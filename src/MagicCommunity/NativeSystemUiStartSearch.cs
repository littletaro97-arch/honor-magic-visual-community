using System.IO;
using System.Text.Json;
using static MagicCommunity.NativeSystemPanel;

namespace MagicCommunity;

internal sealed partial class NativeSystemUiSession
{
    private sealed record SearchEntry(string Id, string Name, string Category, string Path, StartApplication? App = null);
    private static readonly (string Id, string Name)[] SearchFilters =
        [("all", "全部"), ("apps", "应用"), ("files", "文件"), ("folders", "文件夹"), ("photos", "照片")];
    private static string CaptionForSearch(string kind) => SearchFilters.FirstOrDefault(filter => filter.Id == kind).Name ?? "文件";
    private readonly object appsIndexGate = new();
    private readonly SemaphoreSlim appsIndexWorker = new(1, 1);
    private Func<string, CancellationToken, IndexedStartItem[]> readStartIndex = WindowsStartSearch.Read;
    private CancellationTokenSource? appsIndexPending;
    private IndexedStartItem[] appsIndexedItems = [];
    private string appsSearchCategory = "all", appsSearchSelected = "";
    private SearchEntry[] appsSearchOffered = [];
    private bool appsIndexBusy, appsIndexUnavailable;

    private void CancelIndexSearch()
    {
        lock (appsIndexGate)
        {
            appsIndexPending?.Cancel();
            appsIndexPending = null;
        }
    }

    private void ClearAppsSearch()
    {
        CancelIndexSearch();
        appsSearch = appsSearchSelected = "";
        appsSearchCategory = "all";
        appsIndexedItems = [];
        appsSearchOffered = [];
        appsIndexBusy = appsIndexUnavailable = false;
    }

    private bool PrepareAppsSearch(string query)
    {
        if (query == appsSearch || NativeAppsLayout.WindowsSearchUri(query) is null && query.Length != 0) return false;
        ClearAppsSearch();
        appsSearch = query;
        appsFolder = null;
        appsIndexBusy = query.Length != 0;
        ResetAppsScroll();
        return true;
    }

    private async Task StartAppsSearch(string query, string token)
    {
        if (!PrepareAppsSearch(query)) return;
        await UpdateAppsPanel(token);
        BeginAppsIndex(query, token);
    }

    private void BeginAppsIndex(string query, string token)
    {
        if (!appsIndexBusy || query.Length == 0 || appsSearch != query || string.IsNullOrWhiteSpace(token)) return;
        lock (appsIndexGate)
        {
            if (appsIndexPending is not null) return;
            var request = CancellationTokenSource.CreateLinkedTokenSource(stop.Token);
            appsIndexPending = request;
            _ = QueryAppsIndex(query, token, request);
        }
    }

    private async Task QueryAppsIndex(string query, string token, CancellationTokenSource request)
    {
        try
        {
            await appsIndexWorker.WaitAsync(request.Token).ConfigureAwait(false);
            IndexedStartItem[] items;
            bool unavailable = false;
            try
            {
                items = await Task.Run(() => readStartIndex(query, request.Token), request.Token).ConfigureAwait(false);
            }
            catch (Exception error) when (error is not (OperationCanceledException or OutOfMemoryException))
            {
                items = [];
                unavailable = true;
                log("start_windows_search_unavailable", new { type = error.GetType().Name, errorCode = error.HResult });
            }
            finally { appsIndexWorker.Release(); }

            await popupGate.WaitAsync(request.Token).ConfigureAwait(false);
            try
            {
                lock (currentGate) if (currentToken != token || appsSearch != query) return;
                request.Token.ThrowIfCancellationRequested();
                appsIndexedItems = items;
                appsIndexUnavailable = unavailable;
                appsIndexBusy = false;
                await UpdateAppsPanel(token, preserveScroll: true);
            }
            finally { popupGate.Release(); }
        }
        catch (OperationCanceledException) when (request.IsCancellationRequested) { }
        catch (Exception error) when (error is not OutOfMemoryException)
        { log("start_search_update_failed", new { type = error.GetType().Name }); }
        finally
        {
            lock (appsIndexGate)
            {
                if (appsIndexPending == request) appsIndexPending = null;
                request.Dispose();
            }
        }
    }

    private NativeSystemPanel AppsSearchPanel()
    {
        var panel = new NativeSystemPanel();
        panel.Data["appsView"] = "search";
        panel.Data["appsRevision"] = appsRevision;
        panel.Data["hostPid"] = Environment.ProcessId;
        var applications = applicationEntries.Concat(startCatalog?.SearchOnly ?? [])
            .Where(app => app.Available && app.Children is null && ApplicationSearchFiles.Matches(app.Name, app.Target, appsSearch))
            .DistinctBy(app => app.Id).OrderBy(app => !app.Name.Equals(appsSearch, StringComparison.CurrentCultureIgnoreCase))
            .ThenBy(app => !app.Name.StartsWith(appsSearch, StringComparison.CurrentCultureIgnoreCase))
            .Take(24).Select(app => new SearchEntry("app-" + app.Id, app.Name, "apps", app.Target, app));
        var files = appsIndexedItems.Select(item => new SearchEntry("file-" + WindowsStartCatalog.Id(item.Path),
            item.Name, item.Category, item.Path));
        appsSearchOffered = applications.Concat(files)
            .Where(item => appsSearchCategory == "all" || item.Category == appsSearchCategory).ToArray();
        var selected = appsSearchOffered.FirstOrDefault(item => item.Id == appsSearchSelected) ?? appsSearchOffered.FirstOrDefault();
        appsSearchSelected = selected?.Id ?? "";

        void Control(string id, string label, string operation, string value = "", string control = "button", bool active = false)
            => panel.Add(id, label, command: Local("apps-control", new { kind = operation, value }), control: control, active: active);
        Control("search", "搜索应用和本机文件", "search", control: "text");
        Control("apps-search-submit", "资源管理器", "search-submit");
        Control("apps-search-web", "网页搜索 · Enter", "search-web");
        Control("apps-search-back", "返回", "search-back");
        foreach (var facet in SearchFilters)
            Control("search-filter:" + facet.Id, facet.Name, "search-filter", facet.Id, active: appsSearchCategory == facet.Id);
        foreach (var item in appsSearchOffered)
        {
            string description = item.App is null ? Path.GetDirectoryName(item.Path) ?? "" : "应用";
            string label = item.Name.Length <= 128 ? item.Name : item.Name[..128];
            panel.Add("search-result:" + item.Id, label, description,
                Local("apps-control", new { kind = "search-pick", value = item.Id }),
                image: item.App is { } application ? NativeAppsLayout.IconPath(application) : "", active: item.Id == appsSearchSelected);
            var row = panel.Data["rows"]!.AsArray().Last()!.AsObject();
            row["searchCategory"] = item.Category;
            if (item.App is { } app) AddStartAppMetadata(row, app);
            else row["hasLocation"] = WindowsStartSearch.IsLocalPath(item.Path);
        }
        if (selected is not null)
        {
            panel.Data["appsSearchName"] = selected.Name;
            panel.Data["appsSearchCategoryName"] = CaptionForSearch(selected.Category);
            panel.Data["appsSearchCategoryId"] = selected.Category;
            panel.Data["appsSearchPath"] = selected.Path;
            panel.Data["appsSearchRow"] = "search-result:" + selected.Id;
            Control("apps-search-open", "打开", "search-open", selected.Id);
        }
        string status = appsIndexBusy ? "正在搜索本机文件…"
            : appsIndexUnavailable ? "Windows 索引暂不可用，可在资源管理器继续搜索"
            : appsSearchOffered.Length == 0 ? "没有匹配的结果" : "";
        if (status.Length != 0) panel.Add("apps-search-status", status, control: "label");
        AddAppsFooter(panel);
        return panel;
    }

    private async Task StartSearchAction(SearchEntry item, StartContextAction action, string token)
    {
        if (item.App is { } app) { await StartAppAction(app, action, token); return; }
        if (!WindowsStartSearch.IsLocalPath(item.Path) || !File.Exists(item.Path) && !Directory.Exists(item.Path)) return;
        switch (action)
        {
            case StartContextAction.Open: await OpenStartSearchResult(item.Id); break;
            case StartContextAction.OpenLocation:
                await ApplicationCommand(JsonSerializer.SerializeToElement(new { path = item.Path }), "open-location"); break;
            case StartContextAction.CopyPath:
                await ui.InvokeAsync(() => System.Windows.Clipboard.SetText(item.Path)); break;
        }
    }

    private async Task OpenStartSearchResult(string id)
    {
        var item = appsSearchOffered.FirstOrDefault(candidate => candidate.Id == id);
        if (item is null) return;
        LaunchSearchItem(item);
        await popups.Close(stop.Token);
    }

    private void LaunchSearchItem(SearchEntry item)
    {
        if (item.App is { } app){
            Launch(JsonSerializer.SerializeToElement(new { id = app.Id, path = app.Target, umid = app.Aumid }), false);
            RememberGridApp(app.Id,app.ResolvedExecutable,app.Aumid);
        }
        else if (WindowsStartSearch.IsLocalPath(item.Path) && (File.Exists(item.Path) || Directory.Exists(item.Path)))
            OpenUri(item.Path);
        else throw new FileNotFoundException("Windows 搜索中的文件已移动或不可访问。");
    }

    private async Task OpenSearchUri(string? uri)
    {
        if (uri is null) return;
        OpenUri(uri);
        await popups.Close(stop.Token);
    }
}
