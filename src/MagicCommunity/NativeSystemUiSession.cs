using System.Collections.Concurrent;
using System.Diagnostics;
using System.IO;
using System.Runtime.InteropServices;
using System.Text.Json;
using System.Text.Json.Nodes;
using System.Windows;
using System.Windows.Threading;
using static MagicCommunity.NativeSystemPanel;

namespace MagicCommunity;

// The independent backend owns only this session. There is no legacy discovery,
// HTTP system-host forwarding or background service fallback in this adapter.
internal sealed partial class NativeSystemUiSession : IDisposable
{
    private readonly NativeSystemDeployment deployment;
    private readonly NotificationHintSettings notificationHints;
    private readonly NativeSystemClient backend;
    private readonly NativeMediaEndpoints mediaEndpoints;
    private readonly NativeNetworkPortal networkPortal;
    private readonly NativeNetworkDetails networkDetails, bluetoothDetails;
    private readonly ToolbarExtensions extensions;private int extensionProjectionQueued;
    private readonly NativeToolbarMusic music;
    private readonly NativeAiWebLauncher aiWeb;
    private readonly NativeControlCenter controlCenter;
    private readonly NativeMobileHotspot mobileHotspot;
    private readonly NativePowerTimers powerTimers;
    private ExternalAppMemoryScheduler? externalMemory;
    private Action? releaseMemoryPreferences;
    private WindowsAccountAvatar? userAvatar;
    private readonly ElevatedWindowActions elevatedWindows;
    private readonly NativeSystemPresentationSession presentation;
    private readonly CommunitySettingsDock settingsDock;
    private readonly CompositionShellSession shell;
    private readonly CompositionPopupSession popups;
    private readonly Dispatcher ui;
    private readonly int renderer;
    private readonly Func<string, Task> community;
    private readonly Action<string, object> log;
    private readonly Func<object, Task> send;
    private readonly CancellationTokenSource stop = new();
    // Project copies the provider dictionary, retaining the same immutable JsonElement
    // until a tray read, reconfiguration or removal. Publish source and map together.
    private sealed record TrayImages(JsonElement Source,IReadOnlyDictionary<string,JsonElement> Entries)
    {
        internal static readonly TrayImages Empty=new(default,new Dictionary<string,JsonElement>(StringComparer.Ordinal));
        // Borrow immutable nodes from this provider only. Decode the requested
        // value directly into the wire payload, without retaining a UTF-16 URI.
        internal string? Png(string id)=>Entries.TryGetValue(id,out var node)?node.GetString():null;
        internal TrayImages Next(JsonElement source)
        {
            if(Source.Equals(source))return this;
            if(source.ValueKind!=JsonValueKind.Object||!source.TryGetProperty("icons",out var icons)||icons.ValueKind!=JsonValueKind.Array)return Empty;
            var entries=new Dictionary<string,JsonElement>(StringComparer.Ordinal);
            foreach(var icon in icons.EnumerateArray())
            {
                if(icon.ValueKind!=JsonValueKind.Object||!icon.TryGetProperty("png",out var png)||png.ValueKind!=JsonValueKind.String)continue;
                // Unescaped length cannot exceed the UTF-8 length between quotes.
                // At the boundary apply the original decoded length rule even for escapes.
                int bytes=JsonMarshal.GetRawUtf8Value(png).Length-2;
                if(bytes==0||(bytes>=90000&&png.GetString()!.Length>=90000))continue;
                entries["tray:"+Text(icon,"id")]=png;
            }
            return new(source,entries);
        }
    }
    private TrayImages images=TrayImages.Empty;
    private readonly TaskCompletionSource barsReady = new(TaskCreationOptions.RunContinuationsAsynchronously);
    private View? lastShellView;private long shellPublishes,shellDuplicates;
    internal object Diagnostics => new { shellPublishes=Interlocked.Read(ref shellPublishes),shellDuplicates=Interlocked.Read(ref shellDuplicates),presentation=presentation.Diagnostics };
    private readonly SemaphoreSlim popupGate = new(1, 1), configurationGate = new(1, 1);
    private readonly object currentGate = new();
    private readonly ConcurrentDictionary<string,byte> pendingWindowActions = new();
    private readonly RecycleBinCommand recycleBinCommand = new();
    private readonly ShowDesktopCommand showDesktopCommand = new();
    internal JsonElement LatestSystemSample => presentation.LatestSystemSample;
    internal Task Released { get; private set; } = Task.CompletedTask;
    private readonly NativeNotificationWindows notificationWindows = new();
    private NativeSystemPanel? currentPanel;
    private string? currentToken, currentKind;
    private bool brightnessDiscovering;
    private NativeTaskbarLease? taskbar;
    internal sealed record View(JsonElement Data)
    {
        // The element owns the exact UTF-8 payload. No second long-lived image
        // buffer. Never expose the temporary writer to asynchronous readers.
        private static WeakReference<System.Buffers.ArrayBufferWriter<byte>>? spare;
        internal ReadOnlySpan<byte> Serialized => Data.ValueKind==JsonValueKind.Undefined
            ? default : JsonMarshal.GetRawUtf8Value(Data);
        internal bool Matches(View? other) => ReferenceEquals(this,other) ||
            (other!=null && Serialized.SequenceEqual(other.Serialized));

        internal View Next(JsonObject projected)
        {
            var slot=Interlocked.Exchange(ref spare,null);
            if(slot==null || !slot.TryGetTarget(out var bytes))
            {
                bytes=new System.Buffers.ArrayBufferWriter<byte>(Math.Clamp(Serialized.Length+1024,4096,524288));
                slot=new(bytes);
            }
            try
            {
                using(var writer=new Utf8JsonWriter(bytes))
                    JsonSerializer.Serialize(writer,projected);
                return bytes.WrittenSpan.SequenceEqual(Serialized) ? this : new(JsonElement.Parse(bytes.WrittenSpan));
            }
            finally
            {
                if(bytes.Capacity<=1024*1024)
                {
                    bytes.Clear();
                    Interlocked.CompareExchange(ref spare,slot,null);
                }
            }
        }
    }
    private View latestView = new(default);
    private JsonElement CurrentView => Volatile.Read(ref latestView).Data;
    private int expectedBars, closing, failureSignalled;private bool mediaPopupSubscribed;
    private volatile bool notificationQuiet, windowsNotificationQuiet;
    private WindowsQuietHours? windowsQuietHours;
    private bool NotificationBannersMuted => NativeNotificationQuiet.Muted(notificationQuiet,windowsNotificationQuiet,notificationScheduleQuiet,notificationGameQuiet);
    private readonly PcManagerApplication? pcManager = PcManagerApplication.Find();
    private Task[] work = []; private long startMenuEpoch, quickSettingsEpoch, notificationsEpoch, popupGeneration;
    private NativeSystemUiSession(NotificationHintSettings notificationHints, NativeSystemDeployment deployment, NativeSystemClient backend, CompositionShellSession shell, CompositionPopupSession popups, CompositionPopupSession aiWebPopups, int renderer, Dispatcher ui, Func<string, Task> community, Func<object, Task> send, Action<string, object> log, bool? previousShowPages, ElevatedWindowActions? entranceAccess)
    {
        this.notificationHints = notificationHints;
        this.deployment = deployment; this.backend = backend; this.shell = shell; this.popups = popups; this.renderer = renderer; this.ui = ui; this.community = community; this.send = send; this.log = log;
        mediaEndpoints = new(backend.Request, log);
        captureNotices=new(log);
        elevatedWindows = entranceAccess ?? new(deployment, log);
        settingsDock=new(deployment.Root,deployment.Installed);
        presentation = new(backend, true, deployment.Installed
            ? () => NativeSystemBarDefaults.CreateInstalledConfiguration(previousShowPages ?? true) : null, previousShowPages,
            inputFeedbackDemand: InitialInputFeedbackDemand())
        {
            TrayProjection = ProjectTray, TrayCaptureAvailable = deployment.TrayCaptureAvailable, InputDiagnostic = log, SettingsDock=settingsDock,
            ReadDisplayIdentities = () => Displays.Read().GroupBy(screen => screen.Device, StringComparer.OrdinalIgnoreCase)
                .ToDictionary(group => group.Key, group => group.First().Id, StringComparer.OrdinalIgnoreCase)
        };
        networkDetails = new(ReadNetworkDetails, PublishNetworkDetails, stop.Token);
        bluetoothDetails = new(ct => backend.Request("bluetooth-read", new { }, ct), PublishBluetoothDetails, stop.Token);
        networkPortal=new(PortalChanged,uri=>ui.BeginInvoke(new Action(()=>{if(stop.IsCancellationRequested||Volatile.Read(ref closing)!=0)return;try{OpenUri(uri);}catch(Exception e)when(e is not OutOfMemoryException){log("wifi_auth_open_failed",new{type=e.GetType().Name});}})));
        extensions=new(deployment.DataDirectory,QueueExtensionProjection,log,StateStore.AtomicWrite);shell.ExtensionState=ExtensionRenderState;
        music=new(QueueExtensionProjection,deployment.DataDirectory,(path,text)=>StateStore.AtomicWrite(path,text,null));
        applicationAudioPins = new(deployment.DataDirectory, (path, text) => StateStore.AtomicWrite(path, text, null));
        applicationAudio = new((op, args, ct) => backend.Request(op, args, ct), QueueExtensionProjection, log);
        applicationAudioDemand = new(wanted => applicationAudio.Demand(wanted, stop.Token), error => { if (!stop.IsCancellationRequested) log("application_audio_demand_failed", new { type = error.GetType().Name }); });
        clockPreferences = new(deployment.DataDirectory, StateStore.AtomicWrite);
        controlCenter = new(deployment.DataDirectory, StateStore.AtomicWrite);
        mobileHotspot = new((operation, args, cancellation) => backend.Request(operation, args, cancellation));
        powerTimers = new(deployment.DataDirectory, ui, RunScheduledPower);
        aiWeb = new(deployment.DataDirectory, aiWebPopups, address => OpenUri(address.AbsoluteUri),
            () => AllowSetForegroundWindow((uint)renderer), log, stop.Token);
        LoadPreferences(); notificationHints.Changed += QueueExtensionProjection; shell.InlinePng = Image; popups.InlinePng = Image; shell.BarReady += BarReady;
    }
    internal void RefreshUserAvatar()=>userAvatar?.Refresh();
    private string? Image(string id)
    {
        const string prefix="capture-preview:";
        if(id.StartsWith(prefix,StringComparison.Ordinal))
        {
            string? token;lock(currentGate)token=currentToken;
            if(token is not null)QueueCapturePreview(id[prefix.Length..],token);
            return null; // Recovery publishes through the existing panel update.
        }
        return Volatile.Read(ref images).Png(id);
    }
    internal static async Task<NativeSystemUiSession> Start(AppController controller, NativeSystemDeployment deployment, CompositionShellSession shell, CompositionPopupSession popups, CompositionPopupSession aiWebPopups, int renderer, Dispatcher ui, Func<string, Task> community, Func<object, Task> send, Action<string, object> log, CancellationToken cancellation, ElevatedWindowActions? entranceAccess)
    {
        var startupClock=Stopwatch.StartNew();
        var backend = await NativeSystemClient.Start(deployment.Backend, deployment.Files["MagicSystemNative.exe"],
            cancellation, deployment.DataDirectory, log);
        log("independent_startup_phase",new{stage="backend-connected",elapsedMs=startupClock.Elapsed.TotalMilliseconds});
        bool? previousShowPages = controller.Store.ReadOnly ? null : CommunityPreferences.Load(controller.Root).ShowPages;
        var owner = new NativeSystemUiSession(controller.NotificationHints, deployment, backend, shell, popups, aiWebPopups, renderer, ui, community, send, log, previousShowPages, entranceAccess);
        try
        {
        await owner.InitializeStartMenu(controller);
        if (deployment.StartStyleAvailable) await owner.InitializeStartStyle();
        owner.externalMemory=new(deployment.CodeDirectory,()=>CommunityPreferences.Power().Saver,log);
        void MemoryPreferences(){var p=CommunityPreferences.Load(controller.Root);owner.externalMemory.SetEnabled(p.ExternalAppMemoryScheduling);}
        controller.Changed+=MemoryPreferences;owner.releaseMemoryPreferences=()=>controller.Changed-=MemoryPreferences;MemoryPreferences();

            await ui.InvokeAsync(() =>
            {
                owner.windowsQuietHours = new(ui, owner.WindowsQuietHoursChanged);
                owner.windowsNotificationQuiet = owner.windowsQuietHours.Active;
                owner.notificationQuietClock=new(ui,active=>{owner.notificationScheduleQuiet=active;owner.QueueExtensionProjection();_ = owner.RepublishNotificationQuiet();});
                owner.notificationQuietClock.Configure(owner.QuietOptions);
            });
            var initial = await owner.presentation.Initialize(cancellation);log("independent_startup_phase",new{stage="providers-ready",elapsedMs=startupClock.Elapsed.TotalMilliseconds,providers=owner.presentation.InitialProviderMs});await owner.Publish(initial, cancellation);
            await owner.barsReady.Task.WaitAsync(TimeSpan.FromSeconds(10), cancellation);
            var expiry = deployment.StartAcceptance();
            owner.taskbar = await NativeTaskbarLease.Start(deployment.Guard, deployment.Files["MagicTaskbarGuard.exe"], renderer, backend.ProcessId, expiry,
                Path.Combine(deployment.Root, "runtime/system/native-taskbar"), () => ui.BeginInvoke(new Action(() =>
                {
                    if (Volatile.Read(ref owner.closing) != 0 || ui.HasShutdownStarted || Application.Current is not { } application) return;
                    log("independent_native_lease_ended", new { adapterPid = Environment.ProcessId, backendPid = backend.ProcessId,
                        rendererPid = renderer, firstTransportFailure = backend.FirstTransportFailure });
                    application.Shutdown();
                })), continuous: deployment.Continuous, cancellation: cancellation,
                reportOwner: check => log("native_taskbar_lease_owner", check.Diagnostic("acquire")),
                onVisibilityChanged: owner.WindowsTaskbarVisibilityChanged);
            owner.log("independent_native_ready", new { protocol = NativeSystemClient.Protocol, backendPid = backend.ProcessId, rendererPid = renderer, guardPid = owner.taskbar.ProcessId, expiresUtc = expiry, acceptanceMode=deployment.AcceptanceMode, originalGuiBootstrapped = false, backendDerivedFromSeelen = false, manualAcceptance = "pending" });
            log("independent_startup_phase",new{stage="desktop-ready",elapsedMs=startupClock.Elapsed.TotalMilliseconds});
            if (deployment.MissingOptional.Length > 0)
            {
                log("installed_optional_components_missing", new { files=deployment.MissingOptional, repair=InstalledDesktop.Repair });
                try { await send(new { type="card-notice", title="缺少可选组件，部分功能已停用", text=InstalledDesktop.Repair }); }
                catch (Exception e) when (e is not OutOfMemoryException && !cancellation.IsCancellationRequested)
                { log("installed_repair_notice_failed", new { reason=e.GetType().Name }); }
            }
            var keyboard=ShortcutPreferences.Initialize(controller.Root,controller.Store.ReadOnly);
            try {
                if(keyboard.WinD)
                {
                    try
                    {
                        var saved=keyboard.ReservedDesktop;
                        using var deadline=CancellationTokenSource.CreateLinkedTokenSource(cancellation);
                        deadline.CancelAfter(TimeSpan.FromSeconds(2));
                        bool available=ReservedDesktopShell.Supported&&await ReservedDesktopShell.CheckSavedAsync(saved,
                            ()=>ReservedDesktopShell.ReserveAsync(saved,false,deadline.Token),
                            ()=>log("desktop_reservation_retry",new{readOnly=true}),deadline.Token);
                        log("desktop_reservation_checked",new{available});
                        if(!available)keyboard=keyboard with{WinD=false};
                    }
                    catch(Exception e) when(e is not OutOfMemoryException && !cancellation.IsCancellationRequested)
                    {
                        log("desktop_reservation_unavailable",new{reason=e.GetType().Name});
                        keyboard=keyboard with{WinD=false};
                    }
                }
                try { await owner.SetKeyboardModes(keyboard,cancellation); }
                catch(Exception e) when(keyboard.WinD && e is not OutOfMemoryException && !cancellation.IsCancellationRequested)
                {
                    log("desktop_isolation_unavailable",new{reason=e.GetType().Name});
                    keyboard=keyboard with{WinD=false};
                    await owner.SetKeyboardModes(keyboard,cancellation);
                }
                var receipt=await backend.Request("shortcuts-subscribe",new{enabled=true,production=true},cancellation);
                if(Flag(receipt,"shortcutHookActive")!=(owner.EffectiveKeyboard(keyboard).Modes!=0))throw new IOException("快捷键钩子未就绪。");
                controller.KeyboardPreferences=keyboard;
                if(keyboard.WinD) owner.LogDesktopObserver(receipt);
                owner.presentation.DesktopEvents=update=>owner.ReceiveDesktopEvents(update,controller.KeyboardPreferences);
                controller.ApplyKeyboardPreferences=value=>owner.ChangeKeyboard(controller,value);
                controller.ApplyStartMenuMode=owner.applyStartMode=value=>owner.ChangeStartMenu(controller,value);
            } catch(Exception e) when(e is not OutOfMemoryException && !cancellation.IsCancellationRequested) {
                await backend.Request("shortcuts-subscribe",new{enabled=false},cancellation);
                owner.log("keyboard_capture_unavailable",new{reason=e.GetType().Name});
            }
            using (var process = Process.GetCurrentProcess()) StateStore.AtomicWrite(Path.Combine(deployment.Root, "runtime/system/native-ready.json"), JsonSerializer.Serialize(new { schemaVersion = 1, protocol = NativeSystemClient.Protocol, nonce = deployment.Nonce, active = true, keyboardPreferencesVersion = 1, version = AppController.Version, adapterPid = Environment.ProcessId, adapterCreated = process.StartTime.ToFileTimeUtc().ToString(), backendPid = backend.ProcessId, rendererPid = renderer, guardPid = owner.taskbar.ProcessId, expiresUtc = expiry, acceptanceMode=deployment.AcceptanceMode, manualAcceptance = "pending" }), null);
            await ui.InvokeAsync(() => controller.SetAccountAvatar(null));
            owner.userAvatar = new WindowsAccountAvatar(async ct =>
            {
                var result = await backend.Request("user-picture-read", new { }, ct);
                string image = Text(result, "base64");
                return image.Length is > 0 and <= 349528 ? Convert.FromBase64String(image) : null;
            }, (png, portrait) =>
            {
                var settingsUpdate = ui.InvokeAsync(() =>
                {
                    if (Volatile.Read(ref owner.closing) == 0) controller.SetAccountAvatar(portrait);
                }, DispatcherPriority.Background, owner.stop.Token).Task;
                return Task.WhenAll(settingsUpdate, send(new { type = "user-avatar", png }));
            });
            owner.userAvatar.SetEnabled(true);
            owner.work = [owner.Pump(), owner.Commands()];
            await owner.SyncVolumeKeys(cancellation);
            owner.WarmStartCatalog();
            return owner;
        }
        catch { owner.Dispose(); throw; }
    }
    private void BarReady() { if (expectedBars > 0 && shell.ReadyWindowCount >= expectedBars) barsReady.TrySetResult(); }
    private int taskbarPromptState;
    private void ObserveTaskbarPrompt(JsonElement snapshot)
    {
        int state = Flag(snapshot, "uacPending") ? 2 : Flag(snapshot, "taskbarReviewPending") ? 1 : 0;
        if (Interlocked.Exchange(ref taskbarPromptState, state) != state)
            log("taskbar_prompt_state", new { state = state switch { 2 => "system-image", 1 => "restricted-window", _ => "cleared" } });
    }
    private async Task Publish(JsonObject projected, CancellationToken cancellation, bool projectionOnly = false)
    {
        await SyncInputFeedbackDemand(cancellation, ReadInputFeedbackMaster(projected));
        await SyncVolumeKeys(cancellation);
        if(!projectionOnly){notificationWindows.Observe(presentation.State.Snapshot);
            var state=presentation.State;
            ObserveTaskbarPrompt(state.Snapshot);
            ObserveGridFocus(state.Snapshot);
            externalMemory?.Observe(state.Snapshot,state.SystemSample,state.Providers.GetValueOrDefault("media"));
            if(presentation.State.Providers.TryGetValue("wifi",out var wifiStatus))networkPortal.Observe(wifiStatus);
            ProjectJumpLists(projected);extensions.Configure(projected);}
        // Partial refreshes begin with the previous view including its old extensions.
        if (projectionOnly || pcManager is null)
            projected["toolbarModules"] = NativeSystemPresentation.ToolbarModuleCatalog(pcManager is not null);
        extensions.Project(projected, freshCatalog:true);
        ProjectPcManager(projected);
        ProjectClockPreferences(projected);
        await ObserveApplicationAudio(projected, projectionOnly, cancellation);
        bool musicVisible;lock(currentGate)musicVisible=currentPanel?.Data["nativeMusicView"]?.GetValue<bool>()==true;
        lock(mediaProjectionGate){music.Project(projected,presentation.State.Providers.GetValueOrDefault("media"),musicVisible,mediaCardWanted&&applicationAudioPins.Card is null);EmitMediaCard();}
        EmitEncoAudio();
        projected["hostPid"]=Environment.ProcessId;
        notificationGameQuiet=QuietOptions.Game&&projected["focused"] is JsonObject quietFocus&&quietFocus["isFullscreened"]?.GetValue<bool>()==true;
        projected["magicNotificationQuiet"]=NotificationBannersMuted;
        var notificationState = presentation.State;
        notificationHints.Committed.Project(projected, notificationState.Snapshot,
            notificationState.Providers.GetValueOrDefault("notifications"), notificationQuiet);
        if(!projectionOnly)
        {
            var current=Volatile.Read(ref images);
            var next=current.Next(presentation.State.Providers.GetValueOrDefault("tray"));
            if(!ReferenceEquals(current,next))Volatile.Write(ref images,next);
        }
        lock (orderReceipts) { projected["orderReceipts"] = new JsonArray(orderReceipts.Select(x => (JsonNode)x.DeepClone()).ToArray()); }
        lock (customIcons) foreach (string surface in new[] { "toolbar", "dock" }) foreach (string section in new[] { "left", "center", "right" }) foreach (var row in projected[surface]![section]!.AsArray()) if (customIcons.TryGetValue(row!["id"]!.GetValue<string>(), out var image)) {row["icon"] = image;row["customIcon"]=true;}
        var previous = Volatile.Read(ref latestView);
        var previousView = previous.Data;
        var nextView=previous.Next(projected);
        var view=nextView.Data;
        if(!ReferenceEquals(previous,nextView))
        {
            Volatile.Write(ref latestView,nextView);
            expectedBars = Array(view, "monitors").Sum(m => (Flag(m, "toolbar") ? 1 : 0) + (Flag(m, "dock") ? 1 : 0));
        }
        if (expectedBars == 0) throw new InvalidDataException("Independent validation requires an enabled toolbar or Dock.");
        if (!nextView.Matches(lastShellView))
        {
            if (await shell.UpdateNative(nextView, cancellation))
            {
                lastShellView = nextView;
                Interlocked.Increment(ref shellPublishes);
            }
        }
        else Interlocked.Increment(ref shellDuplicates);
        await ui.InvokeAsync(BarReady);
        if (!projectionOnly && presentation.ChangedTopics.Contains("notifications"))
        {
            QueueCaptureNotices(ObjectFromProvider("notifications"));
            string id = Text(Object(view, "notification"), "key");
            if (id != captureBanner)
            {
                captureBanner = id;
                if (captureNotices.Find(id) is { } capture) await SendCapturePreview(id, capture);
            }
        }
        bool centerVisible;
        lock (currentGate) centerVisible = currentKind == "@magic/quick-settings" && currentPanel?.Data["nativeControlCenter"]?.GetValue<bool>() == true;
        bool centerChanged = centerVisible && (Flag(previousView, "magicNotificationQuiet") != NotificationBannersMuted ||
            previousView.ValueKind != JsonValueKind.Object ||
            Flag(previousView, NativeSystemPresentation.StagePreference) != Flag(view, NativeSystemPresentation.StagePreference) ||
            NativeSystemPanel.DockPinned(previousView) != NativeSystemPanel.DockPinned(view) ||
            !JsonElement.DeepEquals(previousView.GetProperty("toolbarModules"), view.GetProperty("toolbarModules")));
        if(!projectionOnly&&Flag(previousView,"magicNotificationQuiet")!=NotificationBannersMuted&&!presentation.ChangedTopics.Contains("notifications"))
            await RepublishNotificationQuiet(); // Focus/game changes reuse the cached notice list.
        if (projectionOnly)
        {
            if (musicVisible) await PublishMusicPanel(cancellation);
            else { string? audioToken,audioKey; lock(currentGate){audioToken=currentToken;audioKey=currentPanel?.Data["nativeApplicationAudioTargets"]?.GetValue<bool>()==true?currentPanel.Data["applicationAudioKey"]?.GetValue<string>():null;}if(audioToken is not null&&audioKey is not null)await PublishApplicationAudioPanel(audioToken,audioKey); }
            if (centerChanged) await UpdateQuickSettings(null, cancellation);
            return;
        }
        await ObserveStartShortcut(presentation.State.Snapshot);
        long quickEpoch=(long)Number(presentation.State.Snapshot,"quickSettingsEpoch");
        if(quickEpoch>quickSettingsEpoch){quickSettingsEpoch=quickEpoch;await Open("@magic/quick-settings",default);}
        long noticeEpoch=(long)Number(presentation.State.Snapshot,"notificationsEpoch");
        if(noticeEpoch>notificationsEpoch){notificationsEpoch=noticeEpoch;await Open("@magic/notifications",default);}
        string? token, kind; bool powerView,displayView; lock (currentGate) { token = currentToken; kind = currentKind; powerView=currentPanel?.Data["nativePowerView"]?.GetValue<bool>()==true;displayView=currentPanel?.Data["nativeDisplayView"]?.GetValue<bool>()==true;musicVisible=currentPanel?.Data["nativeMusicView"]?.GetValue<bool>()==true; }
        if (token is not null && kind is not null && kind is not ("@magic/apps-menu" or "@magic/keyboard-selector" or "@magic/calendar-popup" or "@magic/user-menu" or NativePopupIds.PowerMenu))
        {
            var topic = kind switch { "@magic/bluetooth-popup" => "bluetooth", "@magic/network-popup" => "wifi", "@magic/media-popup" => "media", "@magic/notifications" => "notifications", "@magic/system-tray" => "tray", _ => "windows-system" };
            bool quickChanged = kind == "@magic/quick-settings" && (centerChanged ||
                presentation.ChangedTopics.Overlaps(new[] { "audio", "brightness", "wifi", "bluetooth" }));
            if (kind is NativePopupIds.StageDisplay or NativePopupIds.DockPinDisplay)
            {
                if (previousView.ValueKind == JsonValueKind.Object &&
                    JsonElement.DeepEquals(previousView.GetProperty("monitors"), view.GetProperty("monitors"))) return;
                if (kind == NativePopupIds.DockPinDisplay && !Flag(view, "dockPinDisplayChoice"))
                {
                    await popups.Update(JsonSerializer.SerializeToElement(new { token, close = true }), cancellation);
                    return;
                }
            }
            else if (!presentation.ChangedTopics.Contains(topic) && !quickChanged && !(kind == "@magic/media-popup" && presentation.ChangedTopics.Overlaps(new[] { "audio", "application-audio" })) && !presentation.ChangedTopics.Contains("configuration")) return;
            if (kind == "@magic/quick-settings")
            {
                await UpdateQuickSettings(token, cancellation);
                if (centerVisible && presentation.ChangedTopics.Contains("wifi")) _ = RefreshMobileHotspot(token);
                return;
            }
            if (kind == "@magic/notifications") { await RefreshNotificationPanel(token); return; }
            var state = presentation.State;
            if (topic == "bluetooth" && kind == "@magic/bluetooth-popup") { bluetoothDetails.Show(token); return; }
            if (topic == "wifi") { if (NetworkPopupAcceptsDetails(token)) networkDetails.Show(token); return; }
            if(kind=="@magic/media-popup") {
                string? audioKey; lock(currentGate) audioKey=currentPanel?.Data["nativeApplicationAudioTargets"]?.GetValue<bool>()==true?currentPanel.Data["applicationAudioKey"]?.GetValue<string>():null;
                if(audioKey is not null){await PublishApplicationAudioPanel(token,audioKey);return;}
            }
            if(kind=="@magic/media-popup"&&musicVisible){await PublishMusicPanel(cancellation);return;}
            if (kind == "@magic/media-popup") state = await MediaState(state, cancellation);
            var panel = NativeSystemPanel.Build(kind, NetworkState(state),powerView,notificationQuiet,displayView,HonorPcManager.ServicesVisible,windowsQuiet:windowsNotificationQuiet,stageDisplays:view);
            if (kind == "@magic/notifications") captureNotices.Attach(panel);
            panel.Data["hostPid"] = Environment.ProcessId; lock (currentGate) { if (currentToken == token) currentPanel = panel; else return; }
            await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), cancellation);
        }
    }
    private async Task Pump()
    {
        try
        {
            while (!stop.IsCancellationRequested)
            {
                var next = await presentation.Next(5000, stop.Token);
                if (next is not null)
                {
                    // Only a new provider event invalidates the snapshot, not
                    // extension/media projections reusing the last topic set.
                    if (presentation.ChangedTopics.Contains("wifi")) networkDetails.Invalidate();
                    if (presentation.ChangedTopics.Contains("bluetooth")) bluetoothDetails.Invalidate();
                    await Publish(next, stop.Token);
                }
            }
        }
        catch (Exception error) when (error is not OutOfMemoryException) { Failed(error, "provider-pump"); }
    }
    private async Task Commands()
    {
        try
        {
            while (!stop.IsCancellationRequested)
            {
                var value = JsonSerializer.SerializeToElement(await shell.Next(stop.Token));
                try { await ShellCommand(value); }
                catch (Exception error) when (error is not OutOfMemoryException)
                {
                    await Notice(error, Number(value, "dockPinToken"));
                }
            }
        }
        catch (Exception error) when (error is not OutOfMemoryException) { Failed(error, "shell-commands"); }
    }
    private void Failed(Exception error, string source)
    {
        if (stop.IsCancellationRequested || Volatile.Read(ref closing) != 0 || ui.HasShutdownStarted ||
            Interlocked.Exchange(ref failureSignalled, 1) != 0) return;
        var request = error as NativeSystemRequestException;
        log("independent_native_session_failed", new
        {
            type = error.GetType().Name, error = error.Message, operation = request?.Operation, errorCode = request?.ErrorCode,
            source, adapterPid = Environment.ProcessId, backendPid = backend.ProcessId, rendererPid = renderer,
            firstTransportFailure = backend.FirstTransportFailure
        });
        taskbar?.RequestStop();
        ui.BeginInvoke(new Action(() =>
        {
            if (Volatile.Read(ref closing) == 0 && !ui.HasShutdownStarted) Application.Current?.Shutdown(1);
        }));
    }
    private Task Notice(Exception error) => Notice(error, 0);
    private Task Notice(Exception error, double dockPinToken)
    {
        if (stop.IsCancellationRequested) return Task.CompletedTask;
        log("independent_native_action_failed", new { type = error.GetType().Name, error = error.Message, operation = (error as NativeSystemRequestException)?.Operation, errorCode = (error as NativeSystemRequestException)?.ErrorCode });
        return send(new { type = "card-notice", title = "操作未完成", text = error.Message, dockPinToken });
    }
    private JsonElement? Offered(string id)
    {
        var latest = CurrentView; foreach (string surface in new[] { "toolbar", "dock" }) foreach (string section in new[] { "left", "center", "right" }) foreach (var row in Array(Object(latest, surface), section)) if (Text(row, "id") == id || Text(row, "key") == id) return row; return null;
    }
    private JsonElement ObjectFromProvider(string name)=>presentation.State.Providers.GetValueOrDefault(name);
    internal async Task<object> AdjustFlyout(JsonElement command){
        double value=Number(command,"value",double.NaN);if(!double.IsFinite(value)||value<0||value>1)throw new InvalidDataException("Adjustment outside 0..1.");
        string token = Text(command, "token");
        if (token.Length > 0)
        {
            Command? offered;
            lock (currentGate) offered = currentToken == token ? currentPanel?.Commands.GetValueOrDefault(Text(command, "row")) : null;
            if (offered is null || offered.Local.Length > 0 || offered.BooleanValue || offered.ValueField != "value" ||
                offered.Operation is not ("audio-action" or "brightness-action" or "microphone-action" or "mixer-action"))
                throw new InvalidDataException("调节入口已变化，请重新打开面板。");
            try { return await SetRange(offered, value,Flag(command,"feedback")); }
            catch (Exception error) when (error is not OutOfMemoryException) { await Notice(error); throw; }
        }
        string mode=Text(command,"mode");
        if(mode=="volume"){var audio=ObjectFromProvider("audio");if(!Flag(audio,"available"))throw new InvalidOperationException("音频设备暂不可用。");return await SetRange(Backend("audio-action",new{action="set-volume",deviceId=Text(audio,"defaultDeviceId")},"value"),value,Flag(command,"feedback"));}
        else if(mode=="brightness"){string target=Text(command,"displayId");if(!Array(ObjectFromProvider("brightness"),"displays").Any(d=>Text(d,"id")==target))throw new InvalidDataException("亮度目标已变化。");return await SetRange(Backend("brightness-action",new{displayId=target},"value"),value);}
        else throw new InvalidDataException("Unknown adjustment.");
    }
    private async Task<object> SetRange(Command action, double value,bool feedback=false)
    {
        var args = action.Arguments.DeepClone().AsObject(); args["value"] = value;
        var response = await backend.Request(action.Operation, args, stop.Token);
        double actual = Number(response, "value", double.NaN);
        if (!Flag(response, "accepted") || !double.IsFinite(actual) || actual < 0 || actual > 1) throw new InvalidOperationException("设备未确认调节结果，请重试。");
        if(NativeVolumeFeedback.ShouldPlay(feedback,action.Operation,actual,Flag(response,"muted"))&&!NativeVolumeFeedback.Play())
            log("volume_feedback_unavailable",new{reason="sound-sample"});
        return response;
    }
    internal static string SelectWindowAction(string verb,bool wasFocused,int count,bool minimized) =>
        verb=="close-one" ? "close" :
        verb is "close" or "minimize" or "restore" ? verb :
        verb=="activate"&&wasFocused&&count==1&&!minimized ? "minimize" : "activate";
    private async Task DispatchWindowAction(JsonElement window,string action,string key)
    {
        try { await PerformWindowAction(window,action); }
        catch(Exception error) when(error is not OutOfMemoryException) { await Notice(error); }
        finally { pendingWindowActions.TryRemove(key,out _); }
    }
    internal async Task ActivateStageWindow(string windowId,ulong hwnd)
    {
        var view = CurrentView;
        if (!Flag(view, NativeSystemPresentation.StagePreference) || windowId.Length == 0 || hwnd == 0)
            throw new InvalidOperationException("台前调度的目标窗口已变化，请重新选择。");
        // The renderer checks MonitorFromWindow against the selected display.
        // A minimized window's reported rectangle can sit outside that display.
        var window = Array(view, "appWindows").FirstOrDefault(row =>
            Text(row, "nativeWindowId") == windowId && row.TryGetProperty("hwnd", out var handle) &&
            handle.TryGetUInt64(out ulong candidate) && candidate == hwnd);
        if (window.ValueKind != JsonValueKind.Object)
            throw new InvalidOperationException("台前调度的目标窗口已变化，请重新选择。");
        if (!pendingWindowActions.TryAdd(windowId, 0)) return;
        try { await PerformWindowAction(window, "activate"); }
        finally { pendingWindowActions.TryRemove(windowId, out _); }
    }
    private async Task PerformWindowAction(JsonElement window,string action)
    {
        // The renderer grants this adapter its click permission. Pass it to the
        // actual foreground caller immediately before the interactive request.
        if(action is "activate" or "restore")NativeDesktopOcclusion.Covered(new IntPtr((long)Number(window,"hwnd")),renderer,lower:true);
        bool granted=(action is "activate" or "restore") && AllowSetForegroundWindow((uint)backend.ProcessId);
        var response=await backend.Request("window-action",new{windowId=Text(window,"nativeWindowId"),action},stop.Token);
        bool foregroundReturned=Flag(response,"foregroundReturned");
        if(Flag(response,"needsElevation") && action is "activate" or "restore" or "minimize" or "close")
        {
            var observation = await ui.InvokeAsync(() => new WindowActionObservation(new IntPtr((long)Number(window,"hwnd"))));
            try
            {
                await elevatedWindows.Ensure(stop.Token);
                // Resolve the original opaque identity again after the UAC wait.
                // No fallback to another window from the same application.
                var identity=await backend.Request("window-action",new{windowId=Text(window,"nativeWindowId"),action="inspect"},stop.Token);
                await ui.InvokeAsync(() => { if(observation.Expired)throw new InvalidOperationException("原窗口已关闭，请重新选择。"); });
                response=await elevatedWindows.Perform(identity,action,stop.Token);
                await ui.InvokeAsync(() => { if(action!="close"&&observation.Expired)throw new InvalidOperationException("操作期间原窗口已关闭。"); });
            }
            finally { await ui.InvokeAsync(observation.Dispose); }
        }
        bool accepted=Flag(response,"accepted");
        log("independent_native_window_action",new{action,foregroundGranted=granted,foregroundReturned,accepted,response});
        if(!accepted)throw new InvalidOperationException(Flag(response,"restored") ? "窗口已恢复，但 Windows 未允许切到前台；请再次点击。" : "Windows 未完成窗口操作。请检查目标应用是否响应或受到权限限制。");
    }
    internal void VerifyRecycleDrop(string monitor,string key)=>DockRecycleDrop.RequireTarget(CurrentView,monitor,key);
    private Task SendWindowsTaskbarVisibility(bool shown) => send(new { type = "windows-taskbar-visibility", shown });

    private void WindowsTaskbarVisibilityChanged()
    {
        if (Volatile.Read(ref closing) != 0 || ui.HasShutdownStarted) return;
        ui.BeginInvoke(new Action(() =>
        {
            if (Volatile.Read(ref closing) == 0 && taskbar is { } lease)
            {
                bool shown = lease.WindowsEntryVisible;
                log("taskbar_reveal_state", new { shown });
                _ = SendWindowsTaskbarVisibility(shown);
            }
        }));
    }

    private async Task RevealWindowsTaskbar(string source)
    {
        log("taskbar_reveal_requested", new { source, guardAvailable = taskbar is not null });
        if (taskbar is not { } lease) return;
        await SendWindowsTaskbarVisibility(true);
        lease.RevealWindowsEntry();
    }

    private async Task ShellCommand(JsonElement command)
    {
        string id = Text(command, "id"), verb = Text(command, "verb", "activate");
        if (verb is "tray-hover-enter" or "tray-hover-leave") { await ShellTrayHover(command, verb == "tray-hover-enter"); return; }
        if (verb == "notification-capture-copy")
        {
            await CopyNotificationCapture(Text(command, "notificationId"));
            return;
        }
        if(verb=="notification-open"){
            await OpenNotification(Text(command, "notificationId"), Text(command, "appId"));
            return;
        }
        if(verb=="extension-action"){_ = ExtensionInvoke(command);return;}
        if (id == "__measure-popup") { await Open(Text(command, "widget"), command); return; }
        if ((id is "bar:toolbar" or "bar:dock") && verb == "windows-authorization") { await RevealWindowsTaskbar(id == "bar:dock" ? "dock-menu" : "toolbar-menu"); return; }
        if ((id is "bar:toolbar" or "bar:dock") && verb == "show-desktop") { showDesktopCommand.Request(Notice); return; }
        if (id is "bar:toolbar" or "bar:dock") { await ConfigureBar(id == "bar:dock" ? "dock" : "toolbar", command); return; }
        if (id == "" && Text(command, "widget").Length > 0) { await Open(Text(command, "widget"), command); return; }
        if(verb=="remove"&&Offered(id) is {} external&&Text(external,"type")=="Extension"){extensions.SetEnabled(Text(external,"nativeExtension"),false);return;}
        var offered = Offered(id) ?? throw new InvalidOperationException("此入口已变化，请重试。");
        if (id.StartsWith("native:parked:", StringComparison.Ordinal))
        {
            string receipt = Text(offered, "parkingToken");
            if (verb is "activate" or "restore" or "focus" && receipt.Length > 0 && id == "native:parked:" + receipt)
            {
                var response = await backend.Request("window-action", new { windowId = receipt, action = "parked-return" }, stop.Token);
                if (!Flag(response, "accepted")) throw new InvalidOperationException("窗口已变化，请在任务视图中核对。");
            }
            return;
        }
        if (verb == "volume-wheel") { await AdjustToolbarVolumeWheel(offered, command); return; }
        if (verb == "windows-quick-link") { await OpenWindowsQuickLink(offered, command); return; }
        if (Text(offered, "type") == "Uac")
        {
            await RevealWindowsTaskbar(Flag(offered, "reviewOnly") ? "review-entry" : "authorization-entry");
            return;
        }
        if (Text(offered, "type") is "Media" or "Music" && (verb is "prev" or "play" or "next")) {
            if(Text(offered,"type")=="Music"&&!Flag(offered,verb=="prev"?"canPrevious":verb=="next"?"canNext":Flag(offered,"playing")?"canPause":"canPlay"))return;
            await backend.Request("media-action", new { sessionId = Text(offered, "nativeSessionId"), trackId = Text(offered,"nativeTrackId"), action = verb == "prev" ? "previous" : verb == "play" ? "toggle" : "next" }, stop.Token); return;
        }
        if(Text(offered,"type")=="Music"&&verb=="activate"){var trigger=JsonNode.Parse(command.GetRawText())!.AsObject();trigger["nativeMusicView"]=true;await Open("@magic/media-popup",JsonSerializer.SerializeToElement(trigger));return;}
        if(Text(offered,"type")=="Media"&&verb=="open-source"){_ = OpenMediaSource(offered);return;}
        if (Text(offered, "type") == "Tray")
        {
            if (verb is "right" or "context") await popups.Close(stop.Token);
            await TrayAction(Text(offered, "nativeTrayId"), verb is "right" or "context" ? "context" : verb == "double" ? "double-click" : verb == "middle" ? "middle" : "activate", Number(command, "x"), Number(command, "y")); return;
        }
        if (Text(offered, "type") == "AppOrFile")
        {
            if(verb=="jump-prefetch"){_ = PrefetchJump(offered);return;}if(verb=="jump-open"){_ = OpenJump(offered,Text(command,"destination"));return;}
            if (verb is "pin" or "unpin" or "remove" or "open-location" or "run-as" or "runas" or "new-instance" or "launch" or "edit-icon") { await ApplicationCommand(offered, verb); return; }
            var windows = Array(offered, "windows");
            if (verb == "close") { foreach (var entry in windows) await PerformWindowAction(entry, "close"); return; }
            if (verb == "kill") { OpenUri(Path.Combine(Environment.SystemDirectory, "Taskmgr.exe")); return; }
            double target = Number(command, "target"); var window = windows.FirstOrDefault(w => Number(w, "hwnd") == target); if (window.ValueKind != JsonValueKind.Object) { if(target!=0)throw new InvalidOperationException("目标窗口已变化，请重新选择。"); window = windows.FirstOrDefault(); }
            if (window.ValueKind == JsonValueKind.Object && verb != "open")
            {
                string action = SelectWindowAction(verb,Flag(command,"wasFocused")&&!NativeDesktopOcclusion.Covered(new IntPtr((long)Number(window,"hwnd")),renderer),windows.Length,IsIconic(new IntPtr((long)Number(window,"hwnd"))));
                string key=Text(window,"nativeWindowId");
                if(pendingWindowActions.TryAdd(key,0)) _=DispatchWindowAction(window,action,key);
            }
            // A tray restoration can wait for a new task window. Keep that
            // bounded observation off the shared Dock/toolbar command queue.
            else _=DispatchDockApplication(offered); return;
        }
        if (verb is "remove" or "move-left" or "move-right" or "edit-custom-icon") { await ConfigureBar(Text(offered, "nativeSurface", "dock"), command); return; }
        await ActivateBuiltInModule(Text(offered, "nativeModule"), id, command, verb);
    }

    private async Task ActivateBuiltInModule(string module, string id, JsonElement command, string verb = "activate")
    {
        if(module=="magic.start"){if(verb=="activate")await Open("@magic/apps-menu",command);return;}
        if (module == NativePlacement.Screenshot)
        {
            if (verb == "activate") await HandleScreenSnipShortcut();
            return;
        }
        if (module == NativeSystemBarDefaults.PageModule)
        {
            if (verb != "activate") return;
            double x = Number(command, "x"), y = Number(command, "y");
            if (x == 0 && y == 0) { GetCursorPos(out var point); x = point.X; y = point.Y; }
            await popups.Close(stop.Token);
            await send(new { type = "desktop-pages-menu", x, y });
            return;
        }
        if (module == NativeSystemPresentation.StageModule)
        {
            if (verb == "activate") await ToggleStageManager(command);
            return;
        }
        if (module == NativeSystemBarDefaults.DockPinModule)
        {
            if (verb == "activate") await ToggleDockPin(command);
            return;
        }
        if (module == NativeSystemPresentation.AiWebModule && verb == "activate")
        {
            var anchor = NativeAiWebAnchor.FromCommand(command, id);
            if (Volatile.Read(ref closing) == 0) await aiWeb.Toggle(anchor);
            return;
        }
        string kind = module switch { "magic.user" or "magic.brand" => "@magic/user-menu", "magic.power-menu" => NativePopupIds.PowerMenu, "magic.clock" => "@magic/calendar-popup", "magic.tray" => "@magic/system-tray", "magic.bluetooth" => "@magic/bluetooth-popup", "magic.network" or "magic.network-usage" => "@magic/network-popup", "magic.keyboard" => "@magic/keyboard-selector", "magic.quick-settings" => "@magic/quick-settings", "magic.audio" or "magic.player" => "@magic/media-popup", "magic.notifications" => "@magic/notifications", "magic.start" => "@magic/apps-menu", _ => "" };
        if (module == "magic.pc-manager") { (pcManager ?? throw new InvalidOperationException("未检测到荣耀或华为电脑管家。")).Open(); return; }
        if (module == "magic.desktop") { showDesktopCommand.Request(Notice); return; }
        if (module == "magic.recycle") { if (verb == "empty-bin") recycleBinCommand.Request(Notice); else OpenUri("shell:RecycleBinFolder"); return; }
        if(module=="magic.battery"){var trigger=JsonNode.Parse(command.GetRawText())!.AsObject();trigger["nativePowerView"]=true;await Open("@magic/quick-settings",JsonSerializer.SerializeToElement(trigger));return;}
        if (kind.Length > 0) await Open(kind, command);
        else if (module is "magic.cpu" or "magic.memory" or "magic.gpu" or "magic.storage")
        {
            OpenUri(Path.Combine(Environment.SystemDirectory, "Taskmgr.exe"));
            await elevatedWindows.TrySelectPerformance(stop.Token);
        }
        else throw new InvalidOperationException("当前组件未提供可执行动作。");
    }
    private Task<NativeSystemPresentationSession.Published> MediaState(NativeSystemPresentationSession.Published state, CancellationToken cancellation)
        => mediaEndpoints.Read(state, cancellation);
    // popupGate serializes subscription transitions and receipt cleanup.
    private async Task SetMediaPopupSubscription(bool enabled){
        if(mediaPopupSubscribed==enabled)return;
        try{await backend.Request("mixer-subscribe",new{enabled},stop.Token);await backend.Request("microphone-subscribe",new{enabled},stop.Token);mediaPopupSubscribed=enabled;}
        catch{if(enabled&&!stop.IsCancellationRequested){foreach(string operation in new[]{"mixer-subscribe","microphone-subscribe"})try{await backend.Request(operation,new{enabled=false},stop.Token);}catch(Exception e)when(e is not OutOfMemoryException){log("independent_audio_panel_rollback",new{type=e.GetType().Name});}mediaPopupSubscribed=false;}throw;}
    }
    private readonly SemaphoreSlim keyboardChanges=new(1,1);
    private bool? volumeKeyPreference;
    private async Task SyncVolumeKeys(CancellationToken cancellation)
    {
        if (work.Length == 0) return;
        await keyboardChanges.WaitAsync(cancellation);
        try {
            bool enabled = notificationHints.Committed.Volume;
            if (volumeKeyPreference == enabled) return;
            volumeKeyPreference = enabled;
            // Wake the existing event reader before changing its provider demand.
            await backend.Request("audio-keys-config", new { enabled = false }, cancellation);
            await presentation.SetVolumeFeedbackDemand(enabled, cancellation);
            if (enabled)
                await backend.Request("audio-keys-config", new { enabled = true, production = true }, cancellation);
        } catch (Exception error) when (error is not OutOfMemoryException && !cancellation.IsCancellationRequested) {
            log("volume_key_capture_unavailable", new { type = error.GetType().Name });
        } finally { keyboardChanges.Release(); }
    }
    private void LogDesktopObserver(JsonElement receipt) =>
        log("desktop_isolation_observer",new {
            active=Flag(receipt,"winDActive"),
            observing=Flag(receipt,"desktopShortcutObserverActive"),
            windows=Flag(receipt,"windowsSubscribed")
        });

    private async Task SetKeyboardModes(ShortcutPreferences value,CancellationToken token,string? startMode=null)
    {
        value=EffectiveKeyboard(value,startMode);
        var receipt=await backend.Request("shortcuts-config",new{win=value.Win,winA=value.WinA,winN=value.WinN,winShiftS=value.WinShiftS,
            winDDesktop=value.WinD?value.ReservedDesktop.ToString("B"):"",production=true},token);
        if(value.WinD && presentation.DesktopEvents!=null) LogDesktopObserver(receipt);
        if(Flag(receipt,"winDActive")!=value.WinD)throw new IOException(value.WinD?"未能开启全屏隔离。":"请先从 Dock 取回所有隔离窗口，再关闭此功能。");
        if(Number(receipt,"shortcutModes",-1)!=value.Modes)throw new IOException("系统后台未确认快捷键设置。");
    }
    private async Task ChangeKeyboard(AppController controller,ShortcutPreferences value)
    {
        await keyboardChanges.WaitAsync(stop.Token);
        try {
            if(controller.Store.ReadOnly||ShortcutPreferences.IsReadOnly(controller.Root))throw new IOException("当前配置为只读。");
            var before=controller.KeyboardPreferences;
            if(value.WinD&&!before.WinD)
            {
                var reserved=await ReservedDesktopShell.ReserveAsync(before.ReservedDesktop,true,stop.Token);
                // Save the identity while still off, so an interrupted activation
                // or a backend failure never allocates another desktop on retry.
                before=before with{ReservedDesktop=reserved};
                controller.KeyboardPreferences=before;
                before.Save(controller.Root);
                value=value with{ReservedDesktop=reserved};
            }
            try {
                await SetKeyboardModes(value,stop.Token);
                value.Save(controller.Root);
            } catch {
                try {await SetKeyboardModes(before,stop.Token);}
                catch(Exception e) when(e is not OutOfMemoryException){
                    await backend.Request("shortcuts-subscribe",new{enabled=false},stop.Token);
                    controller.KeyboardPreferences=new();controller.ApplyKeyboardPreferences=null;
                }
                throw;
            }
            controller.KeyboardPreferences=value;controller.SetStatus("快捷键设置已生效。");
        } finally {keyboardChanges.Release();}
    }
    private async Task OpenPanel(string kind, JsonElement trigger)
    {
        kind=NativePopupIds.Canonical(kind);
        if (kind is not (NativePopupIds.StageDisplay or NativePopupIds.DockPinDisplay) && !CompositionPopupSession.Supported.Contains(kind))
            throw new InvalidDataException("Unknown panel.");
        if(kind=="@magic/apps-menu"&&UsesWindowsStart)return;
        if(kind is "@magic/user-menu" or "@magic/power-menu")userAvatar?.Refresh();
        var timing=Stopwatch.StartNew();await popupGate.WaitAsync(stop.Token);double queuedMs=timing.Elapsed.TotalMilliseconds;bool shown=false;long audioGeneration=0;
        try
        {
            networkDetails.Hide(); bluetoothDetails.Hide();
            long generation = Interlocked.Increment(ref popupGeneration);
            // Capture before any provider awaits or popup takes focus. This is
            // independent of the Dock list, which deliberately excludes desktop windows.
            // Capture on entry, while the application still owns foreground.
            // A switch from another bar panel can then reuse its validated target.
            JsonElement inputTarget=default;
            if(Text(trigger,"id")!="__measure-popup"){
                try{inputTarget=await backend.Request("input-target",new{popupProcessId=renderer},stop.Token);}
                catch(NativeSystemRequestException e){log("input_target_unavailable",new{kind,e.Message});}
            }
            bool musicView=kind=="@magic/media-popup"&&Flag(trigger,"nativeMusicView");
            audioGeneration=generation; await BeginApplicationAudioPanel(musicView,generation);
            if(musicView)music.Observe(presentation.State.Providers.GetValueOrDefault("media"),true,true);
            bool media = kind == "@magic/media-popup"&&!musicView; await SetMediaPopupSubscription(media);
            var state = media ? await MediaState(presentation.State, stop.Token) : presentation.State;
            if (kind == "@magic/notifications")
            {
                await backend.Request("notifications-subscribe", new { enabled = true }, stop.Token);
                var providers = new Dictionary<string, JsonElement>(state.Providers)
                {
                    ["notifications"] = await presentation.Origins.Enrich(await backend.Request("notifications-read", new { }, stop.Token), stop.Token)
                };
                state = state with { Providers = providers };
            }
            if (kind == "@magic/keyboard-selector")
            {
                var inputProviders = new Dictionary<string, JsonElement>(state.Providers);
                if(Flag(inputTarget,"available")){
                    try{inputProviders["input"]=await backend.Request("input-read",new{windowId=Text(inputTarget,"id"),includeProfiles=true},stop.Token);}
                    catch(NativeSystemRequestException){inputTarget=default;}
                }
                if(!Flag(inputTarget,"available"))inputProviders["input"]=await backend.Request("input-read",new{includeProfiles=true},stop.Token);
                state = state with { Providers = inputProviders };
            }
            bool powerView = Flag(trigger, "nativePowerView"), displayView = Flag(trigger, "nativeDisplayView");
            bool discoverBrightness = kind == "@magic/quick-settings" && !powerView;
            var center = discoverBrightness && !displayView ? controlCenter.Snapshot(CurrentView, false) : null;
            double providerMs=timing.Elapsed.TotalMilliseconds;
            var panel = musicView ? MusicSourcesPanel() : kind == "@magic/apps-menu" ? await AppsPanel(opening: true, initialSearch: NativeDesktopStartSearch.InitialQuery(trigger)) :
                kind=="@magic/notifications"?BuildNotifications(state):
                NativeSystemPanel.Build(kind, NetworkState(state), powerView, NotificationBannersMuted, displayView,
                    HonorPcManager.ServicesVisible, discoverBrightness, windowsNotificationQuiet, center,
                    stageEnabled: Flag(CurrentView, NativeSystemPresentation.StagePreference), stageDisplays: CurrentView, mobileHotspot: mobileHotspot.State,
                    pendingTheme: themeChange.Pending);
            // The shared popup gate never waits for Wi-Fi enumeration. Show
            // current state now and refresh only the still-visible network token.
            if (kind == "@magic/network-popup") panel = NativeSystemPanel.Build(kind, NetworkPanelState(), notificationQuiet: notificationQuiet);
            if (kind == "@magic/system-tray")
            {
                lock (trayPromoted) panel.Data["trayList"] = trayListView;
            }
            if (kind == "@magic/notifications") captureNotices.Attach(panel);
            if (kind is NativePopupIds.PowerMenu or "@magic/user-menu")
                await ui.InvokeAsync(() => powerTimers.AttachPanel(panel));
            if (kind == "@magic/calendar-popup") AttachCalendarPanel(panel);
            panel.Data["hostPid"] = Environment.ProcessId;if(Text(trigger,"id")=="__measure-popup")panel.Data["measurement"]=true;
            string foreground = Text(inputTarget, "id");
            if(kind=="@magic/keyboard-selector"){
                panel.Data["inputTargetAvailable"]=foreground.Length>0;
                if(foreground.Length==0)panel.Data["title"]="键盘布局 · 请先激活输入窗口";
            }
            double x = Number(trigger, "x"), y = Number(trigger, "y"); if (x == 0 && y == 0) { GetCursorPos(out var point); x = point.X; y = point.Y; }
            // Bar input grants this adapter foreground rights. Return them to
            // our owned renderer before it activates the requested popup.
            bool delegated=AllowSetForegroundWindow((uint)renderer);double panelMs=timing.Elapsed.TotalMilliseconds;
            var opened = JsonSerializer.SerializeToElement(await popups.Open(JsonSerializer.SerializeToElement(new { widgetId = kind, payload = new { desiredPosition = new { x, y }, followForeground = kind=="@magic/apps-menu"&&trigger.ValueKind==JsonValueKind.Undefined, alignX = "Center", alignY = y > SystemParameters.PrimaryScreenHeight / 2 ? "End" : "Start" }, data = panel.Data }), stop.Token));
            log(kind=="@magic/apps-menu"?"independent_apps_open_timing":"independent_popup_open_timing",new{kind,triggerSource=trigger.ValueKind==JsonValueKind.Undefined?"keyboard":"shell",delegated,queueMs=queuedMs,providerMs=providerMs-queuedMs,panelMs=panelMs-providerMs,rendererAckMs=timing.Elapsed.TotalMilliseconds-panelMs,totalAckMs=timing.Elapsed.TotalMilliseconds,accepted=Flag(opened,"accepted"),reason=Text(opened,"reason"),stage=Text(opened,"stage"),failureType=Text(opened,"failureType"),dataBytes=Number(opened,"dataBytes"),warmIcons=Number(opened,"warmIcons"),scope="Owned renderer receipt; not first DWM frame"});
            if (!Flag(opened, "accepted")){if(media)await SetMediaPopupSubscription(false);return;} string token = Text(opened, "token");shown=true;
            bool startBrightness;
            lock (currentGate)
            {
                currentToken = token; currentKind = kind; currentPanel = panel;
                PowerModes(token, kind == "@magic/quick-settings" && powerView && HonorPcManager.ServicesVisible);
                startBrightness = discoverBrightness && !brightnessDiscovering;
                if (startBrightness) brightnessDiscovering = true;
            }
            if (kind == "@magic/notifications")
            {
                QueueCaptureNotices(state.Providers.GetValueOrDefault("notifications"));
                // A renderer image request can precede binding currentPanel.
                // Cover the first viewport once after the popup receipt is bound.
                foreach(string id in captureNotices.Keys().Take(NativeCaptureNotices.PreviewBatchLimit))
                    if(captureNotices.Find(id) is {Png.Length:0})QueueCapturePreview(id,token);
            }
            if (startBrightness) _ = RefreshPopupBrightness();
            if (center?.Placed.Any(module => module.Id == NativeControlCenter.MobileHotspot) == true) _ = RefreshMobileHotspot(token);
            QueueExtensionProjection(); // Stop lyrics belonging only to the previous popup view.
            if (kind == "@magic/network-popup") networkDetails.Show(token);
            if (kind == "@magic/bluetooth-popup") bluetoothDetails.Show(token);
            _ = WaitPopup(token, kind, foreground, generation);
            if (kind == "@magic/apps-menu")
            {
                if (NativeDesktopStartSearch.InitialQuery(trigger) is { } initialQuery) BeginAppsIndex(initialQuery, token);
                _ = RefreshApplications(token, generation);
                _ = RefreshRecentApplications(token, generation);
                _ = RefreshStartOpening(token, generation);
            }
        }
        finally {if(!shown&&audioGeneration!=0)EndApplicationAudioPanel(audioGeneration);try{if(kind=="@magic/media-popup"&&!shown&&mediaPopupSubscribed&&!stop.IsCancellationRequested)try{await SetMediaPopupSubscription(false);}catch(Exception e)when(e is not OutOfMemoryException){log("independent_audio_panel_release",new{type=e.GetType().Name});}}finally{popupGate.Release();}}
    }
    private async Task WaitPopup(string token, string kind, string foreground, long generation)
    {
        try
        {
            while (!stop.IsCancellationRequested)
            {
                var received = JsonSerializer.SerializeToElement(await popups.Wait(JsonSerializer.SerializeToElement(new { token }), stop.Token));
                bool keep = Flag(received, "keepOpen"); var result = keep ? Object(received, "result") : received;
                if (Text(result, "action") == "native-command")
                {
                    Command? action; lock (currentGate) { action = currentToken == token ? currentPanel?.Commands.GetValueOrDefault(Text(result, "id")) : null; }
                    if (action is not null) try { await PanelCommand(action, result, token); } catch (Exception error) when (error is not OutOfMemoryException) { await Notice(error); }
                }
                else if (Text(result, "action") != "cancel") try { await FinalPopup(result, foreground, kind, token); } catch (Exception error) when (error is not OutOfMemoryException) { await Notice(error); }
                if (!keep) break;
            }
        }
        catch (Exception error) when (error is not OutOfMemoryException) { if (!stop.IsCancellationRequested) log("independent_popup_ended", new { kind, type = error.GetType().Name }); }
        finally
        {
            EndApplicationAudioPanel(generation);
            if (kind == "@magic/network-popup") networkDetails.Hide(token);
            if (kind == "@magic/bluetooth-popup") bluetoothDetails.Hide(token);
            if (kind == "@magic/system-tray") CancelTrayHoverSource("popup:" + token);
            bool musicClosed=false;lock (currentGate) { if (currentToken == token) { if(kind=="@magic/apps-menu")CancelIndexSearch();musicClosed=currentPanel?.Data["nativeMusicView"]?.GetValue<bool>()==true;currentToken = currentKind = null; currentPanel = null; } }
            if(musicClosed)QueueExtensionProjection();
            if(kind=="@magic/media-popup"&&!stop.IsCancellationRequested){bool entered=false;try{await popupGate.WaitAsync(stop.Token);entered=true;if(Interlocked.Read(ref popupGeneration)==generation)await SetMediaPopupSubscription(false);}catch(Exception error)when(error is not OutOfMemoryException){log("independent_audio_panel_release",new{type=error.GetType().Name});}finally{if(entered)popupGate.Release();}}
        }
    }
    private async Task PanelCommand(Command action, JsonElement result, string token)
    {
        if (action.Local.Length > 0) { await LocalCommand(action, result, token); return; }
        if(action.Operation=="notifications-clear"){await ClearCaptureNotifications(true,token);return;}
        var args = action.Arguments.DeepClone().AsObject();
        if (action.ValueField.Length > 0) { if (action.ValueField == "password") args["password"] = Text(Object(result, "fields"), "password"); else if (action.BooleanValue) { var v = result.GetProperty("value"); if (v.ValueKind is JsonValueKind.True or JsonValueKind.False) args[action.ValueField] = v.GetBoolean(); else { double n = v.GetDouble(); if (n != 0 && n != 1) throw new InvalidDataException("Toggle value outside 0/1."); args[action.ValueField] = n == 1; } } else args[action.ValueField] = Number(result, "value", double.NaN); }
        if(action.Operation=="wifi-action"&&args["action"]?.GetValue<string>()=="forget-profile"){
            if(!NativeSystemPanel.WifiForgetConfirmed(result))throw new LayoutEditException("请再次点击“不保存”确认。");
            args["confirmed"]=true;
        }
        if(action.Operation is "wifi-action" or "bluetooth-action" or "bluetooth-unpair"){
            JsonObject? busy=null;lock(currentGate){if(currentToken==token&&currentPanel is not null)busy=currentPanel.Data.DeepClone().AsObject();}
            if(busy is not null){foreach(var row in busy["rows"]!.AsArray())row!["enabled"]=false;await popups.Update(JsonSerializer.SerializeToElement(new{token,data=busy}),stop.Token);}
            try{var deviceResult=await backend.Request(action.Operation,args,stop.Token);if(deviceResult.TryGetProperty("accepted",out var acceptedDevice)&&acceptedDevice.ValueKind==JsonValueKind.False)throw new InvalidOperationException("Windows 尚未确认设备操作，已重新读取实际状态。");}
            finally{
                string topic=action.Operation.StartsWith("wifi-",StringComparison.Ordinal)?"wifi":"bluetooth";
                if (topic == "wifi") NetworkActionCompleted(token);
                else {
                    bluetoothDetails.Invalidate();
                    lock(currentGate) if(currentToken==token && currentKind=="@magic/bluetooth-popup") bluetoothDetails.Show(token);
                }
            }
            return;
        }
        var response = await backend.Request(action.Operation, args, stop.Token);
        if (action.Operation=="notifications-remove")
        {
            var state = presentation.State; var providers = new Dictionary<string, JsonElement>(state.Providers);
            providers["notifications"] = await presentation.Origins.Enrich(await backend.Request("notifications-read", new { }, stop.Token), stop.Token);
            var panel = BuildNotifications(state with { Providers = providers });
            captureNotices.Attach(panel);
            panel.Data["hostPid"] = Environment.ProcessId;
            lock (currentGate) { if (currentToken != token) return; currentPanel = panel; }
            await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), stop.Token);
            if(response.TryGetProperty("accepted",out var done)&&done.ValueKind==JsonValueKind.False)
                throw new NativeSystemRequestException($"Windows 尚未移除 {Number(response,"remaining")} 条通知，已刷新列表。",response.TryGetProperty("errorCode",out var errorCode)?errorCode.GetInt32():null,action.Operation);
        }
        else if (response.TryGetProperty("accepted", out var accepted) && accepted.ValueKind == JsonValueKind.False) throw new InvalidOperationException("Windows 未完成该操作，请查看设备当前状态。");
    }
    private async Task FinalPopup(JsonElement result, string foreground, string kind, string token)
    {
        string action = Text(result, "action");
        NativePowerConfirmation.RequirePanelAction(kind,action,result);
        if (action == "keyboard-select") {
            string layout = Text(result, "id");
            Command? choice;
            lock (currentGate)
                choice = currentToken == token && kind == "@magic/keyboard-selector" ? currentPanel?.Commands.GetValueOrDefault(layout) : null;
            if (foreground.Length == 0 || choice is null) throw new InvalidOperationException("输入目标或键盘布局已变化，请重新打开面板。");
            var arguments = choice.Arguments.DeepClone().AsObject();
            arguments["windowId"] = foreground;
            AllowSetForegroundWindow((uint)backend.ProcessId);
            var selectionClock = Stopwatch.StartNew();
            var selected = await backend.Request(choice.Operation, arguments, stop.Token);
            bool? delivered = selected.TryGetProperty("delivered", out var delivery) ? delivery.GetBoolean() : null;
            log("independent_input_selection", new { choice.Operation, accepted = Flag(selected,"accepted"), delivered, requestMs = selectionClock.Elapsed.TotalMilliseconds, deliveryMs = Number(selected,"deliveryMs"), win32Error = Number(selected,"win32Error") });
            if(!Flag(selected,"accepted"))throw new InvalidOperationException("目标应用尚未确认输入法切换，请先激活目标应用；未重复发送切换请求。");
            return; }
        if (action == "keyboard-settings") { OpenUri("ms-settings:regionlanguage"); return; }
        if (action == "date-settings") { OpenUri("ms-settings:dateandtime"); return; }
        if (action is "settings" or "update" or "about" or "account" or "feedback" or "exit") { await ui.InvokeAsync(() => community(action)).Task.Unwrap(); return; }
        await Task.Run(() => ExecutePowerAction(action), stop.Token);
    }

    private void RunScheduledPower(string[] actions)
    {
        _ = RefreshPowerTimers();
        _ = Task.Run(async () =>
        {
            foreach (string action in actions)
            {
                if (Volatile.Read(ref closing) != 0 || stop.IsCancellationRequested) return;
                try
                {
                    log("independent_power_timer_due", new { action });
                    ExecutePowerAction(action);
                }
                catch (Exception error) when (error is not OutOfMemoryException) { await Notice(error); }
            }
        });
    }

    private async Task RefreshPowerTimers(string? expectedToken = null)
    {
        if (Volatile.Read(ref closing) != 0) return;
        try
        {
            await ui.InvokeAsync(async () =>
            {
                string? token;
                NativeSystemPanel? panel;
                lock (currentGate)
                {
                    token = currentToken;
                    panel = currentKind is NativePopupIds.PowerMenu or "@magic/user-menu" ? currentPanel : null;
                    if (panel is null || token is null || (expectedToken is not null && expectedToken != token)) return;
                    panel.Data["powerTimers"] = JsonSerializer.SerializeToNode(powerTimers.Snapshot());
                }
                await popups.Update(JsonSerializer.SerializeToElement(new { token, data = panel.Data }), stop.Token);
            }).Task.Unwrap();
        }
        catch (Exception error) when (error is not OutOfMemoryException)
        {
            if (!stop.IsCancellationRequested) log("independent_power_timer_update", new { error = error.GetType().Name });
        }
    }

    private void ExecutePowerAction(string action)
    {
        if (Volatile.Read(ref closing) != 0 || stop.IsCancellationRequested) return;
        if (action == "lock") { if (!LockWorkStation()) throw new System.ComponentModel.Win32Exception(); return; }
        if (action == "sleep") {
            var clock=Stopwatch.StartNew();log("sleep_requested",new{force=false,disableWake=false});
            try{string method=NativeSleepRequest.Sleep();log("sleep_request_completed",new{elapsedMs=clock.Elapsed.TotalMilliseconds,method,completion="request-submitted"});}
            catch(Exception error)when(error is not OutOfMemoryException){log("sleep_request_failed",new{elapsedMs=clock.Elapsed.TotalMilliseconds,error=error.Message,win32Error=error is System.ComponentModel.Win32Exception native?native.NativeErrorCode:(int?)null,rawWin32Error=error.Data["MagicSleepRawWin32Error"],method=error.Data["MagicSleepMethod"],hresult=error.HResult});throw;}
            return;
        }
        if (action is "restart" or "shutdown") { var start = new ProcessStartInfo(Path.Combine(Environment.SystemDirectory, "shutdown.exe")) { UseShellExecute = false, CreateNoWindow = true }; start.ArgumentList.Add(action == "restart" ? "/r" : "/s"); start.ArgumentList.Add("/t"); start.ArgumentList.Add("0"); Process.Start(start)?.Dispose(); return; }
        throw new InvalidDataException("Popup action is not offered.");
    }
    private static void OpenUri(string uri) { Process.Start(new ProcessStartInfo(uri) { UseShellExecute = true })?.Dispose(); }
    public void Dispose()
    {
        if (Interlocked.Exchange(ref closing, 1) != 0) return;
        var startStyleStopped = StopStartStyle();
        var screenSnipStopped=screenSnip?.Stop()??Task.CompletedTask;
        notificationHints.Changed -= QueueExtensionProjection;
        backend.ExpectShutdown();

        void CloseUi()
        {
            DisposeStartMenu();
            windowsQuietHours?.Dispose();
            notificationQuietClock?.Dispose();
            powerTimers.Dispose();
        }
        if (ui.CheckAccess()) CloseUi();
        else if (!ui.HasShutdownStarted) ui.BeginInvoke(new Action(CloseUi));
        releaseMemoryPreferences?.Invoke();releaseMemoryPreferences=null;externalMemory?.Dispose();userAvatar?.Dispose();userAvatar=null;
        music.Dispose();
        try { string path = Path.Combine(deployment.Root, "runtime/system/native-ready.json"); if (File.Exists(path) && new FileInfo(path).Length < 8192) { var ready = JsonNode.Parse(File.ReadAllText(path))!.AsObject(); if (ready["nonce"]?.GetValue<string>() == deployment.Nonce && ready["adapterPid"]?.GetValue<int>() == Environment.ProcessId) { ready["active"] = false; ready["stoppedUtc"] = DateTimeOffset.UtcNow.ToString("o"); StateStore.AtomicWrite(path, ready.ToJsonString(), null); } } } catch (Exception error) { log("independent_native_readiness_close", new { type = error.GetType().Name }); }
        lock(jumpGate)jumpLists.Clear();MediaCardChanged=null;EncoAudioChanged=null;networkPortal.Dispose();networkDetails.Dispose();bluetoothDetails.Dispose();stop.Cancel(); var windowActionsStopped=elevatedWindows.CloseAsync(presentation.LastSnapshot); taskbar?.RequestStop(); shell.BarReady -= BarReady; shell.InlinePng = null; popups.InlinePng = null;shell.ExtensionState=null; Volatile.Write(ref images, TrayImages.Empty);
        Released = Task.Run(async () => {
            await windowActionsStopped.ConfigureAwait(false);
            await startStyleStopped.ConfigureAwait(false);
            await screenSnipStopped.ConfigureAwait(false);
            try { if (taskbar is not null) await taskbar.DisposeAsync(); }
            finally {
                try { await applicationAudio.DisposeAsync(); await extensions.DisposeAsync(); await presentation.DisposeAsync(); }
                finally { try { await StopTrayHover(); await StopCaptureNotices(); await backend.DisposeAsync(); } finally { stop.Dispose(); } }
            }
        });
        _ = Released.ContinueWith(task => log("independent_native_release", new { error = task.Exception!.GetBaseException().GetType().Name }), CancellationToken.None, TaskContinuationOptions.OnlyOnFaulted, TaskScheduler.Default);
    }
    [StructLayout(LayoutKind.Sequential)] private struct Point { internal int X, Y; }
    [DllImport("user32.dll")] private static extern bool GetCursorPos(out Point point);
    [DllImport("user32.dll")] private static extern bool AllowSetForegroundWindow(uint processId);
    [DllImport("user32.dll")] private static extern bool IsIconic(IntPtr window);
    [DllImport("user32.dll")] private static extern bool LockWorkStation();
    [DllImport("user32.dll", CharSet = CharSet.Unicode)] private static extern IntPtr FindWindow(string cls, string? title);
    [DllImport("user32.dll")] private static extern bool PostMessage(IntPtr h, uint message, IntPtr w, IntPtr l);
}
