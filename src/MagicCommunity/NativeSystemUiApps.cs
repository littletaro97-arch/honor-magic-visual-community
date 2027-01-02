using System.Diagnostics;
using System.IO;
using System.Text.Json;
using System.Text;
using System.Text.Json.Nodes;
using static MagicCommunity.NativeSystemPanel;

namespace MagicCommunity;

internal sealed partial class NativeSystemUiSession
{
    private WindowsStartCatalog? startCatalog;
    private WindowsStartViews? startViews;
    private string? windowsAppsView;
    private string AllAppsMode => WindowsStartViews.Resolve(appsLayout.AllAppsView, windowsAppsView);
    private StartApplication[] windowsPinnedApps = [], pinnedApps = [];
    private HashSet<string> windowsPinnedIds=new(StringComparer.Ordinal);
    private StartApplication[] applicationEntries => startCatalog?.All ?? [];
    private readonly Dictionary<string, StartApplication> offeredApps = new(StringComparer.Ordinal);
    private readonly object appScanGate = new();
    private CancellationTokenSource? startCatalogDemand;
    private Func<CancellationToken,Task<WindowsStartCatalog>> readStartCatalog = WindowsStartCatalog.Read;
    private Func<CancellationToken,StartRecentItem[]> readStartRecent = WindowsStartRecent.Read;
    private Task<WindowsStartCatalog>? appScan;
    private CancellationToken StartCatalogCancellation()
    {
        // Called only under appScanGate after the effective-mode check.
        startCatalogDemand ??= CancellationTokenSource.CreateLinkedTokenSource(stop.Token);
        return startCatalogDemand.Token;
    }
    private void ResetStartCatalogDemand(bool shutdown=false)
    {
        CancellationTokenSource? previous; Task pending;
        lock(appScanGate)
        {
            previous=startCatalogDemand;startCatalogDemand=null;
            pending=Task.WhenAll(appScan??Task.CompletedTask,recentScan??Task.CompletedTask,startPreparation.Pending??Task.CompletedTask);
            startPreparation.Clear();
            appScan=null;recentScan=null;shownRecent=[];
            if(UsesWindowsStart||shutdown)
            {
                startCatalog=null;startViews=null;windowsPinnedApps=[];pinnedApps=[];
                offeredApps.Clear();offeredFolderMembers.Clear();
            }
        }
        if(previous is null)return;
        try { previous.Cancel(); }
        catch(Exception error) when(error is not OutOfMemoryException) { LogStart("native_start_cancel_failed",new{reason=error.GetType().Name}); }
        _=pending.ContinueWith(task=>{_ = task.Exception;previous.Dispose();},CancellationToken.None,
            TaskContinuationOptions.ExecuteSynchronously,TaskScheduler.Default);
    }
    private Task<StartRecentItem[]>? recentScan;
    private StartRecentItem[] shownRecent = [];
    private DateTimeOffset appsRead;
    private long startLayoutStamp;
    private long loadedStartCacheStamp = -1;
    private string StartPinCachePath => Path.Combine(deployment.DataDirectory, "start-pin-cache.json");
    private bool appsAll;
    private bool launcherGrid;
    // Retain only application identities in memory. Freeze the order per opening.
    private readonly List<(string id,string exe,string aumid)> gridHistory = [];
    private (string id,string exe,string aumid)[] gridOrder = [];

    private string GridHistoryPath=>Path.Combine(deployment.DataDirectory,"launcher-recent.json");
    private bool gridHistoryLoaded;
    private void ReadHistoryOnce(){
        if(gridHistoryLoaded)return;
        gridHistoryLoaded=true;
        try{
            if(File.Exists(GridHistoryPath))
                foreach(var saved in (JsonSerializer.Deserialize<string[]>(File.ReadAllText(GridHistoryPath))??[])
                    .Where(x=>!string.IsNullOrEmpty(x)&&x.Length<=512).Distinct().Take(8))
                    gridHistory.Add((saved,"",""));
        }catch(Exception ex) when(ex is IOException or UnauthorizedAccessException or JsonException){}
    }
    private void RememberGridApp(string id,string exe,string aumid)
    {
        if(id.Length==0 && exe.Length==0 && aumid.Length==0)return;
        lock(gridHistory){
            ReadHistoryOnce();
            var key=(id,exe,aumid);
            if(gridHistory.Count>0 && gridHistory[0]==key)return;
            gridHistory.Remove(key);
            gridHistory.Insert(0,key);
            if(gridHistory.Count>40)gridHistory.RemoveAt(40);
            if((startCatalog??(appScan is {IsCompletedSuccessfully:true} scan?scan.Result:null)) is {} cat)
                SaveRecentGrid(cat);
        }
    }
    private void SaveRecentGrid(WindowsStartCatalog cat){
        lock(gridHistory){
            ReadHistoryOnce();
            var ordered=RecentItems(cat.All,gridHistory).Select(a=>a.Id).ToArray();
            if(ordered.Length==0||ordered.SequenceEqual(lastSaved))return;
            try{StateStore.AtomicWrite(GridHistoryPath,JsonSerializer.Serialize(ordered),null);lastSaved=ordered;}
            catch(Exception ex) when(ex is IOException or UnauthorizedAccessException){}
        }
    }
    private string[] lastSaved=[];
    private HashSet<string>? gridWindowIds;
    private void ObserveGridFocus(JsonElement snapshot)
    {
        var windows=Array(snapshot,"windows").ToArray();
        var now=windows.Select(w=>Text(w,"id")).ToHashSet(StringComparer.Ordinal);
        var previous=Interlocked.Exchange(ref gridWindowIds,now);
        foreach(var w in windows.OrderBy(w=>Flag(w,"focused"))){
            if(!Flag(w,"focused") && (previous is null || previous.Contains(Text(w,"id"))))continue;
            string exe=Text(w,"executable"),umid=Text(w,"aumid"),id="";
            // Match hosted apps without retaining titles or document names.
            string title=Text(w,"title");
            if(title.Length is >0 and <100 && (exe.EndsWith("ApplicationFrameHost.exe",StringComparison.OrdinalIgnoreCase)
                ||exe.Contains(@"\WindowsApps\",StringComparison.OrdinalIgnoreCase)||umid.Length>0)){
                var names=applicationEntries.Where(a=>string.Equals(a.Name,title,StringComparison.OrdinalIgnoreCase)).Take(2).ToArray();
                if(names.Length==1)id=names[0].Id;
            }
            RememberGridApp(id,exe,umid);
        }
    }
    private static StartApplication[] RecentItems(StartApplication[] list,IEnumerable<(string id,string exe,string aumid)> order)
    {
        var recent=new List<StartApplication>();
        var gridRecent=new HashSet<string>();
        foreach(var key in order){
            var found=list.FirstOrDefault(a=>key.id.Length>0 && a.Id==key.id || key.aumid.Length>0 &&
                string.Equals(a.Aumid,key.aumid,StringComparison.OrdinalIgnoreCase));
            if(found is null && key.exe.Length>0){
                var matches=list.Where(a=>string.Equals(a.ResolvedExecutable,key.exe,StringComparison.OrdinalIgnoreCase)
                    ||string.Equals(a.Target,key.exe,StringComparison.OrdinalIgnoreCase)).Take(2).ToArray();
                if(matches.Length==1)found=matches[0];
            }
            if(found is not null && gridRecent.Add(found.Id))recent.Add(found);
            if(recent.Count==8)break;
        }
        return recent.ToArray();
    }
    private StartApplication[] gridSide=[];
    private StartApplication[] LauncherItems(WindowsStartCatalog catalog){
        var list=LauncherCatalog.Unique(catalog.All.Where(LauncherCatalog.Include))
            .OrderBy(a=>LauncherCatalog.Initial(a.Name)).ThenBy(a=>a.Name,LauncherCatalog.Names).ThenBy(a=>a.Id,StringComparer.Ordinal).ToArray();
        SaveRecentGrid(catalog);
        gridSide=RecentItems(list,gridOrder).Take(5).ToArray();
        return list;
    }
    private async Task GridWebSearch(string query,string token)
    {
        query=query.Trim();
        if(query.Length==0)return;
        try{
            var target=CompositionDesktopRuntime.BrowserSearch(query);
            await Task.Run(()=>Process.Start(target)?.Dispose(),stop.Token);
            await popups.Close(stop.Token);
        }catch(Exception e) when(e is InvalidOperationException or System.ComponentModel.Win32Exception){
            appsNotice="无法启动默认浏览器，请检查系统默认应用设置。";
            await UpdateAppsPanel(token,true);
        }
    }
    private string appsSearch = "", appsNotice = "", appsSelectedGroup = "";
    private const int SearchSubmit = 21;
    private int appsWindowFirst, appsFolderFirst, appsRevision;
    private StartApplication? appsFolder;
    private StartMenuLayout appsLayout = StartMenuLayout.Empty;
    private readonly HashSet<string> offeredFolderMembers = new(StringComparer.Ordinal);
    private bool appsFoldersWritable;
    private FolderDraft? appsFolderDraft;
    private sealed record FolderDraft(string Id, HashSet<string> Items)
    {
        internal string Name { get; set; } = "";
    }
    private readonly Dictionary<string, bool> trayPromoted = new(StringComparer.Ordinal);
    private readonly List<string> trayOrder = [];
    private bool trayListView;
    private readonly Dictionary<string, bool> trayLowerMenu = new(StringComparer.Ordinal);

    private void ResetAppsScroll()
    {
        appsWindowFirst = appsFolderFirst = 0;
        appsSelectedGroup = "";
        appsRevision++;
    }

    private StartApplication[] AppsItems()
    {
        if (appsFolderDraft is { } draft)
        {
            var otherMembers = appsLayout.Folders.Where(folder => folder.Id != draft.Id)
                .SelectMany(folder => folder.Items).ToHashSet(StringComparer.Ordinal);
            return pinnedApps.Where(app => app.Available && !otherMembers.Contains(app.Id)).ToArray();
        }
        if (!appsAll) return StartMenuFolders.Pinned(pinnedApps, appsLayout.Folders, appsLayout.Order).Where(a=>a.Children is not null || LauncherCatalog.Include(a)).ToArray();
        if (startCatalog is null) return [];

        startViews ??= new(startCatalog);
        if (launcherGrid) return LauncherItems(startCatalog);
        return AllAppsMode == WindowsStartViews.Category ? startViews.Categories : startViews.Alphabetical;
    }

    private void WarmStartCatalog() => _ = PrepareAndWarmStart();

    private void BeginAppScan(long stamp)
    {
        if(UsesWindowsStart||Volatile.Read(ref closing)!=0)throw new OperationCanceledException();
        startLayoutStamp = stamp;
        appsRead = DateTimeOffset.UtcNow;
        Interlocked.Increment(ref startCatalogReads);
        var epoch=Interlocked.Read(ref startModeGeneration);var cancellation=StartCatalogCancellation();
        appScan = Task.Run(()=>LoadStartCatalog(stamp,epoch,cancellation),cancellation);
    }

    private async Task<WindowsStartCatalog> LoadStartCatalog(long stamp,long epoch,CancellationToken cancellation)
    {
        var timer = Stopwatch.StartNew();
        cancellation.ThrowIfCancellationRequested();
        long before=stamp!=0?stamp:WindowsStartCatalog.LayoutStamp();
        var catalog = await readStartCatalog(cancellation).ConfigureAwait(false);
        lock(appScanGate)
        {
            cancellation.ThrowIfCancellationRequested();
            if(UsesWindowsStart||epoch!=Interlocked.Read(ref startModeGeneration)||Volatile.Read(ref closing)!=0)throw new OperationCanceledException(cancellation);
        }
        // File enumeration and atomic cache writes must never hold appScanGate.
        // The first frame can keep using the last immutable catalog meanwhile.
        if(catalog.Pins is {} pins&&before!=0&&before==WindowsStartCatalog.LayoutStamp())
            WindowsStartCatalog.SavePinCache(StartPinCachePath,before,pins);
        LauncherCatalog.CheckIcons(catalog.All,cancellation);
        SaveRecentGrid(catalog);
        log("independent_apps_catalog_ready", new { ms = timer.ElapsedMilliseconds, pins = catalog.Pins?.Length, all = catalog.All.Length });
        return catalog;
    }
    private Task<NativeSystemPanel> AppsPanel(bool opening = false, bool preserveScroll = false, string? initialSearch = null)
    {
        if(UsesWindowsStart||Volatile.Read(ref closing)!=0)throw new OperationCanceledException();
        Interlocked.Increment(ref startPanelBuilds);
        if (opening)
        {
            appsAll = true;
            launcherGrid = true;
            lock(gridHistory){ ReadHistoryOnce();gridOrder=gridHistory.ToArray(); }
            ClearAppsSearch();
            appsNotice = "";
            appsFolder = null;
            appsFolderDraft = null;
            ResetAppsScroll();
            WarmStartCatalog();
            if(startPreparation.Cached is {} prepared)ApplyStartOpening(prepared);
            shownRecent = [];
            lock(appScanGate){var cancellation=StartCatalogCancellation();recentScan=Task.Run(()=>readStartRecent(cancellation),cancellation);}
        }

        if (opening && initialSearch is not null) PrepareAppsSearch(initialSearch);

        Task<WindowsStartCatalog> scan;
        lock (appScanGate)
        {
            long stamp = opening ? startPreparation.Cached?.Stamp??startLayoutStamp : startLayoutStamp;
            if (appScan is { IsCompletedSuccessfully: true } completed && !ReferenceEquals(startCatalog, completed.Result))
            {
                bool keepPosition = !opening && launcherGrid && appsAll && startCatalog is not null &&
                    startCatalog.All.Select(a=>a.Id).SequenceEqual(completed.Result.All.Select(a=>a.Id));
                startCatalog = completed.Result;
                startViews = null;
                if (startCatalog.Pins is not null) windowsPinnedApps = startCatalog.Pins;
                if(keepPosition) preserveScroll = true;
                else { ResetAppsScroll(); preserveScroll = false; }
            }

            if (appScan is null || opening && appScan.IsCompleted)
                BeginAppScan(stamp);
            scan = appScan!;

        }

        pinnedApps = MergeStartPins();
        var draft = appsFolderDraft;
        if (draft is null && appsSearch.Length != 0) return Task.FromResult(AppsSearchPanel());
        bool canGroup = CanGroupApps;
        var panel = new NativeSystemPanel();
        var list = AppsItems();
        var (first, length) = NativeAppsLayout.Window(appsWindowFirst, list.Length);
        var openedFolder = draft is null ? appsFolder : null;
        var children = openedFolder?.Children ?? [];
        var (childFirst, childLength) = NativeAppsLayout.Window(appsFolderFirst, children.Length, NativeAppsLayout.FolderWindowCapacity);
        bool canMoveMembers = !appsAll && appsFoldersWritable && openedFolder is not null &&
            appsLayout.Folders.Any(folder => folder.Id == openedFolder.Id);
        panel.Data["appsView"] = draft is not null ? "edit" : appsAll ? "all" : "favorites";
        panel.Data["appsTitle"] = draft is null ? "" : draft.Id.Length == 0 ? "新建文件夹" : "编辑文件夹";
        panel.Data["appsFolderId"] = openedFolder?.Id ?? "";
        panel.Data["appsFolderTitle"] = openedFolder?.Name ?? "";
        panel.Data["appsCanMoveMembers"] = canMoveMembers;
        panel.Data["appsFolderStart"] = childFirst;
        panel.Data["appsFolderTotal"] = children.Length;
        panel.Data["appsRevision"] = appsRevision;
        panel.Data["appsCanGroup"] = canGroup;
        if (preserveScroll) panel.Data["appsPreserveScroll"] = true;
        panel.Data["appsStart"] = first;
        panel.Data["appsLoaded"] = length;
        panel.Data["appsTotal"] = list.Length;
        if (appsAll)
        {
            panel.Data["appsMode"] = launcherGrid ? "launcher" : AllAppsMode;
            panel.Data["appsModePreference"] = WindowsStartViews.Known(appsLayout.AllAppsView) ?? "follow";
            if (!launcherGrid && AllAppsMode != WindowsStartViews.Category && startViews is not null)
                panel.Data["appsAlphabet"] = JsonSerializer.SerializeToNode(startViews.LetterGroups.Select(group =>
                    new { label = group.Label, count = group.Count }));
        }
        panel.Data["hostPid"] = Environment.ProcessId;
        void Control(string id, string label, string kind, string control = "button") =>
            panel.Add(id, label, command: Local("apps-control", new { kind }), control: control);

        Control("search", "搜索应用和本机文件", "search", "text");
        Control("apps-search-submit", "资源管理器", "search-submit");
        if (draft is not null)
        {
            Control("apps-back", "取消", "back");
            panel.Data["favoriteFolderName"] = draft.Name;
            Control("folder-name", "文件夹名称", "save", "text");
            Control("apps-folder-save", "完成", "save");
            if (draft.Id.Length > 0) Control("apps-folder-remove", "解散文件夹", "remove");
            panel.Add("apps-folder-hint", appsNotice.Length != 0 ? appsNotice : "点选要放入文件夹的固定应用", control: "label");
        }
        else
        {
            Control("apps-view", appsAll ? "已固定" : "全部应用", "view");
            if (!appsAll && appsFoldersWritable) Control("apps-folder-add", "新建文件夹", "new");
            if (appsAll && openedFolder is null)
            {
                Control("apps-display", launcherGrid ? "视图 · 网格" : "视图 · " + WindowsStartViews.Label(AllAppsMode), "display");
                if (!launcherGrid && AllAppsMode != WindowsStartViews.Category && list.Length > 0)
                    Control("apps-index", "字母索引", "index");
            }
            if (openedFolder is not null)
            {
                Control("apps-folder-close", "关闭文件夹", "back");
                if (canMoveMembers)
                {
                    Control("apps-folder-title", openedFolder.Name, "rename", "text");
                    Control("apps-folder-edit", "编辑", "edit");
                }
                if (childLength < children.Length) Control("apps-folder-scroll", "", "folder-scroll");
            }
        }
        if (length < list.Length) Control("apps-scroll", "", "scroll");
        if (draft is null && appsNotice.Length != 0) panel.Add("apps-notice", appsNotice, control: "label");

        offeredApps.Clear();
        offeredFolderMembers.Clear();
        var rows = panel.Data["rows"]!.AsArray();
        void AddTiles(StartApplication[] items, int offset, int count, bool inFolder, bool side=false)
        {
            var identities = new HashSet<string>(StringComparer.Ordinal);
            for (int index = 0; index < offset + count; index++)
            {
                var app = items[index];
                string id = identities.Add(app.Id) ? app.Id : app.Id + "-" + index;
                string rowId = side ? "app:recent-grid:" + id : inFolder ? "app:inside:" + id : id;
                if (index < offset) continue;
                offeredApps.Add(rowId, app);
                if (inFolder) offeredFolderMembers.Add(rowId);
                var item = new { id = app.Id, rowId, path = app.Target, location = app.Location, umid = app.Aumid, label = app.Name };
                string label = app.Name.Length <= 128 ? app.Name : app.Name[..(char.IsHighSurrogate(app.Name[127]) ? 127 : 128)];
                panel.Add(rowId, label, command: app.Available ? Local("apps-item", item) : null,
                    image: app.Children is null ? NativeAppsLayout.IconPath(app) : "", active: draft?.Items.Contains(app.Id) == true || app.Id == appsSelectedGroup);
                var row = rows.Last()!.AsObject();
                AddStartAppMetadata(row, app);
                if (side) row["gridRecent"] = true;
                if (canGroup || canMoveMembers) row["appIdentity"] = app.Id;
                // Keep the combined grid and folder response inside the renderer transport budget.
                if (row["folderIcons"] is JsonArray previews)
                    while (previews.Count > 0 && Encoding.UTF8.GetByteCount(row.ToJsonString()) > 1600)
                        previews.RemoveAt(previews.Count - 1);
                if (Encoding.UTF8.GetByteCount(row.ToJsonString()) > 1600)
                {
                    row["image"] = "";
                    row["iconUmid"] = "";
                }
            }
        }

        if(launcherGrid && appsAll && startCatalog is not null)AddTiles(gridSide,0,gridSide.Length,false,true);
        AddTiles(list, first, length, false);
        if (openedFolder is not null) AddTiles(children, childFirst, childLength, true);

        if (list.Length == 0)
        {
            string status = !scan.IsCompleted ? "正在读取 Windows 开始菜单…"
                : scan.IsFaulted || scan.IsCanceled ? "Windows 应用目录暂不可用"
                : !appsAll && startCatalog?.PinReadError is not null ? "暂时无法读取 Windows 已固定"
                : appsAll ? "没有匹配的应用" : "暂无已固定项目";
            panel.Add("apps-status", status, control: "label");
        }
        if (!appsAll && draft is null && openedFolder is null && recentScan is { IsCompletedSuccessfully: true } read)
        {
            shownRecent = read.Result;
            foreach (var recent in shownRecent)
            {
                panel.Add(recent.Id, recent.Name, command: Local("apps-recent", new { path = recent.Link }), image: recent.Link);
                rows.Last()!.AsObject()["imageVersion"] = recent.LastWriteTicks.ToString(System.Globalization.CultureInfo.InvariantCulture);
            }
        }
        AddAppsFooter(panel, showShortcuts: draft is null);
        return Task.FromResult(panel);
    }

    private IEnumerable<StartApplication> StartPinCatalog() => applicationEntries.Concat(startCatalog?.SearchOnly ?? [])
        .Concat((startCatalog?.ProgramFolders ?? []).SelectMany(folder => folder.Children ?? []))
        .Concat(appsLayout.DesktopPins??[]);

    private StartApplication[] MergeStartPins()
    {
        var system=StartMenuFolders.CanonicalWindowsPins(windowsPinnedApps,appsLayout);
        windowsPinnedIds=system.Select(pin=>pin.Id).ToHashSet(StringComparer.Ordinal);
        return StartMenuFolders.MergePins(system,appsLayout,StartPinCatalog());
    }
    private string StartPinState(StartApplication app)
    {
        if (!appsFoldersWritable || app.Children is not null || app.TileArguments is not null) return "";
        if (windowsPinnedIds.Contains(app.Id)) return "system";
        return appsLayout.LocalPins?.Contains(app.Id, StringComparer.Ordinal) == true ? "local" : "available";
    }

    private void AddStartAppMetadata(JsonObject row, StartApplication app)
    {
        row["iconUmid"] = app.Aumid;
        if (app.IconVersion.Length > 0) row["imageVersion"] = app.IconVersion;
        row["hasPath"] = app.Target.Length > 0;
        row["hasLocation"] = WindowsStartSearch.IsLocalPath(NativeAppsLayout.IconPath(app));
        row["canRunAs"] = NativeAppsLayout.AdministratorTarget(app).Length != 0;
        row["secondaryTile"] = app.TileArguments is not null;
        row["folder"] = app.Children is not null;
        bool category = app.Id.StartsWith(WindowsStartViews.CategoryPrefix, StringComparison.Ordinal);
        if (app.Children is { } members && (category || app.Id.StartsWith("app:folder:", StringComparison.Ordinal)))
        {
            row["folderKind"] = category ? "category" : "group";
            var icons = new JsonArray();
            foreach (var member in members.Take(category ? 7 : 4))
            {
                string path = NativeAppsLayout.IconPath(member);
                icons.Add(new JsonObject {
                    ["id"] = "apps-folder-icon:" + row["id"]!.GetValue<string>() + ":" + member.Id,
                    ["image"] = path.Length <= 384 ? path : "",
                    ["iconUmid"] = member.Aumid.Length <= 160 ? member.Aumid : "",
                    ["imageVersion"] = member.IconVersion
                });
            }
            row["folderIcons"] = icons;
        }
        row["startPin"] = StartPinState(app);
    }

    private async Task ChangeStartPin(StartApplication app, bool pinned, string token)
    {
        await popupGate.WaitAsync(stop.Token);
        try
        {
            lock (currentGate) if (currentToken != token) return;
            if (StartPinState(app) != (pinned ? "available" : "local")) return;
            var next = StartMenuFolders.SetLocalPin(appsLayout, app.Id, pinned);
            StartMenuFolders.Write(deployment.DataDirectory, next);
            appsLayout = next;
            if (!pinned && appsFolder is { } open && appsLayout.Folders.Any(folder => folder.Id == open.Id))
            {
                var pins = MergeStartPins();
                appsFolder = StartMenuFolders.Pinned(pins, appsLayout.Folders, appsLayout.Order).FirstOrDefault(folder => folder.Id == open.Id);
            }
            else if (!pinned && appsFolder is { } old && old.Id.StartsWith("app:folder:", StringComparison.Ordinal))
                appsFolder = null;
            appsRevision++;
            await UpdateAppsPanel(token, preserveScroll: true);
        }
        finally { popupGate.Release(); }
    }

    private async Task StartAppAction(StartApplication app, StartContextAction action, string token)
    {
        if (app.Children is not null || app.TileArguments is not null) return;
        string location = NativeAppsLayout.IconPath(app);
        var args = JsonSerializer.SerializeToElement(new { id = app.Id, path = app.Target, location, umid = app.Aumid, label = app.Name });
        switch (action)
        {
            case StartContextAction.Open: await popups.Close(stop.Token); Launch(args, false); break;
            case StartContextAction.PinDock: await ApplicationCommand(args, "pin"); break;
            case StartContextAction.RunAs:
                string target = NativeAppsLayout.AdministratorTarget(app);
                if (target.Length == 0) return;
                await popups.Close(stop.Token);
                Launch(JsonSerializer.SerializeToElement(new { path = target, umid = app.Aumid }), true);
                break;
            case StartContextAction.OpenLocation when WindowsStartSearch.IsLocalPath(location):
                await ApplicationCommand(args, "open-location"); break;
            case StartContextAction.AppSettings: OpenUri("ms-settings:appsfeatures"); break;
            case StartContextAction.EditIcon: await EditIcon(app.Id); break;
            case StartContextAction.PinStart: case StartContextAction.UnpinStart:
                await ChangeStartPin(app, action == StartContextAction.PinStart, token); break;
        }
    }

    private static readonly (string Icon, string Name, string Location)[] AppsShortcuts =
    [
        ("file", "文档", "shell:Personal"),
        ("download", "下载", "shell:Downloads"),
        ("eighth-note", "音乐", "shell:My Music"),
        ("image", "图片", "shell:My Pictures"),
        ("video", "视频", "shell:My Video"),
        ("folder-open", "文件资源管理器", "")
    ];

    internal static void AddAppsFooter(NativeSystemPanel panel, bool showShortcuts = true)
    {
        if (showShortcuts)
            foreach (var (icon, name, location) in AppsShortcuts)
                panel.Add("apps-shortcut:" + icon, name, command: Local("apps-shortcut", new { location }));
        panel.Add("apps-power", "电源", command: Local("panel", new { kind = NativePopupIds.PowerMenu }));
    }

    internal static ProcessStartInfo AppsShortcutProcess(string location)
    {
        var explorer = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.Windows), "explorer.exe");
        var start = new ProcessStartInfo(explorer) { UseShellExecute = false };
        if (location.Length != 0) start.ArgumentList.Add(location);
        return start;
    }

    private async Task RefreshApplications(string token, long generation)
    {
        long modeEpoch=Interlocked.Read(ref startModeGeneration);
        Task<WindowsStartCatalog>? scan; lock (appScanGate) scan = appScan;
        if (scan is null) return;
        try { await scan; }
        catch (Exception error) when (error is not OutOfMemoryException) { if (stop.IsCancellationRequested||UsesWindowsStart||modeEpoch!=Interlocked.Read(ref startModeGeneration)) return; log("independent_apps_catalog_failed", new { type = error.GetType().Name }); }
        bool entered = false;
        try
        {
            await popupGate.WaitAsync(stop.Token); entered = true;
            lock (currentGate) if (UsesWindowsStart || currentToken != token || popupGeneration != generation || currentKind != "@magic/apps-menu") return;
            if(scan.IsCompletedSuccessfully&&ReferenceEquals(startCatalog,scan.Result))return;
            var panel = await AppsPanel();
            lock (currentGate) { if (currentToken != token || popupGeneration != generation) return; currentPanel = panel; }
            await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), stop.Token);
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested || UsesWindowsStart || modeEpoch!=Interlocked.Read(ref startModeGeneration)) { }
        finally { if (entered) popupGate.Release(); }
    }
    private async Task RefreshRecentApplications(string token, long generation)
    {
        long modeEpoch=Interlocked.Read(ref startModeGeneration);
        var read = recentScan;
        if (read is null) return;
        bool entered = false;
        try
        {
            var recent = await read;
            await popupGate.WaitAsync(stop.Token);
            entered = true;
            lock (currentGate) if (UsesWindowsStart || currentToken != token || popupGeneration != generation || currentKind != "@magic/apps-menu") return;
            if (!ReferenceEquals(read, recentScan) || ReferenceEquals(recent, shownRecent) || recent.Length == 0 ||
                appsAll || appsFolder is not null || appsFolderDraft is not null || appsSearch.Length != 0) return;
            await UpdateAppsPanel(token, preserveScroll: true);
        }
        catch (OperationCanceledException) when (stop.IsCancellationRequested || UsesWindowsStart || modeEpoch!=Interlocked.Read(ref startModeGeneration)) { }
        finally { if (entered) popupGate.Release(); }
    }

    private void BeginAppsFolderEdit(StartMenuFolder? folder)
    {
        if (!appsFoldersWritable) return;
        appsFolderDraft = new(folder?.Id ?? "", new(folder?.Items ?? [], StringComparer.Ordinal)) { Name = folder?.Name ?? "" };
        appsNotice = "";
        ResetAppsScroll();
    }

    private bool CanGroupApps => appsFoldersWritable && !appsAll && appsFolder is null && appsFolderDraft is null;

    private void SaveAppsFolder(FolderDraft draft, bool remove)
    {
        if (!appsFoldersWritable || remove && draft.Id.Length == 0) return;
        try
        {
            var folders = appsLayout.Folders.ToList();
            int index = folders.FindIndex(folder => folder.Id == draft.Id);
            var anchor = index < 0 ? null : folders[index].Anchor;
            var entry = remove ? null : StartMenuFolders.Set(draft.Id, draft.Name, draft.Items, anchor);
            if (index >= 0)
            {
                if (entry is null) folders.RemoveAt(index);
                else folders[index] = entry;
            }
            else if (entry is not null) folders.Add(entry);

            var next = StartMenuFolders.WithFolders(pinnedApps, appsLayout, folders.ToArray());
            StartMenuFolders.Write(deployment.DataDirectory, next);
            appsLayout = next;
            appsFolder = null;
            appsFolderDraft = null;
            appsNotice = "";
            ResetAppsScroll();
        }
        catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidDataException)
        {
            ReportAppsFolderError(error);
        }
    }

    private void ReportAppsFolderError(Exception error)
    {
        appsNotice = error is InvalidDataException ? error.Message : "无法保存文件夹，请重试。";
        log("independent_start_folders_save_failed", new { type = error.GetType().Name });
    }

    private async Task ApplyAppsDrop(JsonElement args, JsonElement drop, string token, StartDrop operation)
    {
        await popupGate.WaitAsync(stop.Token);
        try
        {
            lock (currentGate) if (currentToken != token) return;
            var openFolder = appsFolder;
            string sourceId = Text(args, "rowId");
            string targetId = Text(drop, "destination");
            bool extracting = operation is StartDrop.ExtractBefore or StartDrop.ExtractAfter;
            if (!appsFoldersWritable || appsAll || appsFolderDraft is not null || Number(drop, "value", -1) != appsRevision ||
                !offeredApps.TryGetValue(sourceId, out var source) || source.Id != Text(args, "id") ||
                (openFolder is not null) != offeredFolderMembers.Contains(sourceId))
                return;
            var target = extracting && targetId.Length == 0 ? openFolder : offeredApps.GetValueOrDefault(targetId);
            if (target is null || (openFolder is not null && !extracting) != offeredFolderMembers.Contains(targetId))
                return;

            try
            {
                if (StartMenuFolders.ApplyDrop(pinnedApps, appsLayout, source, target, operation, openFolder?.Id) is { } result)
                {
                    StartMenuFolders.Write(deployment.DataDirectory, result.Layout);
                    appsLayout = result.Layout;
                    appsSelectedGroup = result.Selected;
                    appsNotice = "";
                    appsRevision++;
                    if (extracting) appsFolder = null;
                    else if (openFolder is not null)
                        appsFolder = AppsItems().FirstOrDefault(app => app.Id == openFolder.Id);
                }
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidDataException)
            {
                ReportAppsFolderError(error);
            }

            await UpdateAppsPanel(token, preserveScroll: true);
        }
        finally { popupGate.Release(); }
    }

    private async Task RenameOpenedFolder(string text, string token)
    {
        string name = text.Trim();
        if (name.Length == 0) return;

        await popupGate.WaitAsync(stop.Token);
        try
        {
            lock (currentGate) if (currentToken != token) return;
            if (!appsFoldersWritable || appsAll || appsFolderDraft is not null || appsFolder is not { } open) return;
            int index = System.Array.FindIndex(appsLayout.Folders, folder => folder.Id == open.Id);
            if (index < 0 || appsLayout.Folders[index].Name == name) return;

            try
            {
                var folders = (StartMenuFolder[])appsLayout.Folders.Clone();
                folders[index] = folders[index] with { Name = name };
                var updated = appsLayout with { Folders = folders };
                StartMenuFolders.Write(deployment.DataDirectory, updated);
                appsLayout = updated;
                appsFolder = open with { Name = name };
                appsNotice = "";
                appsRevision++;
            }
            catch (Exception error) when (error is IOException or UnauthorizedAccessException or JsonException or InvalidDataException)
            {
                ReportAppsFolderError(error);
            }

            await UpdateAppsPanel(token, preserveScroll: true);
        }
        finally { popupGate.Release(); }
    }

    private async Task UpdateAppsPanel(string token, bool preserveScroll = false)
    {
        lock(currentGate)if(UsesWindowsStart||currentToken!=token||currentKind!="@magic/apps-menu")return;
        var panel = await AppsPanel(preserveScroll: preserveScroll);
        lock (currentGate) { if (currentToken != token) return; currentPanel = panel; }
        await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), stop.Token);
    }

    private async Task AppsCommand(Command action, JsonElement result, string token)
    {
        long epoch=Interlocked.Read(ref startModeGeneration);
        await keyboardChanges.WaitAsync(stop.Token);
        try
        {
            lock(currentGate)if(UsesWindowsStart||epoch!=Interlocked.Read(ref startModeGeneration)||currentToken!=token||currentKind!="@magic/apps-menu")return;
            await AppsCommandCore(action,result,token);
        }
        finally{keyboardChanges.Release();}
    }
    private async Task AppsCommandCore(Command action, JsonElement result, string token)
    {
        var args = JsonSerializer.SerializeToElement(action.Arguments);
        double pressed = Number(result, "button");
        if (action.Local == "apps-item" && pressed == Math.Truncate(pressed) &&
            pressed is >= (int)StartDrop.Group and <= (int)StartDrop.ExtractAfter)
        {
            await ApplyAppsDrop(args, result, token, (StartDrop)pressed);
            return;
        }

        bool preserveScroll = false;
        var draft = appsFolderDraft;
        var fields = Object(result, "fields");
        if (draft is not null && fields.ValueKind == JsonValueKind.Object &&
            fields.TryGetProperty("folder-name", out var name) && name.ValueKind == JsonValueKind.String)
            draft.Name = name.GetString() ?? "";

        if (action.Local == "apps-control")
        {
            switch (Text(args, "kind"))
            {
                case "view": appsAll = !appsAll; appsFolder = null; ClearAppsSearch(); appsNotice = ""; ResetAppsScroll(); break;
                case "display":
                    if (!appsAll || appsFolder is not null || pressed != Math.Truncate(pressed) || pressed is < 0 or > 3) return;
                    launcherGrid = false;
                    string? choice = WindowsStartViews.Choice((int)pressed);
                    if (choice is null) windowsAppsView = WindowsStartViews.ReadPreference();
                    if (choice != appsLayout.AllAppsView)
                    {
                        var layout = appsLayout with { AllAppsView = choice };
                        if (appsFoldersWritable) StartMenuFolders.Write(deployment.DataDirectory, layout);
                        appsLayout = layout;
                    }
                    ResetAppsScroll();
                    break;
                case "search":
                    var query = Text(fields, "search").Trim();
                    if (draft is not null)
                    {
                        if (pressed == SearchSubmit) await OpenSearchUri(NativeAppsLayout.WindowsSearchUri(query));
                    }
                    else if (pressed == SearchSubmit) await GridWebSearch(query,token);
                    else await StartAppsSearch(query, token);
                    return;
                case "search-submit":
                    var explorerQuery = Text(fields, "search");
                    if (string.IsNullOrWhiteSpace(explorerQuery))
                    {
                        await popups.Close(stop.Token);
                        Process.Start(AppsShortcutProcess(""))?.Dispose();
                    }
                    else await OpenSearchUri(NativeAppsLayout.WindowsSearchUri(explorerQuery));
                    return;
                case "search-web":
                    await GridWebSearch(Text(fields, "search"),token);
                    return;
                case "search-back": ClearAppsSearch(); ResetAppsScroll(); break;
                case "search-filter":
                    string category = Text(args, "value");
                    if (!SearchFilters.Any(filter => filter.Id == category) || category == appsSearchCategory) return;
                    appsSearchCategory = category; appsSearchSelected = ""; ResetAppsScroll(); break;
                case "search-pick":
                    string selected = Text(args, "value");
                    if (appsSearchOffered.FirstOrDefault(item => item.Id == selected) is not { } entry) return;
                    if (pressed != 0)
                    {
                        if (pressed == Math.Truncate(pressed)) await StartSearchAction(entry, (StartContextAction)pressed, token);
                        return;
                    }
                    appsSearchSelected = selected; preserveScroll = true; break;
                case "search-open":
                    await OpenStartSearchResult(Text(args, "value"));
                    return;
                case "scroll": case "folder-scroll":
                    if (!int.TryParse(Text(result, "destination"), out var revision) || revision != appsRevision) return;
                    double request = Number(result, "value", -1);
                    if (request is < 0 or > 16384 || request != Math.Truncate(request)) return;
                    if (Text(args, "kind") == "scroll") appsWindowFirst = (int)request;
                    else appsFolderFirst = (int)request;
                    break;
                case "back":
                    if (draft is not null) { appsFolderDraft = null; ResetAppsScroll(); }
                    else { appsFolder = null; appsFolderFirst = 0; appsRevision++; preserveScroll = true; }
                    appsNotice = ""; break;
                case "rename":
                    await RenameOpenedFolder(Text(fields, "apps-folder-title"), token);
                    return;
                case "new": BeginAppsFolderEdit(null); break;
                case "edit":
                    if (appsLayout.Folders.FirstOrDefault(folder => folder.Id == appsFolder?.Id) is { } local) BeginAppsFolderEdit(local);
                    break;
                case "save": case "remove":
                    if (draft is not null) SaveAppsFolder(draft, Text(args, "kind") == "remove");
                    break;
            }
        }
        else
        {
            if (!offeredApps.TryGetValue(Text(args, "rowId"), out var app) || app.Id != Text(args, "id") || !app.Available)
                throw new InvalidOperationException("应用目录已变化，请重新打开。");
            int button = (int)Number(result, "button");
            if (button == 0 && draft is not null)
            {
                if (!draft.Items.Add(app.Id)) draft.Items.Remove(app.Id);
            }
            else if (button == 0 && app.Children is not null)
            {
                appsFolder = app;
                appsFolderFirst = 0;
                appsNotice = appsSelectedGroup = "";
                appsRevision++;
                preserveScroll = true;
            }
            else
            {
                if (draft is not null || app.Children is not null) return;
                if (button == 0)
                {
                    await popups.Close(stop.Token);
                    if (app.TileArguments is not null) NativeJumpLists.ActivateStartTile(app.Aumid, app.TileArguments);
                    else Launch(args, false);
                    RememberGridApp(app.Id,app.ResolvedExecutable,app.Aumid);
                    return;
                }
                if (pressed == button) await StartAppAction(app, (StartContextAction)button, token);
                return;
            }
        }

        await UpdateAppsPanel(token, preserveScroll);
    }

    internal static async Task<object> ProbeApplications()
    {
        var timer = Stopwatch.StartNew();
        var catalog = await WindowsStartCatalog.Read(CancellationToken.None);
        return new { milliseconds = timer.ElapsedMilliseconds, all = catalog.All.Length,
            unique = catalog.All.Select(a => a.Id).Distinct().Count(), searchOnly = catalog.SearchOnly.Length, programFolders = catalog.ProgramFolders.Length,
            pins = catalog.Pins?.Length, available = catalog.Pins?.Count(a => a.Available),
            systemAppIds = catalog.All.Select(a => a.Id),
            orderedPins = catalog.Pins?.Select(a => new { a.Id, path = a.Target.Length > 0 ? WindowsStartCatalog.Id(a.Target) : null }),
            searchIds = catalog.SearchOnly.Select(a => a.Id),
            catalog.PinReadError, scope = "Read-only Windows catalog. No application launched." };
    }
    internal static bool DefaultLowerTrayMenu(string path) =>
        path.EndsWith(@"\HONOR\PCManager\PCManagerTray.exe", StringComparison.OrdinalIgnoreCase) ||
        path.EndsWith(@"\HONOR\PCManager\PCManager.exe", StringComparison.OrdinalIgnoreCase);

    private JsonElement ProjectTray(JsonElement input)
    {
        var data = JsonObject.Create(input)!;
        var icons = data["icons"]!.AsArray();
        lock (trayPromoted)
        {
            foreach (var item in icons.OfType<JsonObject>())
            {
                string key = item["stableId"]!.GetValue<string>();
                if (trayPromoted.TryGetValue(key, out bool promoted)) item["promoted"] = promoted;
                item["lowerMenu"] = trayLowerMenu.GetValueOrDefault(key, DefaultLowerTrayMenu(item["executable"]?.GetValue<string>() ?? ""));
            }
            // This is a private projection. Clear detaches the nodes so we can
            // reattach in stable order without copying their PNG payloads.
            if(trayOrder.Count>0 && icons.Count>1)
            {
                var sorted=icons.OrderBy(x =>
                {
                    int n=trayOrder.IndexOf(x!["stableId"]!.GetValue<string>());
                    return n<0 ? int.MaxValue : n;
                }).ToArray();
                icons.Clear();
                foreach(var item in sorted)icons.Add(item);
            }
        }
        return JsonSerializer.SerializeToElement(data);
    }
    private void SaveTrayView(bool list)
    {
        lock (trayPromoted)
        {
            if (trayListView == list) return;
            StateStore.AtomicWrite(Path.Combine(deployment.DataDirectory, "tray-preferences.json"),
                NativeTrayView.Serialize(trayPromoted, trayOrder, trayLowerMenu, list), null);
            trayListView = list;
        }
    }

    private async Task TrayPreference(JsonElement args, JsonElement result, string token)
    {
        string receipt = Text(result, "reorderReceipt");
        try
        {
            string id = Text(args, "stableId"), targetId = "";
            int button = (int)Number(result, "button");
            var live = Array(await backend.Request("tray-read", new { }, stop.Token), "icons");
            lock (currentGate)
            {
                if (currentToken != token || currentKind != "@magic/system-tray") return;
                if (button == 5)
                {
                    var target = currentPanel?.Commands.GetValueOrDefault(Text(result, "destination"));
                    if (target is null || target.Local != "tray") throw new InvalidDataException("Tray reorder target expired.");
                    targetId = Text(JsonSerializer.SerializeToElement(target.Arguments), "stableId");
                }
            }
            if (!live.Any(icon => Text(icon, "stableId") == id)) throw new InvalidDataException("Tray source expired.");
            lock (trayPromoted)
            {
                var promoted = new Dictionary<string, bool>(trayPromoted, StringComparer.Ordinal);
                var order = trayOrder.ToList();
                var lowerMenu = new Dictionary<string, bool>(trayLowerMenu, StringComparer.Ordinal);
                if (button == 6)
                {
                    bool defaultLower = DefaultLowerTrayMenu(Text(live.First(icon => Text(icon, "stableId") == id), "executable"));
                    bool next = !lowerMenu.GetValueOrDefault(id, defaultLower);
                    if (next == defaultLower) lowerMenu.Remove(id);
                    else lowerMenu[id] = next;
                }
                else if (button == 4) promoted[id] = !(promoted.TryGetValue(id, out bool saved) ? saved : live.Any(icon => Text(icon, "stableId") == id && Flag(icon, "promoted")));
                else
                {
                    var visible = live.Select(icon => Text(icon, "stableId")).Distinct(StringComparer.Ordinal)
                        .OrderBy(key => { int n = order.IndexOf(key); return n < 0 ? int.MaxValue : n; }).ToArray();
                    var moved = NativeTrayOrder.Move(visible, id, targetId, Flag(result, "after"));
                    moved.AddRange(order.Where(key => !visible.Contains(key, StringComparer.Ordinal)));
                    order = moved;
                }
                if (promoted.Count > 256 || order.Count > 256 || lowerMenu.Count > 256) throw new InvalidOperationException("托盘偏好已达到上限。");
                StateStore.AtomicWrite(Path.Combine(deployment.DataDirectory, "tray-preferences.json"), NativeTrayView.Serialize(promoted, order, lowerMenu, trayListView), null);
                trayLowerMenu.Clear(); foreach (var pair in lowerMenu) trayLowerMenu.Add(pair.Key, pair.Value);
                trayPromoted.Clear(); foreach (var pair in promoted) trayPromoted.Add(pair.Key, pair.Value);
                trayOrder.Clear(); trayOrder.AddRange(order);
            }
            await backend.Request("tray-refresh", new { }, stop.Token);
        }
        finally
        {
            // A queued renderer command is not a save acknowledgement. Return
            // authoritative order even on rejection, so the preview can settle
            // or roll back without changing pin/hidden state or invoking an app.
            if (receipt.Length > 0)
            {
                var state = presentation.State;
                var providers = new Dictionary<string, JsonElement>(state.Providers);
                providers["tray"] = ProjectTray(await backend.Request("tray-read", new { }, stop.Token));
                var panel = NativeSystemPanel.Build("@magic/system-tray", state with { Providers = providers });
                panel.Data["hostPid"] = Environment.ProcessId; panel.Data["trayReorderReceipt"] = receipt;
                bool current;
                lock (currentGate) { current = currentToken == token && currentKind == "@magic/system-tray"; if (current) currentPanel = panel; }
                if (current) await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), stop.Token);
            }
        }
    }
}
