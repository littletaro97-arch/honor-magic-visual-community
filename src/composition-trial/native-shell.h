#pragma once
#include "native-popup.h"
#include "native-topdrop-policy.h"
#include "native-tray-menu-anchor.h"
#include "native-top-edge-windows.h"
#include "native-dock-groups.h"
#include "native-dock-recycle.h"
#include "native-windows-quick-links.h"
#include <dwmapi.h>
#include "native-toolbar-assets.h"
#include "native-dissolve.h"
#include "../shared/brightness-feedback.h"
#include "native-toolbar-contrast.h"
#include "native-window-close.h"
#include "native-stage-strip.h"
#include "native-notification-seen.h"
#include "native-toolbar-corners.h"
#include "native-bar-sizing.h"
#include "native-shell-icon-density.h"
#include "../shared/foreground-fullscreen.h"
using magic::shell::NativeTrueFullscreen;
inline JsonObject ShellObject(JsonObject const &data, wchar_t const *key)
{
    auto value = data.TryLookup(key);
    return value && value.ValueType() == JsonValueType::Object ? value.GetObject() : JsonObject{};
}
struct NativeBarSettingsEntry{wchar_t const *label,*verb,*icon;};
inline constexpr NativeBarSettingsEntry NativeBarSettingsEntries[]={{L"Windows 设置",L"windows-settings",L"BsWindows"},{L"magic视界设置",L"settings",L"RiSettings4Fill"}};
inline bool NativeNotificationMuted(JsonObject const &snapshot,std::wstring const &widget,double value){return value<0&&widget==L"@magic/notifications"&&Bool(snapshot,L"magicNotificationQuiet");}
inline bool NativeHintEnabled(JsonObject const &snapshot,std::wstring_view kind,std::wstring const &widget,bool browser=false)
{
    auto settings=ShellObject(snapshot,L"flyouts");
    bool enabled=Bool(settings,L"enabled",true);
    if(kind==L"volume")return enabled&&Bool(settings,L"showVolumeChange",true);
    if(kind==L"brightness")return enabled&&Bool(settings,L"showBrightnessChange",true);
    if(widget==L"@magic/keyboard-selector")return enabled&&Bool(settings,L"showInputMethodChange",true);
    if(widget==L"@magic/notifications")return enabled&&!NativeNotificationMuted(snapshot,widget,-1)&&
        Bool(settings,browser?L"showBrowserNotifications":L"showNotifications",true);
    return true;
}
inline UINT NativeToolbarHideDelay(JsonObject const &preferences,JsonObject const &settings){
    const auto normal=static_cast<UINT>(std::clamp(Num(settings,L"delayToHide",300),1.,5000.));
    // Numeric values match the persisted ToolbarHideDelay enum.
    double choice=Num(preferences,L"toolbarAutoHideDelay");
    if(choice==1)return std::min<UINT>(normal,120);
    if(choice==2)return std::max<UINT>(normal,900);
    return normal;
}
inline bool NativeToolbarUsesOverlay(JsonObject const &preferences,JsonObject const &settings){
    return Bool(preferences,L"toolbarAutoHideOnMaximize")&&Str(settings,L"position")==L"Top";
}
inline bool NativeToolbarWindowCoversWorkArea(RECT bounds,RECT work,bool maximized){
    if(bounds.right<=bounds.left||bounds.bottom<=bounds.top)return false;
    return maximized||(bounds.left<=work.left+2&&bounds.top<=work.top+2&&bounds.right>=work.right-2&&bounds.bottom>=work.bottom-2);
}
inline bool NativeMoveYieldsBar(JsonObject const &preferences,bool moveOnMonitor,bool hooksAvailable,bool intersects,bool backendMove){
    // MoveSizeStart/End is authoritative. GetAsyncKeyState can report zero
    // across UIPI and is also false for a valid keyboard-driven move.
    const bool moving=moveOnMonitor||(!hooksAvailable&&intersects&&backendMove);
    return moving&&!Bool(preferences,L"keepToolbarOnWindowDrag");
}
struct NativeShell;
struct NativePreview;
struct NativeBar;
inline bool NativeDockPointerHold(RECT body,RECT screen,POINT point,std::wstring const &side){
    if(PtInRect(&body,point))return true;
    if(!PtInRect(&screen,point))return false;
    // The reveal strip spans the display edge. Keep that strip and the gap
    // to the floating Dock stable while the pointer travels into its body.
    if(side==L"Left")return point.x<body.left;
    if(side==L"Right")return point.x>=body.right;
    if(side==L"Top")return point.y<body.top;
    return point.y>=body.bottom;
}
void InstallNativeBarDrop(NativeBar &bar);
inline bool NativeTopDropExperiment=false;
struct NativeBar : NativePopup
{
    static constexpr UINT_PTR DockBodyTimer=104,DockPreviewTimer=106,DockPointerTimer=115;
    static constexpr UINT DockPointerMessage=WM_APP+159;
    static_assert(DockBodyTimer!=DockPreviewTimer);
    NativeShell &shell;
    std::wstring monitor;
    bool dock = false, edge = false, reserved = false, menuOpen = false, recoveryOpen = false, hidePending=false, showPending=false,edgePointerWatch=false;
    // dpi is the content/render DPI; systemDpi remains the actual Windows DPI.
    bool dpiRefreshPending=false;float pendingDpi=96,systemDpi=96;
    void RefreshDpi();
    JsonObject data{nullptr}, settings{nullptr};
    ContainerVisual toolbarRoot{nullptr},toolbarLayer{nullptr},barHost{nullptr},dockBodyLayer{nullptr};
    NativeToolbarCorners desktopCornerLayer;RECT desktopCornerMonitor{};
    void SyncDesktopCorners();int OwnedDesktopCornerRows(RECT,int)const;
    NativeDissolve::Session dockDissolve;NativeHoverVisual barInteraction;
    void ResetBarDissolve(){dockDissolve.Reset(barHost,toolbarRoot);desktopCornerLayer.Raise(barHost);}
    NativeToolbarContrast toolbarContrast;
    std::map<std::wstring,bool> toolbarInk;
    std::shared_ptr<NativeToolbarContrastWork::State> contrastWork;
    NativeToolbarBackground::Capture toolbarColorCapture;
    NativeToolbarBackground::Cadence toolbarColorCadence;
    NativeToolbarBackground::TintLayer toolbarTint;
    ULONGLONG nextToolbarInk=0,nextToolbarColor=0,toolbarSampleTimer=0;
    bool ToolbarItemDark(int)const;
    bool ToolbarSamplingVisible()const;
    std::optional<RECT> ToolbarColorStrip(HWND &sampleWindow)const;
    bool ToolbarColorStripBlocked(RECT const &)const;
    void ResetToolbarColor();
    void StopToolbarSampling();
    void ArmToolbarSampling();
    void RefreshToolbarInk(){
        NativeToolbarContrastWork::Cancel(contrastWork);
        nextToolbarInk=0; // Draw re-arms at the short initial delay. Keep the last ink until then.
    }
    void ScheduleToolbarContrast();
    void SampleToolbarContrast();
    void FinishToolbarContrast(WPARAM);
    bool toolbarOccluded=false,occlusionAnimating=false,occlusionLower=false;
    HWND toolbarMaximizedWindow=nullptr;
    bool sessionLocked=false;
    bool ToolbarAutoHide()const{return !dock&&settings&&NativeToolbarUsesOverlay(app.model.preferences,settings);}
    UINT scheduledToolbarHideDelay=0;
    bool OnToolbarRevealEdge(POINT point)const{
        MONITORINFO monitorInfo{sizeof(monitorInfo)};
        return GetMonitorInfoW(MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST),&monitorInfo)&&
            point.y==monitorInfo.rcMonitor.top&&point.x>=monitorInfo.rcMonitor.left&&point.x<monitorInfo.rcMonitor.right;
    }
    static constexpr int ToolbarSlideMs=200;
    float3 HiddenBarOffset()const{
        auto side=Str(settings,L"position");
        float extent=((Vertical()?width:height)+2*static_cast<float>(Num(settings,L"margin")))*dpi/96;
        return Vertical()?float3{side==L"Left"?-extent:extent,0,0}:float3{0,side==L"Bottom"?extent:-extent,0};
    }
    void SlideBar(bool reveal,bool fromCurrent){
        auto c=app.graphics.compositor;
        auto hidden=HiddenBarOffset();
        auto motion=c.CreateVector3KeyFrameAnimation();
        if(fromCurrent)motion.InsertExpressionKeyFrame(0,L"this.StartingValue");
        else motion.InsertKeyFrame(0,hidden);
        auto easing=dock?c.CreateCubicBezierEasingFunction({.42f,0},{.58f,1}):
            c.CreateCubicBezierEasingFunction({.2f,.6f},{.35f,1.f});
        motion.InsertKeyFrame(1,reveal?float3{0,0,0}:hidden,easing);
        motion.Duration(std::chrono::milliseconds(ToolbarSlideMs));
        motion.StopBehavior(AnimationStopBehavior::SetToFinalValue);
        toolbarRoot.StartAnimation(L"Offset",motion);
    }
    bool BarInteractionHeld()const{return topFileDrag||menuOpen||recoveryOpen||touchPrimary||barDrag||TrayMenuAnchor().HoldsBar(hwnd)||GetCapture()==hwnd;}
    bool ToolbarWindowNeedsSpace(HWND window,HMONITOR display)const;
    void UpdateToolbarMaximized(HWND foreground,DWORD foregroundPid,bool application,HMONITOR display);
    void ScheduleToolbarAutoHide();
    void FinishToolbarOcclusion(){
        if(!occlusionAnimating)return;occlusionAnimating=false;KillTimer(hwnd,99);ResetBarDissolve();
        if(toolbarRoot){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(1);}
        if(toolbarOccluded){if(occlusionLower)SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);else ShowWindow(hwnd,SW_HIDE);visible=false;Release();}
    }
    void SetToolbarOccluded(bool value,bool lower=false,bool immediate=false){
        if(dock)return;
        // A dragged window can go fullscreen without an intervening reveal.
        if(value&&occlusionLower&&!lower)toolbarInk.clear();
        occlusionLower=lower;
        if(toolbarOccluded==value){
            if(value&&immediate&&(occlusionAnimating||visible||IsWindowVisible(hwnd))){
                occlusionAnimating=true;
                FinishToolbarOcclusion();
            }
            return;
        }
        toolbarOccluded=value;ReportExtensions();
        if(value&&desktopCornerLayer.Reset())NativeDesktopCornersChanged(app);
        bool interrupted=occlusionAnimating;occlusionAnimating=false;KillTimer(hwnd,99);
        if(hidingToolbar){hidingToolbar=false;edge=false;toolbarRoot.StopAnimation(L"Offset");toolbarRoot.Offset({0,0,0});}
        if(value){KillTimer(hwnd,91);StopToolbarSampling();HideBarTooltip();barInteraction.Release(toolbarRoot);}
        else if(ToolbarAutoHide()&&toolbarMaximizedWindow){
            // Restore the edge from fullscreen or Snap without showing a
            // full-height hit target above the application's caption.
            visible=true;edge=true;Hide(false,false);return;
        }
        else{if(ToolbarAutoHide())edge=false;if(!interrupted&&toolbarRoot){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(0);}visible=true;PositionBar(SWP_NOACTIVATE|SWP_SHOWWINDOW);Layout();Draw();ScheduleClock();}
        bool animate=!immediate&&toolbarRoot&&NativeFeedbackMotion(app.model)&&(!value||visible&&!edge);
        if(animate){
            bool grain=false;
            if(NativeMotion(app.model)){if(dockDissolve.Active()){dockDissolve.Play(app.graphics.compositor,!value,true);grain=true;}else grain=dockDissolve.Start(app.graphics,barHost,toolbarRoot,width,height,dpi/96,!value);}
            desktopCornerLayer.Raise(barHost);
            if(grain){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(1);}
            else{ResetBarDissolve();if(!interrupted){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(value?1.f:0.f);}NativeInteractionMotion::Opacity(app.graphics.compositor,toolbarRoot,value?0.f:1.f,NativeDissolve::DurationMs);}
            occlusionAnimating=true;if(SetTimer(hwnd,99,NativeDissolve::DurationMs+16,nullptr))return;
        }
        occlusionAnimating=true;FinishToolbarOcclusion();
    }
    void RevealToolbarDesktop(){
        if(dock||!toolbarRoot||!visible||edge||toolbarOccluded||!NativeFeedbackMotion(app.model))return;
        if(occlusionAnimating)FinishToolbarOcclusion();
        bool grain=NativeMotion(app.model)&&dockDissolve.Start(app.graphics,barHost,toolbarRoot,width,height,dpi/96,true);
        desktopCornerLayer.Raise(barHost);
        if(grain){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(1);}
        else{toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(0);NativeInteractionMotion::Opacity(app.graphics.compositor,toolbarRoot,1.f,NativeDissolve::DurationMs);}
        occlusionAnimating=true;if(!SetTimer(hwnd,99,NativeDissolve::DurationMs+16,nullptr))FinishToolbarOcclusion();
    }
    void SyncBarInteraction(float x,float y,int index){if(dock)return;auto region=index>=0&&index<static_cast<int>(rows.size())?NativeRegion(rows[index].rect,{0,0,width,height},NativeMetrics::ControlRadius,rows[index].enabled):NativeInteractionRegion{};barInteraction.Sync(app.graphics.compositor,toolbarRoot,region,{x-contentX,y-contentY},dpi/96,NativeMotion(app.model),dark);}
    void FinishToolbarHide(){if(!hidingToolbar)return;hidingToolbar=false;KillTimer(hwnd,99);toolbarRoot.StopAnimation(L"Offset");toolbarRoot.Offset({0,0,0});Hide(false,false);}
    float dockHoverAxis=-FLT_MAX;bool dockMotionEnabled=false,dockBackdropDirty=false,dockReorderHoverBlocked=false;std::wstring dockHoverTop;std::set<std::wstring> dockRegionItems;RECT dockRegionBody{};float dockRegionDpi=0,dockRegionRadius=-1;
    void InvalidateDockBackdrop(){if(dock){dockBackdropDirty=true;toolbarBackgroundKey.clear();}}
    ULONGLONG dockEnterAt=0,dockResizeAt=0;bool dockEnterPending=false,dockBodyPending=false,dockHasShown=false;
    float dockFromWidth=0,dockFromHeight=0,dockShiftX=0,dockShiftY=0,dockItemScaleFrom=1;RECT dockEnvelope{};InsetClip dockViewportClip{nullptr};CompositionPropertySet dockReflowInsets{nullptr};std::wstring dockViewportSide;
    void StartDockEntrance();void PrepareDockReflow(float,float,RECT const &,float priorDpiRatio=1);void ApplyDockReflow();void ResetDockBodyMotion();
    float CornerRadius()const{return dock?(Num(settings,L"margin")>0||Str(settings,L"mode")!=L"FullWidth"?16.f:0.f):Num(settings,L"margin")>0?height*.3f:0.f;}
    void PositionBar(UINT flags);void SyncDockHover(bool refreshMotionPolicy=true);void UpdateDockRegion(bool force=false);
    void SyncTopEdgeWindows();
    std::optional<float2> DockInputPoint(float x,float y)const;
    void DockPointer(float x,float y);void ClearDockHover();void ReturnDockHover();void LockDockReorderHover();void DockPointerLeft(bool outside);
    void QueueDockPointer(POINT);void StartDockPointer();void TickDockPointer();void StopDockPointer();
    bool AdvanceDockHover(float seconds);
    void UpdatePointerFeedback(float x,float y);
    void SendTrayHover(NativeTrayHover::Target const&,bool) override;
    void CancelTrayHover() override;void PointTrayHover(float,float) override;void TickTrayHover() override;void ValidateTrayHover() override;
    std::shared_ptr<NativePreviewMotion::ResizeFrames> dockPointerFrames;
    std::optional<POINT> dockPointerPending;
    ULONGLONG dockPointerClockRetryAt=0,dockPointerMoves=0,dockPointerUpdates=0,dockRegionUpdates=0;
    NativePreviewMotion::ResizeClock::time_point dockWaveFrame{};
    float dockHoverWeight=0,dockWaveAxis=-FLT_MAX,dockReorderPress=0;
    bool dockPointerTimer=false,dockMouseTracking=false;
    int DockHoverPercent()const{return static_cast<int>(Num(app.model.preferences,L"dockHoverPercent"));}
    bool dockFitted=false;
    bool DockHoverYields()const{return !dockFitted&&Bool(app.model.preferences,L"dockHoverYields");}
    float DockHoverLiftPixels()const{
        return static_cast<float>(std::clamp(Num(app.model.preferences,L"dockHoverLiftPixels",NativeInteractionMotion::DefaultDockLiftPixels),
            0.0,static_cast<double>(NativeInteractionMotion::MaxDockLiftPixels)));
    }
    bool DockHoverTracking()const;
    void UpdateDockYield(bool presented=false);
    void SyncDockYieldBody();
    RECT dockAvailableArea{};
    float dockYieldRoom=0,dockYieldOutset=0,dockYieldApplied=0;
    D2D1_RECT_F DockHoverBody()const{
        float outset=dockYieldApplied;
        float x=Vertical()?0:outset,y=Vertical()?outset:0;
        return {contentX-x,contentY-y,contentX+width+x,contentY+height+y};
    }
    std::vector<NativeInteractionMotion::DockYieldSlot> dockYieldSlots;
    std::vector<std::optional<NativeInteractionMotion::DockPose>> dockYieldPoses;
    NativeInteractionMotion::DockPose DockPose(int index,bool maximum=false,bool yield=true)const;
    NativeInteractionMotion::DockPose PresentedDockPose(int index,ULONGLONG now)const;
    std::optional<NativeWindowMotion::DockPoint> MotionAnchor(int index)const;
    void PulseMotionIcon(int index);
    D2D1_RECT_F VisualRowBounds(int index)const override;

    std::map<std::wstring,NativeToolbarVisual> toolbarVisuals;
    NativeDockMarkers::Foreground dockForeground;
    NativeToolbarSvg toolbarSvg;
    std::map<std::wstring,float> textWidths;
    std::wstring toolbarBackgroundKey,dropId;std::set<std::wstring> dropRows;
    std::vector<std::wstring> dragOrder,dragOriginalOrder;
    // Composition and SetWindowRgn can dispatch input while the row and visual
    // tables are being rebuilt. Keep gesture messages in order across that frame.
    struct PointerContact {POINTER_INPUT_TYPE type;POINT screen;};
    struct DragMessage {UINT message;WPARAM w;LPARAM l;std::optional<PointerContact> contact;};
    std::deque<DragMessage> deferredDragInput;
    bool replayingDragInput=false;
    static bool IsPointerContact(UINT msg){return msg==WM_POINTERDOWN||msg==WM_POINTERUPDATE||msg==WM_POINTERUP;}
    static bool IsDragMessage(UINT msg,WPARAM w){
        return msg==WM_MOUSEMOVE||msg==WM_MOUSELEAVE||msg==WM_LBUTTONDOWN||msg==WM_LBUTTONUP||
            msg==WM_LBUTTONDBLCLK||msg==WM_CAPTURECHANGED||msg==WM_MOUSEWHEEL||IsPointerContact(msg)||
            msg==WM_POINTERCAPTURECHANGED||(msg==WM_KEYDOWN&&w==VK_ESCAPE);
    }
    void DeferDragInput(DragMessage const &event){
        const bool move=event.message==WM_MOUSEMOVE||event.message==WM_POINTERUPDATE;
        if(move&&!deferredDragInput.empty()&&deferredDragInput.back().message==event.message&&deferredDragInput.back().w==event.w)
            deferredDragInput.back()=event;
        else if(deferredDragInput.size()<32)deferredDragInput.push_back(event);
        else {deferredDragInput.clear();deferredDragInput.push_back({WM_KEYDOWN,VK_ESCAPE,0,{}});}
        app.QueueRenderWork();
    }
    void FlushDragInput();
    std::vector<JsonObject> dragEntries;
    std::vector<D2D1_RECT_F> dragRects;
    struct DragTarget {size_t originalIndex;float midpoint;};
    std::vector<DragTarget> dragTargets;
    float dragTargetScroll=0;
    size_t dragOriginalIndex=0,dragPlacement=0;
    ULONGLONG dropUntil=0;
    std::map<std::wstring,float> extensionWidths;bool extensionWidthsReady=false;
    std::map<std::wstring,std::wstring> extensionPreparedSessions,extensionReports;
    std::wstring extensionPressId,extensionPressSession,extensionPressRevision,extensionPressAction;
    float ExtensionTextWidth(std::wstring const &,bool bold=false);float ExtensionNaturalWidth(JsonObject const &);
    void BudgetExtensions();void PaintExtensionItem(ID2D1DeviceContext*,int);std::wstring ExtensionActionAt(int,float,bool context=false);
    void SyncExtensionMotion(NativeToolbarVisual &,JsonObject const &);void ReportExtensions(bool remove=false);
    JsonObject dockGroupsSource{nullptr},dockGroupsView{nullptr};std::wstring dockGroupsOptions;
    bool paintedTransparentToolbar=false,toolbarCoveredByApplication=false;
    bool TransparentToolbar()const{return !dock&&!NativeLowPower(app.model)&&Bool(app.model.preferences,L"transparentToolbar")&&!toolbarCoveredByApplication;}
    bool ToolbarCoveredByApplication()const{
        auto display=MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST);MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(display,&info))return false;
        auto covers=[&](HWND window){
            if(!IsWindow(window)||!IsWindowVisible(window)||IsIconic(window)||GetAncestor(window,GA_ROOT)!=window)return false;
            DWORD pid=0;GetWindowThreadProcessId(window,&pid);wchar_t name[80]{};GetClassNameW(window,name,80);
            if(!pid||pid==GetCurrentProcessId()||pid==static_cast<DWORD>(Num(data,L"hostPid"))||!wcscmp(name,L"Progman")||!wcscmp(name,L"WorkerW")||!wcscmp(name,L"Shell_TrayWnd")||!wcscmp(name,L"Shell_SecondaryTrayWnd"))return false;
            RECT bounds{};if(!GetWindowRect(window,&bounds))return false;
            bool maximized=IsZoomed(window)&&MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST)==display;
            // Most windows are small; avoid DWM queries for every unrelated
            // window on each coalesced foreground/location event.
            if(!NativeToolbarWindowCoversWorkArea(bounds,info.rcWork,maximized))return false;
            DWORD cloaked=0;if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return false;
            RECT frame{};if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_EXTENDED_FRAME_BOUNDS,&frame,sizeof(frame))))bounds=frame;
            return NativeToolbarWindowCoversWorkArea(bounds,info.rcWork,maximized);
        };
        // Only tracked application windows can change the desktop material.
        // Control Center and other shell flyouts can have a monitor-sized
        // transparent HWND; their foreground bounds are not app occlusion.
        // Reuse the existing event-driven list so our own popups also cannot
        // switch the ink above a still-maximized application.
        for(auto const &entry:data.GetNamedArray(L"appWindows",JsonArray{}))if(covers(reinterpret_cast<HWND>(static_cast<INT_PTR>(Num(entry.GetObject(),L"hwnd")))))return true;
        return false;
    }
    bool hidingToolbar=false,clockSeconds=false;std::wstring clockConfiguration;
    void ScheduleClock(){
        if(!hwnd)return;KillTimer(hwnd,91);
        if(!visible||edge||!std::any_of(entries.begin(),entries.end(),[&](auto const &e){return dock?Bool(e,L"dockClock"):Bool(e,L"clock");}))return;
        auto configuration=Str(data,L"dateFormat")+L"|"+Str(data,L"language")+L"|"+std::to_wstring(ToolbarClockSeconds(data));
        if(configuration!=clockConfiguration){clockConfiguration=configuration;clockSeconds=ToolbarClockSeconds(data);}
        SYSTEMTIME now{};GetLocalTime(&now);SetTimer(hwnd,91,clockSeconds?1000-now.wMilliseconds:60000-now.wSecond*1000-now.wMilliseconds,nullptr);
    }
    void SyncToolbarVisuals();void ToolbarFade(Visual const &,bool);
    void AnimateToolbarOffset(Visual const &,float3,bool drop=false);
    float MeasureToolbarText(std::wstring const &,float);
    JsonArray ToolbarContent(JsonObject const &);float ToolbarContentWidth(JsonObject const &);float ToolbarMetricWidth(JsonObject const &);
    void PaintToolbarItem(ID2D1DeviceContext *,int);void PaintDockItem(ID2D1DeviceContext *,int,bool retainedMedia=false);
    bool monitorDockPinned=false;
    static bool IsDockPin(JsonObject const &item){return Str(item,L"nativeModule")==L"magic.dock-pin";}
    bool PresentedDockPin(int index)const;
    void SyncDockState(NativeToolbarVisual &,int,float,float3,bool,NativeDockMarkers::Frame &);
    void SyncDockForeground(NativeDockMarkers::Frame const &);
    void SyncMediaTitle(NativeToolbarVisual &,int,float);void SyncMediaSize(NativeToolbarVisual &,int,float,bool);
    void Release(){StopDockPointer();dockMouseTracking=false;if(desktopCornerLayer.Reset())NativeDesktopCornersChanged(app);StopToolbarSampling();occlusionAnimating=false;if(toolbarRoot){toolbarRoot.StopAnimation(L"Opacity");toolbarRoot.Opacity(1);}ResetDockBodyMotion();barInteraction.Release(toolbarRoot);ResetBarDissolve();if(toolbarRoot)ReleaseNativeGlass(dockBodyLayer?dockBodyLayer:toolbarRoot,materialVisual);NativePopup::Release();if(toolbarLayer)toolbarLayer.Children().RemoveAll();toolbarVisuals.clear();dockForeground={};dockYieldPoses.clear();dockHoverTop.clear();dockHoverAxis=-FLT_MAX;dockHoverWeight=0;dockRegionItems.clear();dockRegionDpi=0;toolbarSvg.documents.clear();toolbarBackgroundKey.clear();dropId.clear();dropRows.clear();dropUntil=0;if(hwnd){KillTimer(hwnd,97);KillTimer(hwnd,99);KillTimer(hwnd,DockPreviewTimer);KillTimer(hwnd,105);edgePointerWatch=false;}hidingToolbar=false;if(toolbarRoot){toolbarRoot.StopAnimation(L"Offset");toolbarRoot.Offset({0,0,0});}}
    std::wstring batteryMeasureText;float batteryMeasureWidth=0;
    std::vector<JsonObject> entries;
    RECT full{}, requestedBar{}, reservedBar{}, notifiedBar{};
    bool reservationDirty=true, positioningBar=false,readyNotified=false,themeRefreshPending=false;
    int down=-1,mediaHover=-1,mediaDown=-1;
    int MediaButtonAt(int,float,float)const;
    std::wstring downId;
    POINT downPoint{},contactPoint{};
    float iconSize = 40, gap = 8, padding = 8, tooltipDpi=0;
    long long paints = 0,itemRedraws=0;
    size_t SurfaceBytes()const{size_t total=surfaceBytes+dockDissolve.maskBytes+dockDissolve.layerBytes;for(auto const &[_,v]:toolbarVisuals)total+=v.bytes;if(nativeTooltip)total+=nativeTooltip->surfaceBytes;return total;}
    HWND tooltip = nullptr;
    std::wstring tooltipText;
    std::unique_ptr<NativePopup> nativeTooltip;
    POINTER_INPUT_TYPE pointerKind=PT_MOUSE;UINT32 pointerId=0;ULONGLONG pointerDownAt=0;bool pointerCancelled=false,pointerDispatch=false,touchPrimary=false;
    void ShowBarTooltip();
    void HideBarTooltip(){if(hwnd)KillTimer(hwnd,100);if(nativeTooltip)nativeTooltip->Hide(false);}

    NativeBar(App &app, NativeShell &shell, std::wstring monitor, bool dock)
        : NativePopup(app), shell(shell), monitor(std::move(monitor)), dock(dock)
    {
    }
    ~NativeBar()
    {
        Close();
    }
    void ReleaseAppBar(){
        if(!reserved)return;
        APPBARDATA bar{sizeof(bar)};bar.hWnd=hwnd;
        SHAppBarMessage(ABM_REMOVE,&bar);reserved=false;reservationDirty=true;
    }
    void Close()
    {
        CancelTrayHover();
        visible=false;if(desktopCornerLayer.Reset())NativeDesktopCornersChanged(app);
        ReleaseAppBar();
        if (life)
            life->owner = nullptr;
        if (hwnd)
            RevokeDragDrop(hwnd);
        if (tooltip)
        {
            DestroyWindow(tooltip);
            tooltip = nullptr;
        }
        HideBarTooltip();nativeTooltip.reset();
        if(hwnd){auto closingWindow=hwnd;WTSUnRegisterSessionNotification(closingWindow);
            SetWindowLongPtrW(closingWindow,GWLP_USERDATA,0);Release();NativeGlassStates().erase(closingWindow);
            if(target){try{target.Root(nullptr);}catch(...){}}target=nullptr;visual=nullptr;toolbarRoot=nullptr;toolbarLayer=nullptr;barHost=nullptr;
            hwnd=nullptr;DestroyWindow(closingWindow);}
        hwnd = nullptr;
    }
    Board *PageBoard(){
        // Layout IDs are persistent hardware identities. Bar monitor IDs are
        // Windows device names, already carried by each board's screen snapshot.
        Board *match=nullptr;
        for(auto &board:app.model.boards)if(!board.displayDevice.empty()&&
            !_wcsicmp(board.displayDevice.c_str(),monitor.c_str())){
            if(match)return nullptr; // Ambiguous/cloned snapshots cannot route a page action.
            match=&board;
        }
        if(match)return match;
        if(auto board=app.model.Find(monitor);board&&board->displayDevice.empty())return board;
        // Compatibility with old snapshots without device metadata. The Bar
        // itself can be above the desktop work area, so intersect the physical
        // display, never the Bar's upper-left point.
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(MonitorFromRect(&full,MONITOR_DEFAULTTONULL),&info))return nullptr;
        for(auto &board:app.model.boards)if(board.displayDevice.empty()){
            RECT work{board.x,board.y,board.x+board.width,board.y+board.height},overlap{};
            if(!IntersectRect(&overlap,&info.rcMonitor,&work))continue;
            if(match)return nullptr;
            match=&board;
        }
        return match;
    }
    static bool IsPageModule(JsonObject const &item){return Str(item,L"nativeModule")==L"magic.pages";}
    void OpenPageMenu(int index);
    std::wstring BarText(wchar_t const *key)const{return NativeShellText(Str(data,L"language"),(dock?L"dock.":L"toolbar.")+std::wstring(key));}
    void Create();
    void Update(JsonObject const &snapshot, JsonObject const &screen,bool notifyReady=true);
    void Layout();
    bool barDrag=false,toolbarSequential=false,dragSequential=false,topFileDrag=false;
    HRESULT dropRegistration=S_FALSE;
    bool topFileClip=false;CompositionClip topFileBaseClip{nullptr};
    JsonObject dragEntry{nullptr};std::wstring dragId,dragSection=L"left";int dragIndex=0;
    std::optional<float> dragDockBoundary;
    std::optional<NativeDockGroups::PinChange> dragDockPin;
    float dragWidth=0,dragGrab=0,dragPointer=0,dragLastHit=0;float toolbarBoundaries[2]{};
    int Hit(float x,float y)const override;
    void ToolbarDrag(float x,float y);
    std::optional<size_t> ToolbarTrayGap(float pointer) const;
    bool MoveToolbarDrag(float x,float y);
    void EndToolbarDrag(bool commit);
    static bool TrayRoot(JsonObject const &e){return Str(e,L"nativeModule")==L"magic.tray"||Str(e,L"id")==L"toolbar:@seelen/tb-system-tray";}
    bool TrayTriggerHit(float x,float y)const{
        if(!visible||edge)return false;int index=Hit(x,y);
        return index>=0&&index<static_cast<int>(entries.size())&&rows[index].enabled&&TrayRoot(entries[index]);
    }
    static std::wstring CompoundOwner(JsonObject const &e){auto id=Str(e,L"id");auto owner=Str(e,L"module");return TrayRoot(e)?id:owner;}
    float ToolbarGroupWidth(std::vector<JsonObject> const &);
    float ItemWidth(JsonObject const &item);float DockGroupWidth(wchar_t const *section);
    std::vector<JsonObject> GroupItems(wchar_t const *section,JsonObject const &source=nullptr);
    bool primary=true,attentionReveal=false,gridSuppressed=false,gridWasEdge=false,fullscreenSuppressed=false,taskbarSuppressed=false;
    HWND fullscreenNoticeOwner=nullptr,fullscreenWindow=nullptr;
    bool HeldForWindowsStart() const;
    bool WindowIsFullscreen(HWND window, RECT screen) const {
        return magic::shell::WindowCoversMonitor(window, screen, window == fullscreenNoticeOwner);
    }
    bool ForegroundFullscreen(){
        if (HeldForWindowsStart()) return false;
        HWND window=GetForegroundWindow();
        DWORD pid=0;GetWindowThreadProcessId(window,&pid);
        auto monitor=MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{sizeof(info)};
        if(!GetMonitorInfoW(monitor,&info))return false;
        if(!window||pid==GetCurrentProcessId()||pid==static_cast<DWORD>(Num(data,L"hostPid"))){
            // Keep the real fullscreen window while a transient Magic
            // surface has focus, but recheck it after resize or destruction.
            for(auto const &desktop:app.windows)if(desktop->hwnd==window){fullscreenWindow=nullptr;return false;}
            if(WindowIsFullscreen(fullscreenWindow,info.rcMonitor))return true;
            fullscreenWindow=nullptr;return false;
        }
        wchar_t name[80]{};GetClassNameW(window,name,80);
        if(!pid||!wcscmp(name,L"Progman")||!wcscmp(name,L"WorkerW")||
           !wcscmp(name,L"Shell_TrayWnd")||!wcscmp(name,L"Shell_SecondaryTrayWnd")){
            fullscreenWindow=nullptr;return false;
        }
        fullscreenWindow=magic::shell::FullscreenOwnerWindow(window,info.rcMonitor,fullscreenNoticeOwner);
        return fullscreenWindow!=nullptr;
    }
    void HideForFullscreen(){
        if(IsWindowVisible(hwnd))ShowWindow(hwnd,SW_HIDE);
        KillTimer(hwnd,92);KillTimer(hwnd,93);hidePending=showPending=false;
        down=-1;downId.clear();pointerId=0;touchPrimary=false;
        if(barDrag)EndToolbarDrag(false);
        if(GetCapture()==hwnd)ReleaseCapture();
        SetToolbarOccluded(true,false,true);
    }
    HWND fullscreenSampleOwner=nullptr;
    ULONGLONG fullscreenSampleAt=0;
    bool SuppressFullscreen(bool pointerSample=false);
    void RetractDock(bool temporaryTaskbar=false);
    bool KeepsVisible() const {
        return Str(settings,L"hideMode")==L"Never" || (dock&&(monitorDockPinned||
            (hwnd&&app.popup&&app.popup->hwnd&&GetPropW(app.popup->hwnd,L"Magic.GridDock")==hwnd)));
    }
    void SetGridSuppressed(bool value);
    std::set<long long> attentionWindows;
    std::vector<float> sectionSeparators;
    float barScroll=0,contentLength=0;
    bool Vertical()const{return dock&&(Str(settings,L"position")==L"Left"||Str(settings,L"position")==L"Right");}
    void PaintPreview70(ID2D1DeviceContext *c);
    void Draw() override;
    void Activate(int index) override;
    void Hide(bool notify = true, bool restore = false) override
    {
        CancelTrayHover();
        if(gridSuppressed||taskbarSuppressed||sessionLocked||HeldForWindowsStart()||(!dock&&toolbarOccluded)||(dock&&KeepsVisible()))return;if(occlusionAnimating)FinishToolbarOcclusion();
        ResetDockBodyMotion();ClearDockHover();KillTimer(hwnd,DockPreviewTimer);KillTimer(hwnd,91);KillTimer(hwnd,105);edgePointerWatch=false;HideBarTooltip();
        if(!edge&&toolbarRoot&&NativeMotion(app.model)){
            hidingToolbar=true;edge=true;ReportExtensions();SyncTopEdgeWindows();
            if(desktopCornerLayer.Reset())NativeDesktopCornersChanged(app);
            if(dock&&Bool(app.model.preferences,L"dockDissolve")&&dockDissolve.Start(app.graphics,barHost,toolbarRoot,width,height,dpi/96)){
                if(SetTimer(hwnd,99,NativeDissolve::DurationMs+16,nullptr))return;
                hidingToolbar=false; // Timer failure must not strand a transparent hit target.
            }else{
                SlideBar(false,true);
                if(SetTimer(hwnd,99,ToolbarSlideMs+10,nullptr))return;
                hidingToolbar=false;
            }
        }
        if(hidingToolbar)return;
        edge = true;ReportExtensions();SyncTopEdgeWindows();
        if(desktopCornerLayer.Reset())NativeDesktopCornersChanged(app);
        Release();
        PositionHiddenEdge();
    }
    void PositionHiddenEdge(){
        auto side=Str(settings,L"position");MONITORINFO screen{sizeof(screen)};
        if(!GetMonitorInfoW(MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST),&screen)){
            // A display change can invalidate the edge. Drop the hit surface
            // until the next geometry event resolves a valid monitor.
            ShowWindow(hwnd,SW_HIDE);
            return;
        }
        RECT r=screen.rcMonitor;
        if(side==L"Left")r.right=r.left+1;else if(side==L"Right")r.left=r.right-1;else if(side==L"Top")r.bottom=r.top+1;else r.top=r.bottom-1;
        SetWindowRgn(hwnd,nullptr,FALSE);
        NativeLayerPosition(hwnd,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|(visible?SWP_SHOWWINDOW:0));
    }
    void Reveal()
    {
        if(gridSuppressed||taskbarSuppressed||sessionLocked||toolbarOccluded||(dock&&SuppressFullscreen()))return;
        KillTimer(hwnd,92);hidePending=false;
        KillTimer(hwnd,93);showPending=false;
        if(!edge)return;
        if(!dock&&ForegroundFullscreen()){HideForFullscreen();return;}
        bool dissolved=dockDissolve.Active();ResetBarDissolve();
        bool animate=NativeMotion(app.model)&&!dissolved;bool midway=hidingToolbar;hidingToolbar=false;KillTimer(hwnd,99);
        if(!dock&&toolbarRoot){
            if(animate){if(!midway)toolbarRoot.Offset(HiddenBarOffset());}
            else{
                toolbarRoot.StopAnimation(L"Offset");
                toolbarRoot.Offset({0,0,0});
            }
        }
        edge = false;
        PositionBar(SWP_NOACTIVATE|(visible?SWP_SHOWWINDOW:0));
        Layout();ScheduleClock();Draw();
        if(dock){dockEnterPending=false;if(animate)StartDockEntrance();return;}
        if(animate&&toolbarRoot)SlideBar(true,midway);
    }
    void Send(int index, std::wstring verb = L"activate", long long target = 0, std::wstring destination = L"", int wheelSteps = 0);
    std::wstring volumeWheelId;int volumeWheelDelta=0;
    void ResetVolumeWheel(){volumeWheelId.clear();volumeWheelDelta=0;}
    bool ToolbarVolumeWheel(int index,int delta){
        if(dock||index<0||index>=static_cast<int>(entries.size())||index>=static_cast<int>(rows.size())||Str(entries[index],L"nativeModule")!=L"magic.audio"){ResetVolumeWheel();return false;}
        if(!rows[index].enabled||rows[index].offscreen){ResetVolumeWheel();return true;}
        auto id=Str(entries[index],L"commandId");if(id.empty())id=rows[index].id;
        if(volumeWheelId!=id){ResetVolumeWheel();volumeWheelId=id;}
        volumeWheelDelta+=delta;int steps=volumeWheelDelta/WHEEL_DELTA;volumeWheelDelta%=WHEEL_DELTA;
        if(steps)Send(index,L"volume-wheel",0,L"",steps);return true;
    }
    std::wstring menuItemKey,menuJumpStamp;
    static std::wstring JumpStamp(JsonObject const &item){std::wstring value;for(auto key:{L"jumpPinned",L"jumpFrequent",L"jumpRecent",L"jumpTasks"})value+=item.GetNamedArray(key,JsonArray{}).Stringify();return value;}
    void Menu(int index,bool refresh=false,std::optional<POINT> client={});
    void OrderSlots(std::vector<std::wstring> &order,std::vector<DragTarget> &targets) const;
    JsonObject ToolbarSlot(LONG clientX) const;
    unsigned long long toolbarMenuEpoch=0;
    void RecycleMenu(int index);
    void SendBar(std::wstring const &verb,std::wstring const &destination=L"",int item=-1,JsonObject slot=nullptr);
    void ScheduleHide();
    bool PointerKeepsOpen(POINT point){
        if(!dock&&!ToolbarAutoHide())return PtInRect(&full,point);
        MONITORINFO screen{sizeof(screen)};if(!GetMonitorInfoW(MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST),&screen))return PtInRect(&full,point);
        RECT body=full;LONG outset=static_cast<LONG>(std::ceil(dockYieldOutset*dpi/96));
        if(Vertical()){body.top-=outset;body.bottom+=outset;}else{body.left-=outset;body.right+=outset;}
        return NativeDockPointerHold(body,screen.rcMonitor,point,Str(settings,L"position"));
    }
    void WatchEdgePointer(POINT point){
        bool watchGap=dock||(ToolbarAutoHide()&&toolbarMaximizedWindow);
        bool needed=watchGap&&visible&&!edge&&!menuOpen&&!barDrag&&PointerKeepsOpen(point)&&!PtInRect(&full,point);
        if(needed&&!edgePointerWatch)edgePointerWatch=SetTimer(hwnd,105,100,nullptr)!=0;
        else if(!needed){KillTimer(hwnd,105);edgePointerWatch=false;}
    }
    static LRESULT CALLBACK Proc(HWND hwnd, UINT msg, WPARAM w, LPARAM l);
    static LRESULT HandleMessage(HWND window,UINT message,WPARAM w,LPARAM l,std::optional<PointerContact> contact);
};
struct NativeShell
{
    App &app;
    std::unique_ptr<NativeWindowClose::Controller> captionClose;
    std::unique_ptr<NativeStageStrip> stage;
    std::map<std::wstring, std::unique_ptr<NativeBar>> bars;
    struct MotionSlot {NativeBar *bar;int index;NativeWindowMotion::DockPoint point;};
    std::optional<MotionSlot> FindMotionSlot(HWND window,RECT const &rect)const;
    bool windowMotionGeometryDirty=false;
    std::map<std::wstring, Icon> icons;std::map<std::wstring,float> luminances;
    std::set<std::wstring> pending;std::map<std::wstring,UINT> iconRasterEdges;
    std::unique_ptr<NativePopup> toast;
    double lastVolume = -1;
    bool lastVolumeMuted=false;
    bool hintsInitialized = false, lastPaused = false;
    std::wstring lastPlayer, lastInputNotice;
    NativeNotificationSeen notificationSeen;
    magic::feedback::LevelFeedbackCursor brightnessFeedback, volumeFeedback;
    std::map<std::wstring, std::wstring> lastWorkspaces;
    std::map<std::wstring, double> brightness;
    size_t iconBytes = 0;
    long long iconAge = 0;
    bool stopping = false,windowsTaskbarShown=false;
    std::wstring snipToken;
    bool DockBlocked()const{return windowsTaskbarShown||!snipToken.empty();}
    void SetWindowsTaskbarVisibility(bool shown){
        if(windowsTaskbarShown==shown)return;
        windowsTaskbarShown=shown;
        SyncDockBlock();
    }
    void SyncDockBlock(){
        const bool shown=DockBlocked();
        for(auto const &[_,bar]:bars)if(bar->dock){
            bar->taskbarSuppressed=shown;
            if(shown)bar->RetractDock(true);
        }
        // Restore against the latest snapshot, including fullscreen and auto-hide.
        if(!shown)ScheduleGeometry();
    }
    void SnipDock(std::wstring const &token,bool begin){
        if(token.size()!=32||token.find_first_not_of(L"0123456789abcdef")!=std::wstring::npos)return;
        if(!begin){
            if(snipToken==token){snipToken.clear();SyncDockBlock();}
            return;
        }
        if(!snipToken.empty()&&snipToken!=token)return;
        // A timed-out caller closes its own event. Never start a stale hold.
        winrt::handle ready{OpenEventW(EVENT_MODIFY_STATE,FALSE,(L"Local\\Magic.SnipDock."+token).c_str())};
        if(!ready)return;
        snipToken=token;
        SyncDockBlock();
        for(auto const &[_,bar]:bars)if(bar->dock&&bar->hwnd&&IsWindowVisible(bar->hwnd))return;
        SetEvent(ready.get());
    }
    static inline NativeShell *eventOwner=nullptr;
    std::vector<HWINEVENTHOOK> windowHooks;
    NativeTopEdgeWindows topEdgeWindows;
    void SyncTopEdgeWindows(){
        if(stopping)return;
        if(app.model.synthetic||!app.model.desktopRuntime||!app.relay){
            if(!topEdgeWindows.bars.empty())topEdgeWindows.Reset();
            return;
        }
        std::vector<NativeTopEdgeWindows::Bar> bounds;
        for(auto const &[_,bar]:bars)if(!bar->dock&&!bar->ToolbarAutoHide()&&bar->visible&&!bar->edge&&!bar->toolbarOccluded&&
            !bar->gridSuppressed&&Str(bar->settings,L"position")==L"Top"&&IsWindowVisible(bar->hwnd))
            bounds.push_back({bar->hwnd,bar->full});
        topEdgeWindows.SetBars(app.relay,std::move(bounds));
    }
    NativeClockPreferenceWatch clockWatch, regionalClockWatch;
    void ClockPreferenceChanged(){
        clockWatch.Arm();
        regionalClockWatch.Arm();
        InvalidateNativeClockSeconds();
        if(app.popup&&app.popup->kind==L"@magic/calendar-popup")app.popup->CalendarTick();
        for(auto const &[_,bar]:bars){
            if(!bar->visible||bar->edge||!std::any_of(bar->entries.begin(),bar->entries.end(),[&](auto const &entry){return Bool(entry,bar->dock?L"dockClock":L"clock");}))continue;
            bar->Layout();bar->ScheduleClock();bar->Draw();
        }
    }
    HWND movingWindow=nullptr;
    HWND startObservedForeground = nullptr;
    bool windowsStartFocused = false;
    HMONITOR windowsStartMonitor = nullptr;

    HMONITOR StartOverlayMonitor(HWND previous) const {
        HWND owner = GetAncestor(previous, GA_ROOTOWNER);
        HMONITOR display = previous ? MonitorFromWindow(previous, MONITOR_DEFAULTTONULL) : nullptr;
        bool needsBars = display && std::any_of(bars.begin(), bars.end(), [&](auto const &entry) {
            auto const &bar = *entry.second;
            if (MonitorFromRect(&bar.full, MONITOR_DEFAULTTONULL) != display) return false;
            if (bar.fullscreenWindow && (bar.fullscreenWindow == previous || bar.fullscreenWindow == owner)) return true;
            if (!bar.ToolbarAutoHide()) return false;
            // A framed maximized or snapped application can hide the Bar too.
            // Reuse both the last observed owner and its current top-edge bounds.
            return (bar.toolbarMaximizedWindow &&
                    (bar.toolbarMaximizedWindow == previous || bar.toolbarMaximizedWindow == owner)) ||
                bar.ToolbarWindowNeedsSpace(previous, display) ||
                (owner != previous && bar.ToolbarWindowNeedsSpace(owner, display));
        });
        return needsBars ? display : magic::shell::FullscreenMonitor(previous);
    }

    void ObserveStartForeground(HWND foreground) {
        if (app.model.synthetic || !foreground || foreground == startObservedForeground) return;
        bool isStart = magic::shell::IsWindowsStartWindow(foreground);
        if (!isStart) windowsStartMonitor = nullptr;
        else if (!windowsStartFocused) {
            // Capture the application before Start can resize or minimize it.
            windowsStartMonitor = StartOverlayMonitor(startObservedForeground);
        }
        startObservedForeground = foreground;
        windowsStartFocused = isStart;
    }

    bool geometryQueued=false,geometryDeferred=false;
    void ScheduleGeometry(){if(!stopping&&!geometryQueued&&app.relay){geometryQueued=true;PostMessageW(app.relay,WM_APP+22,0,0);}}
    static void CALLBACK WindowEvent(HWINEVENTHOOK,DWORD event,HWND window,LONG object,LONG child,DWORD,DWORD time){
        auto owner=eventOwner;if(!owner||owner->stopping)return;
        const bool mainWindow=window&&object==OBJID_WINDOW&&child==CHILDID_SELF;
        if (event == EVENT_SYSTEM_FOREGROUND) owner->ObserveStartForeground(window);
        auto affectsBar=[&]{
            if (owner->windowsStartFocused && window == owner->startObservedForeground) return true;
            HWND foreground=GetForegroundWindow();
            return magic::shell::ForegroundOwnerIncludes(foreground,window)||
                std::any_of(owner->bars.begin(),owner->bars.end(),[window](auto const &entry){
                    auto const &bar=*entry.second;
                    return bar.toolbarMaximizedWindow==window||bar.fullscreenWindow==window;
                });
        };
        if(owner->captionClose)owner->captionClose->ObserveSystemMinimize(event,window,object,child);
        if(owner->captionClose)owner->captionClose->Event(event,window,object,child,time);
        if(event==EVENT_OBJECT_STATECHANGE){
            if(mainWindow&&affectsBar())owner->ScheduleGeometry();
            return;
        }
        if(mainWindow)owner->topEdgeWindows.Observe(event,window);
        if(event==EVENT_OBJECT_LOCATIONCHANGE&&(!mainWindow||!affectsBar()))return;
        if(event==EVENT_OBJECT_HIDE||event==EVENT_OBJECT_DESTROY||event==EVENT_OBJECT_SHOW){
            if(!mainWindow)return;
            if(!affectsBar()){
                if(!owner->authoritative)return;
                auto windows=owner->authoritative.GetNamedArray(L"appWindows",JsonArray{});
                if(!std::any_of(windows.begin(),windows.end(),[window](auto const &value){
                    return reinterpret_cast<HWND>(static_cast<INT_PTR>(Num(value.GetObject(),L"hwnd")))==window;
                }))return;
            }
        }
        if(event==EVENT_SYSTEM_MOVESIZESTART)owner->movingWindow=window;
        if(event==EVENT_SYSTEM_MOVESIZEEND){owner->movingWindow=nullptr;for(auto const &[_,bar]:owner->bars)bar->reservationDirty=true;}
        if(event==EVENT_SYSTEM_FOREGROUND||event==EVENT_SYSTEM_MINIMIZEEND)for(auto const &[_,bar]:owner->bars)bar->InvalidateDockBackdrop();
        owner->ScheduleGeometry();
    }
    wchar_t const *updatePhase=L"projection";
    void SyncStage();
    bool iconDensityDirty=false;
    void RefreshGeometry(){
        if(NativeRenderScope::busy){geometryDeferred=true;app.QueueRenderWork();return;}
        geometryDeferred=false;geometryQueued=false;if(stopping||!authoritative)return;
        HWND foreground = GetForegroundWindow();
        ObserveStartForeground(foreground);
        // Start can receive focus before its window is shown. Use visibility
        // only to settle a dismissal that left no foreground window.
        if (!foreground && windowsStartFocused && !IsWindowVisible(startObservedForeground)) {
            startObservedForeground = nullptr;
            windowsStartFocused = false;
            windowsStartMonitor = nullptr;
        }
        if(std::exchange(windowMotionGeometryDirty,false)&&captionClose)captionClose->Reset();
        // Position existing bars without replaying toasts or creating windows.
        bool revealed=false;
        for(auto const &[_,bar]:bars)if(bar->data)for(auto const &value:authoritative.GetNamedArray(L"monitors",JsonArray{})){
            auto screen=value.GetObject();if(Str(screen,L"id")!=bar->monitor)continue;
            bool showing=bar->visible&&!bar->edge;
            bar->Update(bar->data,screen,false);
            revealed|=!showing&&bar->visible&&!bar->edge;
            break;
        }
        SyncTopEdgeWindows();
        if(stage)stage->Refresh();
        // Items added while the Dock was hidden have not requested any icons.
        // Geometry changes on an already exposed bar remain free of icon IO.
        if(std::exchange(iconDensityDirty,false)||revealed)RequestIcons();
    }
    struct PendingOrder {
        std::wstring token;
        bool dock;
        std::vector<std::wstring> items;
        std::optional<NativeDockGroups::PinChange> pin;
    };
    std::vector<PendingOrder> pendingOrders;
    JsonObject authoritative{nullptr};
    unsigned long long orderSequence=0;
    struct DockPinChange { uint64_t token; bool pinned; double savedRevision=-1; };
    std::optional<DockPinChange> pendingDockPin;
    uint64_t dockPinSequence=0;
    bool DockPinValue(bool saved)const{return pendingDockPin?pendingDockPin->pinned:saved;}
    void RedrawDockPin(){
        for(auto const &[_,bar]:bars)
            if(std::any_of(bar->entries.begin(),bar->entries.end(),NativeBar::IsDockPin))bar->Draw();
    }
    void DockPinResult(uint64_t token,double revision=-1){
        if(!pendingDockPin||pendingDockPin->token!=token)return;
        // A save receipt may arrive before the authoritative shell snapshot.
        if(revision>=0&&(!authoritative||Num(authoritative,L"configurationRevision",-1)<revision)){
            pendingDockPin->savedRevision=revision;
            return;
        }
        pendingDockPin.reset();
        RedrawDockPin();
    }
    std::vector<std::wstring> provisionalOrder;
    HWND provisionalOwner=nullptr;
    static JsonObject ToolbarOrderModel(JsonObject const &source,std::vector<std::wstring> const &order,
        std::optional<NativeDockGroups::PinChange> const &pin={}){
        std::map<std::wstring,std::vector<JsonObject>> blocks;
        for(auto group:{L"left",L"center",L"right"})for(auto const &v:source.GetNamedArray(group,JsonArray{})){
            auto item=v.GetObject();auto owner=Str(item,L"module"),id=Str(item,L"id");blocks[owner.empty()?id:owner].push_back(item);
            if(id.empty())blocks[Str(item,L"key")].push_back(item);
        }
        auto a=std::find(order.begin(),order.end(),L"@boundary:left"),b=std::find(order.begin(),order.end(),L"@boundary:right");
        if(a==order.end()||b==order.end())return source;if(a>b)std::swap(a,b);
        JsonObject projected;for(auto section:{L"left",L"center",L"right"})projected.Insert(section,JsonArray{});
        for(auto it=order.begin();it!=order.end();++it){if(it==a||it==b)continue;auto section=it<a?L"left":it<b?L"center":L"right";
            // A module changes slots as a unit. Its children already carry the published display order.
            for(auto const &row:blocks[*it]){
                if(pin&&*it==pin->id&&Str(row,L"type")==L"AppOrFile"){
                    auto item=JsonObject::Parse(row.Stringify());
                    item.Insert(L"pinned",JsonValue::CreateBooleanValue(pin->pinned));
                    projected.GetNamedArray(section).Append(item);
                }else projected.GetNamedArray(section).Append(row);
            }
        }for(auto group:{L"left",L"center",L"right"})for(auto const &v:source.GetNamedArray(group,JsonArray{}))if(Str(v.GetObject(),L"type")==L"Uac")projected.GetNamedArray(L"left").Append(v);return projected;
    }
    void PreviewToolbarOrder(NativeBar &owner,std::vector<std::wstring> const &order){
        NativeRenderScope projecting(app.relay);
        provisionalOrder=order;provisionalOwner=owner.hwnd;
        for(auto const &[_,bar]:bars)if(bar->dock==owner.dock&&bar.get()!=&owner&&bar->data){
            JsonObject projected;for(auto const &v:authoritative)projected.Insert(v.Key(),v.Value());ProjectToolbar(projected);ProjectDock(projected);bar->data=projected;bar->Layout();bar->Draw();
        }
    }
    void ReorderToolbarSequence(NativeBar &bar,std::vector<std::wstring> const &order,
        std::optional<NativeDockGroups::PinChange> const &pin={}){
        provisionalOrder.clear();provisionalOwner=nullptr;
        if(!authoritative||pendingOrders.size()>=32){if(authoritative)Update(authoritative);return;}
        auto token=std::to_wstring(GetTickCount64())+L"-"+std::to_wstring(++orderSequence);
        pendingOrders.push_back({token,bar.dock,order,pin});
        AllowSetForegroundWindow(static_cast<DWORD>(Num(bar.data,L"hostPid")));app.inputEpoch++;
        JsonObject command,request;JsonArray ids;for(auto const &id:order)ids.Append(Text(id));
        Put(command,L"id",std::wstring(bar.dock?L"bar:dock":L"bar:toolbar"));Put(command,L"verb",std::wstring(L"order"));Put(command,L"orderToken",token);command.Insert(L"order",ids);
        if(pin){
            Put(command,L"dockPinId",pin->id);
            command.Insert(L"dockPinTarget",JsonValue::CreateBooleanValue(pin->pinned));
        }
        Put(request,L"op",std::wstring(L"shell-command"));Put(request,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(bar.hwnd)));request.Insert(L"command",command);
        // Applying a snapshot may remove a monitor and destroy its bar.
        Update(authoritative);
        JsonObject trace;Put(trace,L"token",token);Put(trace,L"stage",std::wstring(L"projected"));app.Telemetry(L"bar-reorder",trace);
        app.Request(request,[this,token](JsonObject const &response){if(!Bool(response,L"ok")){std::erase_if(pendingOrders,[&](auto const &p){return p.token==token;});if(authoritative)Update(authoritative);JsonObject d;Put(d,L"error",Str(response,L"error"));app.Telemetry(L"toolbar-order-rejected",d);}});
        Put(trace,L"stage",std::wstring(L"queued"));app.Telemetry(L"bar-reorder",trace);
    }
    void ProjectToolbar(JsonObject const &data){
        auto receipts=data.GetNamedArray(L"orderReceipts",JsonArray{});
        for(auto const &v:receipts){auto receipt=v.GetObject();auto token=Str(receipt,L"token");
            bool found=std::any_of(pendingOrders.begin(),pendingOrders.end(),[&](auto const &order){return order.token==token;});
            if(found&&!Bool(receipt,L"ok")){JsonObject detail;Put(detail,L"error",Str(receipt,L"error"));app.Telemetry(L"toolbar-order-save-failed",detail);}
            // A successful save can precede publication of its new configuration.
            // Keep the optimistic order until that exact revision is visible.
            if(!Bool(receipt,L"ok")||Num(data,L"configurationRevision")>=Num(receipt,L"revision"))std::erase_if(pendingOrders,[&](auto const &order){return order.token==token;});
        }
        auto toolbar=ShellObject(data,L"toolbar");
        for(auto const &order:pendingOrders)if(!order.dock)toolbar=ToolbarOrderModel(toolbar,order.items);
        if(!provisionalOrder.empty()){auto owner=std::find_if(bars.begin(),bars.end(),[&](auto const &v){return v.second->hwnd==provisionalOwner;});if(owner!=bars.end()&&!owner->second->dock)toolbar=ToolbarOrderModel(toolbar,provisionalOrder);}
        data.Insert(L"toolbar",toolbar);
    }
    void ProjectDock(JsonObject const &data){
        auto dock=ShellObject(data,L"dock");
        for(auto const &order:pendingOrders)if(order.dock)dock=ToolbarOrderModel(dock,order.items,order.pin);
        if(!provisionalOrder.empty()){
            auto owner=std::find_if(bars.begin(),bars.end(),[&](auto const &v){return v.second->hwnd==provisionalOwner;});
            if(owner!=bars.end()&&owner->second->dock)
                dock=ToolbarOrderModel(dock,provisionalOrder,owner->second->dragDockPin);
        }
        data.Insert(L"dock",dock);
    }
    std::map<std::wstring,std::wstring> iconSources,resolvedExecutables;
    std::set<std::wstring> refreshIcons;
    static std::wstring IconSource(JsonObject const &item){
        auto windows=item.GetNamedArray(L"windows",JsonArray{});
        return Str(item,L"icon")+L":"+Str(item,L"imageVersion")+L":"+Str(item,L"umid")+L":"+
            Str(item,L"path")+L":"+Str(item,L"iconExecutable")+L":"+Str(item,L"iconIdentity")+L":"+
            (windows.Size()?std::to_wstring(static_cast<long long>(Num(windows.GetAt(0).GetObject(),L"hwnd"))):L"");
    }
    std::unique_ptr<NativePreview> preview;
    NativeShell(App &app,bool observeWindows=true);
    ~NativeShell();
    void ShowPreview(NativeBar &bar,int index,bool byClick=false);void RefreshPreview();
    bool ClickPreviewOpen(NativeBar const *owner=nullptr)const;
    void HidePreview(NativeBar *owner = nullptr);
    bool PreviewHasCursor();
    bool HoverPreviewOpen(NativeBar const *owner)const;
    bool PreviewFor(NativeBar const &bar,int index);bool PreviewHasPoint(POINT);
    // Bars own their mutable fields. Immutable descendants (window catalogs,
    // settings, and row content) share the authoritative snapshot. Detach
    // the affected container before appending monitor-specific entries.
    static JsonObject CopyFields(JsonObject const &source){
        JsonObject result;
        for(auto const &field:source)result.Insert(field.Key(),field.Value());
        return result;
    }
    static JsonArray DetachArray(JsonObject const &owner,wchar_t const *key){
        JsonArray result;
        for(auto const &entry:owner.GetNamedArray(key))result.Append(entry);
        owner.Insert(key,result);
        return result;
    }
    JsonObject ProjectBars(){
        auto data=CopyFields(authoritative);
        ProjectToolbar(data);ProjectDock(data);
        if(app.model.recoveryCount>0){
            auto dock=CopyFields(data.GetNamedObject(L"dock"));
            data.Insert(L"dock",dock);
            auto right=DetachArray(dock,L"right");
            JsonObject sep,item;
            Put(sep,L"type",std::wstring(L"Separator"));Put(sep,L"key",std::wstring(L"@magic/recovery-separator"));right.Append(sep);
            Put(item,L"type",std::wstring(L"Recovery"));Put(item,L"key",std::wstring(L"@magic/display-recovery"));Put(item,L"id",std::wstring(L"@magic/display-recovery"));Put(item,L"label",std::wstring(L"副屏内容 · ")+std::to_wstring(app.model.recoveryCount));Put(item,L"icon",std::wstring(L"RiComputerLine"));item.Insert(L"enabled",JsonValue::CreateBooleanValue(true));Put(item,L"recoveryCount",app.model.recoveryCount);right.Append(item);
        }
        return data;
    }
    void Update(JsonObject const &incoming)
    {
        updatePhase=L"projection";
        authoritative=JsonObject::Parse(incoming.Stringify());
        ObserveStartForeground(GetForegroundWindow());
        const bool pinPublished=pendingDockPin&&pendingDockPin->savedRevision>=0&&
            Num(authoritative,L"configurationRevision",-1)>=pendingDockPin->savedRevision;
        if(pinPublished)pendingDockPin.reset();
        auto data=ProjectBars();
        if(Bool(data,L"windowMoving")&&!ClickPreviewOpen())HidePreview();
        if (data.GetNamedArray(L"monitors").Size() == 0)
        {
            HidePreview();
            SyncStage();
            bars.clear();
            if(captionClose)captionClose->Reset();
            SyncTopEdgeWindows();
            if (toast)
                toast->Hide(false);
            return;
        }
        std::map<std::wstring,std::wstring> sources;
        auto dockData=ShellObject(data,L"dock");
        auto toolbarData=ShellObject(data,L"toolbar");
        for(auto group:{L"left",L"center",L"right"})for(auto const &value:dockData.GetNamedArray(group,JsonArray{})){
            auto item=value.GetObject();auto key=Str(item,L"key"),path=IconSource(item);sources[key]=path;
            auto badge=ShellObject(item,L"badge");if(Str(badge,L"kind")==L"image"){auto badgeKey=key+L":badge",stamp=Str(badge,L"value")+L":"+std::wstring(badge.Stringify());sources[badgeKey]=stamp;if(!iconSources.contains(badgeKey)||iconSources[badgeKey]!=stamp){refreshIcons.insert(badgeKey);pending.erase(badgeKey);}}

            if(!iconSources.contains(key)||iconSources[key]!=path){refreshIcons.insert(key);pending.erase(key);}
        }
        for(auto group:{L"left",L"center",L"right"})for(auto const &value:toolbarData.GetNamedArray(group,JsonArray{})){
            auto item=value.GetObject();if(Str(item,L"icon").empty())continue;auto key=Str(item,L"id"),source=Str(item,L"icon")+L":"+Str(item,L"imageVersion");sources[key]=source;
            if(!iconSources.contains(key)||iconSources[key]!=source){auto found=icons.find(key);if(found!=icons.end()){iconBytes-=found->second.bytes;icons.erase(found);}pending.erase(key);}
        }
        auto notice=ShellObject(data,L"notification");auto noticeIcon=Str(notice,L"iconKey");
        if(!noticeIcon.empty()&&!sources.contains(noticeIcon))sources[noticeIcon]=L"notification:"+Str(notice,L"appId");
        if(toast&&toast->visible&&!toast->dismissing){auto key=Str(toast->Data(),L"notificationIconKey");if(!key.empty()&&!sources.contains(key)&&iconSources.contains(key))sources[key]=iconSources.at(key);}
        std::erase_if(refreshIcons,[&](auto const &key){return !sources.contains(key);});
        std::erase_if(pending,[&](auto const &key){return !sources.contains(key);});
        std::erase_if(resolvedExecutables,[&](auto const &pair){return !sources.contains(pair.first)||!iconSources.contains(pair.first)||sources.at(pair.first)!=iconSources.at(pair.first);});
        std::erase_if(iconRasterEdges,[&](auto const &pair){return !icons.contains(pair.first);});
        iconSources=std::move(sources);
        // The same notification can resolve to an already-known Dock asset
        // after its first frame. Follow only that exact sender/notification.
        if(toast&&toast->visible&&!toast->dismissing&&!noticeIcon.empty()&&Str(toast->Data(),L"notificationId")==Str(notice,L"key")&&Str(toast->Data(),L"notificationAppId")==Str(notice,L"appId")){
            Put(toast->Data(),L"notificationIconKey",noticeIcon);auto found=icons.find(noticeIcon);if(found!=icons.end()&&toast->notificationIcon.bitmap.get()!=found->second.bitmap.get()){toast->notificationIcon=found->second;toast->ResizeFlyout(false);}
        }
        double volume = Num(data, L"volume", -1);
        auto flyouts = ShellObject(data, L"flyouts");
        bool muted=Bool(data,L"volumeMuted");
        bool volumeChanged=lastVolume>=0&&volume>=0&&(std::abs(volume-lastVolume)>.001||muted!=lastVolumeMuted);
        auto volumeNotice=ShellObject(data,L"volumeFeedback");
        auto volumeKey=Str(volumeNotice,L"key");
        bool volumeAllowed=volume>=0&&NativeHintEnabled(data,L"volume",L"");
        if(volumeFeedback.Consume(volumeKey,Num(volumeNotice,L"timestampMs"),GetTickCount64(),volumeAllowed))
            Toast(data,L"音量",volume);
        else if(volumeChanged&&volumeKey.empty()&&toast&&toast->visible&&Str(toast->Data(),L"levelKind")==L"volume")
            toast->Hide(false);
        lastVolume=volume;
        lastVolumeMuted=muted;
        updatePhase=L"bar-update";
        std::set<std::wstring> live;
        for (auto const &value : data.GetNamedArray(L"monitors"))
        {
            auto screen = value.GetObject();
            auto id = Str(screen, L"id");
            for (bool dock : {false, true})
            {
                auto key = id + (dock ? L":dock" : L":toolbar");
                if (!Bool(screen, dock ? L"dock" : L"toolbar"))
                    continue;
                live.insert(key);
                auto &bar = bars[key];
                if (!bar){
                    bar = std::make_unique<NativeBar>(app, *this, id, dock);
                    for(auto const &window:app.windows)
                        if(window->boardId==id&&window->gridLayer&&(dock||window->gridSizingTab))
                            bar->SetGridSuppressed(true);
                }
                bar->Update(data, screen);
            }
        }
        for (auto it = bars.begin(); it != bars.end();)
            if (!live.contains(it->first))
            {
                HidePreview(it->second.get());
                if(provisionalOwner==it->second->hwnd){provisionalOrder.clear();provisionalOwner=nullptr;}
                it = bars.erase(it);
            }
            else
                ++it;
        if(pinPublished)RedrawDockPin();
        SyncTopEdgeWindows();
        SyncStage();
        updatePhase=L"window-observation";
        if(captionClose&&app.model.desktopRuntime&&!app.model.synthetic)
            captionClose->ObservePublishedWindows(data.GetNamedArray(L"appWindows",JsonArray{}),static_cast<DWORD>(Num(data,L"hostPid")));
        updatePhase=L"preview-and-notifications";
        RefreshPreview();RequestIcons();
        if(toast&&toast->visible){
            auto shown=toast->Data();
            if(!NativeHintEnabled(data,Str(shown,L"levelKind"),Str(shown,L"sourceWidget"),Bool(shown,L"browserNotification")))
                toast->Hide(false);
        }
        auto playerValue = data.TryLookup(L"player"), notificationValue = data.TryLookup(L"notification");
        auto player =
            playerValue && playerValue.ValueType() == JsonValueType::Object ? playerValue.GetObject() : JsonObject{};
        auto notification = notificationValue && notificationValue.ValueType() == JsonValueType::Object
                                ? notificationValue.GetObject()
                                : JsonObject{};
        auto inputNotice = ShellObject(data,L"inputNotice");
        std::vector<std::wstring> notificationKeys;for(auto const &id:data.GetNamedArray(L"notificationKeys",JsonArray{}))if(id.ValueType()==JsonValueType::String&&notificationKeys.size()<256)notificationKeys.push_back(std::wstring(id.GetString()));
        bool newNotification=notificationSeen.Consume(Str(notification,L"key"),notificationKeys,Bool(data,L"notificationAccess",true));
        if (hintsInitialized && Bool(flyouts, L"enabled", true))
        {
            if (Bool(flyouts, L"showMediaPlayerChange", true) && !Str(player, L"key").empty() &&
                lastPlayer != Str(player, L"key"))
                Info(data, Str(player, L"title"), Str(player, L"detail"), L"@magic/media-popup");
            if (newNotification)
                Toast(data,Str(notification,L"title"),-1,Str(notification,L"detail"),L"@magic/notifications",L"",
                    Str(notification,L"key"),Str(notification,L"appId"),Bool(notification,L"browser"));
            if (lastPaused != Bool(data, L"shortcutsPaused"))
                Info(data, L"快捷键", Bool(data, L"shortcutsPaused") ? L"已暂停" : L"已恢复", L"");
            if (!Str(inputNotice,L"key").empty() && lastInputNotice != Str(inputNotice,L"key"))
                Info(data, Str(inputNotice,L"title"), Str(inputNotice,L"detail"), L"@magic/keyboard-selector");
        }
        lastPlayer = Str(player, L"key");
        lastInputNotice = Str(inputNotice,L"key");
        lastPaused = Bool(data, L"shortcutsPaused");
        auto brightnessNotice=ShellObject(ShellObject(data,L"brightness"),L"feedback");
        bool brightnessAllowed=hintsInitialized&&NativeHintEnabled(data,L"brightness",L"");
        if(brightnessFeedback.Consume(Str(brightnessNotice,L"key"),Num(brightnessNotice,L"timestampMs"),GetTickCount64(),brightnessAllowed)){
            double level=Num(brightnessNotice,L"value",-1);auto id=Str(brightnessNotice,L"displayId");
            if(!id.empty()&&std::isfinite(level)&&level>=0&&level<=1)Toast(data,L"亮度",level,L"",L"",id);
        }
        std::map<std::wstring, std::wstring> workspaces;
        if (data.HasKey(L"workspaces"))
            for (auto const &entry : data.GetNamedObject(L"workspaces"))
            {
                auto workspace = entry.Value().GetObject();
                std::wstring key{entry.Key()};
                auto active = Str(workspace, L"key");
                workspaces[key] = active;
                if (hintsInitialized && lastWorkspaces.contains(key) && lastWorkspaces[key] != active &&
                    Bool(flyouts, L"enabled", true) && Bool(flyouts, L"showWorkspaceChange", true))
                    Info(data, L"工作区", Str(workspace, L"title"), L"");
            }
        lastWorkspaces = std::move(workspaces);
        hintsInitialized = true;
    }
    void Info(JsonObject const &snapshot, std::wstring const &title, std::wstring const &detail,
              std::wstring const &widget,JsonObject const &peripheral=nullptr)
    {
        Toast(snapshot,title,-1,detail.empty()?title:detail,widget,L"",L"",L"",false,nullptr,peripheral);
    }
    void Toast(JsonObject const &snapshot,std::wstring const &label,double value,std::wstring text=L"",std::wstring widget=L"",std::wstring displayId=L"",std::wstring notificationId=L"",std::wstring appId=L"",bool browser=false,JsonObject const &savedSnip=nullptr,JsonObject const &peripheral=nullptr)
    {
        std::wstring levelKind=value<0?L"info":label==L"亮度"?L"brightness":L"volume";
        if(!NativeHintEnabled(snapshot,levelKind,widget,browser))return;
        if(bars.empty())return;NativeBar *bar=nullptr;auto focused=Str(ShellObject(snapshot,L"focused"),L"monitor");
        for(auto const &[id,candidate]:bars)if(!candidate->dock&&(!bar||candidate->monitor==focused))bar=candidate.get();
        if(!bar)bar=bars.begin()->second.get();if(!bar->hwnd)return;if(!toast)toast=std::make_unique<NativePopup>(app);
        bool muted=levelKind==L"volume"&&Bool(snapshot,L"volumeMuted");
        auto notice=ShellObject(snapshot,L"notification");std::wstring notificationIconKey,notificationTime;
        if(!notificationId.empty()&&Str(notice,L"key")==notificationId&&Str(notice,L"appId")==appId){notificationIconKey=Str(notice,L"iconKey");notificationTime=Str(notice,L"time");}
        auto placement=ShellObject(app.model.preferences,L"notificationPlacement");
        std::wstring placementStamp=placement.Stringify().c_str();auto interaction=NativeHintPlacement::Interaction();
        bool samePosition=NativeHintPlacement::Reuse(toast->flyoutDragging,Bool(placement,L"autoSwitch",true),Str(toast->Data(),L"hintPlacementStamp")==placementStamp,MonitorFromWindow(toast->hwnd,MONITOR_DEFAULTTONULL),interaction);
        if(toast->visible&&!toast->dismissing&&samePosition&&value>=0&&Str(toast->Data(),L"levelKind")==levelKind&&Str(toast->Data(),L"displayId")==displayId){
            KillTimer(toast->hwnd,84);if(!toast->flyoutDragging)SetTimer(toast->hwnd,84,4200,nullptr);
            double shown=Num(toast->Data(),L"value");
            bool editing=toast->flyoutDragging||toast->flyoutInFlight||toast->flyoutPending;
            bool oldEcho=GetTickCount64()<toast->flyoutEchoUntil&&std::abs(value-shown)>.0051;
            if(!editing&&!oldEcho){shown=value;toast->flyoutEchoUntil=0;}
            if(shown!=Num(toast->Data(),L"value")||muted!=Bool(toast->Data(),L"muted")){
                toast->SetFlyoutPresentation(shown,muted);
                toast->Draw();
            }
            return;
        }
        JsonObject packet,payload,position,data,account;Put(packet,L"kind",std::wstring(L"@magic/flyouts"));Put(packet,L"token",std::wstring(L"passive"));
        std::vector<NativeHintPlacement::Monitor> screens;EnumDisplayMonitors(nullptr,nullptr,NativeHintPlacement::Enumerate,reinterpret_cast<LPARAM>(&screens));if(screens.empty())return;
        auto selected=NativeHintPlacement::Select(screens,placement,interaction);
        for(auto const &[key,candidate]:bars)if(candidate->hwnd&&MonitorFromWindow(candidate->hwnd,MONITOR_DEFAULTTONEAREST)==screens[selected].handle){screens[selected].dpi=GetDpiForWindow(candidate->hwnd);break;}
        payload=NativeHintPlacement::Position(placement,screens[selected]);packet.Insert(L"payload",payload);
        Put(data,L"title",NativeLevelTitle(label,value,muted));
        if(levelKind==L"volume")data.Insert(L"muted",JsonValue::CreateBooleanValue(muted));
        if(text.size()>32768)text.resize(32768);Put(data,L"text",text);Put(data,L"value",value);Put(data,L"levelKind",std::wstring(levelKind));Put(data,L"levelLabel",label);Put(data,L"displayId",displayId);
        Put(data,L"hintPlacementStamp",placementStamp);
        if(peripheral)for(auto key:{L"peripheral",L"reading",L"unit"})Put(data,key,Str(peripheral,key));
        data.Insert(L"openSource",JsonValue::CreateBooleanValue(!notificationId.empty()));
        Put(data,L"notificationId",notificationId);
        Put(data,L"notificationAppId",appId);
        if(savedSnip){
            data.Insert(L"capture",savedSnip.GetNamedObject(L"capture"));
            notificationTime=Str(savedSnip,L"time");
        }
        Put(data,L"notificationIconKey",notificationIconKey);Put(data,L"notificationTime",notificationTime);
        data.Insert(L"browserNotification",JsonValue::CreateBooleanValue(browser));
        Put(data,L"sourceWidget",widget);data.Insert(L"canOpen",JsonValue::CreateBooleanValue(!widget.empty()));data.Insert(L"dark",JsonValue::CreateBooleanValue(Bool(snapshot,L"dark",Preview70Theme::systemDark)));
        Put(data,L"duration",label==L"已复制图片"?1400:std::clamp(Num(ShellObject(snapshot,L"flyouts"),L"timeToShow",4)*1000,1000.,10000.));data.Insert(L"rows",JsonArray{});
        Put(data,L"levelKind",std::wstring(levelKind));packet.Insert(L"data",data);packet.Insert(L"account",account);toast->passiveClick={};Icon sourceIcon;if(auto found=icons.find(notificationIconKey);found!=icons.end())sourceIcon=found->second;toast->Show(packet,sourceIcon);RequestIcons();
        auto owner=toast->life;
        if(value>=0)toast->flyoutAdjust=[this,owner,mode=levelKind,displayId](double n,bool feedback,NativePopup::FlyoutAcknowledgement done){
            auto self=owner?owner->owner:nullptr;if(!self||!self->visible){done(false,-1,{});return;}
            JsonObject r;Put(r,L"op",std::wstring(L"flyout-adjust"));Put(r,L"mode",mode);Put(r,L"displayId",displayId);Put(r,L"value",n);r.Insert(L"feedback",JsonValue::CreateBooleanValue(feedback));Put(r,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(self->hwnd)));
            app.Request(r,[done](JsonObject const &reply){
                auto result=reply.GetNamedObject(L"result",JsonObject{});
                double actual=Num(result,L"value",-1);
                std::optional<bool> muted;
                if(auto value=result.TryLookup(L"muted");value&&value.ValueType()==JsonValueType::Boolean)muted=value.GetBoolean();
                done(Bool(reply,L"ok")&&Bool(result,L"accepted")&&std::isfinite(actual)&&actual>=0&&actual<=1,actual,muted);
            });
        };
        auto act=[this,widget,notificationId,appId](bool copy){
            if(bars.empty())return;
            JsonObject command,r;Put(command,L"id",std::wstring(L""));
            if(!notificationId.empty()){
                Put(command,L"verb",std::wstring(copy?L"notification-capture-copy":L"notification-open"));
                Put(command,L"notificationId",notificationId);Put(command,L"appId",appId);
            }else Put(command,L"widget",widget);
            auto bar=bars.begin()->second.get();
            Put(r,L"op",std::wstring(L"shell-command"));Put(r,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(bar->hwnd)));r.Insert(L"command",command);
            AllowSetForegroundWindow(static_cast<DWORD>(Num(bar->data,L"hostPid")));app.Request(r);
        };
        if(!widget.empty())toast->passiveClick=[act]{act(false);};
        if(!notificationId.empty())toast->passiveCaptureCopy=[act]{act(true);};
    }
    void ClearIcons()
    {
        app.honor.Clear();icons.clear();luminances.clear();iconRasterEdges.clear();
        pending.clear();
        iconBytes = 0;
    }
    std::map<std::wstring,UINT> IconDensities()const {
        std::map<std::wstring,UINT> edges;
        for(auto const &[_,bar]:bars)if(!bar->edge)for(size_t index=0;index<bar->entries.size();++index){
            if(index<bar->rows.size()&&bar->rows[index].offscreen)continue;
            auto entry=bar->entries[index];if(bar->dock&&Str(entry,L"type")==L"Media")continue;
            auto key=bar->dock?Str(entry,L"key"):Str(entry,L"id");
            bool official=bar->dock?!HonorDockFile(entry,HonorScheme(app.model.preferences)).empty():!HonorAppFile(entry,HonorScheme(app.model.preferences)).empty();
            float peak=bar->dock&&NativeMotion(app.model)&&index<bar->rows.size()?bar->DockPose(index,true).scale:1.f;
            if(!key.empty()&&!official&&(Str(entry,L"type")==L"AppOrFile"||!Str(entry,L"icon").empty()))edges[key]=std::max(edges[key],NativeShellIconDensity::Requested(bar->iconSize*bar->dpi/96*peak));
            if(!key.empty()&&Str(ShellObject(entry,L"badge"),L"kind")==L"image")edges[key+L":badge"]=NativeIconEdge;
        }
        if(toast&&toast->visible&&!toast->dismissing){auto key=Str(toast->Data(),L"notificationIconKey");if(!key.empty()&&iconSources.contains(key))edges[key]=std::max(edges[key],NativeShellIconDensity::Requested(40*toast->dpi/96));}
        NativeShellIconDensity::Limit(edges);return edges;
    }
    void RequestIcons()
    {
        if (stopping)
            return;
        auto desiredEdges=IconDensities();JsonArray keys;
        for(auto const &[key,edge]:desiredEdges){
            auto prior=iconRasterEdges.contains(key)?iconRasterEdges.at(key):NativeIconEdge;
            if((!icons.contains(key)||refreshIcons.contains(key)||prior!=edge)&&!pending.contains(key)){keys.Append(Text(key));pending.insert(key);if(keys.Size()==16)break;}
        }
        if (!keys.Size())
            return;
        JsonObject request;
        Put(request, L"op", std::wstring(L"shell-icons"));
        request.Insert(L"keys", keys);
        auto requestedSources=iconSources;auto requestedEdges=desiredEdges;
        app.Request(request, [this,requestedSources,requestedEdges](JsonObject const &response) {
            if (stopping)
                return;
            if (!Bool(response, L"ok"))
            {
                pending.clear();
                return;
            }
            auto result = response.GetNamedObject(L"result");
            bool updated = false;
            for (auto const &value : result.GetNamedArray(L"icons"))
            {
                auto row = value.GetObject();
                auto key = Str(row, L"key"), png = Str(row, L"png");
                if(!iconSources.contains(key)||!requestedSources.contains(key)||iconSources[key]!=requestedSources.at(key)){pending.erase(key);continue;}
                auto resolved=Str(row,L"iconExecutable");if(!resolved.empty()&&resolved.size()<=32768&&resolvedExecutables[key]!=resolved){resolvedExecutables[key]=resolved;updated=true;}
                if (png.empty())
                    continue;
                DWORD size = 0;
                if (!CryptStringToBinaryW(png.c_str(), static_cast<DWORD>(png.size()), CRYPT_STRING_BASE64, nullptr,
                                          &size, nullptr, nullptr) ||
                    size > 65536)
                    continue;
                std::vector<BYTE> bytes(size);
                if (!CryptStringToBinaryW(png.c_str(), static_cast<DWORD>(png.size()), CRYPT_STRING_BASE64,
                                          bytes.data(), &size, nullptr, nullptr))
                    continue;
                com_ptr<IStream> stream;
                stream.attach(SHCreateMemStream(bytes.data(), size));
                com_ptr<IWICBitmapDecoder> decoder;
                check_hresult(app.graphics.wic->CreateDecoderFromStream(stream.get(), nullptr,
                                                                        WICDecodeMetadataCacheOnLoad, decoder.put()));
                com_ptr<IWICBitmapFrameDecode> frame;
                check_hresult(decoder->GetFrame(0, frame.put()));
                UINT w, h;
                check_hresult(frame->GetSize(&w, &h));
                if (w > 256 || h > 256 || !w || !h)
                    continue;
                auto requestedEdge=requestedEdges.contains(key)?requestedEdges.at(key):NativeIconEdge;auto raster=NativeIconRaster(app.graphics.wic.get(),frame.get(),w,h,requestedEdge);
                size_t allocation = static_cast<size_t>(w) * h * 4;
                com_ptr<IWICFormatConverter> converter;
                check_hresult(app.graphics.wic->CreateFormatConverter(converter.put()));
                check_hresult(converter->Initialize(raster.get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone,
                                                    nullptr, 0, WICBitmapPaletteTypeCustom));
                com_ptr<ID2D1DeviceContext> context;
                check_hresult(app.graphics.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, context.put()));
                Icon icon;
                check_hresult(context->CreateBitmapFromWicBitmap(converter.get(), nullptr, icon.bitmap.put()));
                std::vector<BYTE> pixels(static_cast<size_t>(w)*h*4);
                if(SUCCEEDED(converter->CopyPixels(nullptr,w*4,static_cast<UINT>(pixels.size()),pixels.data()))){
                    double sum=0;
                    for(size_t k=0;k<pixels.size();k+=4){
                        double alpha=pixels[k+3];
                        if(alpha>0)sum+=(.299*pixels[k+2]+.587*pixels[k+1]+.114*pixels[k])*255/alpha;
                    }
                    luminances[key]=static_cast<float>(sum/(w*h));
                    icon.neutralTrayGlyph=key.starts_with(L"tray:")&&NeutralTrayGlyph(pixels);
                }
                icon.bytes = allocation;
                icon.age = ++iconAge;
                if(auto old=icons.find(key);old!=icons.end()){iconBytes-=old->second.bytes;icons.erase(old);}
                while(!icons.empty()&&(icons.size()>=NativeIconEntries||iconBytes+allocation>IconLimit)){
                    auto old=std::min_element(icons.begin(),icons.end(),[](auto const &a,auto const &b){return a.second.age<b.second.age;});
                    iconBytes-=old->second.bytes;luminances.erase(old->first);iconRasterEdges.erase(old->first);icons.erase(old);
                }
                refreshIcons.erase(key);iconBytes += allocation;
                icons[key] = std::move(icon);iconRasterEdges[key]=requestedEdge;
                pending.erase(key);
                updated = true;
            }
            if (updated)
                for (auto const &[id, bar] : bars)
                    if (!bar->edge){bar->Layout();bar->Draw();}
            if(updated&&toast&&toast->visible&&!toast->dismissing){auto key=Str(toast->Data(),L"notificationIconKey");auto found=icons.find(key);if(found!=icons.end()&&toast->notificationIcon.bitmap.get()!=found->second.bitmap.get()){toast->notificationIcon=found->second;toast->ResizeFlyout(false);}}
            RequestIcons();
        });
    }
};
inline bool NativePopup::TrayContainsPointer(POINT point)const{
    if(TrayMenuAnchor().host==hwnd&&TrayMenuAnchor().Contains(point))return true;
    auto content=ContentScreenRect();if(PtInRect(&content,point))return true;
    if(!app.shell)return false;
    HWND hit=WindowFromPoint(point);
    for(auto const &[_,bar]:app.shell->bars)if(bar->hwnd==hit){
        // The opener owns its toggle on button-up. Dismissing it on the
        // low-level button-down would cancel the receipt and reopen it.
        POINT client=point;if(!ScreenToClient(hit,&client))return false;
        return bar->TrayTriggerHit(client.x*96/bar->dpi,client.y*96/bar->dpi);
    }
    return false;
}
inline int NativeBar::OwnedDesktopCornerRows(RECT monitorBounds,int radius)const{
    if(dock||!hwnd||!visible||edge||hidingToolbar||toolbarOccluded||!desktopCornerLayer.surface||desktopCornerLayer.radius!=radius||!EqualRect(&desktopCornerMonitor,&monitorBounds)||!IsWindowVisible(hwnd))return 0;
    RECT actual{};if(!GetWindowRect(hwnd,&actual))return 0;
    return std::min(desktopCornerLayer.rows,NativeDesktopCornerGeometry::TopRows(actual,monitorBounds,radius));
}
inline void NativeBar::SyncDesktopCorners(){
    int radius=0;RECT bounds{};MONITORINFO info{sizeof(info)};
    if(app.model.desktopRuntime&&!dock&&Bool(app.model.preferences,L"desktopCorners")&&GetMonitorInfoW(MonitorFromRect(&full,MONITOR_DEFAULTTONULL),&info)){
        bounds=info.rcMonitor;float scale=systemDpi/96;
        for(auto const &board:app.model.boards){RECT r{board.x,board.y,board.x+board.width,board.y+board.height};MONITORINFO m{sizeof(m)};
            if(GetMonitorInfoW(MonitorFromRect(&r,MONITOR_DEFAULTTONULL),&m)&&EqualRect(&m.rcMonitor,&bounds)){if(board.projectionScale>0)scale=board.projectionScale;break;}}
        radius=static_cast<int>(std::round(NativeDesktopCornerGeometry::Radius(Num(app.model.preferences,L"desktopCornerRadius"),NativeMetrics::FloatingRadius,scale,bounds.right-bounds.left,bounds.bottom-bounds.top)));
        if(!NativeDesktopCornerGeometry::TopRows(full,bounds,radius))radius=0;
    }
    bool moved=!EqualRect(&bounds,&desktopCornerMonitor);desktopCornerMonitor=bounds;
    bool changed=desktopCornerLayer.Sync(app.graphics,barHost,full.right-full.left,full.bottom-full.top,radius);
    desktopCornerLayer.Raise(barHost);
    if(changed||moved)NativeDesktopCornersChanged(app);
}
inline void NativeBar::Create()
{
    if (hwnd)
        return;
    WNDCLASSEXW type{sizeof(type)};
    type.hInstance = GetModuleHandleW(nullptr);
    type.lpfnWndProc = Proc;
    type.lpszClassName = NativeWindowMotion::ShellBarClass;
    type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    type.style = CS_DBLCLKS;
    RegisterClassExW(&type);
    caption = dock ? L"Magic 视界 · 原生 Dock" : L"Magic 视界 · 原生顶栏";
    kind = dock ? L"dock" : L"toolbar";
    hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_NOACTIVATE | WS_EX_NOREDIRECTIONBITMAP, type.lpszClassName, caption.c_str(),
                           WS_POPUP, full.left, full.top, full.right - full.left, full.bottom - full.top, nullptr,
                           nullptr, type.hInstance, this);
    if (!hwnd)
        throw_last_error();
    check_hresult(
        app.graphics.compositor.as<abiComposition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd, TRUE, reinterpret_cast<abiComposition::Desktop::IDesktopWindowTarget **>(put_abi(target))));
    // Attach each visual once: the container owns the background before becoming the target root.
    visual = app.graphics.compositor.CreateSpriteVisual();
    life = std::make_shared<PopupLife>();
    life->owner = this;
    visible = true;
    auto &compositor=app.graphics.compositor;
    toolbarRoot=compositor.CreateContainerVisual();
    toolbarLayer=compositor.CreateContainerVisual();
    if(dock){
        dockBodyLayer=compositor.CreateContainerVisual();
        toolbarRoot.Children().InsertAtBottom(dockBodyLayer);
        dockBodyLayer.Children().InsertAtBottom(visual);
    }else toolbarRoot.Children().InsertAtBottom(visual);
    toolbarRoot.Children().InsertAtTop(toolbarLayer);
    barHost=compositor.CreateContainerVisual();
    barHost.Children().InsertAtTop(toolbarRoot);
    target.Root(barHost);
    WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION);
    if (dock || NativeTopDropExperiment)
        InstallNativeBarDrop(*this);

}
inline void NativeBar::RefreshDpi(){
    if(!dpiRefreshPending||!hwnd||app.stopping)return;
    if(NativeRenderScope::busy){app.QueueRenderWork();return;}
    {NativeRenderScope updating(app.relay);dpiRefreshPending=false;systemDpi=pendingDpi;Release();}
    Draw();
}
inline bool NativeBar::ToolbarWindowNeedsSpace(HWND window,HMONITOR display)const{
    if(!window||!IsWindowVisible(window)||IsIconic(window)||
       (GetWindowLongPtrW(window,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_NOACTIVATE))||
       MonitorFromWindow(window,MONITOR_DEFAULTTONULL)!=display)return false;
    DWORD cloaked=0;
    if(SUCCEEDED(DwmGetWindowAttribute(window,DWMWA_CLOAKED,&cloaked,sizeof(cloaked)))&&cloaked)return false;
    if(IsZoomed(window))return true;
    RECT bounds{},overlap{};
    return NativeWindowMotion::VisualRect(window,bounds)&&IntersectRect(&overlap,&bounds,&full);
}
inline void NativeBar::UpdateToolbarMaximized(HWND foreground,DWORD foregroundPid,bool application,HMONITOR display){
    if(!ToolbarAutoHide()||!foreground){toolbarMaximizedWindow=nullptr;return;}
    const bool renderer=foregroundPid==GetCurrentProcessId();
    const auto hostPid=static_cast<DWORD>(Num(data,L"hostPid"));
    HWND root=GetAncestor(foreground,GA_ROOTOWNER);
    DWORD rootPid=0;
    GetWindowThreadProcessId(root,&rootPid);
    const bool settingsOwner=hostPid&&(
        (foregroundPid==hostPid&&GetPropW(foreground,L"MagicCommunity.SettingsWindow"))||
        (root!=foreground&&rootPid==hostPid&&GetPropW(root,L"MagicCommunity.SettingsWindow")));
    if(renderer&&std::any_of(app.windows.begin(),app.windows.end(),[&](auto const &window){return window->hwnd==foreground;})){
        toolbarMaximizedWindow=nullptr;
        return;
    }
    if(!settingsOwner&&(renderer||(foregroundPid&&foregroundPid==hostPid))){
        // A Magic flyout can briefly own focus while the application stays
        // maximized. Verify that the previous window still needs the top edge.
        if(!ToolbarWindowNeedsSpace(toolbarMaximizedWindow,display))toolbarMaximizedWindow=nullptr;
        return;
    }
    if(!application&&!settingsOwner){toolbarMaximizedWindow=nullptr;return;}
    if(MonitorFromWindow(foreground,MONITOR_DEFAULTTONULL)==display||
       MonitorFromWindow(root,MONITOR_DEFAULTTONULL)==display){
        toolbarMaximizedWindow=ToolbarWindowNeedsSpace(foreground,display)?foreground:
            root!=foreground&&ToolbarWindowNeedsSpace(root,display)?root:nullptr;
        return;
    }
    if(ToolbarWindowNeedsSpace(toolbarMaximizedWindow,display))return;
    // Reuse the existing shell snapshot for a monitor without focus.
    toolbarMaximizedWindow=nullptr;
    for(auto const &entry:data.GetNamedArray(L"appWindows",JsonArray{})){
        auto window=entry.GetObject();
        if(Str(window,L"monitor")!=monitor)continue;
        HWND candidate=reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(window,L"hwnd")));
        if(ToolbarWindowNeedsSpace(candidate,display)){toolbarMaximizedWindow=candidate;break;}
    }
}

inline void NativeBar::Update(JsonObject const &snapshot, JsonObject const &screen,bool notifyReady)
{
    float previousWidth=width,previousHeight=height,previousDpi=dpi;bool existed=hwnd!=nullptr;
    auto surfaceKey=dock?L"dock":L"toolbar";
    auto settingsKey=dock?L"dockSettings":L"toolbarSettings";
    taskbarSuppressed=dock&&shell.DockBlocked();
    if(taskbarSuppressed&&hwnd&&readyNotified){data=snapshot;return;}
    const bool newDark=Bool(snapshot,L"dark",Preview70Theme::systemDark);
    bool presentationChanged=!data||dark!=newDark;
    // Geometry events often reuse the exact same projection. Avoid serializing
    // unchanged Dock windows and settings during every move/resize notification.
    if(data&&get_abi(data)!=get_abi(snapshot)){
        bool focusChanged=Num(data.GetNamedObject(L"focused"),L"hwnd")!=Num(snapshot.GetNamedObject(L"focused"),L"hwnd");
        if(focusChanged)HideBarTooltip();
        presentationChanged=presentationChanged||focusChanged||
            data.GetNamedObject(surfaceKey).Stringify()!=snapshot.GetNamedObject(surfaceKey).Stringify()||
            data.GetNamedObject(settingsKey).Stringify()!=snapshot.GetNamedObject(settingsKey).Stringify();
    }
    data = snapshot;
    primary=Bool(screen,L"primary",true);
    settings = snapshot.GetNamedObject(settingsKey);
    bool pinned=Bool(screen,L"dockPinned",Bool(snapshot.GetNamedObject(L"dockSettings",JsonObject{}),L"dockPinned"));
    presentationChanged|=monitorDockPinned!=pinned;
    monitorDockPinned=pinned;
    dark = newDark;
    auto rect = screen.GetNamedObject(L"rect");
    float systemScale=static_cast<float>(Num(screen,L"scale",1));
    RECT physical{static_cast<LONG>(Num(rect,L"left")),static_cast<LONG>(Num(rect,L"top")),static_cast<LONG>(Num(rect,L"right")),static_cast<LONG>(Num(rect,L"bottom"))};
    MONITORINFO actual{sizeof(actual)};
    if(hwnd&&GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&actual)&&EqualRect(&physical,&actual.rcMonitor))systemScale=GetDpiForWindow(hwnd)/96.f;
    systemDpi=96*systemScale;
    RECT area=physical;
    auto initialSizing=ShellObject(snapshot,L"initialBarSizing");
    if(dock&&Bool(screen,L"toolbar")){
        auto toolbar=ShellObject(snapshot,L"toolbarSettings");
        if(!NativeToolbarUsesOverlay(app.model.preferences,toolbar)){
            auto reserve=NativeBarSizing::Resolve(app.model.preferences,toolbar,false,static_cast<float>(area.bottom-area.top),
                NativeBarSizing::Pixels(app.model.preferences,initialSizing,false,primary)).Reservation();
            area=NativeBarSizing::DockArea(area,Str(toolbar,L"position"),reserve);
        }
    }
    if(dock)dockAvailableArea=area;
    auto [left,top,right,bottom]=area;
    auto sizing=NativeBarSizing::Resolve(app.model.preferences,settings,dock,static_cast<float>(Vertical()?right-left:bottom-top),
        NativeBarSizing::Pixels(app.model.preferences,initialSizing,dock,primary));
    padding = static_cast<float>(Num(settings, L"padding", 8));
    gap = static_cast<float>(Num(settings, L"spaceBetweenItems", 8));
    iconSize = static_cast<float>(Num(settings, dock ? L"size" : L"itemSize", dock ? 40 : 16));
    float h=iconSize+2*padding;
    float length=2*padding;bool hasDockItems=false;
    if(dock)for(auto const *section:{L"left",L"center",L"right"}){
        auto values=GroupItems(section);hasDockItems|=!values.empty();length+=DockGroupWidth(section);
    }
    if(dock&&!hasDockItems)length=MeasureToolbarText(BarText(L"weg.empty"),12.8f)+6*padding;
    contentLength=length;
    const float axisPixels=std::max(1.f,static_cast<float>(Vertical()?bottom-top:right-left));
    dockFitted=dock&&Bool(app.model.preferences,L"dockShowAllIcons")&&NativeBarSizing::FitDock(sizing,settings,axisPixels,length);
    float scale=sizing.scale;dpi=96*scale;
    float available=(dockFitted?axisPixels:std::max(1.f,axisPixels-2*sizing.margin))/scale;
    if(dockFitted)barScroll=0;
    float w=dock?std::min(length,available):available;
    if(dock&&(dockFitted||Str(settings,L"mode")==L"FullWidth"))w=available;
    if(Vertical()){h=w;w=iconSize+2*padding;}
    width = w;
    height = h;
    bool bottomBar = dock || Str(settings, L"position") == L"Bottom";
    int margin=sizing.margin;
    auto side=Str(settings,L"position");
    auto next=NativeBarSizing::Place(area,dock,side,std::max(1,static_cast<int>(std::lround(w*scale))),
        std::max(1,static_cast<int>(std::lround(h*scale))),margin);
    RECT previous=full;
    bool requestChanged=memcmp(&requestedBar,&next,sizeof(next))!=0;
    requestedBar=next;full=next;
    Create();if(dock&&!existed)dockEnterPending=true;
    if(dock&&existed&&!edge&&!barDrag&&(previousWidth!=width||previousHeight!=height||previousDpi!=dpi))
        PrepareDockReflow((previous.right-previous.left)*96.f/dpi,(previous.bottom-previous.top)*96.f/dpi,previous,previousDpi/dpi);
    if(tooltip){
        if(tooltipDpi!=systemDpi){if(inputFont)DeleteObject(inputFont);inputFont=CreateFontW(-static_cast<int>(12.8f*systemDpi/96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,NativeUiFont::Family().c_str());tooltipDpi=systemDpi;SendMessageW(tooltip,WM_SETFONT,reinterpret_cast<WPARAM>(inputFont),FALSE);}
        auto t=Preview70Theme{dark};auto bg=t.Raised(),fg=t.Ink();SendMessageW(tooltip,TTM_SETTIPBKCOLOR,RGB(static_cast<int>(bg.r*255),static_cast<int>(bg.g*255),static_cast<int>(bg.b*255)),0);SendMessageW(tooltip,TTM_SETTIPTEXTCOLOR,RGB(static_cast<int>(fg.r*255),static_cast<int>(fg.g*255),static_cast<int>(fg.b*255)),0);
        SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,300);
    }
    const bool autoHide=ToolbarAutoHide();
    bool pinnedBottom=dock&&side==L"Bottom"&&!app.model.synthetic&&monitorDockPinned;
    bool reserve=!Bool(snapshot,L"preview")&&(pinnedBottom||(!dock&&!autoHide&&Str(settings,L"hideMode")==L"Never"));
    if(!reserve)ReleaseAppBar();
    if(reserve){
        APPBARDATA bar{sizeof(bar)};bar.hWnd=hwnd;bar.uCallbackMessage=WM_APP+21;bar.uEdge=bottomBar?ABE_BOTTOM:ABE_TOP;
        bool added=!reserved;if(added)reserved=SHAppBarMessage(ABM_NEW,&bar)!=0;
        if(reserved&&(requestChanged||added||reservationDirty)){
            positioningBar=true;reservationDirty=false;
            // Keep the work area stable during window drags. Changing the
            // reservation to align Snap UI also relayouts the desktop/apps.
            LONG inset=dock?NativeBarSizing::DockBottomInset(area,next):sizing.Reservation();
            bar.rc={left,bottomBar?bottom-inset:top,right,bottomBar?bottom:top+inset};
            SHAppBarMessage(ABM_QUERYPOS,&bar);
            if(bottomBar)bar.rc.top=bar.rc.bottom-inset;else bar.rc.bottom=bar.rc.top+inset;
            if(added||memcmp(&reservedBar,&bar.rc,sizeof(bar.rc))!=0)SHAppBarMessage(ABM_SETPOS,&bar);
            reservedBar=bar.rc;positioningBar=false;
        }
        if(reserved){
            if(dock)OffsetRect(&full,0,reservedBar.top-next.top);
            else full={reservedBar.left+margin,reservedBar.top+margin,reservedBar.right-margin,reservedBar.top+margin+sizing.body};
        }
    }
    auto signalReady=[&]{
        if(!notifyReady||readyNotified)return;
        JsonObject request;
        Put(request,L"op",std::wstring(L"shell-ready"));
        Put(request,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
        readyNotified=app.Request(request);
    };
    if(taskbarSuppressed){RetractDock(true);signalReady();return;}
    bool moved=memcmp(&previous,&full,sizeof(full))!=0;
    if(occlusionAnimating&&(moved||!NativeFeedbackMotion(app.model)))FinishToolbarOcclusion();
    if(hidingToolbar&&(moved||!NativeMotion(app.model)||(dockDissolve.Active()&&!Bool(app.model.preferences,L"dockDissolve"))))FinishToolbarHide();
    Layout();ValidateTrayHover();
    if(dock){auto mode=Str(settings,L"revealOnAttention");std::set<long long> live;bool flashing=false;auto focused=static_cast<long long>(Num(data.GetNamedObject(L"focused"),L"hwnd"));
        for(auto const &entry:entries)if(entry.HasKey(L"windows"))for(auto const &v:entry.GetNamedArray(L"windows")){auto window=v.GetObject();auto id=static_cast<long long>(Num(window,L"hwnd"));live.insert(id);if((Str(window,L"attention")==L"Flashing"||Str(window,L"attention")==L"Highlighted")&&id!=focused){flashing|=Str(window,L"attention")==L"Flashing";attentionWindows.insert(id);}}
        std::erase_if(attentionWindows,[&](long long id){return !live.contains(id)||id==focused;});if(mode!=L"UntilActivated")attentionWindows.clear();attentionReveal=mode==L"WhileFlashing"?flashing:mode==L"UntilActivated"&&!attentionWindows.empty();if(attentionReveal)Reveal();
    }
    bool wasCovered=toolbarCoveredByApplication,wasOccluded=toolbarOccluded;
    if(!dock)toolbarCoveredByApplication=Bool(app.model.preferences,L"transparentToolbar")&&ToolbarCoveredByApplication();
    bool desktopReveal=!dock&&surface&&wasCovered&&!toolbarCoveredByApplication&&Bool(app.model.preferences,L"transparentToolbar");
    bool fullscreen=ForegroundFullscreen();
    signalReady();
    if(gridSuppressed||sessionLocked)return;
    HWND foreground=GetForegroundWindow();DWORD foregroundPid=0;GetWindowThreadProcessId(foreground,&foregroundPid);
    wchar_t foregroundClass[80]{};GetClassNameW(foreground,foregroundClass,80);
    bool application=foregroundPid&&foregroundPid!=GetCurrentProcessId()&&foregroundPid!=static_cast<DWORD>(Num(data,L"hostPid"))&&
        wcscmp(foregroundClass,L"Progman")&&wcscmp(foregroundClass,L"WorkerW")&&wcscmp(foregroundClass,L"Shell_TrayWnd")&&wcscmp(foregroundClass,L"Shell_SecondaryTrayWnd");
    fullscreenSuppressed=fullscreen;
    auto focused=snapshot.GetNamedObject(L"focused");
    RECT movingBounds{};bool intersects=application&&GetWindowRect(foreground,&movingBounds)&&movingBounds.left<full.right&&movingBounds.right>full.left&&movingBounds.top<full.bottom&&movingBounds.bottom>full.top;
    bool activeMove=shell.movingWindow==foreground||(shell.windowHooks.empty()&&Bool(snapshot,L"windowMoving")&&reinterpret_cast<HWND>(static_cast<INT_PTR>(Num(focused,L"hwnd")))==foreground);
    HWND dragOwner=shell.movingWindow;
    bool liveDrag=IsWindow(dragOwner)!=FALSE;
    auto display=(autoHide||liveDrag)?MonitorFromRect(&full,MONITOR_DEFAULTTONEAREST):nullptr;
    bool dragOnMonitor=liveDrag&&MonitorFromWindow(dragOwner,MONITOR_DEFAULTTONEAREST)==display;
    const bool wasMaximized=toolbarMaximizedWindow!=nullptr;
    const bool startOverlay = HeldForWindowsStart();
    if (!dock) {
        if (startOverlay) toolbarMaximizedWindow = nullptr;
        else UpdateToolbarMaximized(foreground,foregroundPid,application,display);
    }
    // Snap's own popup can become foreground and the pointer can enter it.
    // Retain the real move owner until MoveSizeEnd instead of raising the bar
    // again merely because the foreground/point left the title-bar strip.
    bool moving=!dock&&NativeMoveYieldsBar(app.model.preferences,dragOnMonitor,!shell.windowHooks.empty(),intersects,activeMove);
    if (fullscreen || (moving&&!startOverlay))
    {
        if(dock){SuppressFullscreen();return;}
        KillTimer(hwnd,91);KillTimer(hwnd,92);KillTimer(hwnd,93);hidePending=false;showPending=false;
        HideBarTooltip();
        // Keep the existing reservation (if any) while dragging. Lower the
        // Bar to let the Snap UI receive input.
        if(fullscreen)HideForFullscreen();else SetToolbarOccluded(true,true);
        return;
    }
    if(!dock&&toolbarOccluded)SetToolbarOccluded(false);
    visible = true;ScheduleClock();
    if (startOverlay) Reveal();
    else if(autoHide){
        if(toolbarMaximizedWindow&&!wasMaximized&&!BarInteractionHeld()&&!edge){
            KillTimer(hwnd,92);hidePending=false;
            Hide(false,false);
            return;
        }
        ScheduleToolbarAutoHide();
    }else if(!KeepsVisible())ScheduleHide();else Reveal();
    if (!edge)
        PositionBar(SWP_NOACTIVATE | SWP_SHOWWINDOW);
    else if(!autoHide)
        Hide(false,false);
    else if(moved||!IsWindowVisible(hwnd))
        PositionHiddenEdge();
    if(!dock&&(moved||previousDpi!=dpi))RefreshToolbarInk();
    if (!edge && (moved || previousDpi!=dpi || dockBackdropDirty || paintedTransparentToolbar!=TransparentToolbar() ||
                  presentationChanged || !surface))
        Draw();
    if(desktopReveal&&!wasOccluded&&!occlusionAnimating)RevealToolbarDesktop();
    if(dock&&dockEnterPending&&!edge){dockEnterPending=false;StartDockEntrance();}
    if(dock&&menuOpen&&!menuItemKey.empty()&&app.menus&&app.menus->visibleLevels==1&&!(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
        for(size_t i=0;i<rows.size()&&i<entries.size();++i)if(rows[i].id==menuItemKey&&JumpStamp(entries[i])!=menuJumpStamp){Menu(static_cast<int>(i),true);break;}
    }
}
inline std::vector<JsonObject> NativeBar::GroupItems(wchar_t const *section,JsonObject const &projected)
{
    std::vector<JsonObject> result;
    auto source=projected?projected:data.GetNamedObject(dock?L"dock":L"toolbar");
    if(!projected&&barDrag)source=NativeShell::ToolbarOrderModel(source,dragOrder,dragDockPin);
    if(dock&&!Bool(source,L"groupedRunningApps")){
        bool line=Bool(app.model.preferences,L"dockRunningSeparator",true);
        bool pinDrag=barDrag&&dragDockBoundary.has_value();
        auto options=monitor+L":"+std::to_wstring(primary)+L":"+Str(settings,L"temporalItemsVisibility")+L":"+Str(settings,L"pinnedItemsVisibility")+L":"+std::to_wstring(line)+L":"+std::to_wstring(pinDrag);
        if(get_abi(source)!=get_abi(dockGroupsSource)||options!=dockGroupsOptions){
            dockGroupsSource=source;dockGroupsOptions=options;dockGroupsView=NativeDockGroups::Project(source,settings,monitor,primary,line,pinDrag);
        }
        source=dockGroupsView;
    }
    for(auto const &v:source.GetNamedArray(section)){
        auto item=NativeShell::CopyFields(v.GetObject());
        auto identityKey=Str(item,L"key");if(identityKey.empty())identityKey=Str(item,L"id");auto identity=shell.resolvedExecutables.find(identityKey);if(identity!=shell.resolvedExecutables.end())Put(item,L"iconExecutable",identity->second);
        if(Str(item,L"nativeModule")==L"magic.recycle")Put(item,L"trashCount",app.model.recycleFull?1.0:0.0);
        if(IsDockPin(item)){
            bool choose=Bool(data,L"dockPinDisplayChoice");
            Put(item,L"tooltip",std::wstring(choose?L"选择要固定 Dock 的屏幕":monitorDockPinned?L"取消固定 Dock":L"固定 Dock"));
        }
        if(!dock&&Str(item,L"type")==L"Extension"&&(!Bool(item,L"extensionReady")||(extensionWidthsReady&&extensionWidths.contains(Str(item,L"id"))&&extensionWidths[Str(item,L"id")]<=0)))continue;
        if(dock&&!primary&&Str(settings,L"pinnedItemsVisibility")==L"WhenPrimary"&&Str(item,L"type")!=L"AppOrFile"&&Str(item,L"type")!=L"Uac")continue;
        if(dock&&Str(item,L"type")==L"AppOrFile"){
            JsonArray windows;
            if(item.HasKey(L"windows"))for(auto const &w:item.GetNamedArray(L"windows"))
                if(Str(settings,L"temporalItemsVisibility")!=L"OnMonitor"||Str(w.GetObject(),L"monitor")==monitor)windows.Append(w);
            bool hidePinned=!primary&&Str(settings,L"pinnedItemsVisibility")==L"WhenPrimary";
            if(!windows.Size()&&(!Bool(item,L"pinned")||hidePinned))continue;
            item.Insert(L"windows",windows);
            if(Bool(settings,L"splitWindows")&&windows.Size()>1){
                for(auto const &w:windows){auto split=NativeShell::CopyFields(item);Put(split,L"commandId",Str(item,L"key"));Put(split,L"visualId",Str(item,L"key")+L":window:"+std::to_wstring(static_cast<long long>(Num(w.GetObject(),L"hwnd"))));JsonArray one;one.Append(w);split.Insert(L"windows",one);result.push_back(split);}continue;
            }
        }
        if(!dock&&IsPageModule(item))if(auto board=PageBoard()){
            auto active=std::find(board->pages.begin(),board->pages.end(),board->pageId);
            auto index=active==board->pages.end()?1:std::distance(board->pages.begin(),active)+1;
            JsonObject count;
            Put(count,L"kind",std::wstring(L"text"));
            Put(count,L"value",std::to_wstring(index)+L" / "+std::to_wstring(std::max<size_t>(1,board->pages.size())));
            NativeShell::DetachArray(item,L"content").Append(count);
        }
        if(!dock&&(Bool(item,L"inline")||Str(item,L"id")==L"toolbar:@default/focused-app-title")&&Str(item,L"label").empty())continue;
        result.push_back(item);
    }
    if(dock&&std::wstring(section)==L"center"&&(!result.empty()||!GroupItems(L"left",source).empty()||!GroupItems(L"right",source).empty())){
        JsonObject a,b;Put(a,L"id",std::wstring(L"@boundary:left"));Put(a,L"key",std::wstring(L"@boundary:left"));Put(a,L"type",std::wstring(L"Separator"));Put(b,L"id",std::wstring(L"@boundary:right"));Put(b,L"key",std::wstring(L"@boundary:right"));Put(b,L"type",std::wstring(L"Separator"));result.insert(result.begin(),a);result.push_back(b);
    }
    return result;
}
#include "native-dock-motion.h"
#include "native-dock-body-motion.h"
#include "native-music-layout.h"
#include "native-dock.h"
#include "native-toolbar-extension.h"
#include "native-toolbar.h"
inline float NativeBar::ItemWidth(JsonObject const &item)
{
    if(Str(item,L"type")==L"Extension"){float w=ExtensionNaturalWidth(item);if(extensionWidthsReady&&extensionWidths.contains(Str(item,L"id")))w=std::min(w,extensionWidths[Str(item,L"id")]);return w>0?w+padding:0;}
    if(item.HasKey(L"dragWidth"))return static_cast<float>(Num(item,L"dragWidth"));
    if(dock){
        if(Str(item,L"type")==L"Separator")return 1+gap;
        if(NativeDockStatusModule(Str(item,L"nativeModule")))return 2*(iconSize+gap);
        if(Str(item,L"type")==L"Media"&&Bool(item,L"hasPlayer"))return iconSize*3+gap*3;
        if(!Vertical()&&Bool(settings,L"showWindowTitle")&&item.HasKey(L"windows")&&item.GetNamedArray(L"windows").Size()){
            auto title=Str(item.GetNamedArray(L"windows").GetAt(0).GetObject(),L"title");
            return std::clamp(iconSize*.85f+MeasureToolbarText(title,std::max(iconSize/3,12.f)),iconSize,iconSize*3+gap*2)+gap;
        }
        return iconSize+gap;
    }
    return std::max(ToolbarContentWidth(item),ToolbarMetricWidth(item))+padding;

}
inline float NativeBar::DockGroupWidth(wchar_t const *section) {
    auto values=GroupItems(section);if(values.empty())return 0;
    float result=-gap;for(auto const &item:values)result+=ItemWidth(item);
    if(std::wstring(section)==L"center"){
        if(GroupItems(L"left").empty())result-=gap;
        if(GroupItems(L"right").empty())result-=gap;
    }
    return std::max(0.f,result);
}
inline void NativeBar::Layout()
{
    NativeRenderScope layout(app.relay);
    if(!dock)BudgetExtensions();
    rows.clear();entries.clear();sectionSeparators.clear();dockYieldPoses.clear();
    float axis=Vertical()?height:width;
    auto source=data.GetNamedObject(dock?L"dock":L"toolbar");
    if(barDrag)source=NativeShell::ToolbarOrderModel(source,dragOrder,dragDockPin);
    std::array groups{GroupItems(L"left",source),GroupItems(L"center",source),GroupItems(L"right",source)};
    float groupWidths[3]{};
    if(!dock){
        float g=iconSize*.25f;
        for(int i=0;i<3;i++)groupWidths[i]=ToolbarGroupWidth(groups[i]);
        // Two 8 DIP boundaries belong to the centered group in Seelen's full
        // sortable list. They must participate in capacity and drop targeting.
        groupWidths[1]+=16+(groups[1].empty()?3:4)*g;
        toolbarSequential=2*std::max(groupWidths[0],groupWidths[2])+groupWidths[1]>width-4*padding+.5f;
        contentLength=groupWidths[0]+groupWidths[1]+groupWidths[2]+4*padding+2*g;
        barScroll=std::clamp(barScroll,0.f,std::max(0.f,contentLength-width));
        float cursor=2*padding-(toolbarSequential?barScroll:0),spare=std::max(0.f,width-contentLength);
        for(int gi=0;gi<3;gi++){
            auto section=gi==0?L"left":gi==1?L"center":L"right";auto const &values=groups[gi];
            float start=toolbarSequential?cursor:gi==0?2*padding:gi==1?(width-groupWidths[1])/2:width-2*padding-groupWidths[2];
            if(toolbarSequential&&gi==2)start+=spare;
            auto boundary=[&](int n){PopupRow r;r.id=r.key=n==0?L"@boundary:left":L"@boundary:right";r.control=L"bar-separator";r.rect={start,padding/2,start+8,height-padding/2};r.enabled=false;JsonObject e;Put(e,L"section",std::wstring(section));Put(e,L"id",r.id);Put(e,L"passive",true);rows.push_back(r);entries.push_back(e);toolbarBoundaries[n]=start+4;start+=8+g;};
            if(gi==1){start+=g;boundary(0);}
            for(size_t i=0;i<values.size();++i){auto item=values[i];auto compound=CompoundOwner(item);auto previous=i?CompoundOwner(values[i-1]):L"",next=i+1<values.size()?CompoundOwner(values[i+1]):L"";
                if(!compound.empty()&&compound!=previous){
                    float bundle=padding;for(size_t j=i;j<values.size()&&CompoundOwner(values[j])==compound;++j)bundle+=ItemWidth(values[j]);
                    PopupRow parent;parent.id=parent.key=compound+L":parent";parent.control=L"module-parent";parent.rect={start,padding/2,start+bundle,height-padding/2};parent.label=L"System Tray";
                    JsonObject e;Put(e,L"id",parent.id);Put(e,L"module",compound);Put(e,L"commandId",compound);Put(e,L"section",std::wstring(section));
                    e.Insert(L"compoundParent",JsonValue::CreateBooleanValue(true));
                    e.Insert(L"passive",JsonValue::CreateBooleanValue(true));
                    e.Insert(L"trayCompound",JsonValue::CreateBooleanValue(TrayRoot(item)||Str(item,L"type")==L"Tray"));
                    rows.push_back(parent);entries.push_back(e);start+=padding/2;
                }
                float w=ItemWidth(item);PopupRow r;r.id=r.key=Str(item,L"id");r.label=Bool(item,L"clock")?ToolbarClock(data):Str(item,L"label");r.rect={start,padding/2,start+w,height-padding/2};r.enabled=Str(item,L"type")!=L"Extension"||Bool(item,L"extensionGranted");r.offscreen=r.rect.right<=0||r.rect.left>=width;
                Put(item,L"section",std::wstring(section));rows.push_back(r);entries.push_back(item);start+=w;
                if(!compound.empty()&&compound!=next)start+=padding/2;
                if(i+1<values.size()&&(compound.empty()||compound!=next))start+=g;
            }
            if(gi==1){if(!values.empty())start+=g;boundary(1);}
            cursor=start+g;
        }
        if(barDrag)for(size_t i=0;i<dragEntries.size();++i){PopupRow r;r.id=r.key=Str(dragEntries[i],L"id");r.label=Str(dragEntries[i],L"label");r.control=L"drag-ghost";
            auto original=dragRects[i];float start=dragPointer-dragGrab+original.left;
            r.rect={start,padding/2,start+original.right-original.left,height-padding/2};rows.push_back(r);entries.push_back(dragEntries[i]);}
        for(int side=0;side<2;side++){PopupRow r;r.id=r.key=side?L"@corner:right":L"@corner:left";r.control=L"corner";r.enabled=true;r.rect={side?width-10:0,0,side?width:10,height};JsonObject e;e.Insert(L"corner",JsonValue::CreateBooleanValue(true));Put(e,L"tooltip",BarText(L"show_desktop"));rows.push_back(r);entries.push_back(e);}
        if(focus>=static_cast<int>(rows.size()))focus=-1;
        return;
    }
    barScroll=std::clamp(barScroll,0.f,std::max(0.f,contentLength-axis));float x=padding-((dock||toolbarSequential)?barScroll:0);bool priorGroup=false;int sectionIndex=0;
    for(auto const *section:{L"left",L"center",L"right"}){
        auto const &values=groups[sectionIndex];float groupWidth=0;
        bool full=dock&&!dockFitted&&Str(settings,L"mode")==L"FullWidth"&&contentLength<=axis;
        if(full&&!values.empty()){
            groupWidth=-gap;for(auto const &item:values)groupWidth+=ItemWidth(item);
            if(sectionIndex==1)groupWidth-=gap*(groups[0].empty()+groups[2].empty());
            groupWidth=std::max(0.f,groupWidth);
        }
        if((!dock&&!toolbarSequential)||full)x=std::wstring(section)==L"left"?padding:std::wstring(section)==L"center"?(axis-groupWidth)/2:axis-padding-groupWidth;
        else if(dock&&priorGroup){x+=0;}
        if(!dock&&toolbarSequential&&sectionIndex){toolbarBoundaries[sectionIndex-1]=x+8;x+=16;}
        priorGroup=true;
        for(auto const &item:values){float size=ItemWidth(item);PopupRow row;
            if(Str(item,L"key")==L"@boundary:right"&&groups[2].empty())x-=gap;
            row.id=Str(item,L"visualId").empty()?(dock?Str(item,L"key"):Str(item,L"id")):Str(item,L"visualId");row.key=row.id;row.label=Bool(item,L"dockClock")?ToolbarClock(data):Str(item,L"label");
            row.rect=Vertical()?D2D1_RECT_F{padding,x,width-padding,x+size-gap}:D2D1_RECT_F{x,padding,x+size-(dock?gap:0),height-padding};row.enabled=!Bool(item,L"automaticRunningSeparator");row.control=Str(item,L"id")==L"@magic/drag-gap"?L"drag-gap":Str(item,L"type")==L"Separator"?L"bar-separator":L"";
            row.offscreen=Vertical()?(row.rect.bottom<=padding||row.rect.top>=height-padding):(row.rect.right<=padding||row.rect.left>=width-padding);
            auto copy=item;Put(copy,L"section",std::wstring(section));rows.push_back(row);entries.push_back(copy);x+=size;
            if(row.key==L"@boundary:left"&&groups[0].empty())x-=gap;
        }
        if(dock&&!values.empty())x-=gap;
        ++sectionIndex;
    }
    if(!dock&&!toolbarSequential){toolbarBoundaries[0]=(padding+groupWidths[0]+(width-groupWidths[1])/2)/2;toolbarBoundaries[1]=((width+groupWidths[1])/2+width-padding-groupWidths[2])/2;}
    if(barDrag&&!dock){PopupRow ghost;ghost.id=ghost.key=dragId;ghost.label=Str(dragEntry,L"label");ghost.control=L"drag-ghost";ghost.rect={dragPointer-dragGrab,padding,dragPointer-dragGrab+dragWidth,height-padding};rows.push_back(ghost);entries.push_back(dragEntry);}
    if(dock&&barDrag)for(size_t i=0;i<dragEntries.size();++i){PopupRow r;r.id=r.key=Str(dragEntries[i],L"visualId").empty()?Str(dragEntries[i],L"key"):Str(dragEntries[i],L"visualId");r.label=Str(dragEntries[i],L"label");r.control=L"drag-ghost";auto original=dragRects[i];float start=dragPointer-dragGrab+(Vertical()?original.top:original.left);
        r.rect=Vertical()?D2D1_RECT_F{padding,start,width-padding,start+original.bottom-original.top}:D2D1_RECT_F{start,padding,start+original.right-original.left,height-padding};rows.push_back(r);entries.push_back(dragEntries[i]);}
    if(focus>=static_cast<int>(rows.size()))focus=-1;
}
inline void NativeBar::ToolbarDrag(float x,float y)
{
    bool redraw;
    {NativeRenderScope move(app.relay);redraw=MoveToolbarDrag(x,y);}
    if(redraw)Draw();
}
inline std::optional<size_t> NativeBar::ToolbarTrayGap(float pointer) const
{
    if(Vertical())return {};
    for(size_t i=0;i<rows.size();++i){
        if(rows[i].control!=L"module-parent"||!Bool(entries[i],L"trayCompound"))continue;
        auto module=Str(entries[i],L"module");
        if(module==dragId)continue;
        auto target=std::find(dragOriginalOrder.begin(),dragOriginalOrder.end(),module);
        if(target==dragOriginalOrder.end())continue;
        auto const &box=rows[i].rect;
        float reach=padding*.5f+iconSize*.25f;
        float left=std::abs(pointer-box.left),right=std::abs(pointer-box.right);
        if(std::min(left,right)>reach)continue;
        size_t index=static_cast<size_t>(target-dragOriginalOrder.begin());
        return index-(index>dragOriginalIndex)+(right<left?1:0);
    }
    return {};
}
// Both the drag preview and a new module use the actual laid-out targets,
// including scrolled section boundaries and a single parent for the tray.
inline void NativeBar::OrderSlots(std::vector<std::wstring> &order,std::vector<DragTarget> &targets) const
{
    order.clear();targets.clear();
    auto groups=data.GetNamedObject(dock?L"dock":L"toolbar");
    for(std::wstring_view section:{L"left",L"center",L"right"}){
        if(section==L"center")order.push_back(L"@boundary:left");
        for(auto const &v:groups.GetNamedArray(section)){
            auto item=v.GetObject();auto type=Str(item,L"type");
            if(type!=L"Tray"&&type!=L"Uac"&&type!=L"Recovery"&&Str(item,L"key")!=L"@magic/recovery-separator")
                order.push_back(Str(item,dock?L"key":L"id"));
        }
        if(section==L"center")order.push_back(L"@boundary:right");
    }
    for(size_t j=0;j<rows.size();++j){
        auto const &r=rows[j];
        if((!CompoundOwner(entries[j]).empty()&&!Bool(entries[j],L"compoundParent"))||r.control==L"drag-ghost"||
           r.control==L"corner")continue;
        auto id=Str(entries[j],dock?L"key":L"module");
        if(id.empty())id=r.id;
        auto position=std::find(order.begin(),order.end(),id);
        if(position!=order.end())
            targets.push_back({static_cast<size_t>(position-order.begin()),
                Vertical()?(r.rect.top+r.rect.bottom)/2:(r.rect.left+r.rect.right)/2});
    }
}
inline JsonObject NativeBar::ToolbarSlot(LONG clientX) const
{
    // Client pixels are already relative to this monitor's bar. The rows
    // already include barScroll. A new item has no prior side for hysteresis.
    float pointer=clientX*96.f/dpi-contentX;
    std::vector<std::wstring> order;std::vector<DragTarget> targets;
    OrderSlots(order,targets);
    std::wstring section=L"left",before;
    for(auto const &target:targets){
        auto const &id=order[target.originalIndex];
        bool left=id==L"@boundary:left",right=id==L"@boundary:right";
        if(pointer<=target.midpoint){
            if(!left&&!right)before=id;
            break;
        }
        if(left||right)section=left?L"center":L"right";
    }
    JsonObject slot;
    Put(slot,L"section",section);Put(slot,L"before",before);Put(slot,L"monitor",monitor);
    Put(slot,L"revision",Num(data,L"configurationRevision",-1));
    return slot;
}
inline bool NativeBar::MoveToolbarDrag(float x,float y)
{
    x-=contentX;y-=contentY;
    if(!Bool(data,dock?L"reorderDock":L"reorderToolbar")||downId.empty())return false;
    bool started=!barDrag,changed=false;float oldScroll=barScroll;
    if(!barDrag){
        auto found=std::find_if(rows.begin(),rows.end(),[&](auto const &r){return r.id==downId;});if(found==rows.end())return false;
        int i=static_cast<int>(found-rows.begin());if(found->id==NativeDockGroups::Separator||found->control==L"corner"||Str(entries[i],L"type")==L"Recovery"||Str(entries[i],L"key")==L"@magic/recovery-separator")return false;
        // Individual tray applications are reordered only inside the tray popup.
        // Never turn dragging one into a whole-module reorder or a later click.
        if(!dock&&Str(entries[i],L"type")==L"Tray"){pointerCancelled=true;downId.clear();down=-1;KillTimer(hwnd,98);return false;}
        dragId=Str(entries[i],dock?L"commandId":L"module");if(dragId.empty())dragId=dock?Str(entries[i],L"key"):found->id;
        dragEntries.clear();dragRects.clear();float left=Vertical()?height:width,right=0;
        for(size_t j=0;j<entries.size();++j)if(rows[j].id==dragId||Str(entries[j],dock?L"key":L"module")==dragId){dragEntries.push_back(entries[j]);dragRects.push_back(rows[j].rect);left=std::min(left,Vertical()?rows[j].rect.top:rows[j].rect.left);right=std::max(right,Vertical()?rows[j].rect.bottom:rows[j].rect.right);dragSection=Str(entries[j],L"section");dragIndex=static_cast<int>(Num(entries[j],L"configurationIndex"));}
        if(dragEntries.empty()&&found->control==L"bar-separator"){JsonObject e;Put(e,L"id",found->id);Put(e,L"passive",true);dragEntries.push_back(e);dragRects.push_back(found->rect);left=found->rect.left;right=found->rect.right;}
        if(dragEntries.empty())return false;
        OrderSlots(dragOrder,dragTargets);
        auto moving=std::find(dragOrder.begin(),dragOrder.end(),dragId);
        if(moving==dragOrder.end())return false;
        dragOriginalIndex=dragPlacement=static_cast<size_t>(moving-dragOrder.begin());
        dragOriginalOrder=dragOrder;
        // Keep the slot boundaries in the coordinate space at pointer-down.
        // A right-aligned section can move as a wide tray group enters it.
        dragTargetScroll=barScroll;
        for(auto &r:dragRects){if(Vertical()){r.top-=left;r.bottom-=left;}else{r.left-=left;r.right-=left;}}
        dragEntry=entries[i];
        dragDockBoundary.reset();dragDockPin.reset();
        if(dock&&Bool(app.model.preferences,L"dockRunningSeparator",true)&&Str(dragEntry,L"type")==L"AppOrFile"&&
            (Bool(dragEntry,L"pinned")||!Bool(dragEntry,L"preventPinning"))){
            float lastPinned=-FLT_MAX,firstRunning=FLT_MAX;
            for(size_t j=0;j<rows.size();++j){
                auto const &box=rows[j].rect;
                float start=Vertical()?box.top:box.left,end=Vertical()?box.bottom:box.right;
                if(rows[j].id==NativeDockGroups::Separator){dragDockBoundary=(start+end)/2;break;}
                if(Str(entries[j],L"type")!=L"AppOrFile")continue;
                if(Bool(entries[j],L"pinned"))lastPinned=std::max(lastPinned,end);
                else firstRunning=std::min(firstRunning,start);
            }
            if(!dragDockBoundary){
                if(lastPinned!=-FLT_MAX&&firstRunning==FLT_MAX)dragDockBoundary=lastPinned+gap/2;
                else if(lastPinned==-FLT_MAX&&firstRunning!=FLT_MAX)dragDockBoundary=firstRunning-gap/2;
            }
        }
        dragWidth=right-left;dragGrab=(Vertical()?downPoint.y:downPoint.x)*96/dpi-(Vertical()?contentY:contentX)-left;
        dragSequential=toolbarSequential;barDrag=true;LockDockReorderHover();previousFocus=GetForegroundWindow();SetForegroundWindow(hwnd);SetFocus(hwnd);KillTimer(hwnd,92);KillTimer(hwnd,98);hidePending=false;
        KillTimer(hwnd,94);shell.HidePreview(this);HideBarTooltip();if(tooltip)SendMessageW(tooltip,TTM_POP,0,0);
    }
    // Restrict to the horizontal axis, as dnd-kit does; vertical pointer motion
    // must not cancel a valid captured drag.
    if(Vertical())x=y;dragPointer=x;
    if(dock||toolbarSequential){if(x<24)barScroll=std::max(0.f,barScroll-12);else if(x>(Vertical()?height:width)-24)barScroll=std::min(std::max(0.f,contentLength-(Vertical()?height:width)),barScroll+12);}
    constexpr float dropHysteresis=4;
    float pointer=x+barScroll-dragTargetScroll;
    size_t placement=dragPlacement;
    if(dock){
        float center=pointer-dragGrab+dragWidth/2,best=FLT_MAX,currentDistance=FLT_MAX;
        if(dragDockBoundary){
            bool before=Bool(dragEntry,L"pinned");
            bool current=dragDockPin?dragDockPin->pinned:before;
            bool next=NativeDockGroups::PinSide(center,*dragDockBoundary,current);
            if(next!=current){
                if(next==before)dragDockPin.reset();
                else dragDockPin=NativeDockGroups::PinChange{dragId,next};
                changed=true;
                SetTimer(hwnd,102,300,nullptr);
            }
        }
        size_t nearest=dragPlacement;
        for(auto const &target:dragTargets){
            float distance=std::abs(center-target.midpoint);
            if(target.originalIndex==dragPlacement)currentDistance=std::min(currentDistance,distance);
            if(distance<best){best=distance;nearest=target.originalIndex;}
        }
        if(best+dropHysteresis<currentDistance)placement=nearest;
    }else if(started||std::abs(pointer-dragLastHit)>=.5f){
        dragLastHit=pointer;
        // A toolbar drop is the gap on the cursor's side of a neighbour.
        // The grab offset affects the ghost only, even for a wide tray.
        for(auto const &target:dragTargets){
            if(target.originalIndex==dragOriginalIndex)continue;
            size_t neighbor=target.originalIndex-(target.originalIndex>dragOriginalIndex);
            if(neighbor>=dragPlacement&&pointer>target.midpoint+dropHysteresis)
                placement=std::max(placement,neighbor+1);
            else if(neighbor<dragPlacement&&pointer<target.midpoint-dropHysteresis)
                placement=std::min(placement,neighbor);
        }
        // Right-aligned groups reflow after each preview. The visible edges
        // of the compound tray still offer the immediate before/after gaps.
        if(auto gap=ToolbarTrayGap(x))placement=*gap;
    }
    if(placement!=dragPlacement){
        dragOrder=dragOriginalOrder;
        auto moving=std::move(dragOrder[dragOriginalIndex]);
        dragOrder.erase(dragOrder.begin()+dragOriginalIndex);
        dragOrder.insert(dragOrder.begin()+placement,std::move(moving));
        dragPlacement=placement;
        changed=true;
        SetTimer(hwnd,102,300,nullptr);
    }
    if(!started&&!changed&&barScroll==oldScroll){
        size_t n=0;for(auto &row:rows)if(row.control==L"drag-ghost"&&n<dragRects.size()){
            auto original=dragRects[n++];float start=dragPointer-dragGrab+(Vertical()?original.top:original.left);if(Vertical()){row.rect.top=start;row.rect.bottom=start+original.bottom-original.top;}else{row.rect.left=start;row.rect.right=start+original.right-original.left;}
            auto found=toolbarVisuals.find(L"@drag:"+row.id);if(found!=toolbarVisuals.end()&&found->second.group){float extra=dock?8.f:CompoundOwner(dragEntries[n-1]).empty()?0.f:2.f;found->second.group.Offset({(row.rect.left-extra)*dpi/96,(row.rect.top-extra)*dpi/96,0});}
        }return false;
    }
    Layout();return true;
}
inline void NativeBar::EndToolbarDrag(bool commit)
{
    if(!barDrag)return;
    // Foreground handoff, positioning and capture release may dispatch nested
    // messages. Keep all monitor snapshots stable through this transaction,
    // including the interval before/after Layout's narrower render scope.
    NativeRenderScope releasing(app.relay);
    JsonObject trace;Put(trace,L"stage",std::wstring(L"release"));Put(trace,L"surface",std::wstring(dock?L"dock":L"toolbar"));
    const bool changed=dragOrder!=dragOriginalOrder||dragDockPin.has_value();
    trace.Insert(L"commit",JsonValue::CreateBooleanValue(commit));trace.Insert(L"changed",JsonValue::CreateBooleanValue(changed));app.Telemetry(L"bar-reorder",trace);
    KillTimer(hwnd,102);auto id=dragId;
    auto pin=std::exchange(dragDockPin,std::nullopt);dragDockBoundary.reset();
    dropRows.clear();for(auto const &e:dragEntries){auto key=Str(e,L"visualId");if(key.empty())key=Str(e,L"id");if(key.empty())key=Str(e,L"key");dropRows.insert(key);}
    barDrag=false;dockReorderPress=0;bool motion=NativeMotion(app.model);dropId=motion?id:L"";dropUntil=motion?GetTickCount64()+250:0;if(motion)SetTimer(hwnd,97,260,nullptr);dragEntry=nullptr;dragId.clear();downId.clear();down=-1;
    // Finish HWND bookkeeping before a model update can remove this monitor.
    if(dock&&hwnd){TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);POINT point{};if(GetCursorPos(&point))DockPointerLeft(!PtInRect(&full,point));}
    if(GetForegroundWindow()==hwnd&&IsWindow(previousFocus))SetForegroundWindow(previousFocus);
    // ReleaseCapture sends WM_CAPTURECHANGED synchronously. Paint its final order
    // only after committing, so the old slot never flashes back during release.
    HWND window=hwnd;bool captured=window&&GetCapture()==window;
    if(commit&&changed)shell.ReorderToolbarSequence(*this,dragOrder,pin);else {shell.provisionalOrder.clear();shell.provisionalOwner=nullptr;if(shell.authoritative)shell.Update(shell.authoritative);else {Layout();Draw();}}
    if(captured&&GetCapture()==window)ReleaseCapture();
}
inline void NativeBar::PaintPreview70(ID2D1DeviceContext *c)
{
    NativePaint p(c,app.graphics,dark);
    float radius=CornerRadius();
    if(dock){
        p.Material({0,0,width,height},NativeMaterial::Dock,Glass(),radius,false);
        NativeContour::Dock(c,{0,0,width,height},radius,dark);
    }else if(!TransparentToolbar()){
        p.Material({0,0,width,height},NativeMaterial::Bar,Glass(),radius,Bool(app.model.preferences,L"toolbarOutline",true));
    }
    if(TransparentToolbar()&&Bool(app.model.preferences,L"transparentToolbarMask")){
        const D2D1_GRADIENT_STOP stops[]={{0,{0,0,0,.22f}},{.35f,{0,0,0,.16f}},{.7f,{0,0,0,.06f}},{1,{0,0,0,0}}};
        com_ptr<ID2D1GradientStopCollection> colors;com_ptr<ID2D1LinearGradientBrush> brush;
        check_hresult(c->CreateGradientStopCollection(stops,4,D2D1_GAMMA_2_2,D2D1_EXTEND_MODE_CLAMP,colors.put()));
        check_hresult(c->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({0,0},{0,height}),colors.get(),brush.put()));
        c->FillRectangle({0,0,width,height},brush.get());
    }
    // Corner commands keep their hit targets without a colored hover overlay.
    if(dock&&rows.empty()){
        com_ptr<IDWriteTextFormat> format;check_hresult(app.graphics.text->CreateTextFormat(app.graphics.fonts.family.c_str(),app.graphics.fonts.collection.get(),DWRITE_FONT_WEIGHT_NORMAL,DWRITE_FONT_STYLE_ITALIC,DWRITE_FONT_STRETCH_NORMAL,12.8f,L"",format.put()));
        format->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER);format->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);auto text=BarText(L"weg.empty");c->DrawTextW(text.c_str(),static_cast<UINT32>(text.size()),format.get(),{padding,0,width-padding,height},p.Color(p.theme.Muted()),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
}
inline void NativeBar::Draw()
{
    NativeRenderScope rendering(app.relay);if(!rendering){if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);return;}
    if (gridSuppressed || !visible || edge || !hwnd)
        return;
    SyncDesktopCorners();
    // Do not apply a delayed sample from the previous surface or monitor.
    if(!dock&&paintedTransparentToolbar!=TransparentToolbar())RefreshToolbarInk();
    paintedTransparentToolbar=TransparentToolbar();dark=app.model.synthetic?Bool(data,L"dark",Preview70Theme::systemDark):Preview70Theme::systemDark;ScheduleToolbarContrast();
    if(dock&&dockBackdropDirty){if(materialVisual){materialVisual.Brush(nullptr);materialVisual.Comment(L"");}dockBackdropDirty=false;}
    auto tier=dock?NativeMaterial::Dock:NativeMaterial::Bar;
    SyncNativeGlass(app.graphics,hwnd,dockBodyLayer?dockBodyLayer:toolbarRoot,materialVisual,{0,0,width,height},dpi/96,CornerRadius(),tier,
        (dock||!paintedTransparentToolbar)&&!NativeLowPower(app.model),visual,0,dark);
    {SyncToolbarVisuals();auto key=std::to_wstring(static_cast<int>(app.graphics.translucency))+L":"+
        std::to_wstring(app.graphics.liquidGeneration)+L":"+std::to_wstring(width)+L":"+std::to_wstring(height)+L":"+std::to_wstring(dpi)+L":"+std::to_wstring(dark)+L":"+std::to_wstring(-1)+L":"+std::to_wstring(!downId.empty())+L":"+std::to_wstring(rows.empty())+L":"+std::to_wstring(Preview70Theme::revision)+L":"+std::to_wstring(Glass())+L":"+std::to_wstring(paintedTransparentToolbar)+L":"+std::to_wstring(Bool(app.model.preferences,L"transparentToolbarMask"))+L":"+std::to_wstring(Bool(app.model.preferences,L"toolbarOutline",true));if(key==toolbarBackgroundKey&&surface){ApplyDockReflow();return;}toolbarBackgroundKey=key;}
    RECT rect{};
    GetClientRect(hwnd, &rect);
    int w = dock?static_cast<int>(std::ceil(width*dpi/96)):rect.right, h = dock?static_cast<int>(std::ceil(height*dpi/96)):rect.bottom;
    if (w < 1 || h < 1 || static_cast<size_t>(w) * h * 4 > 8 * 1024 * 1024)
        return;
    visual.Size({static_cast<float>(w), static_cast<float>(h)});
    if (!surface || surfaceBytes != static_cast<size_t>(w) * h * 4)
    {
        surface = app.graphics.composition.CreateDrawingSurface(
            {static_cast<float>(w), static_cast<float>(h)},
            Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        visual.Brush(app.graphics.compositor.CreateSurfaceBrush(surface));
        surfaceBytes = static_cast<size_t>(w) * h * 4;
    }
    auto interop = surface.as<abiComposition::ICompositionDrawingSurfaceInterop>();
    com_ptr<ID2D1DeviceContext> c;
    POINT offset{};
    check_hresult(interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), c.put_void(), &offset));
    bool ended = false;
    try
    {
        c->SetDpi(dpi, dpi);
        c->SetTransform(D2D1::Matrix3x2F::Translation(offset.x * 96 / dpi, offset.y * 96 / dpi));
        c->Clear(D2D1::ColorF(0,0));
        PaintPreview70(c.get());
        check_hresult(interop->EndDraw());
        ended = true;
        ++paints;
        ++redraws;
        ApplyDockReflow();
    }
    catch (...)
    {
        if (!ended)
            interop->EndDraw();
        throw;
    }
}
inline JsonArray NativePageMenuRows(Board const &board){
    JsonArray rows;
    size_t index=0;
    for(auto const &page:board.pages){
        JsonObject row;
        Put(row,L"id",page);
        Put(row,L"label",L"第 "+std::to_wstring(++index)+L" 页");
        row.Insert(L"checked",JsonValue::CreateBooleanValue(page==board.pageId));
        rows.Append(row);
    }
    if(rows.Size()==0){
        JsonObject first;
        Put(first,L"id",std::wstring(L"single-page"));
        Put(first,L"label",std::wstring(L"第 1 页"));
        first.Insert(L"checked",JsonValue::CreateBooleanValue(true));
        first.Insert(L"enabled",JsonValue::CreateBooleanValue(false));
        rows.Append(first);
    }
    return rows;
}

inline void ShowNativePageMenu(App &app,Board const &board,POINT anchor,std::wstring const &side={},std::function<void()> closed={}){
    auto boardId=board.id;
    auto values=NativePageMenuRows(board);
    auto &menus=Menus(app);
    menus.Begin(anchor,L"toolbar",[&app,boardId,closed](size_t,std::wstring const &page){
        Menus(app).Close(false);
        if(closed)closed();
        auto current=app.model.Find(boardId);
        if(!current||page==current->pageId||std::find(current->pages.begin(),current->pages.end(),page)==current->pages.end())return;
        JsonObject request;
        Put(request,L"op",std::wstring(L"page"));
        Put(request,L"board",boardId);
        Put(request,L"page",page);
        app.Request(request);
    },closed);
    menus.rootAlignX=side==L"Left"?L"Start":side==L"Right"?L"End":L"Center";
    menus.rootAlignY=side==L"Bottom"?L"End":side==L"Left"||side==L"Right"?L"Center":L"Start";
    menus.barSide=side;
    menus.barBoundary=side==L"Left"||side==L"Right"?anchor.x:anchor.y;
    menus.Show(0,values);
}

inline void NativeBar::OpenPageMenu(int index){
    auto board=PageBoard();
    if(!board)return;
    auto side=Str(settings,L"position");
    if(side.empty())side=dock?L"Bottom":L"Top";
    auto rect=rows[index].rect;
    POINT anchor{full.left+std::lround((rect.left+rect.right)*dpi/192),
        full.top+std::lround((rect.top+rect.bottom)*dpi/192)};
    if(side==L"Left")anchor.x=full.right;
    else if(side==L"Right")anchor.x=full.left;
    else anchor.y=side==L"Bottom"?full.top:full.bottom;
    HideBarTooltip();
    KillTimer(hwnd,94);
    shell.HidePreview(this);
    if(app.popup)app.popup->Hide();
    auto state=life;
    ShowNativePageMenu(app,*board,anchor,side,[state]{
        if(state&&state->owner){
            auto bar=static_cast<NativeBar *>(state->owner);
            bar->menuOpen=false;
            bar->ScheduleHide();
        }
    });
    menuOpen=Menus(app).visibleLevels>0;
    if(dock&&menuOpen){KillTimer(hwnd,100);DockPointerLeft(false);}
}

inline void NativeBar::Send(int index, std::wstring verb, long long target, std::wstring destination,int wheelSteps)
{
    CancelTrayHover();
    const bool passive=verb==L"volume-wheel";
    if(!passive)AllowSetForegroundWindow(static_cast<DWORD>(Num(data, L"hostPid")));
    app.inputEpoch++;
    if (index < 0 || index >= static_cast<int>(rows.size()) || index >= static_cast<int>(entries.size()) || !rows[index].enabled)
        return;
    if(IsPageModule(entries[index])&&verb==L"activate"){OpenPageMenu(index);return;}
    JsonObject command;
    Put(command,L"id",!Str(entries[index],L"commandId").empty()?Str(entries[index],L"commandId"):dock?Str(entries[index],L"key"):rows[index].id);
    Put(command, L"verb", verb);
    if(passive)Put(command,L"steps",static_cast<double>(wheelSteps));
    if(Str(entries[index],L"type")==L"Extension"&&(verb==L"activate"||verb==L"extension-action")){
        POINT point{};GetCursorPos(&point);ScreenToClient(hwnd,&point);auto action=verb==L"extension-action"?destination:ExtensionActionAt(index,point.x*96/dpi-contentX-rows[index].rect.left);
        auto session=Str(entries[index],L"extensionSession"),revision=Str(entries[index],L"extensionRevision");
        if(verb==L"activate"&&extensionPressId==rows[index].id){action=extensionPressAction;session=extensionPressSession;revision=extensionPressRevision;}
        if(action.empty())return;Put(command,L"verb",std::wstring(L"extension-action"));Put(command,L"extensionAction",action);Put(command,L"extensionSession",session);Put(command,L"extensionRevision",revision);
    }
    Put(command,L"sentAtTick",static_cast<double>(GetTickCount64()));
    if(!target&&dock&&entries[index].HasKey(L"windows")&&entries[index].GetNamedArray(L"windows").Size()==1)target=static_cast<long long>(Num(entries[index].GetNamedArray(L"windows").GetAt(0).GetObject(),L"hwnd"));
    Put(command, L"target", static_cast<double>(target));
    Put(command, L"destination", destination);
    auto rect = rows[index].rect;auto compound=CompoundOwner(entries[index]);if(!dock&&Str(entries[index],L"type")!=L"Tray"&&!compound.empty())for(auto const &r:rows)if(r.id==compound+L":parent"){rect=r.rect;break;}
    Put(command, L"x", static_cast<double>(full.left + (dock?rect.right:(rect.left+rect.right)/2) * dpi / 96));
    auto side=Str(settings,L"position");float margin=static_cast<float>(Num(settings,L"margin"))*dpi/96;
    Put(command,L"x",static_cast<double>(std::lround(full.left+(rect.left+rect.right)*dpi/192)));
    Put(command,L"y",static_cast<double>(std::lround(side==L"Bottom"?full.top-margin:full.bottom+margin)));
    if(dock&&Vertical()){Put(command,L"x",static_cast<double>(std::lround(side==L"Left"?full.right+margin:full.left-margin)));Put(command,L"y",static_cast<double>(std::lround(full.top+(rect.top+rect.bottom)*dpi/192)));}
    auto entry = entries[index];
    uint64_t pinToken=0;
    if(verb==L"activate"&&IsDockPin(entry)&&!Bool(data,L"dockPinDisplayChoice")){
        bool targetPinned=!shell.DockPinValue(monitorDockPinned);
        pinToken=++shell.dockPinSequence;
        shell.pendingDockPin=NativeShell::DockPinChange{pinToken,targetPinned};
        Put(command,L"dockPinToken",static_cast<double>(pinToken));
        command.Insert(L"dockPinTarget",JsonValue::CreateBooleanValue(targetPinned));
    }
    if(verb==L"activate"&&Str(entry,L"nativeModule")==L"magic.ai-web"){
        Put(command,L"aiWebBar",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
        Put(command,L"aiWebEdge",side);
    }
    // Some tray clients open menus on left/double/middle click too. Arm before
    // dispatch, using the same physical anchor sent to the real tray callback.
    if(!dock&&Str(entry,L"type")==L"Tray"&&(verb==L"activate"||verb==L"double"||verb==L"context"||verb==L"middle")){
        POINT trigger{static_cast<LONG>(Num(command,L"x")),static_cast<LONG>(Num(command,L"y"))};
        auto &menu=TrayMenuAnchor();
        if(menu.Arm(reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(entry,L"ownerHwnd"))),trigger,side==L"Bottom",full,hwnd,
                    NativeTrayMenuAnchor::Source::Bar,verb==L"context",Bool(entry,L"lowerMenu"))){
            Put(command,L"x",static_cast<double>(menu.callbackPoint.x));Put(command,L"y",static_cast<double>(menu.callbackPoint.y));
        }
    }
    auto focused = reinterpret_cast<UINT_PTR>(GetForegroundWindow());
    bool was = false;
    if (entry.HasKey(L"windows"))
        for (auto const &value : entry.GetNamedArray(L"windows"))
            if (static_cast<UINT_PTR>(Num(value.GetObject(), L"hwnd")) == focused)
                was = true;
    command.Insert(L"wasFocused", JsonValue::CreateBooleanValue(was));
    JsonObject request;
    Put(request, L"op", std::wstring(L"shell-command"));
    Put(request, L"window", static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
    request.Insert(L"command", command);
    auto state=life;
    auto send=[state,request,application=&app,pinToken,host=static_cast<DWORD>(Num(data,L"hostPid")),passive]{
        if(application->stopping)return;
        if(!passive)AllowSetForegroundWindow(host);
        application->Request(request,[state,application,pinToken](JsonObject const &response){
            bool ok=Bool(response,L"ok");
            if(pinToken&&!ok&&application->shell)application->shell->DockPinResult(pinToken);
            if(!state->owner)return;
            JsonObject detail;
            detail.Insert(L"ok",JsonValue::CreateBooleanValue(ok));
            Put(detail,L"kind",state->owner->kind);
            if(!ok)Put(detail,L"error",Str(response,L"error"));
            state->owner->app.Telemetry(L"shell-command-result",detail);
        });
    };
    bool windowAction=verb==L"activate"||verb==L"focus"||verb==L"restore"||verb==L"minimize";
    if(dock&&shell.captionClose&&target&&windowAction&&Str(entry,L"type")==L"AppOrFile"){
        auto &motion=*shell.captionClose;
        auto windows=entry.GetNamedArray(L"windows",JsonArray{});
        auto source=reinterpret_cast<HWND>(static_cast<INT_PTR>(target));
        bool offered=false;
        for(auto const &value:windows)
            if(static_cast<long long>(Num(value.GetObject(),L"hwnd"))==target){offered=true;break;}
        if(offered&&IsWindow(source)){
            auto point=shell.stage?shell.stage->MotionAnchor(source):std::nullopt;
            if(!point)point=MotionAnchor(index);
            if(IsIconic(source)&&verb!=L"minimize"){
                if(point&&motion.DockRestore(source,*point,send))return;
            }else if(!IsIconic(source)&&(verb==L"minimize"||(verb==L"activate"&&windows.Size()==1&&source==GetForegroundWindow()))){
                if(point&&motion.DockMinimize(source,*point,send))return;
            }
            motion.Interrupt(source);
        }
    }
    send();
    if(pinToken)shell.RedrawDockPin();
}
inline void NativeBar::Activate(int index)
{
    if(index>=0&&index<static_cast<int>(entries.size())&&Str(entries[index],L"type")==L"Recovery"){OpenDesktopRecovery(app,hwnd);return;}
    if(index>=0&&index<static_cast<int>(entries.size())&&Str(entries[index],L"type")==L"Music"){Send(index);return;}
    if(index>=0&&index<static_cast<int>(entries.size())&&Str(entries[index],L"type")==L"Media"){if(Bool(entries[index],L"hasPlayer"))Send(index,L"open-source");return;}
    if(index>=0&&index<static_cast<int>(entries.size())&&Bool(entries[index],L"corner")){SendBar(L"show-desktop");return;}
    if(index>=0&&index<static_cast<int>(entries.size())&&Str(entries[index],L"type")==L"Separator")return;
    if(dock&&index>=0&&index<static_cast<int>(entries.size())){
        bool previewForItem=shell.PreviewFor(*this,index);
        bool hasGroup=entries[index].HasKey(L"windows")&&entries[index].GetNamedArray(L"windows").Size()>1;
        if(hasGroup||(previewForItem&&shell.ClickPreviewOpen(this))){
            KillTimer(hwnd,94);
            KillTimer(hwnd,DockPreviewTimer);
            if(previewForItem&&(shell.ClickPreviewOpen(this)||!entries[index].HasKey(L"dockMedia")))shell.HidePreview(this);
            else shell.ShowPreview(*this,index,true);
            return;
        }
    }
    if(!dock&&index>=0&&index<static_cast<int>(entries.size())&&Bool(entries[index],L"passive"))return;
    if(dock)shell.HidePreview(this);
    Send(index);
}
inline void NativeBar::SendBar(std::wstring const &verb,std::wstring const &destination,int item,JsonObject slot)
{
    if(item>=0){Send(item,verb,0,destination);return;}
    AllowSetForegroundWindow(static_cast<DWORD>(Num(data,L"hostPid")));app.inputEpoch++;
    JsonObject command,request;Put(command,L"id",std::wstring(dock?L"bar:dock":L"bar:toolbar"));Put(command,L"verb",verb);Put(command,L"destination",destination);
    if(slot)command.Insert(L"toolbarSlot",slot);
    Put(request,L"op",std::wstring(L"shell-command"));Put(request,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));request.Insert(L"command",command);app.Request(request);
}
inline void NativeBar::Menu(int index,bool refresh,std::optional<POINT> client)
{
    if(index>=0&&index<static_cast<int>(entries.size())&&(Str(entries[index],L"type")==L"Recovery"||Str(entries[index],L"key")==L"@magic/recovery-separator"))return;
    bool valid=index>=0&&index<static_cast<int>(entries.size());
    if(valid&&!dock&&(rows[index].control==L"corner"||rows[index].control==L"bar-separator"))valid=false;
    if(valid&&!dock&&Str(entries[index],L"type")==L"Tray"){
        Send(index,L"context");return;
    }
    auto item=valid?entries[index]:JsonObject{};
    if(valid&&!dock&&Str(item,L"type")==L"Extension"&&Bool(item,L"extensionGranted")){
        POINT point{};GetCursorPos(&point);ScreenToClient(hwnd,&point);auto action=ExtensionActionAt(index,(point.x*96/dpi)-contentX-rows[index].rect.left,true);
        if(!action.empty()){Send(index,L"extension-action",0,action);return;}
    }
    if(valid&&dock&&Str(item,L"nativeModule")==L"magic.recycle"){RecycleMenu(index);return;}
    auto slot=client&&!dock?ToolbarSlot(client->x):JsonObject{nullptr};
    const auto epoch=++toolbarMenuEpoch;
    struct Command {std::wstring verb,destination;int item;bool checked=false;};
    std::map<std::wstring,Command> actions;std::map<std::wstring,std::wstring> menuIcons;
    JsonArray values;
    unsigned next=0;
    auto add=[&](JsonArray const &parent,std::wstring label,std::wstring verb,std::wstring destination=L"",bool local=false,std::wstring control=L"",std::wstring detail=L""){
        JsonObject row;auto id=L"bar-menu-"+std::to_wstring(++next);
        Put(row,L"id",id);Put(row,L"label",label);Put(row,L"control",control);Put(row,L"detail",detail);
        row.Insert(L"enabled",JsonValue::CreateBooleanValue(true));parent.Append(row);
        actions[id]={verb,destination,local?index:-1};menuIcons[id]=detail;return row;
    };
    auto separator=[&](JsonArray const &parent){JsonObject row;Put(row,L"control",std::wstring(L"separator"));parent.Append(row);};
    std::wstring headerId;
    if(valid&&dock&&Str(item,L"type")==L"AppOrFile"){
        if(!refresh)Send(index,L"jump-prefetch");
        auto title=add(values,Str(item,L"label"),L"launch",L"",true,L"header",L"open");headerId=Str(title,L"id");
        auto addJumpGroup=[&](wchar_t const* key,wchar_t const* label,wchar_t const* icon){
            auto entries=item.GetNamedArray(key,JsonArray{});if(!entries.Size())return;
            auto heading=add(values,label,L"",L"",false,L"header");heading.Insert(L"enabled",JsonValue::CreateBooleanValue(false));
            for(auto const &entry:entries){auto row=entry.GetObject();add(values,Str(row,L"label"),L"jump-open",Str(row,L"id"),true,L"",icon);}
            separator(values);
        };
        addJumpGroup(L"jumpPinned",L"已固定",L"folder");
        addJumpGroup(L"jumpFrequent",L"常用",L"folder");
        addJumpGroup(L"jumpRecent",L"最近",L"file");
        addJumpGroup(L"jumpTasks",L"任务",L"open");
        if(!Bool(item,L"preventPinning")){
            add(values,BarText(Bool(item,L"pinned")?L"app_menu.unpin":L"app_menu.pin"),Bool(item,L"pinned")?L"unpin":L"pin",L"",true,L"",Bool(item,L"pinned")?L"RiUnpinLine":L"RiPushpinLine");separator(values);
        }
        add(values,BarText(L"app_menu.open_file_location"),L"open-location",L"",true,L"",L"MdOutlineMyLocation");
        add(values,BarText(L"app_menu.run_as"),L"runas",L"",true,L"",L"MdOutlineAdminPanelSettings");
        add(values,BarText(L"app_menu.edit_app_icon"),L"edit-icon",L"",true,L"",L"RiEditBoxLine");
        auto windows=item.GetNamedArray(L"windows",JsonArray{});
        if(windows.Size()){separator(values);if(Bool(data,L"devTools"))add(values,BarText(L"app_menu.copy_handles"),L"copy-handles",L"",true,L"",L"AiOutlineCopy");add(values,BarText(windows.Size()>1?L"app_menu.close_multiple":L"app_menu.close"),L"close",L"",true,L"danger",L"BiWindowClose");if(Bool(settings,L"showEndTask"))add(values,BarText(windows.Size()>1?L"app_menu.kill_multiple":L"app_menu.kill"),L"kill",L"",true,L"danger",L"MdOutlineDangerous");}
    }else if(valid&&dock&&(Str(item,L"type")==L"Media"||Str(item,L"type")==L"Plugin"||Str(item,L"type")==L"Separator")&&!Bool(item,L"automaticRunningSeparator")&&!rows[index].id.starts_with(L"@boundary:")){
        if(Str(item,L"plugin")==L"@default/weg-start-menu"){
            for(auto const &entry:NativeWindowsQuickLinkRows){
                if(!*entry.destination){separator(values);continue;}
                if(std::wstring_view(entry.destination)==L"power-menu"){
                    JsonArray children;for(auto const &child:NativeWindowsQuickLinkPowerRows)add(children,child.label,L"windows-quick-link",child.destination,true,L"",child.icon);
                    auto row=add(values,entry.label,L"",L"",true,L"submenu",entry.icon);row.Insert(L"children",children);
                }else add(values,entry.label,L"windows-quick-link",entry.destination,true,L"",entry.icon);
            }
            separator(values);
            JsonArray controls;
            add(controls,BarText(L"context_menu.edit_icon"),L"edit-custom-icon",L"",true,L"",L"RiEditBoxLine");
            add(controls,BarText(L"context_menu.remove_module"),L"remove",L"",true,L"",L"CgExtensionRemove");
            auto moduleSettings=add(values,L"模块设置",L"",L"",true,L"submenu",L"settings");moduleSettings.Insert(L"children",controls);
        }else{
        if(Str(item,L"plugin")==L"@default/weg-trash-bin"){add(values,BarText(L"trash_bin.empty_bin"),L"empty-bin",L"",true,L"",L"FaRegTrashAlt");separator(values);}
        if(Str(item,L"type")==L"Plugin"&&(Str(item,L"plugin")==L"@default/weg-start-menu"||Str(item,L"plugin")==L"@default/weg-show-desktop"||Str(item,L"plugin")==L"@default/weg-trash-bin")){add(values,BarText(L"context_menu.edit_icon"),L"edit-custom-icon",L"",true,L"",L"RiEditBoxLine");separator(values);}
        add(values,BarText(Str(item,L"type")==L"Separator"?L"context_menu.remove_separator":L"context_menu.remove_module"),L"remove",L"",true,L"",L"CgExtensionRemove");
        }
    }else if(valid&&!dock&&!slot){add(values,BarText(L"context_menu.remove"),L"remove",L"",true,L"",L"CgExtensionRemove");
    }else{
        if(valid&&!dock){add(values,BarText(L"context_menu.remove"),L"remove",L"",true,L"",L"CgExtensionRemove");separator(values);}
        JsonArray modules;
        if(!dock){add(modules,BarText(L"context_menu.restore"),L"restore",L"",false,L"",L"module-menu:restore");separator(modules);}
        auto moduleValues=data.TryLookup(dock?L"dockModules":L"toolbarModules");
        std::vector<JsonObject> sortedModules;if(moduleValues&&moduleValues.ValueType()==JsonValueType::Array)for(auto const &v:moduleValues.GetArray())sortedModules.push_back(v.GetObject());
        std::stable_sort(sortedModules.begin(),sortedModules.end(),[](auto const &a,auto const &b){auto x=Str(a,L"label"),y=Str(b,L"label");return CompareStringEx(LOCALE_NAME_USER_DEFAULT,SORT_DIGITSASNUMBERS,x.c_str(),static_cast<int>(x.size()),y.c_str(),static_cast<int>(y.size()),nullptr,nullptr,0)==CSTR_LESS_THAN;});
        for(auto const &v:sortedModules){
            auto module=v;bool checked=false;auto groups=data.GetNamedObject(dock?L"dock":L"toolbar");
            for(auto const *g:{L"left",L"center",L"right"})for(auto const &entry:groups.GetNamedArray(g)){
                auto row=entry.GetObject();checked|=dock?(Str(module,L"id")==L"@magic/media"?Str(row,L"type")==L"Media":(Str(row,L"nativeModule")==Str(module,L"id")||Str(row,L"plugin")==Str(module,L"id"))):(Str(row,L"id")==L"toolbar:"+Str(module,L"id")||Str(row,L"nativeModule")==Str(module,L"id"));
            }
            auto row=add(modules,Str(module,L"label"),module.HasKey(L"extensionId")?L"toggle-extension":Str(module,L"id")==L"@magic/media"?L"toggle-media":L"toggle-module",module.HasKey(L"extensionId")?Str(module,L"extensionId"):Str(module,L"id"),false,L"",Str(module,L"icon"));if(module.HasKey(L"extensionId"))checked=Bool(module,L"extensionEnabled");row.Insert(L"checked",JsonValue::CreateBooleanValue(checked));
            actions.at(Str(row,L"id")).checked=checked;
        }
        auto module=add(values,BarText(dock?L"taskbar_menu.modules":L"context_menu.modules"),L"",L"",false,L"submenu",L"CgExtensionAdd");module.Insert(L"children",modules);
        if(dock){
            separator(values);add(values,BarText(L"taskbar_menu.add_file"),L"pin-file",L"",false,L"",L"RiFileAddLine");
            POINT cursor{};GetCursorPos(&cursor);ScreenToClient(hwnd,&cursor);float axis=(Vertical()?cursor.y:cursor.x)*96/dpi-(Vertical()?contentY:contentX),best=FLT_MAX;std::wstring destination;
            for(size_t i=0;i<rows.size();++i){auto const &r=rows[i];if(r.control==L"drag-ghost"||r.offscreen||Str(entries[i],L"type")==L"Uac")continue;float center=Vertical()?(r.rect.top+r.rect.bottom)/2:(r.rect.left+r.rect.right)/2,distance=std::abs(axis-center);
                if(distance<best){best=distance;auto key=Str(entries[i],L"commandId");if(key.empty())key=Str(entries[i],L"key");destination=(axis>center?L"after:":L"before:")+key;}}
            add(values,BarText(L"taskbar_menu.add_separator"),L"separator",destination,false,L"",Vertical()?L"LuSeparatorHorizontal":L"LuSeparatorVertical");separator(values);
        }
        if(!dock)separator(values);
        bool locked=!Bool(data,dock?L"reorderDock":L"reorderToolbar");
        auto lock=add(values,BarText(locked?L"context_menu.reorder_enable":L"context_menu.reorder_disable"),L"lock",L"",false,L"",dock?(locked?L"CgLockUnlock":L"CgLock"):(locked?L"VscUnlock":L"VscLock"));
        add(values,BarText(dock?L"taskbar_menu.task_manager":L"context_menu.task_manager"),L"task-manager",L"",false,L"",L"PiChartLineFill");
        if(Str(data,L"providerProtocol")==L"Magic.System.Native/1")add(values,L"临时显示Windows任务栏",L"windows-authorization",L"",false,L"",L"MdOutlineAdminPanelSettings");
        for(auto const &entry:NativeBarSettingsEntries)add(values,entry.label,entry.verb,L"",false,L"",entry.icon);

    }
    HideBarTooltip();KillTimer(hwnd,94);shell.HidePreview(this);
    POINT point{};
    if(client&&!dock){point=*client;ClientToScreen(hwnd,&point);}else GetCursorPos(&point);
    auto state=life;auto &menus=Menus(app);
    auto itemKey=valid?rows[index].id:L"";
    auto choose=[state,actions,itemKey,slot,epoch,owner=hwnd,scale=dpi,bounds=full](size_t,std::wstring const &id){
        if(!state->owner||!actions.contains(id))return;
        auto &bar=*static_cast<NativeBar*>(state->owner);
        if(slot&&(!bar.menuOpen||bar.toolbarMenuEpoch!=epoch))return;
        auto action=actions.at(id);Menus(bar.app).Close(false);
        if(!state->owner)return;
        bar.menuOpen=false;
        JsonObject placement{nullptr};
        if(slot&&(action.verb==L"toggle-module"||action.verb==L"toggle-media"||action.verb==L"toggle-extension")){
            if(bar.hwnd!=owner||bar.monitor!=Str(slot,L"monitor")||bar.dpi!=scale||!EqualRect(&bar.full,&bounds)){
                bar.ScheduleHide();return;
            }
            placement=slot;
            placement.Insert(L"checked",JsonValue::CreateBooleanValue(action.checked));
        }
        if(action.item>=0){
            auto found=std::find_if(bar.rows.begin(),bar.rows.end(),[&](auto const &row){return row.id==itemKey;});
            if(found==bar.rows.end()){bar.ScheduleHide();return;}
            action.item=static_cast<int>(found-bar.rows.begin());
        }
        if(action.verb==L"focus")bar.Send(action.item,action.verb,_wcstoi64(action.destination.c_str(),nullptr,10));
        else bar.SendBar(action.verb,action.destination,action.item,placement);
        bar.ScheduleHide();
    };
    if(refresh)menus.choose=choose;
    else menus.Begin(point,L"toolbar",choose,[state](){if(state->owner){auto bar=static_cast<NativeBar*>(state->owner);bar->menuOpen=false;bar->menuItemKey.clear();bar->ScheduleHide();}});
    menuItemKey=valid&&dock&&Str(item,L"type")==L"AppOrFile"?itemKey:L"";menuJumpStamp=menuItemKey.empty()?L"":JumpStamp(item);
    auto key=valid?Str(item,L"key"):L"";
    menus.icon=[state,key,headerId,menuIcons](ID2D1DeviceContext *c,std::wstring const &id,D2D1_RECT_F rect){
        if(!state->owner)return false;
        auto bar=static_cast<NativeBar*>(state->owner);
        if(auto glyph=menuIcons.find(id);glyph!=menuIcons.end()&&!glyph->second.empty()&&bar->toolbarSvg.Draw(c,glyph->second,rect,Preview70Theme{bar->dark}.Muted()))return true;
        if(id!=headerId||headerId.empty())return false;
        auto &icons=static_cast<NativeBar*>(state->owner)->shell.icons;auto found=icons.find(key);if(found==icons.end())return false;
        NativeRasterIcon(c,found->second.bitmap.get(),rect);return true;
    };
    if(!dock){menus.rootAlignX=L"Center";menus.rootAlignY=Str(settings,L"position")==L"Bottom"?L"End":L"Start";}
    if(dock){auto side=Str(settings,L"position");menus.rootAlignX=side==L"Left"?L"Start":side==L"Right"?L"End":L"Center";menus.rootAlignY=side==L"Top"?L"Start":side==L"Bottom"?L"End":L"Center";
        menus.barSide=side.empty()?L"Bottom":side;
        menus.barBoundary=side==L"Top"?full.bottom:side==L"Left"?full.right:side==L"Right"?full.left:full.top;
        if(side==L"Top")menus.origin.y=full.bottom;
        else if(side==L"Left")menus.origin.x=full.right;
        else if(side==L"Right"){menus.origin.x=full.left;menus.rootAlignX=L"End";}
        else {menus.origin.y=full.top;menus.rootAlignY=L"End";}
    }
    if(app.popup)app.popup->Hide();
    menuOpen=true;
    if(dock&&!refresh){
        KillTimer(hwnd,100);
        DockPointerLeft(false);
    }
    if(refresh)menus.ReplaceRoot(values);else menus.Show(0,values);
}
inline void NativeBar::ShowBarTooltip(){
    if(edge||!visible||barDrag||menuOpen||focus<0||focus>=static_cast<int>(entries.size()))return;
    bool application=dock&&Str(entries[focus],L"type")==L"AppOrFile";
    if(Str(entries[focus],L"nativeModule")==L"magic.ai-web")return;
    bool oneLine=dock||Bool(entries[focus],L"corner");
    auto text=Str(entries[focus],L"tooltip");if(text.empty()&&dock)text=rows[focus].label;if(text.empty())return;
    if(oneLine&&!application&&!NativeDockStatusModule(Str(entries[focus],L"nativeModule")))text=NativeDockTooltipText(text);
    POINT cursor{};GetCursorPos(&cursor);float scale=dpi/96;auto side=Str(settings,L"position");int margin=static_cast<int>(Num(settings,L"margin")*scale);
    int x=cursor.x,y=side==L"Bottom"?full.top-margin:full.bottom+margin;
    if(dock&&side==L"Left"){x=full.right+margin;y=cursor.y;}else if(dock&&side==L"Right"){x=full.left-margin;y=cursor.y;}
    if(dock){
        auto r=VisualRowBounds(focus);
        if(Vertical()){
            x=full.left+static_cast<int>((side==L"Left"?r.right:r.left)*scale)+(side==L"Left"?margin+4:-margin-4);
            y=full.top+static_cast<int>((r.top+r.bottom)*scale/2);
        }else{
            x=full.left+static_cast<int>((r.left+r.right)*scale/2);
            y=full.top+static_cast<int>((side==L"Bottom"?r.top:r.bottom)*scale)+(side==L"Bottom"?-margin-4:margin+4);
        }
    }
    JsonObject packet,payload,data,position;Put(packet,L"kind",std::wstring(L"@magic/bar-tooltip"));Put(packet,L"token",std::wstring(L"local-tooltip"));Put(position,L"x",x);Put(position,L"y",y);payload.Insert(L"desiredPosition",position);
    Put(payload,L"alignX",dock&&side==L"Left"?std::wstring(L"Start"):dock&&side==L"Right"?std::wstring(L"End"):std::wstring(L"Center"));Put(payload,L"alignY",dock&&Vertical()?std::wstring(L"Center"):side==L"Bottom"?std::wstring(L"End"):std::wstring(L"Start"));
    Put(data,L"text",text);data.Insert(L"appTooltip",JsonValue::CreateBooleanValue(application));data.Insert(L"oneLine",JsonValue::CreateBooleanValue(oneLine));data.Insert(L"dark",JsonValue::CreateBooleanValue(dark));data.Insert(L"rows",JsonArray{});packet.Insert(L"payload",payload);packet.Insert(L"data",data);packet.Insert(L"account",JsonObject{});
    if(!nativeTooltip)nativeTooltip=std::make_unique<NativePopup>(app);if(nativeTooltip->visible)nativeTooltip->Hide(false);nativeTooltip->Show(packet);
}
inline bool NativeBar::HeldForWindowsStart() const {
    return shell.windowsStartMonitor &&
        MonitorFromRect(&full, MONITOR_DEFAULTTONULL) == shell.windowsStartMonitor;
}
inline bool NativeBar::SuppressFullscreen(bool pointerSample){
    if(dock&&taskbarSuppressed)return true;
    if(dock&&hwnd&&GetWindow(hwnd,GW_OWNER)&&GetPropW(GetWindow(hwnd,GW_OWNER),L"Magic.GridDock")==hwnd){
        fullscreenSuppressed=false;return false;
    }
    if(!dock||HeldForWindowsStart())return false;
    auto now=NativeInteractionMotion::DockHoverNow();
    auto foreground=GetForegroundWindow();
    if(pointerSample&&foreground==fullscreenSampleOwner&&now-fullscreenSampleAt<16)return fullscreenSuppressed;
    fullscreenSampleOwner=foreground;
    fullscreenSampleAt=now;
    if(!ForegroundFullscreen()){fullscreenSuppressed=false;return false;}
    fullscreenSuppressed=true;
    RetractDock();
    return true;
}
inline void NativeBar::RetractDock(bool temporaryTaskbar){
    CancelTrayHover();
    if(!hwnd||(!visible&&!IsWindowVisible(hwnd)))return;
    if(temporaryTaskbar)ShowWindow(hwnd,SW_HIDE);
    if(barDrag)EndToolbarDrag(false);
    for(UINT_PTR timer:std::initializer_list<UINT_PTR>{91,92,93,94,97,98,99,100,101,102,105,DockPreviewTimer,DockBodyTimer,NativeToolbarContrast::Timer})KillTimer(hwnd,timer);
    showPending=hidePending=hidingToolbar=edgePointerWatch=false;down=-1;downId.clear();pointerId=0;touchPrimary=false;
    if(GetCapture()==hwnd)ReleaseCapture();
    if(menuOpen){Menus(app).Close(false);menuOpen=false;}
    HideBarTooltip();ClearDockHover();shell.HidePreview(this);ResetBarDissolve();ResetDockBodyMotion();
    visible=false;
    if(temporaryTaskbar){dockMouseTracking=false;dropId.clear();dropRows.clear();dropUntil=0;dockBackdropDirty=true;return;}
    edge=true;ShowWindow(hwnd,SW_HIDE);Release();
}
inline void NativeBar::ScheduleToolbarAutoHide(){
    if(gridSuppressed||sessionLocked||!visible||toolbarOccluded)return;
    if(HeldForWindowsStart()||!toolbarMaximizedWindow){Reveal();return;}
    POINT cursor{};
    const bool hasCursor=GetCursorPos(&cursor)!=FALSE;
    const bool held=BarInteractionHeld()||Bool(data,L"workspaceSwitching")||
        (hasCursor&&PointerKeepsOpen(cursor));
    if(hasCursor)WatchEdgePointer(cursor);
    if(held||edge){KillTimer(hwnd,92);hidePending=false;}
    else{
        UINT delay=NativeToolbarHideDelay(app.model.preferences,settings);
        if(!hidePending||delay!=scheduledToolbarHideDelay){
            if(hidePending)KillTimer(hwnd,92);
            hidePending=SetTimer(hwnd,92,delay,nullptr)!=0;
            scheduledToolbarHideDelay=delay;
        }
    }
}

inline void NativeBar::ScheduleHide()
{
    if(ToolbarAutoHide()){ScheduleToolbarAutoHide();return;}
    if(gridSuppressed||taskbarSuppressed||sessionLocked||HeldForWindowsStart()||(dock&&SuppressFullscreen()))return;
    if (BarInteractionHeld() || attentionReveal || KeepsVisible()){
        if(hwnd)KillTimer(hwnd,92);hidePending=false;
        if(KeepsVisible())Reveal();return;
    }
    bool overlap = Str(settings, L"hideMode") == L"Always";
    if(Bool(data,L"workspaceSwitching")){KillTimer(hwnd,92);hidePending=false;return;}
    if(dock&&std::any_of(entries.begin(),entries.end(),[](auto const &e){return Str(e,L"type")==L"Uac";})){KillTimer(hwnd,92);hidePending=false;Reveal();return;}
    auto focused = data.GetNamedObject(L"focused");
    auto value = focused.TryLookup(L"rect");
    DWORD pid=0;HWND active=dock?GetForegroundWindow():reinterpret_cast<HWND>(static_cast<INT_PTR>(Num(focused,L"hwnd")));
    DWORD thread=GetWindowThreadProcessId(active,&pid);wchar_t windowClass[80]{};int classLength=GetClassNameW(active,windowClass,80);
    if(dock&&Str(settings,L"hideMode")!=L"Always"&&(!active||!thread||!pid||!classLength)){
        // An unreadable/transient foreground is not a desktop activation or
        // evidence of no overlap. Keep the current edge/body without a new wait.
        KillTimer(hwnd,92);hidePending=false;return;
    }
    bool application=pid&&pid!=GetCurrentProcessId()&&pid!=static_cast<DWORD>(Num(data,L"hostPid"))&&wcscmp(windowClass,L"Progman")&&wcscmp(windowClass,L"WorkerW")&&wcscmp(windowClass,L"Shell_TrayWnd");
    if (!dock&&application&&value && value.ValueType() == JsonValueType::Object)
    {
        auto rect = value.GetObject();
        overlap = overlap || (Num(rect, L"left") < full.right && Num(rect, L"right") > full.left &&
                              Num(rect, L"top") < full.bottom && Num(rect, L"bottom") > full.top);
    }
    if(dock&&application&&Str(settings,L"hideMode")!=L"Always"){
        // The projection legitimately has no focused row for auxiliary/Shell
        // windows. That is not evidence that existing applications stopped
        // covering the Dock. Keep the real-foreground desktop policy above,
        // but do not gate application overlap on projected focus membership.
        for(auto const &v:data.GetNamedArray(L"appWindows",JsonArray{})){auto w=v.GetObject();if(Str(w,L"monitor")!=monitor||Bool(w,L"isIconic"))continue;auto rect=ShellObject(w,L"rect");overlap|=Num(rect,L"left")<full.right&&Num(rect,L"right")>full.left&&Num(rect,L"top")<full.bottom&&Num(rect,L"bottom")>full.top;}
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    WatchEdgePointer(cursor);
    if (overlap && !PointerKeepsOpen(cursor)){
        if(!edge&&!hidePending)hidePending=SetTimer(hwnd,92,static_cast<UINT>(std::clamp(Num(settings,L"delayToHide",800),1.0,5000.0)),nullptr)!=0;
    }else {KillTimer(hwnd,92);hidePending=false;if(!overlap)Reveal();}
}
inline void NativeBar::FlushDragInput()
{
    if(replayingDragInput||NativeRenderScope::busy||deferredDragInput.empty())return;
    HWND window=hwnd;replayingDragInput=true;
    auto batch=std::exchange(deferredDragInput,{});
    for(auto const &input:batch){
        HandleMessage(window,input.message,input.w,input.l,input.contact);
        if(reinterpret_cast<NativeBar*>(GetWindowLongPtrW(window,GWLP_USERDATA))!=this)return;
    }
    replayingDragInput=false;
}
inline LRESULT CALLBACK NativeBar::Proc(HWND window, UINT message, WPARAM w, LPARAM l)
{
    return HandleMessage(window,message,w,l,{});
}
inline LRESULT NativeBar::HandleMessage(HWND window,UINT message,WPARAM w,LPARAM l,std::optional<PointerContact> contact)
{
    auto self = reinterpret_cast<NativeBar *>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCCREATE)
    {
        self = static_cast<NativeBar *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd = window;
    }
    if (!self)
        return DefWindowProcW(window, message, w, l);
    try
    {
        if(self->dock&&self->taskbarSuppressed){
            if(message==WM_NCHITTEST)return HTTRANSPARENT;
            if((message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST)||IsPointerContact(message)||message==DockPointerMessage)return 0;
        }
        self->ObserveTrayHover(message,w);
        // WM_POINTER data expires when its dispatch returns. Capture only the
        // fields needed for replay and discard Windows' duplicate promoted mouse.
        if(IsPointerContact(message)&&!contact){
            POINTER_INFO info{};
            if(!GetPointerInfo(GET_POINTERID_WPARAM(w),&info)||info.pointerType==PT_MOUSE)return DefWindowProcW(window,message,w,l);
            contact=PointerContact{info.pointerType,info.ptPixelLocation};
        }
        bool mouseContact=message==WM_MOUSEMOVE||message==WM_LBUTTONUP||message==WM_LBUTTONDOWN||message==WM_LBUTTONDBLCLK;
        if(mouseContact&&!self->pointerDispatch&&!self->replayingDragInput&&(static_cast<DWORD>(GetMessageExtraInfo())&0xffffff00)==0xff515700)return 0;
        if(message==WM_NCHITTEST&&self->ToolbarAutoHide()&&self->ForegroundFullscreen()){
            if(NativeRenderScope::busy)self->shell.ScheduleGeometry();else self->HideForFullscreen();
            return HTTRANSPARENT;
        }
        if(message==WM_NCHITTEST&&self->ToolbarAutoHide()&&self->hidingToolbar){
            // Only the physical reveal row takes input during the retracting overlay.
            POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
            return self->OnToolbarRevealEdge(point)?HTCLIENT:HTTRANSPARENT;
        }
        if(NativeRenderScope::busy){
            // Timers remain registered until handled. A hit test must not hide
            // the Dock and release the visuals that the outer frame is painting.
            if(message==WM_TIMER)return 0;
            if(message==WM_NCHITTEST)return self->gridSuppressed||self->toolbarOccluded?HTTRANSPARENT:HTCLIENT;
            if(IsDragMessage(message,w)){
                self->DeferDragInput({message,w,l,contact});
                return 0;
            }
        }else if(IsDragMessage(message,w)&&!self->replayingDragInput&&!self->deferredDragInput.empty()){
            self->FlushDragInput();
            if(reinterpret_cast<NativeBar*>(GetWindowLongPtrW(window,GWLP_USERDATA))!=self)return 0;
        }
        if(message==WM_KEYDOWN)self->extensionPressId.clear();
        bool pointerInput=(message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST)||message==WM_POINTERDOWN||message==WM_POINTERUPDATE||message==WM_POINTERUP;
        if(self->dock&&(pointerInput||message==WM_NCHITTEST||message==WM_TIMER)&&
            self->SuppressFullscreen(message==WM_MOUSEMOVE||message==WM_NCHITTEST))return message==WM_NCHITTEST?HTTRANSPARENT:0;
        if(self->gridSuppressed&&message==WM_NCHITTEST)return HTTRANSPARENT;
        if(self->gridSuppressed&&((message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST)||message==WM_POINTERDOWN||message==WM_POINTERUPDATE||message==WM_POINTERUP))return 0;
        switch (message)
        {
        case DockPointerMessage:
            if(auto frames=self->dockPointerFrames;frames&&frames->generation==w){
                frames->queued=false;
                if(l){
                    self->dockPointerFrames.reset();
                    self->dockPointerClockRetryAt=NativeInteractionMotion::DockHoverNow()+2000;
                    self->dockPointerTimer=SetTimer(window,DockPointerTimer,15,nullptr)!=0;
                }
                self->TickDockPointer();
            }
            return 0;
        case WM_NCHITTEST:
            if(self->toolbarOccluded)return HTTRANSPARENT;
            if(self->dock&&!self->edge){POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(window,&point);float x=point.x*96/self->dpi,y=point.y*96/self->dpi;
                float radius=self->CornerRadius();
                if(!NativeContour::RoundedContains(self->DockHoverBody(),radius,x,y)&&self->Hit(x,y)<0)return HTTRANSPARENT;return HTCLIENT;}break;
        case NativeToolbarContrastWork::Message:self->FinishToolbarContrast(w);return 0;
        case WM_APP+21:
            if(w==ABN_POSCHANGED&&!self->positioningBar){self->reservationDirty=true;self->shell.ScheduleGeometry();}
            else if(w==ABN_FULLSCREENAPP){
                // Shell's full-screen notification is evidence that a framed
                // maximized game is presenting full-screen. Keep it bound to
                // that HWND; another app or monitor must not inherit the hint.
                self->fullscreenNoticeOwner=l?GetForegroundWindow():nullptr;
                NativeDesktopCornersChanged(self->app);
                self->shell.ScheduleGeometry();
            }
            return 0;
        case WM_WINDOWPOSCHANGED:
            if(self->reserved&&!self->positioningBar){
                // The resting Dock edge is the appbar position. Hover changes
                // only the transparent envelope used by the rendered icons.
                RECT rect=self->full;
                if(!self->dock)GetWindowRect(window,&rect);
                if(!EqualRect(&rect,&self->notifiedBar)){
                    self->notifiedBar=rect;
                    APPBARDATA bar{sizeof(bar)};bar.hWnd=window;
                    SHAppBarMessage(ABM_WINDOWPOSCHANGED,&bar);
                }
            }
            break;
        case WM_ACTIVATE:
            if(self->reserved){APPBARDATA bar{sizeof(bar)};bar.hWnd=window;bar.lParam=LOWORD(w)!=WA_INACTIVE;SHAppBarMessage(ABM_ACTIVATE,&bar);}break;
        case WM_DISPLAYCHANGE:
            if(self->dock)self->shell.windowMotionGeometryDirty=true;
            self->reservationDirty=true;self->shell.ScheduleGeometry();return 0;
        case WM_SHOWWINDOW:
            if(w){if(self->dock)self->InvalidateDockBackdrop();InvalidateRect(window,nullptr,FALSE);}return 0;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT: {
            PAINTSTRUCT p{};
            BeginPaint(window, &p);
            EndPaint(window, &p);
            if(self->themeRefreshPending){self->themeRefreshPending=false;Preview70Theme::Refresh();self->dark=Preview70Theme::systemDark;self->barInteraction.Release(self->toolbarRoot);if(self->hidingToolbar)self->FinishToolbarHide();}
            self->Draw();
            return 0;
        }
        case WM_POINTERDOWN:
        case WM_POINTERUPDATE:
        case WM_POINTERUP: {
            POINT point=contact->screen;ScreenToClient(window,&point);self->pointerDispatch=true;
            auto id=GET_POINTERID_WPARAM(w);
            if(message==WM_POINTERDOWN){self->pointerId=id;self->pointerKind=contact->type;self->contactPoint=point;self->pointerDownAt=GetTickCount64();self->pointerCancelled=false;self->touchPrimary=contact->type==PT_TOUCH;self->Reveal();Proc(window,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(point.x,point.y));SetTimer(window,98,contact->type==PT_TOUCH?250:200,nullptr);}
            else if(id==self->pointerId){if(message==WM_POINTERUP){KillTimer(window,98);self->pointerId=0;Proc(window,WM_LBUTTONUP,0,MAKELPARAM(point.x,point.y));}else {self->contactPoint=point;Proc(window,WM_MOUSEMOVE,MK_LBUTTON,MAKELPARAM(point.x,point.y));}}
            if(reinterpret_cast<NativeBar*>(GetWindowLongPtrW(window,GWLP_USERDATA))==self){
                self->pointerDispatch=false;
                if(message==WM_POINTERUP&&self->ToolbarAutoHide()){self->touchPrimary=false;self->ScheduleToolbarAutoHide();}
            }
            return 0;
        }
        case WM_POINTERCAPTURECHANGED:
            if(GET_POINTERID_WPARAM(w)==self->pointerId){
                self->pointerId=0;self->pointerCancelled=true;KillTimer(window,98);
                const bool autoHide=self->ToolbarAutoHide();
                if(autoHide)self->touchPrimary=false;
                if(self->barDrag)self->EndToolbarDrag(false);
                else{
                    if(self->down>=0&&self->down<static_cast<int>(self->entries.size())&&IsDockPin(self->entries[self->down])){
                        self->downId.clear();self->down=-1;
                        if(GetCapture()==window)ReleaseCapture();
                        self->Draw();
                    }
                    if(autoHide)self->ScheduleToolbarAutoHide();
                }
            }
            return 0;
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
    case WM_MOUSEMOVE:
        if(!self->pointerDispatch){self->pointerKind=PT_MOUSE;self->touchPrimary=false;}
        if(self->pointerKind!=PT_MOUSE&&!self->barDrag){float distance=std::hypot((GET_X_LPARAM(l)-self->downPoint.x)*96/self->dpi,(GET_Y_LPARAM(l)-self->downPoint.y)*96/self->dpi);auto delay=self->pointerKind==PT_TOUCH?250:200;
            if(GetTickCount64()-self->pointerDownAt<delay&&distance>(self->pointerKind==PT_TOUCH?5:10)){self->pointerCancelled=true;KillTimer(window,98);}
        }
        if(!self->pointerCancelled&&(self->pointerKind==PT_MOUSE||GetTickCount64()-self->pointerDownAt>=(self->pointerKind==PT_TOUCH?250:200))&&!self->downId.empty()&&(self->barDrag||std::hypot((GET_X_LPARAM(l)-self->downPoint.x)*96/self->dpi,(GET_Y_LPARAM(l)-self->downPoint.y)*96/self->dpi)>=5)){self->ToolbarDrag(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);if(self->barDrag)return 0;}
        {
            if(self->hidePending){KillTimer(window,92);self->hidePending=false;}
            if(!self->dock||!self->dockMouseTracking){
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
                bool tracking=TrackMouseEvent(&track)!=FALSE;
                if(self->dock)self->dockMouseTracking=tracking;
            }
            if(self->dockDissolve.Active())self->Reveal();
            if (self->edge)
            {
                if(!self->showPending)self->showPending=SetTimer(window,93,
                    static_cast<UINT>(std::clamp(Num(self->settings,L"delayToShow",100),1.0,5000.0)),nullptr)!=0;
                return 0;
            }
            if(self->dock&&self->pointerKind==PT_MOUSE&&!self->app.model.synthetic)
                self->QueueDockPointer({GET_X_LPARAM(l),GET_Y_LPARAM(l)});
            else self->UpdatePointerFeedback(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
            return 0;
        }
        case WM_MOUSELEAVE:
            self->CancelTrayHover();
            self->ResetVolumeWheel();
            if(self->dock){
                self->dockMouseTracking=false;
                POINT point{};bool hasCursor=GetCursorPos(&point)!=FALSE;
                // Reshaping the Dock can generate a leave while it still owns the pointer.
                if(!self->edge&&hasCursor&&WindowFromPoint(point)==window){
                    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
                    self->dockMouseTracking=TrackMouseEvent(&track)!=FALSE;
                    return 0;
                }
                self->DockPointerLeft(hasCursor&&!PtInRect(&self->full,point));
            }
            self->SyncBarInteraction(0,0,-1);self->HideBarTooltip();
            KillTimer(window, 94);
            KillTimer(window, 93);
            self->showPending=false;
            self->focus=-1;self->mediaHover=-1;
            if(!self->dock)self->Draw();
            if(self->dock&&self->menuOpen&&!self->shell.ClickPreviewOpen(self))SetTimer(window,DockPreviewTimer,250,nullptr);
            self->ScheduleHide();
            return 0;
        case WM_LBUTTONDBLCLK: {
            int hit=self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
            if(!self->dock&&hit>=0&&hit<static_cast<int>(self->entries.size())&&Str(self->entries[hit],L"type")==L"Tray"){
                // Mirror the tray popup's double-click contract. The following
                // button-up must not replay a second single-click activation.
                KillTimer(window,98);self->downId.clear();self->down=-1;self->mediaDown=-1;self->extensionPressId.clear();
                if(GetCapture()==window)ReleaseCapture();
                self->HideBarTooltip();self->Send(hit,L"double");self->Draw();return 0;
            }
            [[fallthrough]];
        }
        case WM_LBUTTONDOWN:
            self->CancelTrayHover();
            if(!self->pointerDispatch){self->pointerKind=PT_MOUSE;self->pointerCancelled=false;}self->HideBarTooltip();if(self->dockDissolve.Active())self->Reveal();
            self->down = self->Hit(GET_X_LPARAM(l) * 96 / self->dpi, GET_Y_LPARAM(l) * 96 / self->dpi);
            self->downId=self->down>=0?self->rows[self->down].id:L"";
            self->extensionPressId.clear();
            if(self->down>=0&&Str(self->entries[self->down],L"type")==L"Extension"){auto item=self->entries[self->down];self->extensionPressId=self->rows[self->down].id;self->extensionPressSession=Str(item,L"extensionSession");self->extensionPressRevision=Str(item,L"extensionRevision");self->extensionPressAction=self->ExtensionActionAt(self->down,GET_X_LPARAM(l)*96/self->dpi-self->contentX-self->rows[self->down].rect.left);}
            self->downPoint = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};self->mediaDown=self->MediaButtonAt(self->down,GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
            SetCapture(window);if(self->tooltip)SendMessageW(self->tooltip,TTM_POP,0,0);self->Draw();
            if(self->dock&&self->pointerKind==PT_MOUSE&&!self->downId.empty()&&Bool(self->data,L"reorderDock"))SetTimer(window,98,250,nullptr);
            return 0;
        case WM_LBUTTONUP: {
            KillTimer(window,98);
            if(self->barDrag){
                if(self->dragDockBoundary)
                    self->MoveToolbarDrag(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
                self->EndToolbarDrag(true);return 0;
            }
            auto pressedId=std::exchange(self->downId,L"");
            auto pressPoint=self->downPoint;
            ReleaseCapture();
            auto source=std::find_if(self->rows.begin(),self->rows.end(),[&](auto const&r){return !pressedId.empty()&&r.id==pressedId;});self->down=source==self->rows.end()?-1:static_cast<int>(source-self->rows.begin());
            int hit = self->Hit(GET_X_LPARAM(l) * 96 / self->dpi, GET_Y_LPARAM(l) * 96 / self->dpi);
            bool moved=std::hypot((GET_X_LPARAM(l)-pressPoint.x)*96/self->dpi,(GET_Y_LPARAM(l)-pressPoint.y)*96/self->dpi)>=5;
            JsonObject input;Put(input,L"kind",self->kind);input.Insert(L"pressed",JsonValue::CreateBooleanValue(self->down>=0));input.Insert(L"hit",JsonValue::CreateBooleanValue(hit>=0));input.Insert(L"moved",JsonValue::CreateBooleanValue(moved));self->app.Telemetry(L"shell-left-input",input);
            if (!self->pointerCancelled&&!moved&&hit == self->down){
                if(hit>=0&&(Str(self->entries[hit],L"type")==L"Media"||Str(self->entries[hit],L"type")==L"Music")){int button=self->MediaButtonAt(hit,GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);if(button>=0&&button==self->mediaDown)self->Send(hit,button==0?L"prev":button==1?L"play":L"next");else if(button<0&&self->mediaDown<0)self->Activate(hit);}
                else self->Activate(hit);
            }
            self->extensionPressId.clear();self->down=-1;self->mediaDown=-1;self->Draw();
            return 0;
        }
        case WM_CAPTURECHANGED:
            KillTimer(window,98);if(self->barDrag){self->EndToolbarDrag(false);return 0;}
            if(!self->downId.empty()){self->downId.clear();self->down=-1;self->Draw();}
            if(self->ToolbarAutoHide())self->ScheduleToolbarAutoHide();return 0;
        case WM_MOUSEWHEEL: {
            POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(window,&point);int hit=self->Hit(point.x*96/self->dpi,point.y*96/self->dpi);
            if(self->ToolbarVolumeWheel(hit,GET_WHEEL_DELTA_WPARAM(w)))return 0;
            if(hit>=0&&((!self->dock&&(Str(self->entries[hit],L"nativeModule")==L"magic.audio"||self->rows[hit].id==L"toolbar:@seelen/tb-media-popup"))||(self->dock&&CanonicalNativeBarPlugin(Str(self->entries[hit],L"plugin"))==L"@magic/dock-media-popup"))){if(GET_WHEEL_DELTA_WPARAM(w))self->Send(hit,GET_WHEEL_DELTA_WPARAM(w)>0?L"volume-up":L"volume-down");return 0;}
            if(self->dock||self->toolbarSequential){self->barScroll-=GET_WHEEL_DELTA_WPARAM(w)/120.f*(self->iconSize+self->gap)*2;self->Layout();self->Draw();self->shell.RequestIcons();}return 0;}
        case WM_MBUTTONUP: {
            int hit=self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
            if(self->dock&&hit>=0&&Str(self->entries[hit],L"type")==L"AppOrFile")self->Send(hit,Str(self->settings,L"middleClickAction")==L"CloseApp"?L"close-one":L"launch");
            else if(!self->dock&&hit>=0&&Str(self->entries[hit],L"type")==L"Tray")self->Send(hit,L"middle");
            return 0;}
        case WM_CONTEXTMENU:
            if(GET_X_LPARAM(l)==-1&&GET_Y_LPARAM(l)==-1)self->Menu(self->focus);return 0;
        case WM_RBUTTONUP:
            self->Menu(self->Hit(GET_X_LPARAM(l) * 96 / self->dpi, GET_Y_LPARAM(l) * 96 / self->dpi),
                       false,POINT{GET_X_LPARAM(l),GET_Y_LPARAM(l)});
            return 0;
        case WM_KEYDOWN:
            if(w==VK_ESCAPE){
                self->pointerCancelled=true;KillTimer(window,98);
                if(self->barDrag){self->EndToolbarDrag(false);return 0;}
                if(!self->downId.empty()){self->downId.clear();self->down=-1;self->Draw();}
                if(GetCapture()==window)ReleaseCapture();
                return 0;
            }
            self->Key(static_cast<UINT>(w));
            return 0;
        case WM_TIMER:
            if(w==DockPointerTimer){self->TickDockPointer();return 0;}
            if(w==NativeToolbarContrast::Timer){self->SampleToolbarContrast();return 0;}
            if(w==105){POINT point{};GetCursorPos(&point);bool keep=self->PointerKeepsOpen(point);self->WatchEdgePointer(point);if(!keep)self->ScheduleHide();return 0;}
            if(w==DockPreviewTimer){KillTimer(window,DockPreviewTimer);if(self->menuOpen&&!self->shell.ClickPreviewOpen(self)){if(self->shell.PreviewHasCursor())SetTimer(window,DockPreviewTimer,200,nullptr);else self->shell.HidePreview(self);}return 0;}
            if(w==DockBodyTimer){self->ResetDockBodyMotion();return 0;}
            if(w==102){KillTimer(window,102);if(self->barDrag)self->shell.PreviewToolbarOrder(*self,self->dragOrder);return 0;}
            if(w==NativeTrayHover::Timer){self->TickTrayHover();return 0;}
            if(w==100){KillTimer(window,100);self->ShowBarTooltip();return 0;}
            if(w==98){KillTimer(window,98);
                if(self->dock&&self->pointerKind==PT_MOUSE&&!self->pointerCancelled&&!self->downId.empty()&&GetCapture()==window&&(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
                    POINT p=self->downPoint,screen{};if(GetCursorPos(&screen)&&ScreenToClient(window,&screen))p=screen;self->ToolbarDrag(p.x*96/self->dpi,p.y*96/self->dpi);
                }else if(self->pointerId&&!self->pointerCancelled&&!self->downId.empty()){POINT p=self->contactPoint;float distance=std::hypot((p.x-self->downPoint.x)*96/self->dpi,(p.y-self->downPoint.y)*96/self->dpi);if(self->pointerKind==PT_TOUCH||distance>=5)self->ToolbarDrag(p.x*96/self->dpi,p.y*96/self->dpi);}return 0;}
            if(w==99){KillTimer(window,99);if(self->occlusionAnimating)self->FinishToolbarOcclusion();else self->FinishToolbarHide();return 0;}
            if(w==97){KillTimer(window,97);if(GetTickCount64()>=self->dropUntil){self->dropId.clear();self->dropRows.clear();self->dropUntil=0;}self->Draw();return 0;}
            if (w == 94)
            {
                KillTimer(window, 94);
                if(self->dock&&!self->barDrag&&!self->menuOpen&&self->focus>=0&&
                   self->focus<static_cast<int>(self->entries.size())&&Str(self->entries[self->focus],L"type")==L"AppOrFile"){
                    if(self->entries[self->focus].HasKey(L"dockMedia")&&!self->shell.ClickPreviewOpen())
                        self->shell.ShowPreview(*self,self->focus);
                    else self->Send(self->focus,L"jump-prefetch");
                }
            }
            else if (w == 91)
            {
                KillTimer(window, 91);
                if(!self->visible||self->edge)return 0;
                SYSTEMTIME now{};
                GetLocalTime(&now);
                if(!self->dock&&self->clockSeconds){
                    NativeRenderScope rendering(self->app.relay);
                    if(rendering){for(size_t i=0;i<self->entries.size()&&i<self->rows.size();++i)if(Bool(self->entries[i],L"clock"))self->rows[i].label=ToolbarClock(self->data);self->SyncToolbarVisuals();}
                }else{self->Layout();self->Draw();}
                self->ScheduleClock();
            }
            else if (w == 92)
            {
                const bool pending=self->hidePending;
                KillTimer(window, 92);
                self->hidePending=false;
                // KillTimer leaves already queued WM_TIMER messages intact.
                // A cancelled Dock hide must not start another hide/reveal cycle.
                if(self->dock&&!pending)return 0;
                POINT point{};GetCursorPos(&point);
                const bool autoHide=self->ToolbarAutoHide();
                if(!autoHide&&self->KeepsVisible())return 0;
                if(autoHide){
                    if(!self->toolbarMaximizedWindow||self->BarInteractionHeld()||Bool(self->data,L"workspaceSwitching"))return 0;
                    if(!self->ToolbarWindowNeedsSpace(self->toolbarMaximizedWindow,MonitorFromRect(&self->full,MONITOR_DEFAULTTONEAREST))){
                        self->shell.ScheduleGeometry();return 0;
                    }
                }
                if(!self->BarInteractionHeld()&&(autoHide||!self->shell.PreviewHasCursor())){
                    if(self->PointerKeepsOpen(point))self->WatchEdgePointer(point);
                    else self->Hide();
                }
            }
            else if (w == 93)
            {
                KillTimer(window, 93);
                self->showPending=false;
                POINT cursor{};RECT edgeRect{};GetCursorPos(&cursor);GetWindowRect(window,&edgeRect);
                if(self->ToolbarAutoHide()&&!self->edge)return 0;
                bool overEdge=self->ToolbarAutoHide()&&self->hidingToolbar
                    ?self->OnToolbarRevealEdge(cursor):PtInRect(&edgeRect,cursor);
                if(overEdge){self->Reveal();self->shell.RequestIcons();}
            }
            return 0;
        case WM_WTSSESSION_CHANGE:
            self->app.CheckGlassEnvironment();
            if (w == WTS_SESSION_LOCK)
            {
                self->sessionLocked=true;
                KillTimer(window,91);KillTimer(window,92);KillTimer(window,93);
                self->hidePending=self->showPending=false;
                ShowWindow(window, SW_HIDE);
                self->visible = false;
                self->HideBarTooltip();if(self->barDrag){self->barDrag=false;self->downId.clear();self->dragId.clear();self->shell.provisionalOrder.clear();self->shell.provisionalOwner=nullptr;if(GetCapture()==window)ReleaseCapture();}self->Release();
            }
            else if (w == WTS_SESSION_UNLOCK)
            {
                self->sessionLocked=false;
                if(self->ToolbarAutoHide()||self->taskbarSuppressed){self->shell.ScheduleGeometry();return 0;}
                self->visible = true;
                if(!self->gridSuppressed)ShowWindow(window, SW_SHOWNOACTIVATE);
                self->Draw();
                if (!self->dock)
                {
                    SYSTEMTIME now{};
                    GetLocalTime(&now);
                    self->ScheduleClock();
                }
            }
            return 0;
        case WM_NOTIFY:
            if (reinterpret_cast<NMHDR *>(l)->code == TTN_GETDISPINFOW)
            {
                auto info = reinterpret_cast<NMTTDISPINFOW *>(l);
                self->tooltipText = self->focus >= 0 ? (Str(self->entries[self->focus],L"tooltip").empty()?self->rows[self->focus].label:Str(self->entries[self->focus],L"tooltip")) : L"";
                info->lpszText = self->tooltipText.data();
                return 0;
            }
            break;
        case WM_GETOBJECT:
            if (static_cast<LONG>(l) == UiaRootObjectId && self->life)
            {
                auto provider = PopupProvider(self->life);
                auto result = UiaReturnRawElementProvider(window, w, l, provider);
                provider->Release();
                return result;
            }
            break;
        case WM_TIMECHANGE:self->Layout();self->ScheduleClock();self->Draw();return 0;
        case WM_THEMECHANGED:
        case WM_DWMCOLORIZATIONCOLORCHANGED:
        case WM_SETTINGCHANGE:
            self->app.CheckGlassEnvironment();
            if(message==WM_SETTINGCHANGE&&w!=SPI_SETWORKAREA&&self->primary&&!self->dock){JsonObject request;Put(request,L"op",std::wstring(L"user-avatar-refresh"));self->app.Request(request);}
            if(!self->dock&&w!=SPI_SETWORKAREA)self->RefreshToolbarInk();
            InvalidateNativeClockSeconds();self->clockConfiguration.clear();self->Layout();self->ScheduleClock();self->themeRefreshPending=true;InvalidateRect(window,nullptr,FALSE);if(message==WM_SETTINGCHANGE&&w==SPI_SETWORKAREA&&!self->positioningBar){self->reservationDirty=true;self->shell.ScheduleGeometry();}return 0;
        case WM_POWERBROADCAST:self->barInteraction.Release(self->toolbarRoot);if(self->hidingToolbar)self->FinishToolbarHide();self->ResetDockBodyMotion();if(!self->edge)self->PositionBar(SWP_NOACTIVATE);self->ClearDockHover();self->Draw();return TRUE;
        case WM_DPICHANGED:
            if(self->dock)self->shell.windowMotionGeometryDirty=true;
            self->pendingDpi=HIWORD(w);if(!self->dpiRefreshPending){self->dpiRefreshPending=true;self->app.QueueRenderWork();}
            self->reservationDirty=true;self->shell.ScheduleGeometry();
            return 0;
        case WM_DESTROY:
            self->ReportExtensions(true);WTSUnRegisterSessionNotification(window);
            KillTimer(window, 91);
            KillTimer(window, 92);
            KillTimer(window, 93);
            if (self->life)
                self->life->owner = nullptr;
            self->Release();
            self->target = nullptr;
            self->visual = nullptr;
            self->hwnd = nullptr;
            return 0;
        }
    }
    catch (hresult_error const &error)
    {
        JsonObject detail;Put(detail,L"error",std::wstring(error.message()));Put(detail,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Put(detail,L"message",static_cast<double>(message));
        self->app.Telemetry(L"shell-error",detail);self->Release();
    }
    catch (...)
    {
        self->app.Telemetry(L"shell-error");
        self->Release();
    }
    return DefWindowProcW(window, message, w, l);
}

#include "native-dock-preview.h"
inline std::optional<NativeWindowMotion::DockPoint> NativeBar::MotionAnchor(int index)const
{
    if(!dock||!hwnd||!visible||gridSuppressed||taskbarSuppressed||barDrag||
       index<0||index>=static_cast<int>(rows.size())||index>=static_cast<int>(entries.size()))return {};
    auto const &row=rows[index];
    if(row.offscreen||!row.control.empty()||Str(entries[index],L"type")!=L"AppOrFile")return {};
    // The reveal HWND may be one pixel tall or temporarily stretched by the
    // entrance/reflow animation. Use the slot in the normal Dock footprint.
    auto box=edge||dockEnterAt||dockResizeAt?row.rect:VisualRowBounds(index);
    float width=row.rect.right-row.rect.left;
    if(width<1)return {};
    float scale=dpi/96,icon=iconSize*(box.right-box.left)/width*scale;
    NativeWindowMotion::DockPoint point{
        full.left+box.left*scale+icon*.5f,
        full.top+box.top*scale+icon*.5f,
        icon,NativeWindowMotion::DockEdge(Str(settings,L"position")),
        MonitorFromRect(&full,MONITOR_DEFAULTTONULL),scale};
    return point?std::optional{point}:std::nullopt;
}
inline std::optional<NativeShell::MotionSlot> NativeShell::FindMotionSlot(HWND window,RECT const &rect)const
{
    auto display=MonitorFromRect(&rect,MONITOR_DEFAULTTONULL);
    if(!display)return {};
    std::optional<MotionSlot> alternate;
    for(auto const &[_,bar]:bars){
        if(!bar->dock||!bar->visible)continue;
        for(int index=0;index<static_cast<int>(bar->entries.size());index++){
            auto const &entry=bar->entries[index];
            if(Str(entry,L"type")!=L"AppOrFile")continue;
            for(auto const &value:entry.GetNamedArray(L"windows",JsonArray{})){
                if(reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(value.GetObject(),L"hwnd")))!=window)continue;
                if(auto point=bar->MotionAnchor(index);point&&NativeWindowMotion::OnDockDisplay(rect,*point)){
                    MotionSlot slot{bar.get(),index,*point};
                    if(point->display==display)return slot;
                    if(!alternate)alternate=slot;
                }
            }
        }
    }
    return alternate;
}
inline void NativeBar::PulseMotionIcon(int index)
{
    auto found=toolbarVisuals.find(rows[index].id);
    if(found==toolbarVisuals.end()||!found->second.visual)return;
    auto &icon=found->second.visual;
    auto &compositor=app.graphics.compositor;
    auto ease=compositor.CreateCubicBezierEasingFunction({.25f,.1f},{.25f,1});
    auto shrink=compositor.CreateVector3KeyFrameAnimation();
    auto move=compositor.CreateVector3KeyFrameAnimation();
    float scale=dpi/96,mid=(8+iconSize/2)*scale;
    icon.CenterPoint({mid,mid,0});
    bool vertical=Vertical();
    auto side=Str(settings,L"position");
    float lift=(side==L"Left"||side==L"Top"?-2.f:2.f)*scale;
    shrink.InsertKeyFrame(0,{1,1,1});
    shrink.InsertKeyFrame(.45f,vertical?float3{.88f,.92f,1}:float3{.92f,.88f,1},ease);
    shrink.InsertKeyFrame(1,{1,1,1},ease);
    move.InsertKeyFrame(0,{0,0,0});
    move.InsertKeyFrame(.45f,vertical?float3{lift,0,0}:float3{0,lift,0},ease);
    move.InsertKeyFrame(1,{0,0,0},ease);
    shrink.Duration(std::chrono::milliseconds(350));
    move.Duration(std::chrono::milliseconds(350));
    shrink.StopBehavior(AnimationStopBehavior::LeaveCurrentValue);
    move.StopBehavior(AnimationStopBehavior::LeaveCurrentValue);
    icon.StartAnimation(L"Scale",shrink);
    icon.StartAnimation(L"Offset",move);
}

inline void NativeBar::SyncTopEdgeWindows(){if(!dock)shell.SyncTopEdgeWindows();}
inline void NativeShell::SyncStage()
{
    HMONITOR selected=nullptr;
    auto id=Str(authoritative,L"stageManagerMonitor");
    if(app.model.desktopRuntime&&!app.model.synthetic&&captionClose&&Bool(authoritative,L"stageManagerEnabled")&&!id.empty()){
        for(auto const &value:authoritative.GetNamedArray(L"monitors",JsonArray{})){
            auto display=value.GetObject();if(Str(display,L"id")!=id)continue;
            auto rect=ShellObject(display,L"rect");
            POINT origin{static_cast<LONG>(Num(rect,L"left")),static_cast<LONG>(Num(rect,L"top"))};
            selected=MonitorFromPoint(origin,MONITOR_DEFAULTTONULL);
            MONITORINFOEXW info{};info.cbSize=sizeof(info);
            if(!selected||!GetMonitorInfoW(selected,&info)||id!=info.szDevice)selected=nullptr;
            break;
        }
    }
    updatePhase=L"stage-desktop-visibility";
    bool hideIcons=selected!=nullptr;
    if(std::exchange(app.stageDesktopHidden,hideIcons)!=hideIcons){
        for(auto const &window:app.windows){
            // Removed displays leave their Window records in the collection.
            if(!window->hwnd||!window->root||!window->target||!window->pageLayer)continue;
            if(hideIcons){
                window->ResetPageMotion();
                window->CloseFolder(true);
                window->ClearDesktopName();
                window->HideFileHover(true);
                window->selected.clear();window->focusKey.clear();
            }
            window->pageLayer.IsVisible(!hideIcons&&!window->foregroundFolder);
            InvalidateRect(window->hwnd,nullptr,FALSE);
        }
    }
    updatePhase=L"stage-preview-strip";
    if(!selected){
        stage.reset();
        return;
    }
    if(!stage){
        stage=std::make_unique<NativeStageStrip>(app);
        stage->barBottom=[this](HMONITOR display,RECT const &screen){
            LONG bottom=screen.top;
            for(auto const &[_,bar]:bars){
                if(bar->dock||!bar->visible||bar->edge||bar->gridSuppressed||
                   Str(bar->settings,L"position")!=L"Top"||MonitorFromRect(&bar->full,MONITOR_DEFAULTTONULL)!=display)continue;
                bottom=std::max(bottom,bar->full.bottom);
            }
            return bottom;
        };
        stage->monitorScale=[this](HMONITOR display){
            for(auto const &value:authoritative.GetNamedArray(L"monitors",JsonArray{})){
                auto screen=value.GetObject();
                auto r=ShellObject(screen,L"rect");
                RECT bounds{static_cast<LONG>(Num(r,L"left")),static_cast<LONG>(Num(r,L"top")),
                    static_cast<LONG>(Num(r,L"right")),static_cast<LONG>(Num(r,L"bottom"))};
                if(MonitorFromRect(&bounds,MONITOR_DEFAULTTONULL)==display)return static_cast<float>(Num(screen,L"scale",1));
            }
            return 0.f;
        };
        stage->restoreMotion=[this](HWND window,NativeWindowMotion::DockPoint point,std::function<void()> const &send){
            return captionClose&&captionClose->DockRestore(window,point,send);
        };
    }
    stage->SelectDisplay(selected);
    stage->UpdateCatalog(authoritative.GetNamedArray(L"appWindows",JsonArray{}),static_cast<DWORD>(Num(authoritative,L"hostPid")));
    stage->Refresh();
}
inline NativeShell::NativeShell(App &app,bool observeWindows) : app(app)
{
    if(!observeWindows)return;
    captionClose=std::make_unique<NativeWindowClose::Controller>(app);
    captionClose->dockAnchor=[this](HWND window,RECT const &rect)->std::optional<NativeWindowMotion::DockPoint>{
        if(stage)if(auto point=stage->MotionAnchor(window);point&&NativeWindowMotion::OnDockDisplay(rect,*point))return point;
        if(auto slot=FindMotionSlot(window,rect))return slot->point;
        DWORD owner=0;
        GetWindowThreadProcessId(window,&owner);
        if(owner==this->app.parent&&GetPropW(window,L"MagicCommunity.SettingsWindow"))return {};
        return NativeWindowMotion::CenteredBottom(rect,GetDpiForWindow(window)/96.f);
    };
    captionClose->dockPulse=[this](HWND window,RECT const &rect){
        if(auto slot=FindMotionSlot(window,rect))slot->bar->PulseMotionIcon(slot->index);
    };
    captionClose->finishDockPreview=[this]{
        if(!preview||!preview->visible||!preview->dismissing||preview->DockWindowPreview())return false;
        preview->FinishHide();
        return true;
    };
    clockWatch.Start(app.relay);
    regionalClockWatch.Start(app.relay,L"Control Panel\\International");
    InvalidateNativeClockSeconds();
    eventOwner=this;
    for(auto event:{EVENT_SYSTEM_FOREGROUND,EVENT_SYSTEM_MOVESIZESTART,EVENT_SYSTEM_MOVESIZEEND,EVENT_SYSTEM_MINIMIZESTART,EVENT_SYSTEM_MINIMIZEEND,EVENT_OBJECT_LOCATIONCHANGE,EVENT_OBJECT_STATECHANGE,EVENT_OBJECT_HIDE,EVENT_OBJECT_DESTROY,EVENT_OBJECT_SHOW}){
        auto hook=SetWinEventHook(event,event,nullptr,WindowEvent,0,0,WINEVENT_OUTOFCONTEXT|WINEVENT_SKIPOWNPROCESS);if(hook)windowHooks.push_back(hook);
    }
}
inline NativeShell::~NativeShell()
{
    TrayMenuAnchor().Reset();
    stopping = true;if(eventOwner==this)eventOwner=nullptr;
    topEdgeWindows.Reset();
    stage.reset();
    captionClose.reset();
    for(auto hook:windowHooks)UnhookWinEvent(hook);windowHooks.clear();
    if(app.relay)KillTimer(app.relay,76);
    preview.reset();
    bars.clear();
}
inline void NativeShell::ShowPreview(NativeBar &bar,int index,bool byClick)
{
    if(!byClick&&ClickPreviewOpen())return;
    if(PreviewFor(bar,index)&&(!byClick||!preview->DockMediaPreview()))return;
    if(!preview)preview=std::make_unique<NativePreview>(*this);
    preview->Show(bar,index,byClick);
}
inline bool NativeShell::ClickPreviewOpen(NativeBar const *owner)const
{
    return preview&&preview->visible&&!preview->dismissing&&preview->openedByClick&&
           preview->owner&&(!owner||preview->owner==owner);
}
inline bool NativeShell::HoverPreviewOpen(NativeBar const *owner)const
{
    return preview&&preview->visible&&!preview->dismissing&&!preview->openedByClick&&preview->owner==owner;
}
inline void NativeShell::HidePreview(NativeBar *owner)
{
    if (preview && (!owner || preview->owner == owner))
        preview->Hide();
}
inline void NativeShell::RefreshPreview(){if(preview)preview->Refresh();}
inline bool NativeShell::PreviewFor(NativeBar const &bar,int index){return preview&&preview->visible&&!preview->dismissing&&preview->owner==&bar&&index>=0&&index<static_cast<int>(bar.rows.size())&&preview->itemId==bar.rows[index].id;}
inline bool NativeShell::PreviewHasPoint(POINT point){return preview&&preview->ContainsPoint(point);}
inline bool NativeShell::PreviewHasCursor()
{
    return preview && preview->ContainsCursor();
}
// File drops over the Dock pin by reference. Hovering a running app still
// hands off to its real window, and the recycle slot remains a Shell move.
struct NativeBarDrop final : IDropTarget
{
    struct TopState{NativeTopDropPolicy::Transport transport;std::wstring drag;POINTL point{};JsonArray paths{nullptr};};
    std::shared_ptr<TopState> top;
    ULONG refs = 1;
    NativeBar &bar;
    int hover = -1;
    ULONGLONG entered = 0;
    bool activated = false, files = false;
    DWORD allowed = 0;
    NativeBarDrop(NativeBar &bar) : bar(bar) {}
    JsonObject TopPacket(wchar_t const*action,POINTL point)const{
        JsonObject request;Put(request,L"op",std::wstring(L"topdrop-native"));Put(request,L"action",std::wstring(action));
        Put(request,L"drag",top->drag);Put(request,L"x",point.x);Put(request,L"y",point.y);return request;
    }
    void ExpandTopTarget(){
        if(!top||bar.dock||!bar.hwnd||bar.gridSuppressed||bar.sessionLocked||bar.toolbarOccluded||NativeRenderScope::busy)return;
        if(bar.edge)bar.Reveal();
        if(bar.edge||!bar.visible)return;
        MONITORINFO monitor{sizeof(monitor)};RECT actual{};
        if(!GetWindowRect(bar.hwnd,&actual)||!GetMonitorInfoW(MonitorFromRect(&bar.full,MONITOR_DEFAULTTONEAREST),&monitor))return;
        auto expected=NativeTopDropPolicy::Expand({bar.full.left,bar.full.top,bar.full.right,bar.full.bottom},
            {monitor.rcMonitor.left,monitor.rcMonitor.top,monitor.rcMonitor.right,monitor.rcMonitor.bottom});
        if(!bar.topFileClip||actual.left!=expected.left||actual.top!=expected.top||actual.right!=expected.right||actual.bottom!=expected.bottom)bar.PositionBar(SWP_NOACTIVATE);
    }
    void ResetTop(){
        bool restore=bar.topFileDrag;top.reset();bar.topFileDrag=false;
        if(restore&&bar.hwnd&&bar.life&&bar.life->owner){bar.PositionBar(SWP_NOACTIVATE);bar.Draw();}
    }
    void SendTop(POINTL point,bool enter){
        if(!top)return;auto current=top;current->point=point;
        auto sequence=current->transport.Begin(GetTickCount64(),enter);
        auto request=TopPacket(enter?L"enter":L"move",point);if(enter)request.Insert(L"paths",current->paths);
        bar.app.Request(request,[current,sequence](JsonObject const&reply){
            bool ok=Bool(reply,L"ok")&&reply.HasKey(L"result");auto result=ok?reply.GetNamedObject(L"result"):JsonObject{};
            bool tracked=ok&&(result.HasKey(L"tracked")?Bool(result,L"tracked"):Bool(result,L"ready"));
            current->transport.Reply(sequence,ok,tracked,Bool(result,L"ready"),GetTickCount64());
        });
    }
    void TopMove(POINTL point){
        if(!top)return;top->point=point;ExpandTopTarget();
        auto now=GetTickCount64();if(!top->transport.MoveDue(now))return;
        if(top->transport.NeedsEnter(now))SendTop(point,true);else if(top->transport.tracked)SendTop(point,false);
    }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID iid, void **out) override
    {
        if (!out)
            return E_POINTER;
        *out = nullptr;
        if (iid == IID_IUnknown || iid == IID_IDropTarget)
        {
            *out = static_cast<IDropTarget *>(this);
            AddRef();
            return S_OK;
        }
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override
    {
        return ++refs;
    }
    ULONG STDMETHODCALLTYPE Release() override
    {
        auto n = --refs;
        if (!n)
            delete this;
        return n;
    }
    DWORD Target(POINTL point,bool withFiles,int &index,bool &recycle) const
    {
        if(!bar.dock)return DROPEFFECT_NONE;
        POINT client{point.x,point.y};
        if(!bar.visible||bar.edge||bar.gridSuppressed||!ScreenToClient(bar.hwnd,&client))return DROPEFFECT_NONE;
        float x=client.x*96/bar.dpi,y=client.y*96/bar.dpi;
        index=bar.Hit(x,y);
        recycle=index>=0&&index<static_cast<int>(bar.entries.size())&&Str(bar.entries[index],L"nativeModule")==L"magic.recycle";
        if(recycle)return NativeRecycleDropEffect(bar.dock,true,withFiles,allowed);
        bool inside=index>=0||NativeContour::RoundedContains(bar.DockHoverBody(),bar.CornerRadius(),x,y);
        return NativeDockPinDropEffect(inside,false,withFiles,allowed);
    }
    HRESULT STDMETHODCALLTYPE DragEnter(IDataObject *data, DWORD, POINTL point, DWORD *effect) override
    {
        allowed=effect?*effect:0;files=HasFiles(data);
        if(NativeTopDropExperiment&&!bar.dock&&Str(bar.settings,L"position")!=L"Bottom"&&files&&(allowed&DROPEFFECT_COPY)){
          try{
            auto paths=DropFiles(data);if(!paths.Size()||paths.Size()>16||to_string(paths.Stringify()).size()>24000)throw std::runtime_error("Top drop exceeds file/path limit");
            top=std::make_shared<TopState>();GUID id{};check_hresult(CoCreateGuid(&id));wchar_t text[40]{};StringFromGUID2(id,text,40);top->drag=std::wstring(text+1,36);top->point=point;top->paths=paths;
            bar.topFileDrag=true;ExpandTopTarget();SendTop(point,true);
          }catch(...){ResetTop();files=false;if(effect)*effect=DROPEFFECT_NONE;return S_OK;}
        }
        hover = -1;
        activated = false;
        return DragOver(0, point, effect);
    }
    HRESULT STDMETHODCALLTYPE DragOver(DWORD, POINTL point, DWORD *effect) override
    {
        if(top){TopMove(point);if(effect)*effect=top->transport.ready?DROPEFFECT_COPY:DROPEFFECT_NONE;return S_OK;}
        if (effect)
            *effect = DROPEFFECT_NONE;
        bar.ClearDockHover();
        if(bar.edge)bar.Reveal();
        int index=-1;bool recycle=false;
        DWORD action=Target(point,files,index,recycle);
        if (index != hover)
        {
            hover = index;
            entered = GetTickCount64();
            activated = false;
        }
        if(effect)*effect=action;
        int highlight=recycle&&files?index:-1;if(bar.focus!=highlight){bar.focus=highlight;bar.Draw();}
        if (!recycle && index >= 0 && index < static_cast<int>(bar.entries.size()) && bar.entries[index].HasKey(L"windows") &&
            bar.entries[index].GetNamedArray(L"windows").Size() && !activated && GetTickCount64() - entered >= 600)
        {
            activated = true;
            bar.Send(index, L"focus");
        }
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DragLeave() override
    {
        if(top){bar.app.Request(TopPacket(L"leave",top->point));ResetTop();}
        hover = -1;files=false;allowed=0;
        bar.focus=-1;bar.Draw();bar.ScheduleHide();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE Drop(IDataObject *data, DWORD, POINTL point, DWORD *effect) override
    {
        if(!effect)return E_POINTER;*effect=DROPEFFECT_NONE;
        if(top){
          auto current=top;auto state=bar.life;auto* ownerApp=&bar.app;
          try{
            auto request=TopPacket(L"drop",point);auto paths=DropFiles(data);
            if(!paths.Size()||paths.Size()>16||to_string(paths.Stringify()).size()>24000)throw std::runtime_error("Top drop exceeds file/path limit");request.Insert(L"paths",paths);
            auto done=std::make_shared<NativeTopDropPolicy::Acknowledgment>();
            bool sent=bar.app.Request(request,[done](JsonObject const&reply){done->Reply(Bool(reply,L"ok")&&reply.HasKey(L"result")&&Bool(reply.GetNamedObject(L"result"),L"accepted"));});
            auto requestId=static_cast<long long>(request.GetNamedNumber(L"id"));
            // Bounded confirmation pump only for top transfers. Do not let a
            // silent/lost IPC callback hold Explorer's OLE operation forever.
            auto outcome=sent?NativeTopDropPolicy::AwaitAck(
                []{return GetTickCount64();},[done]{return done->done;},[&]{return state&&state->owner&&!ownerApp->stopping;},
                [&](std::uint64_t delay){HANDLE parent=ownerApp->parentHandle;DWORD handles=parent?1:0;
                    DWORD result=MsgWaitForMultipleObjectsEx(handles,parent?&parent:nullptr,static_cast<DWORD>(delay),QS_ALLINPUT,MWMO_INPUTAVAILABLE);
                    return result!=WAIT_FAILED&&!(handles&&result==WAIT_OBJECT_0);},
                [&]{MSG message{};for(unsigned drained=0;drained<64&&PeekMessageW(&message,nullptr,0,0,PM_REMOVE);++drained){
                    if(message.message==WM_QUIT){PostQuitMessage(static_cast<int>(message.wParam));return false;}TranslateMessage(&message);DispatchMessageW(&message);
                    if(!state||!state->owner||bar.app.stopping)return false;}return true;}) : NativeTopDropPolicy::AckResult::Disconnected;
            done->Stop();
            if(outcome==NativeTopDropPolicy::AckResult::Complete&&done->accepted)*effect=DROPEFFECT_COPY;
            else if(sent&&!done->done){
                ownerApp->callbacks.erase(requestId); // A late reply owns no new drag.
                if(NativeTopDropPolicy::NotifyUncertain(sent,done->done,top==current,state&&state->owner&&!ownerApp->stopping)){
                    bar.app.Request(TopPacket(L"uncertain",point));
                    bar.shell.Info(bar.data,L"文件互传",L"投放确认未返回，请核对手机文件；不会自动重复发送。",L"");
                    JsonObject detail;Put(detail,L"reason",std::wstring(outcome==NativeTopDropPolicy::AckResult::TimedOut?L"ack-timeout":L"host-disconnected"));bar.app.Telemetry(L"topdrop-confirmation-uncertain",detail);
                }
            }else if(!sent&&top==current&&state&&state->owner)bar.app.Request(TopPacket(L"leave",point));
          }catch(...){try{if(top==current&&state&&state->owner)bar.app.Request(TopPacket(L"leave",point));}catch(...){} }
          if(top==current){if(state&&state->owner){ResetTop();bar.ScheduleHide();}else top.reset();files=false;allowed=0;}return S_OK;
        }
        auto state=bar.life;
        try{
            int index=-1;bool recycle=false;
            DWORD action=Target(point,HasFiles(data),index,recycle);
            if(action&&(!recycle||bar.PageBoard())){
                JsonObject request;
                Put(request,L"op",std::wstring(recycle?L"dock-recycle":L"dock-pin-files"));
                Put(request,L"monitor",bar.monitor);
                if(recycle){
                    Put(request,L"board",bar.PageBoard()->id);
                    auto item=bar.entries[index];auto key=Str(item,L"key");
                    Put(request,L"target",key.empty()?Str(item,L"id"):key);
                }
                Put(request,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(bar.hwnd)));
                request.Insert(L"paths",DropFiles(data));
                struct Completion{bool done=false;DWORD effect=0;};auto result=std::make_shared<Completion>();
                bool sent=bar.app.Request(request,[result,action,recycle](JsonObject const &response){
                    if(Bool(response,L"ok"))
                        result->effect=recycle?static_cast<DWORD>(Num(response.GetNamedObject(L"result"),L"effect")):action;
                    result->done=true;
                });
                // Keep OLE active until the committed operation is acknowledged.
                MSG message{};
                while(sent&&!result->done&&state&&state->owner){
                    auto fetched=GetMessageW(&message,nullptr,0,0);
                    if(fetched<=0){if(!fetched)PostQuitMessage(static_cast<int>(message.wParam));break;}
                    TranslateMessage(&message);DispatchMessageW(&message);
                }
                if(result->done&&result->effect==action)*effect=action;
            }
        }catch(...){*effect=DROPEFFECT_NONE;}
        if(state&&state->owner){auto owner=static_cast<NativeBar*>(state->owner);owner->focus=-1;owner->Draw();owner->ScheduleHide();}
        hover=-1;files=false;allowed=0;return S_OK;
    }
};
inline void InstallNativeBarDrop(NativeBar &bar)
{
    auto target = new NativeBarDrop(bar);
    bar.dropRegistration=RegisterDragDrop(bar.hwnd,target);
    if(FAILED(bar.dropRegistration)){JsonObject detail;Put(detail,L"kind",bar.kind);Put(detail,L"monitor",bar.monitor);Put(detail,L"hresult",static_cast<double>(bar.dropRegistration));bar.app.Telemetry(L"topdrop-registration-failed",detail);}
    target->Release();
}
