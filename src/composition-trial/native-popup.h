#pragma once
#include "start-icon-policy.h"
#include "native-start-search-layout.h"
#include "native-user-avatar.h"
#include "native-input-chrome.h"
#include "native-file-selection-paint.h"
#include "native-toggle-motion.h"
#include "native-music-layout.h"
#include "native-tooltip-layout.h"
#include "native-popup-placement.h"
#include "native-clock-format.h"
#include "native-calendar-layout.h"
#include "native-hint-placement.h"
#include "native-context-motion.h"
#include "native-menu-dwell.h"
#include "native-marquee.h"
#include "native-preview-motion.h"
#include "native-preview-thumbnails.h"
#include "native-media-artwork.h"
#include "native-toolbar-assets.h"
#include "native-tray-menu-anchor.h"
#include "native-tray-hover.h"
#include "native-outside-pointer.h"
#include "native-official-panels.h"
#include <dwmapi.h>
struct NativePopup;
struct NativePopupResize;
struct PopupLife
{
    NativePopup *owner = nullptr;
};
IRawElementProviderSimple *PopupProvider(std::shared_ptr<PopupLife> const &, std::wstring const &key = L"");
struct PopupRow
{
    std::wstring key, label, detail, action, id, handle;
    D2D1_RECT_F rect{};
    bool enabled = true, active = false, offscreen = false, dimmed = false;
    std::wstring control;
    double value = 0;
    wchar_t mnemonic = 0;
    bool lowerMenu = false;
};
#include "native-tray-order.h"
struct NativeCenterDrag {
    std::wstring module;
    float2 press{}, pointer{}, grab{};
    int from=-1,to=-1,edge=0;
    bool catalog=false,remove=false,moving=false,waiting=false;
    JsonObject deferred{nullptr};
    struct Shift{SpriteVisual visual{nullptr};D2D1_RECT_F destination{};size_t bytes=0;};
    static constexpr size_t MotionBudget=2*1024*1024;
    std::map<std::wstring,D2D1_RECT_F> previousSlots;
    std::map<std::wstring,Shift> shifts;
    ContainerVisual shiftLayer{nullptr};
    SpriteVisual floating{nullptr};
    size_t motionBytes=0;
    ULONGLONG settleAt=0;
    bool rasterUnavailable=false;
};
#include "native-apps-layout.h"
#include "native-panel-layout.h"
#include "native-notification-layout.h"
#include "native-context-style.h"
// One event-driven popup shared by the calendar, input selector and user menu.
// Hidden popups own no drawing surface or timer. Graphics/fonts share App.
struct NativePopup
{
    App &app;
    HWND hwnd = nullptr, previousFocus = nullptr;
    float dpi = 96, width = 360, height = 440;
    std::wstring token, kind, caption, status, armed;
    ULONGLONG armedUntil = 0;
    int ConfirmationSeconds(ULONGLONG now=GetTickCount64())const{return armed.empty()||now>=armedUntil?0:static_cast<int>((armedUntil-now+999)/1000);}
    D2D1_RECT_F ConfirmationBounds(PopupRow const &row)const{return {row.rect.right-150,row.rect.top,row.rect.right-8,row.rect.bottom};}
    JsonObject packet{nullptr};
    bool visible = false, closing = false, english = false, dark = false, yearMode = false;
    int year = 2026, month = 1, selectedDay = 1, selectedYear = 2026, selectedMonth = 1, firstWeekday = 1, scroll = 0,
        focus = -1;
    int visibleRows = 8, hover = -1,pressedTray=-1;
    float appearanceOverflow=0,appearanceTop=0,appearanceView=0,appearanceOffset=0;
    POINT trayPress{};bool trayDragging=false,trayList=false,trayLayoutList=false,trayAnchorEditing=false;
    int TrayCount()const{int n=0;for(auto const&r:rows)n+=r.control==L"tray";return n;}
    void LayoutTrayPanel();void PaintTrayHeader(ID2D1DeviceContext*);
    NativeOutsidePointer outsidePointer;
    static constexpr UINT OutsidePointerMessage=WM_APP+147;
    std::shared_ptr<NativeTrayDrag> trayDrag;
    void PaintTrayItem(ID2D1DeviceContext*,PopupRow const&,D2D1_RECT_F,bool,bool retainedLabel=false);
    D2D1_RECT_F TrayItemRect(int index)const;
    bool TrayOwnsPixels()const{return trayDrag&&trayDrag->layer;}
    void MoveTrayDrag(float x,float y);
    void SyncTrayDrag();
    void EndTrayDrag(bool commit);
    void ResetTrayDrag();
    void FinishTrayFeedback();
    bool DeferTrayUpdate(JsonObject const&);
    int launcherIconStart=-1;
    Preview70Icons appearanceIcons;
    NativeTooltipLayout tooltipLayout;
    std::set<std::wstring> iconRequests,pendingAppearanceIcons;
    StartIconRetryBudget appearanceIconRetries;
    unsigned long long appearanceIconEpoch=0,appearanceIconGeneration=0;
    std::map<std::wstring,std::wstring> imageSources,resolvedExecutables;
    std::set<std::wstring> startIconRows;
    void RequestAppearanceIcons();
    static constexpr UINT_PTR LauncherRetryTimer=0x6132;
    unsigned launcherRetries=0;
    void ScheduleLauncherIcons(){
        if(hwnd&&visible&&!dismissing&&kind==L"@magic/apps-menu"&&Str(Data(),L"appsMode")==L"launcher"){
            launcherRetries=0;
            SetTimer(hwnd,LauncherRetryTimer,320,nullptr);
        }
    }
    void RetryLauncherIcons(){
        KillTimer(hwnd,LauncherRetryTimer);
        if(!visible||dismissing||kind!=L"@magic/apps-menu"||Str(Data(),L"appsMode")!=L"launcher")return;
        bool missing=false;
        for(auto const &r:rows){
            if(r.offscreen||!NativeAppsPanel::IsTile(r)||!imageSources.contains(r.id)||appearanceIcons.values.contains(r.id))continue;
            missing=true;
            iconRequests.erase(r.id);
            pendingAppearanceIcons.erase(r.id);
        }
        if(!missing)return;
        RequestAppearanceIcons();
        if(++launcherRetries<4)SetTimer(hwnd,LauncherRetryTimer,350*launcherRetries,nullptr);
    }
    void AppearanceIconsReady();
    std::wstring CalendarHeadingText()const{
        if(yearMode)return std::to_wstring(year)+Ui(L"年",L"");
        if(year!=selectedYear||month!=selectedMonth)
            return std::to_wstring(year)+Ui(L"年",L" / ")+std::to_wstring(month)+Ui(L"月",L"");

        SYSTEMTIME date{};
        date.wYear=static_cast<WORD>(selectedYear);
        date.wMonth=static_cast<WORD>(selectedMonth);
        date.wDay=static_cast<WORD>(selectedDay);
        wchar_t title[96]{};
        if(GetDateFormatEx(english?L"en-US":L"zh-CN",0,&date,
            english?L"dddd, MMM d, yyyy":L"yyyy'年'M'月'd'日' dddd",title,static_cast<int>(std::size(title)),nullptr))
            return title;
        return std::to_wstring(selectedYear)+L"/"+std::to_wstring(selectedMonth)+L"/"+std::to_wstring(selectedDay);
    }
    float calendarMaxHeight=600,calendarGridOffset=0;
    int calendarLapOffset=0,calendarFontPixels=0;HFONT calendarFont=nullptr;
    bool calendarDirty=false,calendarFilling=false,calendarExpired=false,calendarTimedOut=false,calendarSentDraft=false;
    uint64_t calendarEditSerial=0,calendarSentEdit=0;ULONGLONG calendarPendingUntil=0;
    std::wstring calendarQueuedTab;
    static bool CalendarTab(std::wstring const &id){return id==L"clock:calendar"||id==L"clock:countdown"||id==L"clock:stopwatch";}
    JsonObject CalendarState()const;std::wstring CalendarView()const;
    double CalendarCountdown()const;double CalendarStopwatch()const;float CalendarHeight()const;NativeCalendarLayout::Plan CalendarPlan()const;
    void CalendarAdd(std::wstring,std::wstring,std::wstring,D2D1_RECT_F,bool=true,bool=false,std::wstring=L"");
    void BuildCalendarRows();void PlaceCalendarInputs();void PaintCalendar(ID2D1DeviceContext*);
    float CalendarTextSize(std::wstring const&,float,float);void ScheduleCalendar();void CalendarTick();
    void CalendarSend(std::wstring const&);bool CalendarActivate(PopupRow const&);
    bool CalendarNormalize(HWND);bool CalendarEditMessage(HWND,UINT,WPARAM,LPARAM);
    void CalendarWheel(int);void CalendarReveal(int);bool CalendarKey(UINT);
    bool ToolbarDropdown()const{return AiWeb()||kind==L"@magic/user-menu"||kind==L"@magic/calendar-popup"||kind==L"@magic/keyboard-selector"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/network-popup"||kind==L"@magic/media-popup"||kind==L"@magic/system-tray"||kind==L"@magic/quick-settings"||kind==L"@magic/notifications"||kind==L"@magic/stage-display"||kind==L"@magic/dock-pin-display";}
    // These panels paint through Composition. A redirected GDI plane can flash
    // opaque during resize/view switches; offered text fields use owned hosts.
    DWORD HostStyle()const{return WS_EX_TOOLWINDOW|WS_EX_TOPMOST|(LocalDockPreview()||kind==L"@magic/system-tray"||kind==L"@magic/apps-menu"||kind==L"@magic/quick-settings"||kind==L"@magic/media-popup"||kind==L"@magic/notifications"||AiWeb()||Flyout()?WS_EX_NOREDIRECTIONBITMAP:0);}
    void ResetIncompatibleHost(){
        // Windows does not permit toggling NOREDIRECTIONBITMAP on an existing
        // HWND. Recreate only when crossing tray/input modes, after FinishHide.
        if(hwnd&&bool(GetWindowLongPtrW(hwnd,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)!=bool(HostStyle()&WS_EX_NOREDIRECTIONBITMAP))DestroyHost();
    }
    int DropdownTop(int anchor,float scale)const{return anchor+static_cast<int>(std::lround((NativeMetrics::ToolbarPopupGap-NativeMetrics::PopupInset)*scale));}
    int DropdownClampTop(int y,RECT const &work,int h)const{
        return std::clamp(y,static_cast<int>(work.top),std::max(static_cast<int>(work.top),static_cast<int>(work.bottom)-h));
    }
    int UpdatedPanelTop(RECT const &before,RECT const &work,int h,float unit)const{
        if(NotificationDrawer())return DropdownClampTop(before.top,work,h);
        int y=before.top;auto value=packet?packet.TryLookup(L"payload"):nullptr;
        if(value&&value.ValueType()==JsonValueType::Object){auto payload=value.GetObject();auto position=payload.TryLookup(L"desiredPosition");
            if(position&&position.ValueType()==JsonValueType::Object){int anchor=static_cast<int>(Num(position.GetObject(),L"y"));auto align=Str(payload,L"alignY");
                if(align==L"Start")y=DropdownTop(anchor,unit);else if(align==L"End")y=anchor-h;else if(align==L"Center")y=anchor-h/2;
            }
        }return DropdownClampTop(y,work,h);
    }
    void ResizeCalendar(){
        if(!visible||!hwnd)return;auto payload=packet.GetNamedObject(L"payload"),anchor=payload.GetNamedObject(L"desiredPosition");
        int ax=static_cast<int>(Num(anchor,L"x")),ay=static_cast<int>(Num(anchor,L"y"));float scale=dpi/96;int w=static_cast<int>(std::ceil(width*scale)),h=static_cast<int>(std::ceil(height*scale));
        MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromPoint({ax,ay},MONITOR_DEFAULTTONEAREST),&m);
        bool horizontal=Str(payload,L"alignY")==L"Start"||Str(payload,L"alignY")==L"End";
        auto placement=NativePlacePopup(ax,w,m.rcWork,Str(payload,L"alignX"),scale);int x=placement.x;
        if(!horizontal){int origin=Str(payload,L"alignX")==L"End"?w:Str(payload,L"alignX")==L"Center"?w/2:0;x=std::clamp(ax-origin,static_cast<int>(m.rcWork.left),std::max(static_cast<int>(m.rcWork.left),static_cast<int>(m.rcWork.right)-w));}
        motionAnchorX=horizontal?placement.origin:width/2;centeredAtTrigger=horizontal&&placement.centered;
        int y=DropdownClampTop(Str(payload,L"alignY")==L"Start"?DropdownTop(ay,scale):ay-(Str(payload,L"alignY")==L"End"?h:h/2),m.rcWork,h);
        if(popupRoot)popupRoot.Size({static_cast<float>(w),static_cast<float>(h)});if(popupScene)popupScene.Size({static_cast<float>(w),static_cast<float>(h)});
        NativeLayerPosition(hwnd,x,y,w,h,SWP_NOACTIVATE);auto region=NativeCornerGeometry::GuardedRegion(0,0,w+1,h+1,static_cast<int>(2*MaterialRadius()*scale),static_cast<int>(2*MaterialRadius()*scale));if(!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);
    }
    bool dismissing=false,opening=false,centeredAtTrigger=false;
    float motionAnchorX=-1;
    bool DesktopContext()const{return packet&&LocalContext()&&Str(Data(),L"menuStyle")==L"desktop";}
    bool AnimatedContext()const{return packet&&LocalContext()&&(Str(Data(),L"menuStyle")==L"desktop"||Str(Data(),L"menuStyle")==L"toolbar");}
    bool contextChild=false,contextFlipped=false;float2 contextOrigin{};
    DWORD gridLayout=1;
    bool gridSwitching=false,gridGame=false;
    bool VerticalRecent()const{return gridLayout==2&&height>=550&&width>=640;}
    bool layoutOpen=false,layoutPressed=false,dockFooter=false;
    int layoutHover=-1;
    float AlignDockFooter();
    float LayoutRight()const{return width-(Str(Data(),L"appsView")==L"favorites"?235.f:108.f);}
    void ChooseGridLayout(){
        layoutOpen=!layoutOpen;layoutHover=-1;Draw();
    }
    void PaintLayoutChoices(ID2D1DeviceContext *c){
        NativePaint p(c,app.graphics,dark);auto &t=p.theme;
        float r=LayoutRight(),x=r-174;
        p.Fill({x-1,87,r+1,215},t.Edge(),12);
        p.Fill({x,88,r,214},D2D1::ColorF(dark?0x242b38:0xf6faff),11);
        const wchar_t *titles[]={L"经典设计",L"全屏 · 左右布局",L"全屏 · 上下布局"};
        for(int i=0;i<3;++i){
            float y=94.f+i*38;
            if(i==layoutHover)p.Fill({x+5,y,r-5,y+38},D2D1::ColorF(0x409eff,.18f),7);
            if(gridLayout==DWORD(i))p.Fill({x+14,y+15,x+22,y+23},t.Accent(),4);
            p.Text(titles[i],{x+24,y,r-6,y+38},NativePanelType::Body,t.Ink(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }
    void ApplyGridLayout(DWORD choice){
        layoutOpen=false;
        if(choice==gridLayout){Draw();return;}
        gridLayout=choice;
        RegSetKeyValueW(HKEY_CURRENT_USER,GridKey,L"Layout",REG_DWORD,&gridLayout,sizeof(gridLayout));
        gridSwitching=true;
        JsonObject update;Put(update,L"token",token);update.Insert(L"data",Data());
        Update(update);gridSwitching=false;
    }
    bool DesktopGrid()const{return kind==L"@magic/apps-menu"&&gridLayout!=0&&Bool(Data(),L"fullscreen",true);}
    void PresentLauncherDock();
    DWORD gridTransparency=16;
    bool gridSliding=false;
    static constexpr wchar_t GridKey[]=L"Software\\MagicCommunity\\DesktopGrid";
    bool GridSliderVisible()const{
        if(!DesktopGrid()||width<560||GridTrackRight()<GridTrackLeft()+76)return false;
        auto view=Str(Data(),L"appsView");
        return (view==L"all"||view==L"favorites")&&Str(Data(),L"appsFolderId").empty();
    }
    float GridTrackLeft()const{return 202.f;}
    float GridTrackRight()const{
        const bool indexed=std::any_of(rows.begin(),rows.end(),[](auto const &r){return r.id==L"apps-index"&&!r.offscreen;});
        return std::min(width-(indexed?345.f:284.f),382.f);
    }
    void TintGrid(){
        if(!shade)return;
        auto alpha=static_cast<unsigned char>(((100-gridTransparency)*255+50)/100);
        if(dark)shade.Brush(app.graphics.compositor.CreateColorBrush({alpha,19,32,54}));
        else shade.Brush(app.graphics.compositor.CreateColorBrush({alpha,211,229,250}));
    }
    void EndGridSlide(){
        if(!std::exchange(gridSliding,false))return;
        if(GetCapture()==hwnd)ReleaseCapture();
        RegSetKeyValueW(HKEY_CURRENT_USER,GridKey,L"Transparency",REG_DWORD,&gridTransparency,sizeof(gridTransparency));
    }
    bool GridPointer(UINT msg,LPARAM l){
        if(msg==WM_LBUTTONUP&&std::exchange(layoutPressed,false))return true;
        if(visible&&!dismissing&&kind==L"@magic/apps-menu"&&!gridSliding&&
           (msg==WM_LBUTTONDOWN||msg==WM_LBUTTONDBLCLK||msg==WM_MOUSEMOVE||msg==WM_MOUSEWHEEL)){
            float x=GET_X_LPARAM(l)*96.f/dpi-contentX,y=GET_Y_LPARAM(l)*96.f/dpi-contentY;
            if(layoutOpen){
                if(msg==WM_MOUSEWHEEL)return true;
                float r=LayoutRight();
                int i=x>=r-174&&x<=r&&y>=94&&y<208?int((y-94)/38):-1;
                if(msg==WM_MOUSEMOVE){if(i!=layoutHover){layoutHover=i;Draw();}return true;}
                layoutPressed=true;
                if(i>=0)ApplyGridLayout(i);else ChooseGridLayout();
                return true;
            }
            if(msg==WM_LBUTTONDOWN&&!AppsFolderOpen()){
                bool pinned=width>=840&&Str(Data(),L"appsView")==L"favorites"&&Inside({width-345,54,width-235,84},x,y);
                for(auto const &row:rows)if(row.id==L"apps-display"&&!row.offscreen&&Inside(row.rect,x,y))pinned=true;
                if(pinned){layoutPressed=true;ChooseGridLayout();return true;}
            }
        }
        if(gridSliding&&(msg==WM_CAPTURECHANGED||msg==WM_CANCELMODE||msg==WM_DPICHANGED)){
            EndGridSlide();return false;
        }
        if(msg!=WM_LBUTTONDOWN&&!(gridSliding&&(msg==WM_MOUSEMOVE||msg==WM_LBUTTONUP)))return false;
        if(msg==WM_LBUTTONDOWN&&visible&&!dismissing&&kind==L"@magic/apps-menu"){
            float px=GET_X_LPARAM(l)*96.f/dpi-contentX,py=GET_Y_LPARAM(l)*96.f/dpi-contentY;
            if(width>=1000&&px>width-47&&py<48){Hide();return true;}

        }
        if(!visible||dismissing||!GridSliderVisible()){EndGridSlide();return false;}
        float x=GET_X_LPARAM(l)*96.f/dpi-contentX,y=GET_Y_LPARAM(l)*96.f/dpi-contentY;
        float left=GridTrackLeft(),right=GridTrackRight();
        if(msg==WM_LBUTTONDOWN){
            if(y<54||y>84||x<left-10||x>right+10)return false;
            SetCapture(hwnd);gridSliding=GetCapture()==hwnd;
        }
        auto next=static_cast<DWORD>(std::lround(100*std::clamp((x-left)/(right-left),0.f,1.f)));
        if(next!=gridTransparency){gridTransparency=next;TintGrid();Draw();}
        if(msg==WM_LBUTTONUP)EndGridSlide();
        return true;
    }
    ContainerVisual gridDesktop{nullptr};
    void RestoreGridDesktop() noexcept{
        EndGridSlide();
        if(hwnd){
            auto dock=static_cast<HWND>(RemovePropW(hwnd,L"Magic.GridDock"));
            if(dock&&GetWindow(dock,GW_OWNER)==hwnd)
                SetWindowLongPtrW(dock,GWLP_HWNDPARENT,0);
        }
        auto layer=gridDesktop;gridDesktop=nullptr;
        if(layer)try{
            layer.StopAnimation(L"Opacity");layer.Opacity(1);
            layer.StopAnimation(L"Scale");layer.Scale({1,1,1});
        }catch(...){}
    }
    void AnimateDesktopGrid(bool closingGrid){
        auto c=app.graphics.compositor;
        if(!closingGrid){
            auto monitor=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
            for(auto const &w:app.windows){
                if(!w||!w->hwnd||w->foregroundFolder||!w->pageLayer||
                   MonitorFromWindow(w->hwnd,MONITOR_DEFAULTTONEAREST)!=monitor)continue;
                gridDesktop=w->pageLayer;
                auto size=gridDesktop.Size();
                gridDesktop.CenterPoint({size.x*.5f,size.y*.5f,0});
                break;
            }
        }
        auto ease=c.CreateCubicBezierEasingFunction({.23f,.08f},{.32f,1});
        auto fade=[&](Visual const &layer,float end,int ms){
            auto a=c.CreateScalarKeyFrameAnimation();
            a.InsertExpressionKeyFrame(0,L"this.StartingValue");
            a.InsertKeyFrame(1,end,ease);a.Duration(std::chrono::milliseconds(ms));
            layer.StartAnimation(L"Opacity",a);
        };
        if(shade){if(!closingGrid)shade.Opacity(0);fade(shade,closingGrid?0.f:1.f,closingGrid?190:205);}
        if(!gridDesktop)return;
        auto zoom=c.CreateVector3KeyFrameAnimation();
        zoom.InsertExpressionKeyFrame(0,L"this.StartingValue");
        float scale=closingGrid?1.f:.974f;
        zoom.InsertKeyFrame(1,float3{scale,scale,1},ease);
        zoom.Duration(std::chrono::milliseconds(closingGrid?200:230));
        gridDesktop.StartAnimation(L"Scale",zoom);
        fade(gridDesktop,closingGrid?1.f:0.f,closingGrid?195:160);
        // A retiring popup must never reset a newer launcher's animation.
        if(closingGrid)gridDesktop=nullptr;
    }
    bool SpringPanel()const{return LocalPicker()||kind==L"@magic/apps-menu";}
    bool SpringMotionEnabled()const{
        return SpringPanel()&&NativeMotion(app.model);
    }
    RECT SpringHost(RECT panel,RECT work){
        auto host=panel;
        if(DesktopGrid()){
            // The interactive content stays in rcWork; the backdrop spans the display.
            MONITORINFO display{sizeof(display)};
            host=GetMonitorInfoW(MonitorFromRect(&work,MONITOR_DEFAULTTONEAREST),&display)?display.rcMonitor:work;
        }
        else if(SpringMotionEnabled())host=kind==L"@magic/apps-menu"?
            NativeInteractionMotion::AppGrid::Host(panel,work):NativeInteractionMotion::FluidPanel::Host(panel,work,dpi/96);
        contentX=(panel.left-host.left)*96/dpi;
        contentY=(panel.top-host.top)*96/dpi;
        return host;
    }
    RECT PickerPlacement(MONITORINFO const &monitor){
        const float unit=dpi/96;
        const float vw=(monitor.rcMonitor.right-monitor.rcMonitor.left)/unit;
        const float vh=(monitor.rcMonitor.bottom-monitor.rcMonitor.top)/unit;
        float top=vh*.14f,bottom=88;
        width=std::min(1440.f,vw*.88f);
        if(vw<=700){top=32;bottom=24;width=vw-24;}
        if(vh<=600){top=18;bottom=18;}
        height=std::max(100.f,vh-top-bottom);
        int w=std::min(static_cast<int>(std::ceil(width*unit)),static_cast<int>(monitor.rcWork.right-monitor.rcWork.left));
        int h=std::min(static_cast<int>(std::ceil(height*unit)),static_cast<int>(monitor.rcWork.bottom-monitor.rcWork.top));
        width=std::min(width,w/unit);
        height=std::min(height,h/unit);
        int center=(monitor.rcMonitor.left+monitor.rcMonitor.right)/2;
        int x=std::clamp(center-w/2,static_cast<int>(monitor.rcWork.left),static_cast<int>(monitor.rcWork.right-w));
        int y=DropdownClampTop(monitor.rcMonitor.top+static_cast<int>(top*unit),monitor.rcWork,h);
        return {x,y,x+w,y+h};
    }
    void ResizeSpringHost(RECT panel,RECT work){
        auto host=SpringHost(panel,work);
        NativeLayerPosition(hwnd,host.left,host.top,host.right-host.left,host.bottom-host.top,SWP_NOACTIVATE);
        auto size=float2{static_cast<float>(host.right-host.left),static_cast<float>(host.bottom-host.top)};
        for(auto const &layer:{popupRoot,popupScene})if(layer)layer.Size(size);
        if(DesktopGrid()&&shade)shade.Size(size);
        if(visual)visual.Offset({contentX*dpi/96,contentY*dpi/96,0});
    }
    bool springPresenting=false;
    double openPrepareMs=0,openDrawMs=0,openPresentMs=0;
    int PanelCloseMs()const{
        if(DesktopGrid())return NativeInteractionMotion::AppGrid::CloseMs;
        return SpringPanel()?NativeInteractionMotion::FluidPanel::CloseMs:LocalDockPreview()?NativeInteractionMotion::CloseMs:(AnimatedContext()||ToolbarDropdown()||kind==L"@magic/power-menu")?NativeContextMotion::CloseMs:NativeInteractionMotion::CloseMs;}
    RECT ContentScreenRect()const{RECT rect{};if(hwnd)GetWindowRect(hwnd,&rect);float unit=dpi/96;rect.left+=static_cast<LONG>(trayHostFixed?std::round(contentX*unit):contentX*unit);rect.top+=static_cast<LONG>(trayHostFixed?std::round(contentY*unit):contentY*unit);rect.right=rect.left+static_cast<LONG>(std::ceil(width*unit));rect.bottom=rect.top+static_cast<LONG>(std::ceil(height*unit));return rect;}
    bool trayHostFixed=false;RECT trayHost{};
    void PlaceTrayPanel(RECT panel,RECT work){
        float unit=dpi/96;int hostWidth=static_cast<int>(std::ceil(std::min(NativePanelLayout::TrayWidth(false),(work.right-work.left)/unit-20)*unit));
        hostWidth=std::max(hostWidth,static_cast<int>(panel.right-panel.left));
        auto payload=packet.GetNamedObject(L"payload",JsonObject{}),anchor=payload.GetNamedObject(L"desiredPosition",JsonObject{});
        auto placement=NativePlacePopup(static_cast<int>(Num(anchor,L"x",panel.left)),hostWidth,work,Str(payload,L"alignX"),unit);
        RECT envelope{placement.x,work.top,placement.x+hostWidth,work.bottom};
        if(panel.left<envelope.left){envelope.left=panel.left;envelope.right=envelope.left+hostWidth;}
        if(panel.right>envelope.right){envelope.right=panel.right;envelope.left=envelope.right-hostWidth;}
        RECT actual{};GetWindowRect(hwnd,&actual);if(!EqualRect(&actual,&envelope))NativeLayerPosition(hwnd,envelope.left,envelope.top,envelope.right-envelope.left,envelope.bottom-envelope.top,SWP_NOACTIVATE);
        trayHost=envelope;trayHostFixed=true;contentX=(panel.left-envelope.left)/unit;contentY=(panel.top-envelope.top)/unit;
        if(popupRoot)popupRoot.Size({static_cast<float>(envelope.right-envelope.left),static_cast<float>(envelope.bottom-envelope.top)});
        if(popupScene)popupScene.Size({static_cast<float>(envelope.right-envelope.left),static_cast<float>(envelope.bottom-envelope.top)});
        if(visual)visual.Offset({contentX*unit,contentY*unit,0});
        if(!resizePreparing){auto region=NativeCornerGeometry::GuardedRegion(panel.left-envelope.left,panel.top-envelope.top,panel.right-envelope.left+1,panel.bottom-envelope.top+1,static_cast<int>(2*MaterialRadius()*unit),static_cast<int>(2*MaterialRadius()*unit));if(!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);}
    }
    bool MotionPanel()const{return LocalDockPreview()||AnimatedContext()||Flyout()|| LocalPicker()||ToolbarDropdown()||Modal()||kind==L"@magic/apps-menu";}
    void SetMotionInputs(bool show){
        for(auto const &[id,edit]:edits){auto row=std::find_if(rows.begin(),rows.end(),[&](auto const&r){return r.id==id;});
            bool showEdit=show&&!resizeInputsBlocked&&row!=rows.end()&&EditInView(*row);
            ShowInput(id,showEdit);}
    }
    void FocusReadyInput(){
        auto foreground=GetForegroundWindow();if(foreground!=hwnd&&!InputFamily(foreground))return;
        if(kind==L"@magic/apps-menu"){
            for(auto id:{L"folder-name",L"search"}){
                auto input=edits.find(id);
                if(input!=edits.end()&&IsWindowVisible(input->second)){SetFocus(input->second);break;}
            }
        }else if(LocalPicker()){
            auto input=edits.find(L"picker-search");
            if(input!=edits.end()&&IsWindowVisible(input->second))SetFocus(input->second);
        }else if(kind==L"@magic/network-popup")for(auto const &row:rows)if(row.control==L"password"&&edits.contains(row.id)&&IsWindowVisible(edits[row.id])){SetFocus(edits[row.id]);break;}
    }
    void ResetPanelMotion(bool restoreContent=true){
        if(hwnd){KillTimer(hwnd,88);KillTimer(hwnd,89);}
        previewCompletion.Cancel();
        bool wasOpening=std::exchange(opening,false);
        if(popupRoot){popupRoot.StopAnimation(L"Scale");popupRoot.StopAnimation(L"Offset");popupRoot.StopAnimation(L"Opacity");popupRoot.Scale({1,1,1});popupRoot.Offset({0,0,0});popupRoot.Opacity(1);}
        if(shade){shade.StopAnimation(L"Opacity");shade.Opacity(1);}
        if(restoreContent&&wasOpening&&visible&&!dismissing){
            SetMotionInputs(true);UpdateTaskPreviews();
            if(LocalPicker()&&std::exchange(pickerCatalogPending,false))LoadPickerCatalog();
        }
    }
    bool PanelAbove()const{return kind==L"@magic/apps-menu"||Str(packet.GetNamedObject(L"payload"),L"alignY")==L"End";}
    void AnimatePanel(bool close){
        if(!popupRoot)return;
        if(LocalDockPreview()){AnimatePreview(close);return;}
        if(SpringPanel()){
            namespace Motion=NativeInteractionMotion::FluidPanel;
            if(!close)ResetPanelMotion(false);
            opening=!close;
            if(hwnd)KillTimer(hwnd,89);
            SetMotionInputs(false);
            const float unit=dpi/96;
            const bool grid=DesktopGrid();
            if(grid)AnimateDesktopGrid(close);
            if(grid)NativeInteractionMotion::AppGrid::Play(app.graphics.compositor,popupRoot,
                {(contentX+width/2)*unit,(contentY+height/2)*unit,0},close);
            else Motion::Play(app.graphics.compositor,popupRoot,{}, {(contentX+width/2)*unit,(contentY+height)*unit,0},unit,close);
            const int duration=grid?NativeInteractionMotion::AppGrid::OpenMs:Motion::OpenMs;
            if(!close&&(!hwnd||!SetTimer(hwnd,89,duration+16,nullptr)))ResetPanelMotion();
            return;
        }
        if(AnimatedContext()){
            if(close){opening=false;if(hwnd)KillTimer(hwnd,89);NativeContextMotion::Exit(app.graphics.compositor,popupRoot);return;}
            ResetPanelMotion(false);opening=true;auto &c=app.graphics.compositor;float unit=dpi/96,start=contextChild?.9f:.78f;
            popupRoot.CenterPoint({(contentX+contextOrigin.x)*unit,(contentY+contextOrigin.y)*unit,0});popupRoot.Scale({start,start,1});popupRoot.Opacity(0);
            float shift=contextChild?(contextFlipped?6.f:-6.f)*unit:0;popupRoot.Offset({shift,0,0});NativeContextMotion::Enter(c,popupRoot,contextChild);
            if(contextChild){auto move=NativeInteractionMotion::DockSpringVector(c,{shift,0,0},{0,0,0});move.Duration(std::chrono::milliseconds(NativeContextMotion::SubMs));popupRoot.StartAnimation(L"Offset",move);}
            if(!hwnd||!SetTimer(hwnd,89,(contextChild?NativeContextMotion::SubMs:NativeContextMotion::RootMs)+16,nullptr))ResetPanelMotion();return;
        }
        if(ToolbarDropdown()||kind==L"@magic/power-menu"){
            if(close){opening=false;if(hwnd)KillTimer(hwnd,89);NativeContextMotion::Exit(app.graphics.compositor,popupRoot);if(Modal()&&shade)NativeInteractionMotion::Opacity(app.graphics.compositor,shade,0,NativeContextMotion::CloseMs);return;}
            ResetPanelMotion(false);opening=true;auto &c=app.graphics.compositor;
            auto pose=NativeInteractionMotion::Panel(width,height,false,PanelAbove(),1,Modal());
            popupRoot.CenterPoint({(contentX+(!Modal()&&motionAnchorX>=0?motionAnchorX:pose.origin.x))*dpi/96,(contentY+pose.origin.y)*dpi/96,0});popupRoot.Scale({.78f,.78f,1});popupRoot.Opacity(0);
            SetMotionInputs(false);NativeContextMotion::EnterPanel(c,popupRoot,std::max(width,height));if(Modal()&&shade){shade.Opacity(0);NativeInteractionMotion::Opacity(c,shade,1,120);}
            if(!hwnd||!SetTimer(hwnd,89,NativeContextMotion::RootMs+16,nullptr))ResetPanelMotion();return;
        }
        if(Flyout()){
            ResetPanelMotion(false);auto &c=app.graphics.compositor;auto pose=NativeHintPlacement::Motion(packet.GetNamedObject(L"payload",JsonObject{}),width,height);float unit=dpi/96;
            popupRoot.CenterPoint({(contentX+pose.x)*unit,(contentY+pose.y)*unit,0});
            if(close){NativeInteractionMotion::Vector(c,popupRoot,L"Scale",{.93f,.93f,1},NativeInteractionMotion::CloseMs);NativeInteractionMotion::Vector(c,popupRoot,L"Offset",{0,pose.exitY*unit,0},NativeInteractionMotion::CloseMs);NativeInteractionMotion::Opacity(c,popupRoot,0,NativeInteractionMotion::CloseMs);}
            else{opening=true;popupRoot.Scale({.62f,.62f,1});popupRoot.Offset({0,pose.enterY*unit,0});popupRoot.Opacity(0);auto spring=NativeInteractionMotion::DockSpringVector(c,{.62f,.62f,1},{1,1,1});spring.Duration(std::chrono::milliseconds(520));popupRoot.StartAnimation(L"Scale",spring);auto offset=NativeInteractionMotion::DockSpringVector(c,{0,pose.enterY*unit,0},{0,0,0});offset.Duration(std::chrono::milliseconds(520));popupRoot.StartAnimation(L"Offset",offset);NativeInteractionMotion::Opacity(c,popupRoot,1,220);if(!SetTimer(hwnd,89,536,nullptr))ResetPanelMotion();}return;
        }
        bool picker=LocalPicker();auto payload=packet.GetNamedObject(L"payload");bool above=PanelAbove();
        auto pose=NativeInteractionMotion::Panel(width,height,picker,above,1,Modal());float factor=pose.scale,shift=pose.offset.y*dpi/96;
        popupRoot.CenterPoint({(contentX+(!Modal()&&motionAnchorX>=0?motionAnchorX:pose.origin.x))*dpi/96,(contentY+pose.origin.y)*dpi/96,0});
        if(!close){ResetPanelMotion(false);opening=true;popupRoot.Scale({factor,factor,1});popupRoot.Offset({0,shift,0});popupRoot.Opacity(0);if(Modal()&&shade)shade.Opacity(0);}
        else {opening=false;KillTimer(hwnd,89);}
        SetMotionInputs(false);for(auto thumbnail:taskThumbnails)DwmUnregisterThumbnail(thumbnail);taskThumbnails.clear();taskPreviewBytes=0;
        int ms=close?NativeInteractionMotion::CloseMs:NativeInteractionMotion::OpenMs;auto &c=app.graphics.compositor;
        NativeInteractionMotion::Vector(c,popupRoot,L"Scale",close?float3{factor,factor,1}:float3{1,1,1},ms);
        NativeInteractionMotion::Vector(c,popupRoot,L"Offset",close?float3{0,shift,0}:float3{},ms);
        NativeInteractionMotion::Opacity(c,popupRoot,close?0.f:1.f,ms);
        if(Modal()&&shade)NativeInteractionMotion::Opacity(c,shade,close?0.f:1.f,ms);
        if(!close&&!SetTimer(hwnd,89,NativeInteractionMotion::OpenMs+16,nullptr))ResetPanelMotion();
    }
    void FadeIn(){if(MotionPanel()){if(NativeMotion(app.model))AnimatePanel(false);else ResetPanelMotion();return;}if(!visual)return;visual.StopAnimation(L"Opacity");visual.Opacity(1);BOOL enabled=TRUE;
        SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);if(!enabled||!NativeMotion(app.model))return;
        auto animation=app.graphics.compositor.CreateScalarKeyFrameAnimation();animation.InsertKeyFrame(0,0);animation.InsertKeyFrame(1,1);
        animation.Duration(std::chrono::milliseconds(150));visual.StartAnimation(L"Opacity",animation);
    }
    std::vector<HTHUMBNAIL> taskThumbnails;
    size_t taskPreviewBytes=0;
    bool iconReady=false, contextMenuOpen=false;
    void UpdateTaskPreviews();void BuildDockPreviewRows();void PaintDockPreview(ID2D1DeviceContext *,bool includeRetained=true);void UpdateDockPreviewThumbnails();
    NativeToolbarSvg previewSvg;float previewScroll=0;
    com_ptr<ID2D1Bitmap1> dockPreviewIcon;
    com_ptr<ID2D1Bitmap1> dockMediaCover;
    size_t dockMediaCoverBytes=0;
    void LayoutDockMediaPreview();
    void PaintDockMediaPreview(ID2D1DeviceContext *);
    bool DockMediaPreview()const{return LocalDockPreview()&&packet&&Data().HasKey(L"dockMedia");}
    bool DockWindowPreview()const{return LocalDockPreview()&&!DockMediaPreview();}
    NativePreviewMotion::Options previewMotion;
    std::wstring previewSide=L"Bottom";
    float2 previewOrigin{};
    NativeSharedPreview::PreviewGraphics* previewGraphics=nullptr;
    NativeSharedPreview::ThumbnailLayer previewThumbnails;
    NativeSharedPreview::AnimationCompletion previewCompletion;
    bool previewSourcesDirty=true;
    Compositor const& PopupCompositor() const {
        return previewGraphics?previewGraphics->compositor:app.graphics.compositor;
    }
    CompositionGraphicsDevice const& PopupDrawingDevice() const {
        return previewGraphics?previewGraphics->drawing:app.graphics.composition;
    }
    struct PreviewMeasurement { SIZE observed{},source{}; };
    std::map<HWND,PreviewMeasurement> previewMeasurements;
    bool previewMeasureQueued=false;
    RECT previewWork{};
    std::wstring previewPressed;
    NativePreviewMotion::Layout previewLayout;
    NativeSharedPreview::CardVisualLayer previewCards;
    void SyncDockPreviewPose();
    struct DockPreviewResize {
        NativePreviewMotion::ResizeClock::time_point started{};
        RECT from{},host{},painted{};
        SIZE raster{};
        std::shared_ptr<NativePreviewMotion::ResizeFrames> frames;
        bool Active()const{return started!=NativePreviewMotion::ResizeClock::time_point{};}
        std::map<std::wstring,float2> origins;
        float progress=1;
    } previewResize;
    static constexpr UINT_PTR DockPreviewResizeTimer=109;
    NativePreviewMotion::Layout DockPreviewLayout(JsonObject const &payload,RECT work,JsonArray const &windows);
    void UpdateDockPreviewList(JsonArray const &windows,JsonObject const &payload,RECT work);
    void LayoutDockPreviewRows();
    bool ScrollDockPreview(float scroll);
    static constexpr UINT DockPreviewFrameMessage=WM_APP+157;
    static constexpr UINT DockPreviewMeasureMessage=WM_APP+158;
    void PositionDockPreview(RECT bounds,bool retainHost=false);
    void TickDockPreviewResize(NativePreviewMotion::ResizeClock::time_point now=NativePreviewMotion::ResizeClock::now());
    void ResetDockPreviewResize();
    void ClearTaskPreviews();
    void AnimatePreview(bool close);
    static constexpr UINT DockPreviewFinishedMessage=WM_APP+166;
    SpriteVisual refreshVisual{nullptr};CompositionDrawingSurface refreshSurface{nullptr};std::wstring refreshId;ULONGLONG refreshUntil=0;size_t refreshBytes=0;
    bool StartRefreshFeedback(PopupRow const &);void SyncRefreshFeedback();void StopRefreshFeedback();
    std::map<std::wstring,NativeMarquee> textMarquees;size_t marqueeBytes=0;
    void SyncTextMarquees();void ClearTextMarquees(){for(auto &[_,m]:textMarquees)m.Release();textMarquees.clear();marqueeBytes=0;}
    bool LocalDockPreview()const{return kind==L"@magic/dock-preview";}
    virtual void MiddleActivate(int){}
    HWND tooltip=nullptr;
    std::wstring tooltipText;
    HWND changedEdit=nullptr;
    HFONT inputFont=nullptr;
    int inputLineHeight=0;
    std::wstring pickerType,pickerBoard,pickerCategory=L"added",pickerQuery;
    POINT pickerCell{};bool pickerHasCell=false;
    int pickerSize=0;bool pickerConfirm=false,pickerDetail=false,pickerShowsStatus=false,pickerCatalogPending=false;
    bool pickerAddPending=false,pickerFlightHidden=false;uint64_t pickerViewEpoch=0,pickerPendingEpoch=0;
    void SetPickerStatusVisible(bool shown);
    float pickerDetailScale=1;
    float pickerX=0,pickerY=0,pickerMaxX=0,pickerMaxY=0,pickerGalleryX=0,pickerGalleryY=0;
    static constexpr UINT_PTR PickerMotionTimer=108;
    ContainerVisual pickerPaneMotion{nullptr};
    long long pickerRevision=0;
    JsonArray pickerCatalog{};
    JsonArray pickerDefinitions{nullptr};
    JsonArray PickerDefinitions()const;
    JsonObject PickerDefinition(std::wstring_view type)const;
    D2D1_SIZE_F PickerStep()const;
    float PickerRail()const;
    D2D1_RECT_F PickerPane()const;
    D2D1_RECT_F PickerViewport()const;
    int PickerInstances()const;
    void LoadPickerCatalog();void PickerMenu(int index,POINT point);
    void PaintPickerPane(ID2D1DeviceContext *,float top=-FLT_MAX,float bottom=FLT_MAX);
    void StopPickerPaneMotion();
    void SwitchPickerPane(bool forward);
    void PickerSearchChanged();
    void ScrollPicker(float amount,bool horizontal);
    bool BackPicker();
    bool LocalPicker()const{return kind==L"@magic/card-picker";}
    bool LocalTooltip()const{return kind==L"@magic/bar-tooltip";}
    bool LocalContext()const{return kind==L"@magic/context-menu";}
    std::function<void(std::wstring const &)> contextAction;
    std::function<void()> contextDismiss;
    static constexpr UINT ContextOutsideMessage=WM_APP+146;
    std::function<void(uint64_t)> contextOutside;
    NativeMenuDwell menuDwell;
    std::function<void(std::wstring const &)> contextHover,contextPrepare;
    std::function<void()> contextBack;
    std::function<bool(HWND)> contextFamily;
    std::function<bool(ID2D1DeviceContext*,std::wstring const&,D2D1_RECT_F)> contextIcon;
    std::vector<bool> contextQuick;std::wstring contextExpanded;
    bool ContextChildView()const{return packet&&packet.HasKey(L"payload")&&Num(packet.GetNamedObject(L"payload"),L"contextDepth")>0;}
    float ContextPadding()const{return NativeContextLayout::Padding*2;}
    float ContextViewport()const{return std::max(1.f,height-ContextPadding());}
    bool ContextOverflows()const{return contextVertical&&contextTotal>ContextViewport();}
    bool contextVertical=false;
    void ScrollContext(float offset){
        contextScroll=std::clamp(offset,0.f,std::max(0.f,contextTotal-ContextViewport()));
        BuildContextRows();Draw();
    }
    float contextColumnWidth=0;
    int contextColumns=1;
    struct ContextLayout {float width,height,columnWidth;int columns;};
    static ContextLayout MeasureContext(JsonArray const &values,std::wstring const &style,float maximumWidth,float maximumHeight,float preferredWidth,bool child=false){
        auto layout=NativeContextLayout::Measure(NativeContextStyle::Items(values),child,style==L"toolbar",maximumWidth,maximumHeight,preferredWidth);
        return {layout.width,layout.height,layout.columnWidth,layout.columns};
    }
    void LayoutContext(float maximumWidth,float maximumHeight,float preferredWidth){
        auto layout=MeasureContext(Data().GetNamedArray(L"rows"),Str(Data(),L"menuStyle"),maximumWidth,maximumHeight,preferredWidth,ContextChildView());
        width=layout.width;height=layout.height;contextColumnWidth=layout.columnWidth;contextColumns=layout.columns;contextScroll=0;contextVertical=false;
    }
    float contextScroll=0,contextTotal=0,contextDragY=0,contextDragStart=0;
    bool contextDragging=false,contextScrollbarHover=false;
    float ContextRowHeight(JsonObject const &row)const{return Str(row,L"control")==L"separator"?NativeContextLayout::Separator:Str(row,L"control")==L"header"?NativeContextLayout::Header:ContextChildView()?NativeContextLayout::ChildRow:NativeContextLayout::Row;}
    void BuildContextRows();void PaintContext(ID2D1DeviceContext *c);
    RECT ContextWorkArea(RECT work)const{
        auto payload=packet.GetNamedObject(L"payload");
        return NativeContextMotion::ExcludeBar(work,Str(payload,L"contextBarSide"),static_cast<int>(Num(payload,L"contextBarBoundary")),dpi/96);
    }
    float ContextPreferredWidth(){
        float preferred=ContextChildView()?NativeContextLayout::ChildPreferred:NativeContextLayout::Preferred;
        auto measure=[&](std::wstring const &text,float size){com_ptr<IDWriteTextLayout> layout;check_hresult(app.graphics.text->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),app.graphics.Format(size,false,400),4096,100,layout.put()));DWRITE_TEXT_METRICS metrics{};check_hresult(layout->GetMetrics(&metrics));return metrics.widthIncludingTrailingWhitespace;};
        for(auto const &v:Data().GetNamedArray(L"rows")){auto row=v.GetObject();auto label=Str(row,L"label");auto tab=label.find(L'\t');auto shortcut=tab==label.npos?L"":label.substr(tab+1);if(tab!=label.npos)label.resize(tab);
            auto control=Str(row,L"control");if(control==L"separator"||control==L"folder-style")continue;
            if(NativeContextLayout::QuickKey(Str(row,L"detail"))){preferred=std::max(preferred,252.f);continue;}
            float trailing=control==L"submenu"||Bool(row,L"checked")?30.f:10.f;
            float reserved=NativeContextLayout::Padding*2+38+trailing+(shortcut.empty()?0:measure(shortcut,NativePanelType::Caption)+8);
            preferred=std::max(preferred,std::min(420.f,measure(label,NativePanelType::Body)+reserved));}
        return preferred;
    }

    std::optional<RECT> FitContextWork(RECT work){
        float scale=dpi/96,preferred=ContextPreferredWidth();
        auto payload=packet.GetNamedObject(L"payload");
        // Folder avoidance is a root-menu constraint. Submenus are placed
        // beside their parent row within the display's work area.
        if(ContextChildView()||!payload.HasKey(L"contextAvoidFolder")){
            LayoutContext((work.right-work.left)/scale-12,(work.bottom-work.top)/scale-12,preferred);
            return work;
        }
        auto values=Data().GetNamedArray(L"rows");
        auto style=Str(Data(),L"menuStyle");
        auto natural=MeasureContext(values,style,preferred,4096,preferred,ContextChildView());
        auto in=payload.GetNamedObject(L"contextAvoidFolder");
        RECT cover{static_cast<LONG>(Num(in,L"left")),static_cast<LONG>(Num(in,L"top")),
            static_cast<LONG>(Num(in,L"right")),static_cast<LONG>(Num(in,L"bottom"))};
        std::optional<RECT> best;
        float bestScore=0;
        for(auto area:NativeContextMotion::FolderRegions(work,cover,scale)){
            float maxWidth=(area.right-area.left)/scale-12,maxHeight=(area.bottom-area.top)/scale-12;
            if(maxWidth>=natural.width&&maxHeight>=natural.height){
                LayoutContext(maxWidth,maxHeight,preferred);
                return area;
            }
            if(maxWidth<145||maxHeight<70)continue;
            float score=std::min(maxWidth,natural.width)/natural.width*std::min(maxHeight,natural.height)/natural.height;
            if(score>bestScore){best=area;bestScore=score;}
        }
        // On a very small display even a scrollable menu may not fit beside
        // a card. Protect the actual corner before allowing partial overlap.
        if(!best&&Bool(payload,L"contextAvoidCard")){
            LONG side=static_cast<LONG>(std::ceil(28*scale));
            RECT grip{cover.right-side,cover.bottom-side,cover.right,cover.bottom};
            for(auto area:NativeContextMotion::FolderRegions(work,grip,scale)){
                if((area.right-area.left)/scale>=157&&(area.bottom-area.top)/scale>=82){best=area;break;}
            }
            if(!best){LayoutContext((work.right-work.left)/scale-12,(work.bottom-work.top)/scale-12,preferred);return work;}
        }
        if(!best)return {};
        width=std::min(natural.width,(best->right-best->left)/scale-12);
        height=std::min(natural.height,(best->bottom-best->top)/scale-12);
        contextColumnWidth=width;contextColumns=1;contextVertical=height<natural.height;contextScroll=0;
        return best;
    }
    RECT ContextBounds(POINT anchor,RECT work){
        auto payload=packet.GetNamedObject(L"payload");float scale=dpi/96;
        int pw=static_cast<int>(std::ceil(width*scale)),ph=static_cast<int>(std::ceil(height*scale));
        std::optional<NativeContextMotion::Placement> folderPlacement;
        if(!ContextChildView()&&payload.HasKey(L"contextAvoidFolder")){
            auto cover=payload.GetNamedObject(L"contextAvoidFolder");
            RECT bounds{static_cast<LONG>(Num(cover,L"left")),static_cast<LONG>(Num(cover,L"top")),
                static_cast<LONG>(Num(cover,L"right")),static_cast<LONG>(Num(cover,L"bottom"))};
            folderPlacement=NativeContextMotion::PlaceFolder(bounds,anchor,work,pw,ph,scale);
        }
        auto offset=[](std::wstring const &align,int size){return align==L"Center"?size/2:align==L"End"?size:0;};
        int x=anchor.x-offset(Str(payload,L"alignX"),pw),y=anchor.y-offset(Str(payload,L"alignY"),ph);
        contextChild=Num(payload,L"contextDepth")>0;contextFlipped=Bool(payload,L"contextFlipped");
        if(contextChild&&payload.HasKey(L"contextParentLeft")){
            auto side=NativeContextMotion::ChildX(static_cast<int>(Num(payload,L"contextParentLeft")),static_cast<int>(Num(payload,L"contextParentRight")),pw,work,scale);
            anchor.x=x=side.x;contextFlipped=side.flipped;payload.Insert(L"contextFlipped",JsonValue::CreateBooleanValue(side.flipped));
        }
        x=std::clamp(x,static_cast<int>(work.left),std::max(static_cast<int>(work.left),static_cast<int>(work.right)-pw));
        y=std::clamp(y,static_cast<int>(work.top),std::max(static_cast<int>(work.top),static_cast<int>(work.bottom)-ph));
        if(folderPlacement){x=folderPlacement->x;y=folderPlacement->y;contextOrigin=folderPlacement->origin;}
        contentX=contentY=0;
        if(AnimatedContext()){
            if(!folderPlacement){
                auto placement=NativeContextMotion::Place(anchor,work,pw,ph,scale,contextChild,contextFlipped,static_cast<float>(Num(payload,L"contextAnchorY",anchor.y+22*scale)));
                if(!DesktopContext()&&!contextChild)contextOrigin={std::clamp((anchor.x-x)/scale,4.f,std::max(4.f,width-4)),std::clamp((anchor.y-y)/scale,4.f,std::max(4.f,height-4))};
                else{x=placement.x;y=placement.y;contextOrigin=placement.origin;}
            }
            contentX=NativeContextMotion::Gutter(width);contentY=NativeContextMotion::Gutter(height);
            x-=static_cast<int>(contentX*scale);y-=static_cast<int>(contentY*scale);pw+=static_cast<int>(2*contentX*scale);ph+=static_cast<int>(2*contentY*scale);
        }
        return {x,y,x+pw,y+ph};
    }
    void SetContextRows(JsonArray const &values){
        menuDwell.Cancel();Data().Insert(L"rows",values);scroll=0;focus=-1;hover=-1;contextScroll=0;
        if(hwnd){auto position=packet.GetNamedObject(L"payload").GetNamedObject(L"desiredPosition");POINT anchor{static_cast<LONG>(Num(position,L"x")),static_cast<LONG>(Num(position,L"y"))};
            MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromPoint(anchor,MONITOR_DEFAULTTONEAREST),&monitor);float scale=dpi/96;
            auto work=FitContextWork(ContextWorkArea(monitor.rcWork));
            if(!work){FinishHide(false,false);return;}
            auto bounds=ContextBounds(anchor,*work);int pw=bounds.right-bounds.left,ph=bounds.bottom-bounds.top;
            NativeLayerPosition(hwnd,bounds.left,bounds.top,pw,ph,SWP_NOACTIVATE);
            if(AnimatedContext())SetWindowRgn(hwnd,nullptr,FALSE);
            else{auto region=NativeCornerGeometry::GuardedRegion(0,0,pw+1,ph+1,static_cast<int>(2*MaterialRadius()*scale),static_cast<int>(2*MaterialRadius()*scale));if(!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);}
            popupRoot.Size({static_cast<float>(pw),static_cast<float>(ph)});popupScene.Size({static_cast<float>(pw),static_cast<float>(ph)});
            visual.Offset({contentX*scale,contentY*scale,0});ResetPanelMotion();Release();
        }BuildRows();Draw();
    }
    JsonObject PickerDefinition()const;
    void BuildPickerRows();void PaintPicker(ID2D1DeviceContext *c,float top=-FLT_MAX,float bottom=FLT_MAX);void PickerActivate(PopupRow const &row);
    bool PowerView() const;
    bool AiWeb()const{return kind==L"@magic/ai-web";}
    bool AiWebPinned()const{return AiWeb()&&packet&&Bool(Data(),L"aiWebPinned");}
    void LayoutAiWeb();
    void PaintAiWeb(ID2D1DeviceContext *);
    float AiWebHeight()const;
    bool DisplayView()const{return packet&&Bool(Data(),L"nativeDisplayView");}
    bool CenterPanel()const{return kind==L"@magic/notifications"||kind==L"@magic/quick-settings"&&!PowerView()&&!DisplayView();}
    bool ConnectivityPanel()const{return kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup";}
    bool FunctionalPanel()const{return AiWeb()||kind==L"@magic/quick-settings"||kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/media-popup"||kind==L"@magic/notifications";}
    bool MusicView()const{return packet&&kind==L"@magic/media-popup"&&Bool(Data(),L"nativeMusicView");}
    std::wstring musicPress,musicDropTarget;float2 musicPressPoint{};bool musicDragging=false,musicEditing=false,musicAlways=false,musicDirty=false,musicSubmittedAlways=false;
    static constexpr UINT_PTR MusicSaveTimer=0x4d53;
    std::wstring musicSubmittedText;
    int musicTextLimit=20,musicSubmittedLimit=20,musicWidthStart=20,musicWheel=0;
    bool musicAutoWidth=false,musicSubmittedAuto=false,musicWidthConfigured=false,musicSubmittedWidth=false,musicWidthHeld=false;
    void SetMusicLimit(int index);bool MusicWidthPointer(UINT,WPARAM,LPARAM);
    void ScheduleMusicSave(bool immediate=false);void FlushMusicSave();std::wstring MusicText()const;
    bool MusicAction(PopupRow const &);
    float MusicWidth()const;
    void LayoutMusicPanel();void PaintMusicPanel(ID2D1DeviceContext *);bool MusicPointer(UINT,WPARAM,LPARAM);void MusicReorder(std::wstring const &,std::wstring const &);
    bool quickDevices=false,audioAdvanced=false,resizeDisclosure=false;
    void RelayoutDisclosure();
    void LayoutCenterPanel();void PaintCenterPanel(ID2D1DeviceContext *);
    void PaintCenterTile(NativePaint &,int,D2D1_RECT_F,bool floating,bool feedback);
    D2D1_RECT_F CenterFloatingBounds(D2D1_RECT_F tile)const;
    void SyncCenterMotion();
    void ReleaseCenterMotion(bool keepFloating=false);
    bool ControlCenterHome() const {return kind==L"@magic/quick-settings"&&packet&&Bool(Data(),L"nativeControlCenter");}
    bool ControlCenterEditing() const {return ControlCenterHome()&&!quickDevices&&Bool(Data(),L"centerEditing");}
    static constexpr UINT_PTR CenterDragTimer=110;
    std::optional<NativeCenterDrag> centerDrag;
    static D2D1_RECT_F CenterRemoveRect(D2D1_RECT_F);
    std::vector<int> CenterRows(bool catalog,bool preview) const;
    int CenterTileHit(float x,float y) const;
    bool PressCenter(float x,float y);
    void MoveCenter(float x,float y);
    bool ReleaseCenter(float x,float y);
    void TickCenterDrag();
    void CancelCenter(bool redraw=true,bool flush=true);
    bool DeferCenterUpdate(JsonObject const &);
    void CenterMenu(int index,POINT);
    void ChangeCenter(std::wstring_view operation,std::wstring const &module,std::wstring const &destination=L"",bool after=false);
    std::shared_ptr<NativePopupResize> resizeMotion;
    JsonObject resizePending{nullptr};bool resizePreparing=false,resizePainting=false,resizeInputsBlocked=false,resizeImmediate=false,resizePendingDisclosure=false;
    float resizeRasterScale=1;
    bool TryResizeUpdate(JsonObject const &);void FinishResize(bool redraw=true,bool flush=true,bool animatePending=false);size_t ResizeBytes()const;
    float FunctionalHeight(RECT const &work,float unit)const{
        if(AiWeb())return std::min(AiWebHeight(),(work.bottom-work.top)/unit-20);
        bool tray=kind==L"@magic/system-tray",user=kind==L"@magic/user-menu",ime=kind==L"@magic/keyboard-selector";
        float minimum=tray?108.f:user?180.f:ime?170.f:MusicView()?164.f:kind==L"@magic/notifications"?162.f:200.f;
        float content=NotificationDrawer()?NotificationDesiredHeight():tray?NativePanelLayout::TrayHeight(TrayCount(),width,trayList):user?UserMenuHeight():ime?NativePanelLayout::KeyboardHeight(Data().GetNamedArray(L"layouts",JsonArray{}).Size()):functionalExtent+(MusicView()||PowerView()||Bool(Data(),L"nativeApplicationAudioTargets")?18:kind==L"@magic/bluetooth-popup"?NativePanelLayout::BluetoothFooter:kind==L"@magic/network-popup"?NativePanelLayout::NetworkFooter:ControlCenterEditing()?22:66);
        float next=std::min(std::max(minimum,content),(work.bottom-work.top)/unit-20);next=std::min(next,(8*1024*1024.f)/(width*unit*unit*4)*.998f);
        float limit=NativeGlassHeightLimit(width,unit,MaterialTier(),dark,app.graphics.translucency);return limit>=minimum?std::min(next,limit):next;
    }
    bool NotificationDrawer()const{return kind==L"@magic/notifications"&&Bool(Data(),L"nativeNotificationPanel");}
    D2D1_RECT_F quietDrawer{};float quietScroll=0,quietScrollMax=0;
    std::map<std::wstring,D2D1_RECT_F> notificationPreviewRects; // Derived layout only, never image identity.
    NativeNotificationLayout::Hold quietHold;std::wstring quietEditing;bool quietCommitting=false;
    static constexpr UINT QuietRepeatTimer=203;
    void LayoutNotificationPanel();void PaintNotificationPanel(ID2D1DeviceContext*);float NotificationDesiredHeight()const;
    bool QuietPointer(UINT,WPARAM,LPARAM);void StopQuietHold(bool finish=false);void BeginQuietInput(PopupRow const&);void CommitQuietInput(bool);
    bool QuietEditMessage(HWND,UINT,WPARAM);bool NormalizeQuietInput(HWND);void CancelQuietInput();
    void LayoutFunctionalPanel();void PaintFunctionalPanel(ID2D1DeviceContext *);
    struct FunctionalFrame{D2D1_RECT_F rect;std::wstring label;};
    std::vector<FunctionalFrame> functionalFrames,functionalSections;
    std::set<std::wstring> functionalPinned;
    float functionalTop=58,functionalBottom=0,functionalOverflow=0,functionalExtent=0;
    NativeOfficialPanelSvg officialPanelIcons;
    D2D1_RECT_F RangeTrack(PopupRow const &row)const{auto r=row.rect;if(MusicView()&&row.id==L"music-custom-text-limit")return {r.left+14,r.top+6,r.right-14,r.bottom-6};if(kind==L"@magic/media-popup"&&row.id.starts_with(L"volume:")&&row.id!=L"volume:microphone")return {r.left+46,r.top+6,r.right-16,r.bottom-6};bool compact=!Flyout()&&(kind==L"@magic/media-popup"||kind==L"@magic/quick-settings"&&!PowerView()&&!DisplayView());return {r.left+(compact?52:12),r.bottom-34,r.right-(compact?54:12),r.bottom-6};}
    float ContentTop()const{return AiWeb()?14.f:kind==L"@magic/quick-settings"&&!PowerView()&&!DisplayView()?14.f:kind==L"@magic/apps-menu"?18.f:54.f;}
    void LayoutPreview70();
    bool UpdateAppearanceIconSource(JsonObject const &row,std::wstring const &key);
    void LoadAppearanceIcon(JsonObject const &row,std::wstring const &key,std::wstring const &png);
    void RestoreStartIcons();
    std::wstring searchChoice;
    void PaintCardSearch(NativePaint &p,PopupRow const &row)const{
        auto b=row.rect;
        NativeStartSearchCard::Layout layout(b.right-b.left,b.bottom-b.top);
        PaintEdit(p,row,(b.bottom-b.top)*.42f);
        auto r=layout.icon;
        if(!DesktopGrid()){r.left-=6;r.right-=6;}
        p.Icon(L"search",{b.left+r.left,b.top+r.top,b.left+r.right,b.top+r.bottom},p.theme.MaterialMuted());
        auto field=edits.find(row.id);
        if(field==edits.end()||(!GetWindowTextLengthW(field->second)&&!composingInputs.contains(field->second)))
            p.Text(NativeStartSearchCard::Hint,{b.left+(DesktopGrid()?layout.field.left:34.f)+2,b.top,b.right-16,b.bottom},
            NativePanelType::Body,p.theme.MaterialMuted());
    }
    void LayoutAppsPanel();
    JsonArray AppsSelectorRows(bool letters) const;
    void ShowAppsSelector(PopupRow const &);
    NativeAppsPanel::CatalogFlow appsCatalog;
    std::vector<std::pair<std::wstring,D2D1_RECT_F>> appsLetterHeadings;
    void PaintAppsPanel(ID2D1DeviceContext*);
    void LayoutAppsSearch();
    void PaintAppsSearch(ID2D1DeviceContext*);
    float appsSearchSplit=0;
    void PaintAppsIcon(NativePaint&,PopupRow const&,D2D1_RECT_F,bool,D2D1_COLOR_F,JsonObject const& metadata=JsonObject{nullptr});
    bool AppsTilePressed() const;
    bool AppsDragSource(int index) const;
    bool AppsFolderOpen() const;
    bool CloseAppsFolder();
    void BeginAppsRename(PopupRow const &);
    void FinishAppsRename(bool save,bool restoreFocus=true);
    bool appsRenaming=false;
    NativeAppsPanel::DropSpot AppsDropAt(float x,float y) const;
    void BuildAppsPreview(NativeAppsPanel::DropSpot);
    void PaintAppsTile(NativePaint&,int,D2D1_RECT_F,bool);
    void PaintAppsGrid(NativePaint&,bool child);
    void PaintAppsFolder(ID2D1DeviceContext*);
    void SyncAppsShifts();
    void ReleaseAppsShifts();
    void SyncAppsFolderVisual();
    void ReleaseAppsFolderVisual();
    void MoveAppsDrag(float x,float y);
    bool ResetAppsDrag();
    void FinishAppsDrop();
    bool ReleaseAppsPress(int target,float x,float y);
    NativeAppsPanel::Grid appsRootGrid,appsChildGrid;
    NativeAppsPanel::DragGrid appsRootShift,appsChildShift;
    NativeAppsPanel::DropSpot appsDrop;
    D2D1_RECT_F appsFolderBounds{};
    D2D1_POINT_2F appsDragPoint{};
    SpriteVisual appsDragImage{nullptr},appsFolderVisual{nullptr};
    CompositionDrawingSurface appsFolderSurface{nullptr};
    std::wstring appsFolderVisualId;
    bool appsFolderClosing=false,appsGroupDragging=false,appsDropPending=false;
    ULONGLONG appsDropReady=0,appsDropDeadline=0;
    JsonObject appsDeferredDrop{nullptr};
    size_t appsShiftBytes=0;
    int appsDropHover=-1;
    void ScrollApps(int target,bool child=false,float fraction=0);
    void WheelApps(int delta,bool child);
    void TickAppsWheel(ULONGLONG now=NativeInteractionMotion::DockHoverNow());
    void StopAppsWheel(bool reset=false);
    NativeAppsPanel::Scrollbar AppsScrollbar(bool child)const;
    void PaintAppsScrollbar(NativePaint &,bool child);
    bool AppsScrollbarPointer(UINT,WPARAM,LPARAM);
    void CancelAppsScrollbar();
    void FlushAppsScrollbar();
    struct AppsScrollTarget{int row;bool child;};
    std::optional<AppsScrollTarget> appsQueuedScroll;
    std::optional<float> appsScrollGrab;
    bool appsScrollChild=false;
    int appsPendingScroll=-1,appsChildPending=-1,appsChildScroll=0,appsChildOverflow=0,appsWheel=0;
    NativeWheelMotion appsWheelMotion;
    bool appsWheelChild=false,appsWheelArmed=false;
    std::array<float,2> appsScrollFraction{};
    ULONGLONG appsRequestedAt=0;
    float UserMenuHeight()const{return std::max(106.f,functionalExtent)+20;}
    void PaintPreview70(ID2D1DeviceContext *c);
    long long shows = 0, hides = 0, redraws = 0;
    size_t surfaceBytes = 0;
    std::map<std::wstring, HWND> edits;
    std::map<std::wstring, HWND> inputHosts;
    std::set<HWND> composingInputs;
    void SetDark(bool value);
    HWND EnsureInput(PopupRow const &row);
    HWND InputAt(POINT screen)const;
    bool InputMouse(UINT message,WPARAM keys,LPARAM point);
    D2D1_RECT_F EditSlot(PopupRow const &)const;
    bool EditInView(PopupRow const &)const;
    void PaintEdit(NativePaint &,PopupRow const &,float radius=NativeMetrics::ControlRadius)const;
    void PlaceInput(std::wstring const &,int,int,int,int,bool,HFONT=nullptr);
    void ShowInput(std::wstring const &,bool);
    bool InputFamily(HWND window)const;
    static LRESULT CALLBACK InputHostProc(HWND,UINT,WPARAM,LPARAM);
    static LRESULT CALLBACK InputEditProc(HWND,UINT,WPARAM,LPARAM,UINT_PTR,DWORD_PTR);
    void CloseInputs(){
        FlushMusicSave();
        changedEdit=nullptr;if(hwnd)KillTimer(hwnd,83);
        for(auto const &[_,edit]:edits){ShowWindow(edit,SW_HIDE);DestroyWindow(edit);}edits.clear();
        for(auto const &[_,host]:inputHosts){SetWindowLongPtrW(host,GWLP_USERDATA,0);ShowWindow(host,SW_HIDE);DestroyWindow(host);}inputHosts.clear();composingInputs.clear();revealedInputs.clear();
    }
    std::wstring networkExpanded;
    std::map<std::wstring,std::wstring> networkTargets;
    std::set<std::wstring> revealedInputs;
    std::wstring bluetoothExpanded; // Local disclosure only; device commands remain authenticated.
    bool generic = false, passive = false, measurement = false;
    std::function<void()> passiveClick,passiveCaptureCopy;
    Preview70Icons captureImages;
    std::map<std::wstring,JsonObject> captureNoticeRows;
    std::wstring capturePreviewToken;
    std::set<std::wstring> capturePreviewRequests;
    std::wstring capturePressed;
    POINT capturePressPoint{};
    void AddCapturePreview(std::wstring const &,JsonObject const &,D2D1_RECT_F,bool offscreen=false);
    void ReadNotificationCaptures();
    void LayoutNotificationCaptures();
    void PaintCapturePreview(NativePaint &,PopupRow const &);
    D2D1_RECT_F CapturePreviewImageBounds(PopupRow const &)const;
    float CapturePreviewRadius(D2D1_RECT_F rect)const{return NativeContour::Inset(rect,std::max(8.f,NativeContour::NestedRadius(MaterialBounds(),MaterialRadius(),rect)),0).radiusX;}
    bool CapturePreviewPointer(UINT,WPARAM,LPARAM);
    void UpdateCapturePreview(JsonObject const &);
    bool Flyout()const{return kind==L"@magic/flyouts";}
    bool flyoutExpanded=false,flyoutOverflow=false,flyoutDragging=false,flyoutInFlight=false,flyoutPending=false;
    float flyoutFullHeight=0,flyoutScroll=0,flyoutBodyLimit=240;D2D1_RECT_F flyoutBody{};
    Icon notificationIcon;D2D1_RECT_F flyoutIconBounds{};
    using FlyoutAcknowledgement=std::function<void(bool,double,std::optional<bool>)>;
    std::function<void(double,bool,FlyoutAcknowledgement)> flyoutAdjust;
    double flyoutStartValue=0;bool flyoutFeedback=false;
    bool flyoutScheduled=false,flyoutFinalPending=false;ULONGLONG flyoutLastSent=0,flyoutEchoUntil=0;
    std::shared_ptr<NativeFlyoutResize> flyoutResize;bool flyoutResizePainting=false,flyoutResizePending=false;
    void FinishFlyoutResize(bool redraw=true);size_t FlyoutResizeBytes()const;
    void BuildFlyout();void ResizeFlyout(bool animate=false);void PaintFlyout(ID2D1DeviceContext *);
    void SetFlyoutPresentation(double value,std::optional<bool> muted={});
    void SetFlyoutValue(double);void SendFlyoutValue(bool final=false);bool FlyoutPointer(UINT,WPARAM,LPARAM);void ActivateFlyout(PopupRow const &);
    struct RangeEdit {double value=0,confirmed=0;bool pending=false,inFlight=false,feedback=false;ULONGLONG holdUntil=0;};
    std::map<std::wstring,RangeEdit> rangeEdits;
    double rangeStartValue=0;std::wstring rangeDragging;bool rangeInFlight=false,rangeScheduled=false,rangeFinalPending=false;ULONGLONG rangeLastSent=0;
    bool AdjustableRange(PopupRow const &row)const{return generic&&!Flyout()&&row.enabled&&row.control==L"range"&&(row.id.starts_with(L"brightness:")||row.id.starts_with(L"volume:")||row.id.starts_with(L"session:"));}
    void SetRangeValue(std::wstring const &,double);void SendRangeValue(bool final=false);bool RangePointer(UINT,WPARAM,LPARAM);
    double RangeValue(std::wstring const &,double);
    std::vector<PopupRow> rows;
    std::wstring powerTimerSelection;
    int powerTimerDraft=30;
    bool powerTimerFill=false;
    static constexpr UINT_PTR PowerTimerPaint=125;
    static_assert(PowerTimerPaint!=NativeAppsPanel::SettleTimer);
    ULONGLONG powerTimerPaintAt=0;
    static constexpr float PowerDrawerHeight=134.f,PowerDrawerSpace=142.f;
    static D2D1_SIZE_F PowerMenuSize(RECT const &,float,bool);
    static float PowerMenuTop(RECT const &,float);
    static constexpr auto PowerDrawerRequest=L"localPowerTimerDrawer";
    bool PowerTimerPanel() const {return kind==L"@magic/power-menu"||kind==L"@magic/user-menu";}
    bool powerDrawerUpdating=false;
    D2D1_RECT_F PowerDrawerBounds() const;
    float PowerHeaderBottom() const;
    static float PowerControlRadius(PopupRow const &);
    bool PowerActionOwnsFeedback(PopupRow const &) const;
    bool PowerTimerFeedbackRow(PopupRow const &row)const{return PowerTimerPanel()&&(row.action.starts_with(L"power-timer-")||PowerActionOwnsFeedback(row));}
    JsonObject PowerTimerState(std::wstring const &) const;
    void LayoutPowerMenu();
    void LayoutPowerTimers();
    void PaintPowerTimerDrawer(NativePaint &,ULONGLONG now);
    void PaintPowerTimerControl(NativePaint &,int index,ULONGLONG now);
    void PaintPowerMenu(ID2D1DeviceContext *);
    void SetPowerTimerDrawer(std::wstring);
    void ApplyPowerTimerDrawer(std::wstring);
    void FocusPowerMenu();
    void PowerTimerTick(bool redraw=false);
    void StopPowerTimerPaint(){
        if(hwnd&&powerTimerPaintAt)KillTimer(hwnd,PowerTimerPaint);
        powerTimerPaintAt=0;
    }
    bool ActivatePowerTimer(PopupRow const &);
    std::shared_ptr<PopupLife> life;
    Windows::UI::Composition::Desktop::DesktopWindowTarget target{nullptr};
    ContainerVisual popupRoot{nullptr},popupScene{nullptr};
    SpriteVisual shade{nullptr};
    float contentX=0,contentY=0;
    bool LocalConfirmation()const{return kind==L"@magic/card-confirmation";}
    std::function<void()> confirmationAction;
    bool Modal()const{return LocalConfirmation()||kind==L"@magic/power-menu"||kind==L"@magic/task-switcher";}
    SpriteVisual visual{nullptr};
    CompositionDrawingSurface surface{nullptr};
    SpriteVisual materialVisual{nullptr};
    bool materialPreview=false;
    NativeGlassSheet glassSheet;
    NativeHoverVisual interactionVisual;D2D1_POINT_2F interactionPoint{};
    std::map<std::wstring,NativeToggleVisual> toggleVisuals;
    std::map<std::wstring,NativeSliderVisual> rangeVisuals;
    bool RangeHeld(PopupRow const &row)const{return MusicView()&&row.id==L"music-custom-text-limit"?musicWidthHeld:Flyout()?flyoutDragging:rangeDragging==row.id;}
    bool UpdateRangeVisual(PopupRow const &row){
        auto slider=rangeVisuals.find(row.id);
        if(slider==rangeVisuals.end()||!slider->second.root)return false;
        slider->second.Target(static_cast<float>(row.value),RangeHeld(row),row.enabled&&slider->second.allowMotion);
        return true;
    }
    void PaintRange(NativePaint &paint,PopupRow const &row){
        auto centers=RangeTrack(row);
        if(!popupRoot||!visible||materialPreview){paint.Slider(centers,row.value,row.enabled);return;}
        auto clip=MaterialBounds();
        if(FunctionalPanel()&&!functionalPinned.contains(row.id)){
            clip.top=std::max(clip.top,functionalTop);clip.bottom=std::min(clip.bottom,functionalBottom);
        }
        for(auto bounds:{&centers,&clip}){
            bounds->left+=contentX;bounds->right+=contentX;
            bounds->top+=contentY;bounds->bottom+=contentY;
        }
        rangeVisuals[row.id].Sync(app.graphics.compositor,popupRoot,centers,clip,dpi/96,
            static_cast<float>(row.value),row.enabled,RangeHeld(row),NativeMotion(app.model),paint.theme.SectionFilm(),paint.theme.Accent());
    }
    void PaintToggle(NativePaint &paint,PopupRow const &row,D2D1_RECT_F rect,bool header=false){
        if(!popupRoot||!visible){paint.Toggle(rect,row.value>.5,row.enabled);return;}
        auto viewport=D2D1::RectF(14,header?0:ContentTop(),width-14,height-16);
        if(FunctionalPanel()&&!functionalPinned.contains(row.id))viewport={14,functionalTop,width-14,functionalBottom};
        rect.left+=contentX;rect.right+=contentX;rect.top+=contentY;rect.bottom+=contentY;
        viewport.left+=contentX;viewport.right+=contentX;viewport.top+=contentY;viewport.bottom+=contentY;
        toggleVisuals[row.id].Sync(app.graphics.compositor,popupRoot,rect,viewport,dpi/96,row.value>.5,row.enabled,NativeMotion(app.model),Preview70Theme{dark});
    }
    void PaintLabelToggle(NativePaint &paint,PopupRow const &row,D2D1_RECT_F frame,bool detail=true,int weight=500){
        auto slots=NativePanelLayout::ToggleRow(frame,detail&&!row.detail.empty());
        auto ink=row.enabled?paint.theme.Ink():paint.theme.MaterialMuted();
        paint.Label(row.label,slots.label,NativePanelType::Body,ink,weight);
        if(detail&&!row.detail.empty())paint.Label(row.detail,slots.detail,NativePanelType::Caption,paint.theme.MaterialMuted(),400,true);
        PaintToggle(paint,row,slots.toggle);
    }
    bool Glass()const{return app.graphics.translucency!=NativeTranslucency::Low&&!NativeLowPower(app.model)&&(materialVisual||glassSheet.root||materialPreview);}
    NativeMaterial MaterialTier()const{return LocalContext()||LocalTooltip()||LocalPicker()||Flyout()||ToolbarDropdown()||kind==L"@magic/power-menu"?NativeMaterial::Menu:NativeMaterial::Panel;}
    float MaterialRadius()const{return NotificationDrawer()?NativeMetrics::FloatingRadius:LocalContext()?(ContextChildView()?NativeContextLayout::ChildRadius:NativeContextLayout::RootRadius):NativePanelLayout::Reference(kind)||LocalPicker()?NativePanelLayout::ReferenceRadius:Flyout()?28.f:LocalTooltip()||LocalDockPreview()||LocalContext()&&Str(Data(),L"menuStyle")==L"toolbar"?10.f:NativeMetrics::FloatingRadius;}
    D2D1_RECT_F MaterialBounds()const{return LocalContext()?D2D1::RectF(4,4,width-4,height-4):LocalTooltip()||LocalDockPreview()?D2D1::RectF(0,0,width,height):D2D1::RectF(10,10,width-10,height-10);}
    void PaintPanelSurface(ID2D1DeviceContext *);
    bool DividerPanel()const{return ConnectivityPanel()||kind==L"@magic/user-menu"||kind==L"@magic/notifications"||
        kind==L"@magic/keyboard-selector"||kind==L"@magic/quick-settings"||kind==L"@magic/media-popup"&&!MusicView();}
    void PaintDividerFeedback(NativePaint &paint,int index)const{
        auto region=InteractionRegion(index);if(!region.Valid())return;auto r=region.Visible();
        bool hoverFeedback=materialPreview&&index==hover,focused=index==focus&&kind!=L"@magic/quick-settings";
        if(!hoverFeedback&&!focused)return;
        NativeInteractionClip clip(app.graphics,paint.c,region);
        if(materialPreview&&index==hover){
            bool edit=kind==L"@magic/quick-settings"&&rows[index].control==L"center-edit";
            paint.Fill(region.bounds,edit?NativeContextStyle::Hover(dark):paint.theme.SectionFilm(),region.radius);
        }
        if(index!=focus||kind==L"@magic/quick-settings")return;
        if(kind==L"@magic/media-popup")paint.Interaction(region,false,false,true);
        else paint.Line(r.left+1,r.top+7,r.left+1,r.bottom-7,paint.theme.Accent(),2);
    }
    struct PickerTile {SpriteVisual visual{nullptr};CompositionDrawingSurface surface{nullptr};int width=0,height=0;};
    std::vector<PickerTile> pickerTiles;
    com_ptr<ID2D1SolidColorBrush> brush;
    bool TrayContainsPointer(POINT point)const;
    NativeTrayHover::State trayHover;
    virtual void SendTrayHover(NativeTrayHover::Target const&,bool);
    virtual void CancelTrayHover();virtual void PointTrayHover(float,float);virtual void TickTrayHover();virtual void ValidateTrayHover();
    void ObserveTrayHover(UINT message,WPARAM w){
        if(!trayHover.pending.window&&!trayHover.active.window)return;
        if(message==WM_CANCELMODE||message==WM_CAPTURECHANGED||message==WM_DPICHANGED||message==WM_DESTROY||message==WM_NCDESTROY||message==WM_SHOWWINDOW&&!w||message==WM_KEYDOWN&&w==VK_ESCAPE)CancelTrayHover();
        else if(message==WM_WINDOWPOSCHANGED)ValidateTrayHover();
    }
    NativePopup(App &value) : app(value)
    {
    }
    virtual ~NativePopup()
    {
        CancelTrayHover();
        contextAction={};contextDismiss={};contextOutside={};contextFamily={};contextIcon={};contextPrepare={};
        if(life)life->owner=nullptr;
        DestroyHost();
        if(inputFont)DeleteObject(inputFont);
        if(calendarFont)DeleteObject(calendarFont);
    }
    void DestroyHost(){
        RestoreGridDesktop();
        outsidePointer.Stop();
        TrayMenuAnchor().HostClosed(hwnd);
        if(!hwnd)return;auto old=hwnd;WTSUnRegisterSessionNotification(old);SetWindowLongPtrW(old,GWLP_USERDATA,0);
        Release();CloseInputs();if(tooltip){DestroyWindow(tooltip);tooltip=nullptr;}NativeGlassStates().erase(old);
        if(target){try{target.Root(nullptr);}catch(...){}}target=nullptr;visual=nullptr;popupRoot=nullptr;popupScene=nullptr;shade=nullptr;
        RemovePropW(old,NativeSharedPreview::CaptureOverlayProperty);
        hwnd=nullptr;previewGraphics=nullptr;DestroyWindow(old);
    }
    void CreateVisualTree(NativeSharedPreview::PreviewGraphics* backend) {
        previewGraphics=backend;
        auto& compositor=PopupCompositor();
        check_hresult(compositor.as<abiComposition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd,FALSE,reinterpret_cast<abiComposition::Desktop::IDesktopWindowTarget**>(put_abi(target))));
        popupScene=compositor.CreateContainerVisual();
        popupRoot=compositor.CreateContainerVisual();
        shade=compositor.CreateSpriteVisual();
        shade.Brush(compositor.CreateColorBrush({116,0,0,0}));
        shade.IsVisible(false);
        visual=compositor.CreateSpriteVisual();
        popupScene.Children().InsertAtBottom(shade);
        popupScene.Children().InsertAtTop(popupRoot);
        popupRoot.Children().InsertAtTop(visual);
        target.Root(popupScene);
    }
    std::wstring Ui(wchar_t const *zh, wchar_t const *en) const
    {
        return english ? en : zh;
    }
    JsonObject Data() const
    {
        return packet ? packet.GetNamedObject(L"data") : JsonObject{};
    }
    JsonObject RowMetadata(std::wstring const &id)const{
        for(auto const &value:Data().GetNamedArray(L"rows",JsonArray{})){auto row=value.GetObject();if(Str(row,L"id")==id)return row;}return JsonObject{};
    }
    JsonObject Account() const
    {
        return packet.GetNamedObject(L"account");
    }
    std::wstring Kind() const
    {
        return kind.substr(kind.find_last_of(L'/') + 1);
    }
    void Emit(std::wstring const &action, JsonObject result = JsonObject{})
    {
        Put(result, L"action", action);
        JsonObject request;
        Put(request, L"op", std::wstring(L"popup-result"));
        Put(request, L"token", token);
        request.Insert(L"result", result);
        app.Request(request);
    }
    void Metrics(std::wstring const &phase)
    {
        JsonObject detail;
        Put(detail, L"kind", Kind());
        Put(detail,L"view",kind==L"@magic/bluetooth-popup"?L"bluetooth-compact-v1":FunctionalPanel()?L"preview70-functional":L"native");
        Put(detail, L"shows", static_cast<double>(shows));
        Put(detail, L"hides", static_cast<double>(hides));
        Put(detail, L"redraws", static_cast<double>(redraws));
        Put(detail, L"surfaceBytes", static_cast<double>(surfaceBytes));
        Put(detail,L"trayReorderBytes",static_cast<double>(trayDrag?trayDrag->bytes:0));
        Put(detail,L"mediaMarqueeBytes",kind==L"@magic/media-popup"?static_cast<double>(marqueeBytes):0);Put(detail,L"trayMarqueeBytes",kind==L"@magic/system-tray"?static_cast<double>(marqueeBytes):0);Put(detail,L"refreshFeedbackBytes",static_cast<double>(refreshBytes));
        if(auto it=NativeGlassStates().find(hwnd);it!=NativeGlassStates().end()){Put(detail,L"material",it->second.reason);Put(detail,L"materialHresult",static_cast<double>(it->second.error));}
        Put(detail, L"dpi", dpi);detail.Insert(L"centeredAtTrigger",JsonValue::CreateBooleanValue(centeredAtTrigger));
        if(SpringPanel()&&(phase==L"popup-shown"||phase==L"card-picker-shown")){
            Put(detail,L"prepareMs",openPrepareMs);
            Put(detail,L"drawMs",openDrawMs);
            Put(detail,L"presentMs",openPresentMs);
        }
        app.Telemetry(phase, detail);
    }
    virtual void Hide(bool notify = true, bool restore = false)
    {
        StopQuietHold(true);CommitQuietInput(true);
        CancelTrayHover();
        outsidePointer.Stop();FlushMusicSave();
        if(previewResize.Active()){
            auto bounds=ContentScreenRect();
            ResetDockPreviewResize();
            PositionDockPreview(bounds);
            Draw();
        }
        if(!visible||dismissing)return;
        if(trayDrag){ResetTrayDrag();Draw();}
        if(centerDrag)CancelCenter(false,false);
        if(ControlCenterHome()&&contextMenuOpen)CloseAppMenu();
        if(kind==L"@magic/apps-menu"){CancelAppsScrollbar();appsRenaming=false;CloseAppMenu();if(ResetAppsDrag())Draw();}
        if(pickerPaneMotion){StopPickerPaneMotion();Draw();}
        if(PowerTimerPanel()){
            closing=true;
            SetMotionInputs(false);
        }
        FinishResize(true,false);FinishFlyoutResize();
        if(hwnd)KillTimer(hwnd,95);if(refreshVisual)refreshVisual.StopAnimation(L"RotationAngleInDegrees");for(auto &[_,m]:textMarquees)if(m.text)m.text.StopAnimation(L"Offset");
        if(MotionPanel()&&NativeMotion(app.model)&&(!LocalPicker()||NativeMotion(app.model,true))&&!app.stopping&&!measurement&&!app.popupCycles){
            if(PowerTimerPanel()&&!edits.empty())Draw(); // Keep the typed values in the final compositor frame.
            dismissing=closing=true;if(GetCapture()==hwnd)ReleaseCapture();pressedTray=-1;trayDragging=false;
            if(tooltip){DestroyWindow(tooltip);tooltip=nullptr;}
            // Hidden child HWNDs can retain a redirected white input surface.
            // End their lifetime before the visual-only closing animation.
            if(!LocalDockPreview()){
                CloseInputs();
                if(!SpringPanel())RedrawWindow(hwnd,nullptr,nullptr,RDW_INVALIDATE|RDW_ALLCHILDREN|RDW_UPDATENOW);
            }
            for(int timer:{81,82,83,84,85,90,96})KillTimer(hwnd,timer);
            StopPowerTimerPaint();
            interactionVisual.Sync(PopupCompositor(),popupRoot,{}, {},dpi/96,false,dark);
            AnimatePanel(true);
            // The compositor reports the last frame. The timer is only a lost-callback guard.
            unsigned deadline=previewCompletion.batch?750u:static_cast<unsigned>(PanelCloseMs()+16);
            if(!SetTimer(hwnd,88,deadline,nullptr)&&!previewCompletion.batch){FinishHide(notify,restore);return;}
            // Complete the logical dismissal immediately; only the pixels linger.
            if(notify&&!passive&&!LocalPicker()&&!LocalContext()&&!LocalConfirmation())Emit(L"cancel");
            if(restore&&IsWindow(previousFocus))SetForegroundWindow(previousFocus);return;
        }
        FinishHide(notify,restore);
    }
    void FinishHide(bool notify=false,bool restore=false)
    {
        if(hwnd)KillTimer(hwnd,LauncherRetryTimer);
        searchChoice.clear();
        layoutOpen=layoutPressed=dockFooter=false;
        RestoreGridDesktop();
        CancelTrayHover();
        outsidePointer.Stop();
        if (!visible)
            return;
        SetPickerStatusVisible(false);
        visible = false;dismissing=false;closing=true;appsRenaming=false;ShowWindow(hwnd,SW_HIDE);TrayMenuAnchor().HostClosed(hwnd);ResetPanelMotion();
        confirmationAction={};
        auto dismiss=std::move(contextDismiss);contextAction={};if(dismiss)dismiss();
        if(kind==L"@magic/apps-menu"){
            CancelAppsScrollbar();ResetAppsDrag();ReleaseAppsFolderVisual();
            if(app.relay&&app.startIcons.bytes&&!SetTimer(app.relay,NativeStartIconCache::IdleTimer,NativeStartIconCache::WarmMs,nullptr))
                app.startIcons.Clear();
        }
        closing = true;
        notificationPreviewRects.clear();
        if(GetCapture()==hwnd)ReleaseCapture();pressedTray=-1;trayDragging=false;
        KillTimer(hwnd, 81);
        KillTimer(hwnd, 82);
        KillTimer(hwnd, 83);
        KillTimer(hwnd, 84);
        KillTimer(hwnd, 85);KillTimer(hwnd,90);KillTimer(hwnd,96);menuDwell.Cancel();
        StopPowerTimerPaint();powerTimerSelection.clear();powerTimerFill=false;flyoutDragging=flyoutPending=flyoutInFlight=flyoutFeedback=false;flyoutAdjust={};
        rangeEdits.clear();rangeDragging.clear();rangeInFlight=rangeScheduled=rangeFinalPending=false;rangeLastSent=0;
        flyoutScheduled=flyoutFinalPending=false;flyoutLastSent=flyoutEchoUntil=0;
        SetTimer(app.relay, 74, 2000, nullptr);
        if(tooltip){DestroyWindow(tooltip);tooltip=nullptr;}
        officialPanelIcons.documents.clear();functionalFrames.clear();functionalSections.clear();functionalPinned.clear();
        captureImages.Clear();captureNoticeRows.clear();capturePreviewRequests.clear();capturePreviewToken.clear();capturePressed.clear();passiveCaptureCopy={};
        appearanceIcons.Clear();notificationIcon={};flyoutIconBounds={};tooltipLayout.text=nullptr;iconRequests.clear();pendingAppearanceIcons.clear();appearanceIconRetries.Clear();imageSources.clear();resolvedExecutables.clear();startIconRows.clear();iconReady=false;
        pickerConfirm=pickerDetail=pickerAddPending=pickerFlightHidden=false;pickerType.clear();pickerQuery.clear();pickerCategory=L"added";
        pickerX=pickerY=pickerMaxX=pickerMaxY=pickerGalleryX=pickerGalleryY=0;
        pickerCatalog=JsonArray{};pickerDefinitions=nullptr;pickerRevision=0;pickerCatalogPending=false;
        armed.clear();armedUntil=0;contextQuick.clear();contextExpanded.clear();
        if (life)
            life->owner = nullptr;
        ShowWindow(hwnd, SW_HIDE);
        if(shade)shade.IsVisible(false);
        Release();
        CloseInputs();
        rows.clear();
        packet = nullptr;
        dockMediaCover=nullptr;
        dockMediaCoverBytes=0;
        status.clear();
        hides++;
        if (notify && !passive&&!LocalPicker()&&!LocalContext()&&!LocalConfirmation())
            Emit(L"cancel");
        if (restore && IsWindow(previousFocus))
            SetForegroundWindow(previousFocus);
        closing = false;
        Metrics(L"popup-hidden");
    }
    void Release(bool keepFeedback=false)
    {
        if(kind==L"@magic/apps-menu"){CancelAppsScrollbar();appsRenaming=false;ResetAppsDrag();ReleaseAppsFolderVisual();}
        SetPickerStatusVisible(false);
        musicWidthHeld=false;musicWheel=0;
        ResetTrayDrag();trayAnchorEditing=false;
        if(centerDrag)CancelCenter(false,false);
        if(kind==L"@magic/apps-menu"){appsRenaming=false;ResetAppsDrag();ReleaseAppsFolderVisual();}{for(auto &[id,toggle]:toggleVisuals)toggle.Release();toggleVisuals.clear();}
        for(auto &[_,slider]:rangeVisuals)slider.Release();
        rangeVisuals.clear();
        if(!keepFeedback)StopRefreshFeedback();ClearTextMarquees();
        FinishResize(false,false);FinishFlyoutResize(false);ResetPanelMotion(false);interactionVisual.Release(popupRoot);glassSheet.Release(popupRoot);
        if(pickerPaneMotion)StopPickerPaneMotion();
        for(auto const &tile:pickerTiles)if(popupRoot)popupRoot.Children().Remove(tile.visual);
        pickerTiles.clear();
        ResetDockPreviewResize();previewPressed.clear();previewMeasurements.clear();previewMeasureQueued=false;
        ClearTaskPreviews();previewSourcesDirty=true;dockPreviewIcon=nullptr;
        previewSvg.documents.clear();officialPanelIcons.documents.clear();
        if (visual){visual.StopAnimation(L"Opacity");visual.Opacity(1);visual.Brush(nullptr);}

        if(popupRoot)ReleaseNativeGlass(popupRoot,materialVisual);
        surface = nullptr;
        brush = nullptr;
        surfaceBytes = 0;
    }
    void BuildRows()
    {
        kind=CanonicalNativePopupId(kind);
        ValidateTrayHover();
        if(LocalDockPreview()){BuildDockPreviewRows();return;}
        rows.clear();if(Flyout()){BuildFlyout();return;}if(LocalTooltip())return;
        auto data = Data();
        auto add = [&](std::wstring key, std::wstring label, std::wstring action, D2D1_RECT_F r,
                       std::wstring detail = L"", bool enabled = true, bool active = false) {
            rows.push_back({key, label, detail, action, L"", L"", r, enabled, active, false});
        };
        generic = data.HasKey(L"rows");
        if(LocalContext()){generic=true;BuildContextRows();}
        else if(LocalPicker()){generic=true;BuildPickerRows();}
        else if(LocalConfirmation()){
            const float middle=width/2;
            add(L"cancel",Ui(L"取消",L"Cancel"),L"cancel",{20,height-58,middle-5,height-18});
            add(L"confirm",Ui(L"退出账号",L"Sign out"),L"confirm",{middle+5,height-58,width-20,height-18});
            for(auto &row:rows){row.id=row.key;row.control=L"button";}
            if(focus<0)focus=0;
            return;
        }
        else if (generic)
        {
            auto entries = data.GetNamedArray(L"rows");
            int count = std::min(256, static_cast<int>(entries.Size()));
            if(!rangeEdits.empty()){std::set<std::wstring> offeredRanges;for(int i=0;i<count;++i){auto item=entries.GetAt(i).GetObject();if(Str(item,L"control")==L"range")offeredRanges.insert(Str(item,L"id"));}
                std::erase_if(rangeEdits,[&](auto const &edit){return !offeredRanges.contains(edit.first);});}
            if(!FunctionalPanel()&&kind!=L"@magic/apps-menu")scroll = std::clamp(scroll, 0, std::max(0, count - visibleRows));
            for (int i = 0; i < count; i++)
            {
                auto item = entries.GetAt(i).GetObject();
                float y = 58 + (i - scroll) * 56.0f;
                add(Str(item, L"id"), Str(item, L"label"), L"native-command", {14, y, width - 14, y + 52},
                    Str(item, L"detail"), Bool(item, L"enabled", true), Bool(item, L"active"));
                auto &row = rows.back();
                row.id = row.key;
                row.control = Str(item, L"control");
                if(row.control==L"tray")row.lowerMenu=Bool(item,L"lowerMenu");
                if(row.control==L"center-tile"||row.control==L"center-catalog"){
                    row.handle=Str(item,L"centerModule");
                    if(row.control==L"center-tile"&&ControlCenterEditing())row.enabled=true;
                }
                if(kind==L"@magic/power-menu"&&(row.id==L"lock"||row.id==L"sleep"||row.id==L"restart"||row.id==L"shutdown"||row.id==L"settings"||row.id==L"exit"))row.action=row.id;
                row.value = row.control==L"range"?RangeValue(row.id,Num(item,L"value")):Num(item,L"value");
                row.offscreen = FunctionalPanel()?false:i < scroll || i >= scroll + visibleRows;
                if (row.control == L"text" || row.control == L"password")
                {
                    if(!hwnd||!visible||dismissing||(MusicView()&&!musicEditing)||(NotificationDrawer()&&NativeNotificationLayout::TimeField(row.id)&&row.id!=quietEditing))continue;
                    EnsureInput(row); // LayoutPreview70 places the field at its final bounds.

                }
            }
            // The reveal control is local UI, never a backend command or field.
            auto inputRows=rows.size();for(size_t i=0;i<inputRows;++i)if(rows[i].control==L"password"){
                auto id=rows[i].id;add(L"@password:"+id,Ui(L"显示密码",L"Show password"),L"password-reveal",{},L"",true);
                rows.back().id=rows.back().key;rows.back().control=L"password-reveal";rows.back().handle=id;
            }
        }
        else if (kind == L"@magic/keyboard-selector")
        {
            auto layouts = data.GetNamedArray(L"layouts");
            int count = static_cast<int>(layouts.Size());
            visibleRows = NativePanelLayout::KeyboardVisibleRows(height);
            scroll = std::clamp(scroll, 0, std::max(0, count - visibleRows));
            for (int i = 0; i < count && i < 256; i++)
            {
                auto item = layouts.GetAt(i).GetObject();
                float y = NativePanelLayout::KeyboardTop + (i - scroll) * NativePanelLayout::KeyboardBand;
                add(L"layout:" + Str(item, L"id") + Str(item, L"handle"), Str(item, L"language"), L"keyboard-select",
                    {24, y, width - 24, y + NativePanelLayout::KeyboardBand - 4.5f}, Str(item, L"name"),
                    Bool(data,L"inputTargetAvailable",true)&&Bool(item,L"selectable",true), Bool(item, L"active"));
                rows.back().id = Str(item, L"id");
                rows.back().handle = Str(item, L"handle");
                rows.back().offscreen = i < scroll || i >= scroll + visibleRows;
            }
            add(L"settings", Ui(L"更多键盘设置", L"Keyboard settings"), L"keyboard-settings",
                {24, height - 48, width - 24, height - 18});
        }
        else if (kind == L"@magic/calendar-popup") BuildCalendarRows();
        else
        {
            struct Item
            {
                wchar_t const *key, *zh, *en;
            };
            Item items[] = {{L"account", L"荣耀账号", L"HONOR account"},
                            {L"settings", L"设置", L"Settings"},
                            {L"sleep", L"睡眠", L"Sleep"},
                            {L"restart", L"重新启动", L"Restart"},
                            {L"shutdown", L"关机", L"Shut down"},
                            {L"lock", L"锁定", L"Lock"},
                            {L"update", L"检查更新", L"Check for updates"},
                            {L"feedback", L"问题反馈", L"Feedback"},
                            {L"about", L"关于", L"About"},
                            {L"exit", L"退出社区版", L"Exit Magic Community"}};
            float y = 102;
            for (int i = 0; i < 10; i++)
            {
                if (i == 0 && !Bool(Account(), L"honorSignedIn")) continue;
                if (i == 2 || i == 6 || i == 9)
                    y += 8;
                auto const &item = items[i];
                bool enabled = (i != 0 || Bool(Account(), L"accountAvailable"));
                add(item.key, Ui(item.zh, item.en), item.key, {14, y, width - 14, y + 34}, L"", enabled);
                y += 36;
            }
        }
        LayoutPreview70();
        if(armed.starts_with(L"forget-network:")&&std::none_of(rows.begin(),rows.end(),[&](auto const &row){return row.id==armed&&row.enabled&&!row.offscreen;})){armed.clear();armedUntil=0;KillTimer(hwnd,82);}
        RequestAppearanceIcons();
        UpdateTaskPreviews();
        for (auto it = edits.begin(); it != edits.end();)
        {
            if (std::none_of(rows.begin(), rows.end(), [&](auto const &row) {
                    return row.id == it->first && (row.control == L"text" || row.control == L"password");
                }))
            {
                // Clearing an EDIT sends EN_CHANGE synchronously. Retiring a pair
                // of timer fields is not user input and must not submit an empty draft.
                if(kind!=L"@magic/calendar-popup"||!it->first.starts_with(L"clock:cd-"))
                    SetWindowTextW(it->second, L"");
                DestroyWindow(it->second);
                revealedInputs.erase(it->first);
                if(auto host=inputHosts.find(it->first);host!=inputHosts.end()){SetWindowLongPtrW(host->second,GWLP_USERDATA,0);DestroyWindow(host->second);inputHosts.erase(host);}
                it = edits.erase(it);
            }
            else
                ++it;
        }
        if (focus >= static_cast<int>(rows.size()))
            focus = -1;
        if(kind==L"@magic/system-tray")ValidateTrayHover();
        if (life && UiaClientsAreListening())
        {
            auto provider = PopupProvider(life);
            UiaRaiseStructureChangedEvent(provider, StructureChangeType_ChildrenInvalidated, nullptr, 0);
            provider->Release();
        }
    }
    void Show(JsonObject const &value,Icon const &sourceIcon={})
    {
        const auto prepareStart=Clock();
        auto nextKind = CanonicalNativePopupId(Str(value, L"kind")), nextToken = Str(value, L"token");
        if (visible && kind == nextKind && kind == L"@magic/task-switcher")
        {
            token = nextToken;
            auto args = value.GetNamedObject(L"data").GetNamedObject(L"taskArgs");
            packet = value;
            BuildRows();
            int delta = Str(args, L"direction") == L"previous" ? -1 : 1;
            Key(delta < 0 ? VK_UP : VK_DOWN);
            JsonObject ready;
            Put(ready, L"op", std::wstring(L"popup-shown"));
            Put(ready, L"token", token);
            Put(ready, L"window", static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
            ready.Insert(L"shown", JsonValue::CreateBooleanValue(true));
            app.Request(ready);
            return;
        }
        // The session adapter owns toggling and receipt completion. A new
        // packet always represents a display request, never a second toggle.
        FinishHide(!dismissing);
        notificationIcon=nextKind==L"@magic/flyouts"?sourceIcon:Icon{};
        if(app.relay&&nextKind==L"@magic/apps-menu")KillTimer(app.relay,NativeStartIconCache::IdleTimer);
        packet = value;
        token = nextToken;
        kind = nextKind;
        if(kind==L"@magic/apps-menu"){
            DWORD v=1,n=sizeof(v);
            gridLayout=RegGetValueW(HKEY_CURRENT_USER,GridKey,L"Layout",RRF_RT_REG_DWORD,nullptr,&v,&n)==ERROR_SUCCESS&&v<=2?v:1;
        }
        // Seed only on open. In-place data refreshes and resize probes keep the live choice.
        if(kind==L"@magic/system-tray")trayList=Bool(Data(),L"trayList");
        status.clear();
        musicPress.clear();musicDropTarget.clear();musicDragging=false;
        musicEditing=false;musicAlways=musicSubmittedAlways=Bool(Data(),L"musicCustomAlways");musicDirty=false;musicSubmittedText=Str(Data(),L"musicCustomText");
        musicTextLimit=musicSubmittedLimit=NativeMusicLayout::TextStops[NativeMusicLayout::TextIndex(static_cast<int>(Num(Data(),L"musicTextLimit",20)))];
        musicAutoWidth=musicSubmittedAuto=Bool(Data(),L"musicAutoWidth");musicWidthConfigured=musicSubmittedWidth=Bool(Data(),L"musicWidthConfigured");musicWidthHeld=false;musicWheel=0;
        bluetoothExpanded.clear();networkExpanded.clear();networkTargets.clear();revealedInputs.clear();quickDevices=audioAdvanced=false;flyoutExpanded=flyoutDragging=flyoutInFlight=flyoutPending=false;flyoutScroll=0;
        focus = -1;hover=-1;
        scroll = 0;
        appsPendingScroll=appsChildPending=-1;appsChildScroll=appsWheel=0;
        yearMode = false;
        auto data = Data();
        passive = kind == L"@magic/flyouts"||LocalTooltip();
        measurement = Bool(data, L"measurement");
        english = Str(data, L"language").rfind(L"en", 0) == 0;
        dark = Bool(data, L"dark",Preview70Theme::systemDark);
        auto week = Str(data, L"startOfWeek");
        firstWeekday = week == L"Sunday" ? 0 : week == L"Saturday" ? 6 : 1;
        SYSTEMTIME now{};
        GetLocalTime(&now);
        year = selectedYear = now.wYear;
        month = selectedMonth = now.wMonth;
        selectedDay = now.wDay;
        calendarGridOffset=0;calendarLapOffset=0;calendarDirty=calendarExpired=calendarTimedOut=calendarSentDraft=false;calendarPendingUntil=0;calendarQueuedTab.clear();
        generic = data.HasKey(L"rows");
        width = AiWeb()?430.f:kind==L"@magic/system-tray"?NativePanelLayout::TrayWidth(trayList):kind==L"@magic/calendar-popup"||kind==L"@magic/keyboard-selector"||kind==L"@magic/user-menu"||kind==L"@magic/notifications"||PowerView()?330:Flyout()?380:MusicView()?MusicWidth():FunctionalPanel()?360:LocalContext()?300:LocalPicker()?960:kind==L"@magic/apps-menu"?760:kind==L"@magic/task-switcher"?800:kind==L"@magic/user-menu"?370:kind==L"@magic/quick-settings"?360:kind==L"@magic/power-menu"?380:320;
        height = generic                             ? 74 + std::min(8u, data.GetNamedArray(L"rows").Size()) * 56.0f
                 : kind == L"@magic/calendar-popup" ? CalendarHeight()
                 : kind == L"@magic/user-menu"      ? 0
                 : kind == L"@magic/keyboard-selector" ? NativePanelLayout::KeyboardHeight(data.GetNamedArray(L"layouts").Size())
                 : 116 + data.GetNamedArray(L"layouts").Size() * 54.0f;
        auto payload = value.GetNamedObject(L"payload"), point = payload.GetNamedObject(L"desiredPosition");
        int ax = static_cast<int>(Num(point, L"x")), ay = static_cast<int>(Num(point, L"y"));
        if (std::abs(static_cast<long long>(ax)) > 65536 || std::abs(static_cast<long long>(ay)) > 65536)
            throw std::runtime_error("Invalid popup anchor");
        previousFocus = GetForegroundWindow();
        if(kind==L"@magic/apps-menu"){
            auto monitor=NativeStartMenuMonitor(POINT{ax,ay},Bool(payload,L"followForeground"),previousFocus);
            MONITORINFO display{sizeof(display)};if(GetMonitorInfoW(monitor,&display)){ax=(display.rcWork.left+display.rcWork.right)/2;ay=(display.rcWork.top+display.rcWork.bottom)/2;}
        }
        ResetIncompatibleHost();
        auto& previewBackend=app.graphics.previews;
        auto previewCandidate=DockWindowPreview()&&previewBackend.Initialize(app.graphics.d2d.get())?&previewBackend:nullptr;
        if(hwnd&&previewGraphics!=previewCandidate)DestroyHost();
        if (!hwnd)
        {
            WNDCLASSEXW type{sizeof(type)};
            type.hInstance = GetModuleHandleW(nullptr);
            type.style = CS_DBLCLKS; // Only the animated material owns the visible boundary.
            type.lpfnWndProc = Proc;
            type.lpszClassName = L"MagicCompositionPopupWindow";
            type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
            RegisterClassExW(&type);
            hwnd = CreateWindowExW(HostStyle(), type.lpszClassName, L"Magic 视界 · 原生弹窗",
                                   WS_POPUP | WS_CLIPCHILDREN, ax, ay, 1, 1, nullptr, nullptr, type.hInstance, this);
            if (!hwnd)
                throw_last_error();
            try {
                CreateVisualTree(previewCandidate);
            } catch (...) {
                if(!previewCandidate)throw;
                previewCandidate->ready=false;
                target=nullptr;
                CreateVisualTree(nullptr);
            }
            WTSRegisterSessionNotification(hwnd, NOTIFY_FOR_THIS_SESSION);
        }
        BOOL disableTransitions=LocalDockPreview()||SpringPanel();
        if(DockWindowPreview())SetPropW(hwnd,NativeSharedPreview::CaptureOverlayProperty,reinterpret_cast<HANDLE>(1));
        else RemovePropW(hwnd,NativeSharedPreview::CaptureOverlayProperty);
        DwmSetWindowAttribute(hwnd,DWMWA_TRANSITIONS_FORCEDISABLED,&disableTransitions,sizeof(disableTransitions));
        auto anchorMonitor=MonitorFromPoint({ax,ay},MONITOR_DEFAULTTONEAREST);
        if(!SpringPanel()||MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST)!=anchorMonitor)
            NativeLayerPosition(hwnd,ax,ay,1,1,SWP_NOACTIVATE);
        dpi = static_cast<float>(GetDpiForWindow(hwnd));
        float scale = dpi / 96;
        MONITORINFO available{sizeof(available)};
        GetMonitorInfoW(anchorMonitor,&available);
        gridGame=false;
        if(kind==L"@magic/apps-menu"){
            HWND fg=GetForegroundWindow();DWORD pid=0;RECT box{};
            GetWindowThreadProcessId(fg,&pid);
            auto m=available.rcMonitor;
            gridGame=fg&&pid!=GetCurrentProcessId()&&fg!=GetShellWindow()&&!IsIconic(fg)&&GetWindowRect(fg,&box)&&
                box.left<=m.left&&box.top<=m.top&&box.right>=m.right&&box.bottom>=m.bottom;
        }
        if(LocalContext())available.rcWork=ContextWorkArea(available.rcWork);
        if(kind==L"@magic/calendar-popup"){calendarMaxHeight=std::max(220.f,(available.rcWork.bottom-available.rcWork.top)/scale-20);height=CalendarHeight();}
        RECT pickerBounds{};
        if(LocalPicker()){
            pickerBounds=PickerPlacement(available);
        }
        else if(LocalConfirmation()){
            width=std::min(360.f,(available.rcWork.right-available.rcWork.left)/scale-24);
            height=152;
        }
        else if(kind==L"@magic/apps-menu"){
            // The anchor was already resolved before DPI selection: clicked display
            // for a button, foreground display (or pointer fallback) for the Win key.
            ax=(available.rcWork.left+available.rcWork.right)/2;ay=(available.rcWork.top+available.rcWork.bottom)/2;
            Put(payload,L"alignX",std::wstring(L"Center"));Put(payload,L"alignY",std::wstring(L"Center"));
            if(Bool(data,L"fullscreen",true)){width=(available.rcWork.right-available.rcWork.left)/scale-24;height=(available.rcWork.bottom-available.rcWork.top)/scale-24;}
        }

        else if(LocalDockPreview()){
            previewLayout=DockPreviewLayout(payload,available.rcWork,data.GetNamedArray(L"windows"));
            auto bounds=previewLayout.bounds;
            width=(bounds.right-bounds.left)/scale;
            height=(bounds.bottom-bounds.top)/scale;
            previewScroll=0;
        }
        else if(LocalTooltip()){
            appearanceIcons.Clear();auto preview=Str(data,L"previewPng");if(!preview.empty()&&preview.size()<22000)appearanceIcons.Load(app.graphics,L"attachment",preview);
            tooltipLayout.Build(app.graphics,Str(data,L"text"),(available.rcWork.right-available.rcWork.left)/scale-20,Bool(data,L"oneLine"),appearanceIcons.values.contains(L"attachment"),Bool(data,L"appTooltip")?320.f:144.f);
            width=tooltipLayout.width;height=tooltipLayout.height;
        }
        else if(LocalContext()){
            auto work=FitContextWork(available.rcWork);
            if(!work){FinishHide(false,false);return;}
            available.rcWork=*work;
        }
        else if (generic)
        {
            visibleRows =
                passive
                    ? 1
                    : std::clamp(static_cast<int>(((available.rcWork.bottom - available.rcWork.top) / scale - 74) / 56),
                                 2, 8);
            height = passive?130:kind==L"@magic/task-switcher"?450:kind==L"@magic/apps-menu"?520:kind==L"@magic/power-menu"?380:74 + visibleRows * 56.0f;
            if(kind==L"@magic/quick-settings")height=std::min(620.f,(available.rcWork.bottom-available.rcWork.top)/scale-20);
            if(kind==L"@magic/system-tray")height=NativePanelLayout::TrayHeight(data.GetNamedArray(L"rows").Size(),width,trayList);
        }
        if(kind==L"@magic/user-menu"){
            BuildRows();height=UserMenuHeight();
        }
        if(generic&&!Flyout()&&!LocalDockPreview()&&!LocalTooltip()&&!LocalPicker()&&!LocalContext()&&kind!=L"@magic/apps-menu"&&!Modal()){
            BuildRows();float bottom=84;for(auto const &row:rows){if(kind==L"@magic/quick-settings"&&(row.id==L"power"||row.id==L"quick-back"||row.id==L"system-power"))continue;if(FunctionalPanel()&&functionalPinned.contains(row.id))continue;bottom=std::max(bottom,row.rect.bottom);}
            if(CenterPanel())bottom=std::max(bottom,functionalExtent);
            height=FunctionalPanel()||kind==L"@magic/system-tray"?FunctionalHeight(available.rcWork,scale):std::min(std::max(130.f,bottom+(kind==L"@magic/quick-settings"?58:18)),(available.rcWork.bottom-available.rcWork.top)/scale-20);
        }
        if(Flyout()){width=std::min(380.f,(available.rcWork.right-available.rcWork.left)/scale-20);flyoutBodyLimit=std::max(40.f,std::min(280.f,(available.rcWork.bottom-available.rcWork.top)/scale-180));BuildFlyout();}
        if(FunctionalPanel()){
            float limit=NativeGlassHeightLimit(width,scale,MaterialTier(),dark,app.graphics.translucency);
            if(limit>=220)height=std::min(height,limit);
        }
        if(!LocalPicker()&&!LocalContext()&&!LocalDockPreview()){
            width=std::min(width,(available.rcWork.right-available.rcWork.left)/scale-20);
            height=std::min(height,(available.rcWork.bottom-available.rcWork.top)/scale-20);
            float fit=std::min(1.f,std::sqrt((8*1024*1024.f)/(width*height*scale*scale*4)));
            if(fit<1){width*=fit*.998f;height*=fit*.998f;}
        }
        if(kind==L"@magic/apps-menu"){
            auto size=NativeAppsPanel::Size((available.rcWork.right-available.rcWork.left)/scale,(available.rcWork.bottom-available.rcWork.top)/scale,scale,DesktopGrid());
            width=size.width;height=size.height;
        }else if(kind==L"@magic/power-menu"){
            auto size=PowerMenuSize(available.rcWork,scale,false);
            width=size.width;height=size.height;
        }
        int pw = static_cast<int>(std::ceil(width * scale)), ph = static_cast<int>(std::ceil(height * scale));
        auto offset = [](std::wstring const &align, int size) {
            return align == L"Center" ? size / 2 : align == L"End" ? size : 0;
        };
        int x = ax - offset(Str(payload, L"alignX"), pw), y = ay - offset(Str(payload, L"alignY"), ph);
        MONITORINFO monitor{sizeof(monitor)};
        GetMonitorInfoW(MonitorFromPoint({ax, ay}, MONITOR_DEFAULTTONEAREST), &monitor);
        if(LocalContext())monitor.rcWork=available.rcWork;
        if (pw > monitor.rcWork.right - monitor.rcWork.left || ph > monitor.rcWork.bottom - monitor.rcWork.top)
            throw std::runtime_error("Popup exceeds monitor work area; use compatible popup");
        pw = std::min(pw, static_cast<int>(monitor.rcWork.right - monitor.rcWork.left));
        ph = std::min(ph, static_cast<int>(monitor.rcWork.bottom - monitor.rcWork.top));
        x = std::clamp(x, static_cast<int>(monitor.rcWork.left), static_cast<int>(monitor.rcWork.right) - pw);
        if(ToolbarDropdown()&&Str(payload,L"alignY")==L"Start")y=DropdownTop(ay,scale);
        y = DropdownClampTop(y,monitor.rcWork,ph);
        if(LocalPicker()||LocalDockPreview()){
            auto bounds=LocalPicker()?pickerBounds:previewLayout.bounds;
            x=bounds.left;y=bounds.top;pw=bounds.right-x;ph=bounds.bottom-y;
        }
        if(Flyout()){auto origin=NativeHintPlacement::Origin(payload,monitor.rcWork,pw,ph);x=origin.x;y=origin.y;}
        centeredAtTrigger=false;motionAnchorX=-1;
        if(ToolbarDropdown()&&(Str(payload,L"alignY")==L"Start"||Str(payload,L"alignY")==L"End")) {auto placement=NativePlacePopup(ax,pw,monitor.rcWork,Str(payload,L"alignX"),scale);x=placement.x;centeredAtTrigger=placement.centered;motionAnchorX=placement.origin;}
        previewOrigin={static_cast<float>((Num(payload,L"previewAnchorX",ax)-x)/scale),Str(payload,L"alignY")==L"End"?height:Str(payload,L"alignY")==L"Start"?0.f:static_cast<float>((Num(payload,L"previewAnchorY",ay)-y)/scale)};
        contentX=contentY=0;trayHostFixed=false;
        if(LocalContext()){auto bounds=ContextBounds({ax,ay},monitor.rcWork);x=bounds.left;y=bounds.top;pw=bounds.right-bounds.left;ph=bounds.bottom-bounds.top;}
        if(Modal()){
            int fullW=monitor.rcWork.right-monitor.rcWork.left,fullH=monitor.rcWork.bottom-monitor.rcWork.top;
            contentX=(fullW-pw)/2.f/scale;
            contentY=kind==L"@magic/power-menu"?PowerMenuTop(monitor.rcWork,scale):(fullH-ph)/2.f/scale;
            x=monitor.rcWork.left;y=monitor.rcWork.top;pw=fullW;ph=fullH;
        }
        if(SpringPanel()){
            auto host=SpringHost({x,y,x+pw,y+ph},monitor.rcWork);
            x=host.left;y=host.top;pw=host.right-x;ph=host.bottom-y;
        }
        if(popupRoot)popupRoot.Size({static_cast<float>(pw),static_cast<float>(ph)});if(popupScene)popupScene.Size({static_cast<float>(pw),static_cast<float>(ph)});
        if(shade){shade.Size({static_cast<float>(pw),static_cast<float>(ph)});shade.IsVisible(Modal()||DesktopGrid());
            if(DesktopGrid()){
                DWORD saved=0,bytes=sizeof(saved);
                if(RegGetValueW(HKEY_CURRENT_USER,GridKey,L"Transparency",RRF_RT_REG_DWORD,nullptr,&saved,&bytes)==ERROR_SUCCESS)
                    gridTransparency=std::min<DWORD>(saved,100);
                TintGrid();
                shade.Opacity(SpringMotionEnabled()?0.f:1.f);
            }else shade.Brush(app.graphics.compositor.CreateColorBrush({116,0,0,0}));}
        visual.Offset({contentX*scale,contentY*scale,0});
        // User32 clips ordinary popups; modal scrims use a color visual instead
        // of allocating a full-screen bitmap.
        if(Modal()||AnimatedContext()||DockWindowPreview()||SpringPanel())SetWindowRgn(hwnd,nullptr,FALSE);
        else{
            auto radius=static_cast<int>(2*MaterialRadius()*scale);
            auto region=NativeCornerGeometry::GuardedRegion(0,0,pw+1,ph+1,radius,radius);
            if(region&&!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);
        }
        NativeLayerPosition(hwnd, x, y, pw, ph, SWP_NOACTIVATE);
        if(kind==L"@magic/system-tray")PlaceTrayPanel({x,y,x+pw,y+ph},monitor.rcWork);
        life = std::make_shared<PopupLife>();
        life->owner = this;
        visible = true;
        caption = kind == L"@magic/calendar-popup"      ? Ui(L"日历", L"Calendar")
                  : kind == L"@magic/keyboard-selector" ? Ui(L"键盘布局", L"Keyboard layouts")
                                                         : Ui(L"用户菜单", L"User menu");
        if (!Str(data,L"title").empty())
            caption = Str(data, L"title");
        if(inputFont)DeleteObject(inputFont);
        inputFont=CreateFontW(-static_cast<int>(std::lround(13*dpi/96)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,NativeUiFont::Family().c_str());
        inputLineHeight=0;
        if(SpringMotionEnabled()){
            opening=true;
            popupRoot.Opacity(0);
        }
        BuildRows();
        if (kind == L"@magic/task-switcher" && !rows.empty())
            focus = rows.size() > 1 ? 1 : 0;
        if(kind==L"@magic/system-tray"||kind==L"@magic/network-popup"||kind==L"@magic/notifications"||kind==L"@magic/power-menu"||ControlCenterHome()){
            tooltip=CreateWindowExW(WS_EX_TOPMOST,TOOLTIPS_CLASSW,nullptr,WS_POPUP|TTS_ALWAYSTIP|TTS_NOPREFIX,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,CW_USEDEFAULT,hwnd,nullptr,GetModuleHandleW(nullptr),nullptr);
            if(tooltip){TOOLINFOW tool{sizeof(tool)};tool.uFlags=TTF_IDISHWND|TTF_SUBCLASS;tool.hwnd=hwnd;tool.uId=reinterpret_cast<UINT_PTR>(hwnd);tool.lpszText=LPSTR_TEXTCALLBACKW;
                SendMessageW(tooltip,TTM_ADDTOOLW,0,reinterpret_cast<LPARAM>(&tool));SendMessageW(tooltip,WM_SETFONT,reinterpret_cast<WPARAM>(inputFont),FALSE);SendMessageW(tooltip,TTM_SETMAXTIPWIDTH,0,300);}
        }
        const bool animatePreview=LocalDockPreview()&&Bool(data,L"previewAnimate",true);
        if(animatePreview&&NativeMotion(app.model))popupRoot.Opacity(0);
        const auto drawStart=Clock();
        Draw();
        const auto presentStart=Clock();
        if(!SpringPanel()&&(!LocalDockPreview()||DockWindowPreview()&&animatePreview))FadeIn();
        // A fixture measures painting/lifetime without borrowing user focus.
        // Production still requires actual foreground activation before acceptance.
        struct PaintGuard{bool &value;~PaintGuard(){value=false;}} guard{springPresenting};
        springPresenting=SpringPanel();
        if(!app.popupCycles&&!passive&&!measurement&&DesktopGrid()&&!app.model.synthetic)PresentLauncherDock();
        ShowWindow(hwnd, measurement&&app.model.synthetic?SW_HIDE:(app.popupCycles || passive || measurement || DockMediaPreview()) ? SW_SHOWNOACTIVATE : SW_SHOW);
        if(DockMediaPreview()&&animatePreview)FadeIn();
        if(SpringPanel()){
            // The content already has its final raster. Rebind only the
            // backdrop now that DWM knows about the HWND.
            if(surfaceBytes){
                if(SyncPaintMaterial(surfaceBytes))Draw();
                ValidateRect(hwnd,nullptr);
            }else InvalidateRect(hwnd,nullptr,FALSE);
            FadeIn();
        }else InvalidateRect(hwnd,nullptr,FALSE); // Rebind hidden-created backdrop after DWM show.
        if (!app.popupCycles && !passive && !measurement && !DockMediaPreview())
        {
            SetForegroundWindow(hwnd);
            if(gridGame){
                SetWindowPos(hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_SHOWWINDOW);
                SetTimer(hwnd,0x6131,180,nullptr);
            }
            if(GetForegroundWindow()==hwnd)SetFocus(hwnd);

        }
        if(SpringPanel()){
            openPrepareMs=Millis(prepareStart,drawStart);
            openDrawMs=Millis(drawStart,presentStart);
            openPresentMs=Millis(presentStart);
        }
        springPresenting=false;
        shows++;
        if(kind==L"@magic/system-tray"&&!app.model.synthetic&&!app.popupCycles&&!measurement)
            outsidePointer.Start(hwnd,OutsidePointerMessage,[this](POINT point){return TrayContainsPointer(point);});
        if (kind == L"@magic/calendar-popup") ScheduleCalendar();
        if (passive)
        {
            if(LocalTooltip())return;
            SetTimer(hwnd, 84, static_cast<UINT>(std::clamp(Num(data, L"duration", 4000), 1000.0, 10000.0)), nullptr);
            Metrics(L"flyout-shown");
            return;
        }
        if (kind == L"@magic/task-switcher" && Bool(data.GetNamedObject(L"taskArgs"), L"autoConfirm"))
            SetTimer(hwnd, 85, 50, nullptr);
        if(!app.popupCycles&&!measurement)FocusReadyInput();
        if(LocalDockPreview()){Metrics(L"dock-preview-shown");return;}
        if(LocalContext()){Metrics(L"context-menu-shown");return;}
        if(LocalPicker()){
            Metrics(L"card-picker-shown");
            // The known definitions can paint immediately. A catalog refresh
            // must not schedule another layout during the opening spring.
            if(opening)pickerCatalogPending=true;else LoadPickerCatalog();
            return;
        }
        if(LocalConfirmation())return;
        JsonObject ready;
        Put(ready, L"op", std::wstring(L"popup-shown"));
        Put(ready, L"token", token);
        Put(ready, L"window", static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
        HWND foreground=GetForegroundWindow();
        bool activated = app.popupCycles || passive || measurement || foreground == hwnd || InputFamily(foreground);
        ready.Insert(L"shown", JsonValue::CreateBooleanValue(activated));
        auto owner = life;
        app.Request(ready, [owner](JsonObject const &response) {
            if(owner->owner){if(!Bool(response,L"ok"))owner->owner->Hide();
                else{owner->owner->iconReady=true;owner->owner->RequestAppearanceIcons();}}
        });
        if (!activated)
        {
            Hide(false);
            return;
        }
        Metrics(L"popup-shown");
    }
    void Update(JsonObject const &value)
    {
        if (!visible || dismissing || Str(value, L"token") != token)
            return;
        if(PowerTimerPanel()&&resizePending&&resizePending.HasKey(PowerDrawerRequest)&&!value.HasKey(PowerDrawerRequest)){
            // Preserve a click deferred during drawing when a new timer
            // snapshot arrives before the resize can start.
            JsonObject update;
            for(auto const &entry:value)update.Insert(entry.Key(),entry.Value());
            update.Insert(PowerDrawerRequest,resizePending.GetNamedValue(PowerDrawerRequest));
            Update(update);
            return;
        }
        if(kind==L"@magic/system-tray"&&DeferTrayUpdate(value))return;
        if(ControlCenterHome()&&centerDrag&&DeferCenterUpdate(value))return;
        if(kind==L"@magic/apps-menu"){
            if(appsDropPending){appsDeferredDrop=value;FinishAppsDrop();return;}
            if(pressedTray>=0){ResetAppsDrag();if(GetCapture()==hwnd)ReleaseCapture();}
        }
        if(!resizePreparing&&TryResizeUpdate(value))return;
        bool previousPower=PowerView(),previousFullscreen=Bool(Data(),L"fullscreen",true);
        auto data = value.GetNamedObject(L"data");
        if(LocalDockPreview()&&(Data().HasKey(L"dockMedia")!=data.HasKey(L"dockMedia"))){
            // Window previews use the shared interop compositor; media uses
            // the normal material compositor. Reuse Show's ordered teardown
            // and backend selection instead of mixing both trees in-place.
            JsonObject next;for(auto const &entry:packet)next.Insert(entry.Key(),entry.Value());
            next.Insert(L"data",data);if(value.HasKey(L"payload"))next.Insert(L"payload",value.GetNamedValue(L"payload"));
            Show(next);return;
        }
        auto appsView=kind==L"@magic/apps-menu"?Str(data,L"appsView"):L"";
        bool appsViewChanged=kind==L"@magic/apps-menu"&&Str(Data(),L"appsView")!=appsView;
        if(kind==L"@magic/apps-menu"&&(appsViewChanged||Num(data,L"appsRevision")!=Num(Data(),L"appsRevision"))){
            CancelAppsScrollbar();
            if(!Bool(data,L"appsPreserveScroll"))scroll=0;
            appsPendingScroll=appsChildPending=-1;appsWheel=0;hover=-1;
            if(Str(data,L"appsFolderId")!=Str(Data(),L"appsFolderId")){
                appsChildScroll=0;appsRenaming=false;ShowInput(L"apps-folder-title",false);
            }
        }
        if (!data.HasKey(L"taskArgs") && Data().HasKey(L"taskArgs"))
            data.Insert(L"taskArgs", Data().GetNamedValue(L"taskArgs"));
        if(kind==L"@magic/quick-settings"&&(Bool(data,L"nativeControlCenter")!=ControlCenterHome()||
            Bool(data,L"centerEditing")!=ControlCenterEditing()||Bool(data,L"centerSubview")!=Bool(Data(),L"centerSubview"))){
            scroll=0;quickDevices=false;
        }
        packet.Insert(L"data", data);
        if(kind==L"@magic/calendar-popup"){calendarPendingUntil=0;calendarTimedOut=false;if(calendarSentDraft&&calendarSentEdit==calendarEditSerial&&Str(data,L"clockError").empty())calendarDirty=false;}
        if(PowerTimerPanel()&&!powerTimerSelection.empty()&&Num(PowerTimerState(powerTimerSelection),L"minutes")>0)
            FocusPowerMenu();
        SetDark(Bool(data,L"dark",dark));
        if(!Str(data,L"title").empty())caption=Str(data,L"title");
        if(kind==L"@magic/apps-menu"&&(gridSwitching||previousFullscreen!=Bool(data,L"fullscreen",true))){
            MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor);float scale=dpi/96;
            auto size=NativeAppsPanel::Size((monitor.rcWork.right-monitor.rcWork.left)/scale,(monitor.rcWork.bottom-monitor.rcWork.top)/scale,scale,DesktopGrid());
            width=size.width;height=size.height;
            int w=static_cast<int>(std::ceil(width*scale)),h=static_cast<int>(std::ceil(height*scale));
            int x=monitor.rcWork.left+(monitor.rcWork.right-monitor.rcWork.left-w)/2;
            int y=monitor.rcWork.top+(monitor.rcWork.bottom-monitor.rcWork.top-h)/2;
            ResetPanelMotion(false);
            RestoreGridDesktop();
            ResizeSpringHost({x,y,x+w,y+h},monitor.rcWork);
            if(shade){shade.Size(popupRoot.Size());shade.IsVisible(DesktopGrid());if(DesktopGrid()){TintGrid();PresentLauncherDock();}}
            Release();
        }
        auto focused = focus >= 0 && focus < static_cast<int>(rows.size()) ? rows[focus].key : L"";
        if(PowerTimerPanel()&&value.HasKey(PowerDrawerRequest)){
            auto next=Str(value,PowerDrawerRequest);
            focused=L"power-timer-open:"+(next.empty()?powerTimerSelection:next);
            ApplyPowerTimerDrawer(std::move(next));
        }
        if(LocalTooltip()){
            // Tooltip paint uses a retained IDWrite layout, not Data().text.
            // Keep that layout and its live HWND in sync during OLE key changes.
            RECT bounds{};GetWindowRect(hwnd,&bounds);MONITORINFO monitor{sizeof(monitor)};
            GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor);float scale=dpi/96;
            appearanceIcons.Clear();auto preview=Str(data,L"previewPng");if(!preview.empty()&&preview.size()<22000)appearanceIcons.Load(app.graphics,L"attachment",preview);
            tooltipLayout.Build(app.graphics,Str(data,L"text"),(monitor.rcWork.right-monitor.rcWork.left)/scale-20,Bool(data,L"oneLine"),appearanceIcons.values.contains(L"attachment"),Bool(data,L"appTooltip")?320.f:144.f);
            width=tooltipLayout.width;height=std::min(tooltipLayout.height,(monitor.rcWork.bottom-monitor.rcWork.top)/scale-20);
            float fit=std::min(1.f,std::sqrt((8*1024*1024.f)/(width*height*scale*scale*4)));if(fit<1){width*=fit*.998f;height*=fit*.998f;}
            int w=static_cast<int>(std::ceil(width*scale)),h=static_cast<int>(std::ceil(height*scale));
            int x=std::clamp<LONG>(bounds.left,monitor.rcWork.left,monitor.rcWork.right-w),y=std::clamp<LONG>(bounds.top,monitor.rcWork.top,monitor.rcWork.bottom-h);
            if(popupRoot)popupRoot.Size({static_cast<float>(w),static_cast<float>(h)});if(popupScene)popupScene.Size({static_cast<float>(w),static_cast<float>(h)});
            auto radius=static_cast<int>(2*MaterialRadius()*scale);auto region=NativeCornerGeometry::GuardedRegion(0,0,w+1,h+1,radius,radius);if(region&&!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);
            NativeLayerPosition(hwnd,x,y,w,h,SWP_NOACTIVATE);
        }
        if(FunctionalPanel()||kind==L"@magic/system-tray"||kind==L"@magic/user-menu"||kind==L"@magic/keyboard-selector"){
            MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor);float scale=dpi/96;
            float oldWidth=width;if(kind==L"@magic/system-tray")width=std::min(NativePanelLayout::TrayWidth(trayList),(monitor.rcWork.right-monitor.rcWork.left)/scale-20);
            if(MusicView()&&!musicEditing&&!resizeDisclosure&&!resizePendingDisclosure)width=std::min(MusicWidth(),(monitor.rcWork.right-monitor.rcWork.left)/scale-20);
            BuildRows();float next=FunctionalHeight(monitor.rcWork,scale);
            if(std::abs(next-height)>.5f||std::abs(oldWidth-width)>.5f){RECT bounds=trayHostFixed?ContentScreenRect():RECT{};if(!trayHostFixed)GetWindowRect(hwnd,&bounds);height=next;int w=static_cast<int>(std::ceil(width*scale)),h=static_cast<int>(std::ceil(height*scale));
                int y=UpdatedPanelTop(bounds,monitor.rcWork,h,scale),x=bounds.left;
                if(packet.HasKey(L"payload")){auto payload=packet.GetNamedObject(L"payload");if(payload.HasKey(L"desiredPosition")){auto position=payload.GetNamedObject(L"desiredPosition");auto placed=NativePlacePopup(static_cast<int>(Num(position,L"x")),w,monitor.rcWork,Str(payload,L"alignX"),scale);x=placed.x;centeredAtTrigger=placed.centered;motionAnchorX=placed.origin;}}
                if(trayHostFixed)PlaceTrayPanel({x,y,x+w,y+h},monitor.rcWork);
                else{NativeLayerPosition(hwnd,x,y,w,h,SWP_NOACTIVATE);if(popupRoot)popupRoot.Size({static_cast<float>(w),static_cast<float>(h)});if(popupScene)popupScene.Size({static_cast<float>(w),static_cast<float>(h)});auto region=NativeCornerGeometry::GuardedRegion(0,0,w+1,h+1,static_cast<int>(2*MaterialRadius()*scale),static_cast<int>(2*MaterialRadius()*scale));if(!SetWindowRgn(hwnd,region,FALSE))DeleteObject(region);}
                // Keep the last complete frame and live material until Draw
                // publishes the new size, including the no-animation path.
                // The morph repaints only the foreground against that material.
                if(resizePreparing){surface=nullptr;surfaceBytes=0;brush=nullptr;}BuildRows();}
        }else BuildRows();
        if(kind==L"@magic/apps-menu"&&appsQueuedScroll&&
           (appsQueuedScroll->child?appsChildPending:appsPendingScroll)<0)FlushAppsScrollbar();
        for (int i = 0; i < static_cast<int>(rows.size()); i++)
            if (rows[i].key == focused)
                focus = i;
        Draw();
        if(kind==L"@magic/calendar-popup"&&!calendarQueuedTab.empty()){
            auto tab=calendarQueuedTab;calendarQueuedTab.clear();
            if(tab!=L"clock:"+CalendarView())CalendarSend(tab);
        }
        if(appsViewChanged){
            auto field=edits.find(L"search");
            if(appsView==L"all"&&field!=edits.end()&&GetWindowTextLengthW(field->second)>0)SetWindowTextW(field->second,L"");
            if(appsView==L"all"||appsView==L"edit"||appsView==L"search")FocusReadyInput();
        }
        if(kind==L"@magic/quick-settings"&&previousPower!=PowerView()&&!resizePreparing)FadeIn();
    }
    JsonArray AppMenuRows(int index);
    void AppMenu(int index,POINT point);
    void MobileHotspotMenu(int index);
    void CloseAppMenu();
    void Command(PopupRow const &row, double value = -1, int button = 0,std::wstring destination=L"")
    {
        CancelTrayHover();
        bool forget=kind==L"@magic/network-popup"&&row.id.starts_with(L"forget-network:");
        if(forget&&(armed!=row.id||!ConfirmationSeconds())){
            armed=row.id;armedUntil=GetTickCount64()+4000;SetTimer(hwnd,82,1000,nullptr);Draw();return;
        }
        if(kind==L"@magic/network-popup"){armed.clear();armedUntil=0;KillTimer(hwnd,82);}
        if(kind==L"@magic/bluetooth-popup"&&row.id==L"bt-discover"){auto feedback=row;for(auto const&r:rows)if(r.action==L"bt-refresh"){feedback=r;break;}if(!StartRefreshFeedback(feedback))return;}
        if(kind==L"@magic/network-popup"&&row.id.starts_with(L"scan:")&&!StartRefreshFeedback(row))return;
        if(Flyout()&&row.control==L"range"){SetFlyoutValue(value<0?row.value:value);SendFlyoutValue();return;}
        if(AdjustableRange(row)){SetRangeValue(row.id,value<0?row.value:value);SendRangeValue(true);return;}
        if(row.control==L"toggle"&&value<0)value=row.value>.5?0:1;
        if(auto host=static_cast<DWORD>(Num(Data(),L"hostPid")))AllowSetForegroundWindow(host);
        POINT trayPoint{};
        if(kind==L"@magic/system-tray")GetCursorPos(&trayPoint);
        if(kind==L"@magic/system-tray"&&row.control==L"tray"&&button>=0&&button<=3){
            for(auto const &v:Data().GetNamedArray(L"rows")){auto item=v.GetObject();if(Str(item,L"id")!=row.id)continue;
                MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromPoint(trayPoint,MONITOR_DEFAULTTONEAREST),&monitor);
                bool above=trayPoint.y>(monitor.rcWork.top+monitor.rcWork.bottom)/2;
                auto &menu=TrayMenuAnchor();
                if(menu.Arm(reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(item,L"ownerHwnd"))),trayPoint,above,ContentScreenRect(),
                            hwnd,NativeTrayMenuAnchor::Source::Popup,button==2,Bool(item,L"lowerMenu")))trayPoint=menu.callbackPoint;
                break;
            }
        }
        if(kind==L"@magic/apps-menu"&&(row.id==L"apps-view"||row.id==L"apps-search-back")){scroll=0;if(edits.contains(L"search")){closing=true;SetWindowTextW(edits[L"search"],L"");closing=false;KillTimer(hwnd,83);}}
        JsonObject result;
        Put(result, L"action", std::wstring(L"native-command"));
        Put(result, L"id", row.id);
        Put(result, L"value", value < 0 ? row.value : value);
        Put(result, L"button", static_cast<double>(button));
        if(forget)result.Insert(L"confirmed",JsonValue::CreateBooleanValue(true));
        if(kind==L"@magic/system-tray"){Put(result,L"x",static_cast<double>(trayPoint.x));Put(result,L"y",static_cast<double>(trayPoint.y));}
        if(ControlCenterHome()&&row.control==L"center-tile"){
            auto bounds=ContentScreenRect();
            Put(result,L"x",bounds.left+(row.rect.left+row.rect.right)*dpi/192);
            Put(result,L"y",bounds.top+row.rect.bottom*dpi/96);
            Put(result,L"aiWebBar",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
            Put(result,L"aiWebEdge",std::wstring(L"Top"));
        }
        Put(result,L"destination",destination);
        if(MusicView()&&row.id==L"music-custom-text"){
            Put(result,L"text",MusicText());result.Insert(L"always",JsonValue::CreateBooleanValue(musicAlways));
            if(musicWidthConfigured){Put(result,L"textLimit",static_cast<double>(musicTextLimit));result.Insert(L"autoWidth",JsonValue::CreateBooleanValue(musicAutoWidth));}
        }
        JsonObject fields;
        for (auto const &[id, edit] : edits)
        {
            auto separator = row.id.find(L':');
            bool notification = row.id.rfind(L"action:", 0) == 0 || row.id.rfind(L"notification:", 0) == 0;
            if (notification)
            {
                auto end = row.id.find(L':', separator + 1);
                auto number = row.id.substr(separator + 1, end == std::wstring::npos ? end : end - separator - 1);
                if (id.rfind(L"input:" + number + L":", 0) != 0)
                    continue;
            }
            else if (!(kind==L"@magic/calendar-popup"&&id.starts_with(L"clock:cd-")) && id != L"password" && id != L"username" && id != L"pin" && id != L"search" && id!=L"folder-name" && id!=L"apps-folder-title" && !(AiWeb()&&id==L"ai-custom-address"))
                continue;
            int n = std::min(AiWeb()?2048:1024, GetWindowTextLengthW(edit));
            std::wstring text(n + 1, L'\0');
            GetWindowTextW(edit, text.data(), n + 1);
            text.resize(n);
            Put(fields, id.c_str(), text);
        }
        result.Insert(L"fields", fields);
        if(kind==L"@magic/calendar-popup"){
            bool edited=calendarDirty&&CalendarView()==L"countdown"&&fields.HasKey(L"clock:cd-hours")&&fields.HasKey(L"clock:cd-minutes");
            result.Insert(L"clockEdited",JsonValue::CreateBooleanValue(edited));
        }
        JsonObject request;
        Put(request, L"op", std::wstring(L"popup-command"));
        Put(request, L"token", token);
        request.Insert(L"result", result);
        // Capture must start after this HWND is actually hidden, including
        // its shadow/edits. A spring dismissal or pipe write alone is too early.
        if(ControlCenterHome()&&row.control==L"center-tile"&&row.handle==L"center.screenshot")
            FinishHide(false);
        const bool queued=app.Request(request);
        if(!queued&&kind==L"@magic/calendar-popup"){
            calendarPendingUntil=0;calendarQueuedTab.clear();calendarTimedOut=true;
        }
    }
    void Text(ID2D1DeviceContext *c, std::wstring const &value, D2D1_RECT_F r, float size, bool center = false,
              bool muted = false)
    {
        brush->SetColor(muted?Preview70Theme{dark}.Gray(700):Preview70Theme{dark}.Ink());
        c->DrawTextW(value.c_str(), static_cast<UINT32>(value.size()), app.graphics.Format(size, center), r,
                     brush.get(), D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    bool SyncPaintMaterial(size_t content){
        if(DesktopGrid()){
            glassSheet.Release(popupRoot);ReleaseNativeGlass(popupRoot,materialVisual);return false;
        }
        auto bounds=MaterialBounds();
        bounds.left+=contentX;bounds.right+=contentX;bounds.top+=contentY;bounds.bottom+=contentY;
        bool previous=Glass(),hadMaterial=static_cast<bool>(materialVisual);
        bool large=(SpringPanel()||LocalContext())&&content>3*1024*1024;
        if(DockWindowPreview()||(DockMediaPreview()&&dockMediaCover)){
            glassSheet.Release(popupRoot);ReleaseNativeGlass(popupRoot,materialVisual);
        }else if(large){
            ReleaseNativeGlass(popupRoot,materialVisual);
            glassSheet.Sync(app.graphics,hwnd,popupRoot,bounds,dpi/96,MaterialRadius(),MaterialTier(),!NativeLowPower(app.model),visual,
                content<64*1024*1024?std::min<size_t>(32*1024*1024,64*1024*1024-content):0,dark);
        }else if(!resizePreparing){
            glassSheet.Release(popupRoot);
            SyncNativeGlass(app.graphics,hwnd,popupRoot,materialVisual,bounds,dpi/96,MaterialRadius(),MaterialTier(),!NativeLowPower(app.model),visual,0,dark);
        }
        if(materialVisual&&!hadMaterial){
            auto opacity=app.graphics.compositor.CreateExpressionAnimation(L"content.Opacity");
            opacity.SetReferenceParameter(L"content",visual);materialVisual.StartAnimation(L"Opacity",opacity);
        }
        return previous!=Glass();
    }
    virtual void Draw()
    {
        for(auto it=toggleVisuals.begin();it!=toggleVisuals.end();){bool keep=std::any_of(rows.begin(),rows.end(),[&](auto const&r){return r.id==it->first&&r.control==L"toggle"&&!r.offscreen;});if(!keep){it->second.Release();it=toggleVisuals.erase(it);}else ++it;}
        if(flyoutResize||resizeMotion)return;
        for(auto it=rangeVisuals.begin();it!=rangeVisuals.end();){
            bool offered=std::any_of(rows.begin(),rows.end(),[&](auto const &row){
                return row.id==it->first&&row.control==L"range"&&!row.offscreen;
            });
            if(!offered){it->second.Release();it=rangeVisuals.erase(it);}
            else ++it;
        }
        NativeRenderScope rendering(app.relay);if(!rendering){if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);return;}
        if (!visible || dismissing || !hwnd)
            return;
        if(PowerTimerPanel())PowerTimerTick();
        if(DockWindowPreview())UpdateDockPreviewThumbnails();
        if(trayDrag)SyncTrayDrag();
        if(kind==L"@magic/apps-menu"){SyncAppsShifts();SyncAppsFolderVisual();}
        if(centerDrag)SyncCenterMotion();
        SyncRefreshFeedback();
        SyncTextMarquees();
        if(interactionVisual.root&&(interactionVisual.active||(kind==L"@magic/power-menu"&&hover>=0)))
            SyncInteraction(Hit(interactionPoint.x+contentX,interactionPoint.y+contentY));
        RECT bounds{};
        GetClientRect(hwnd, &bounds);
        const bool panelRaster=Modal()||Flyout()||AnimatedContext()||trayHostFixed||SpringPanel();
        int w=panelRaster?static_cast<int>(std::ceil(width*dpi/96)):bounds.right;
        int h=panelRaster?static_cast<int>(std::ceil(height*dpi/96)):bounds.bottom;
        SyncPaintMaterial(static_cast<size_t>(w)*h*4);
        // Retain the original raster through the brief shrink and release it
        // once the final bounds are reached. The material and viewport use the current frame.
        if(LocalDockPreview()&&previewResize.Active()){
            w=previewResize.raster.cx;
            h=previewResize.raster.cy;
        }
        dockFooter=false;
        if(DesktopGrid()){
            float bottom=AlignDockFooter();
            dockFooter=bottom>0;
            if(dockFooter)h=std::max(h,int(std::ceil(bottom*dpi/96)));
        }
        auto clientWidth=w,clientHeight=h;
        float rasterDpi=dpi;
        if(dockFooter&&size_t(w)*h*4>NativeAppsPanel::SurfaceBudget){
            float factor=std::sqrt(float(NativeAppsPanel::SurfaceBudget-65536)/(4.f*w*h));
            w=int(w*factor);h=int(h*factor);rasterDpi*=factor;
        }else if(resizePainting&&resizeRasterScale<1){
            w=static_cast<int>(std::ceil(w*resizeRasterScale));
            h=static_cast<int>(std::ceil(h*resizeRasterScale));
            rasterDpi=dpi*resizeRasterScale;
        }
        // Retained window cards already own their complete pixels. Keep only a
        // transparent lifecycle surface here, preserving logical host/reflow size.
        bool retainedPreview=DockWindowPreview()&&previewCards.viewport&&std::all_of(rows.begin(),rows.end(),[&](auto const &row){
            if(row.offscreen||row.control!=L"dock-preview")return true;
            auto source=reinterpret_cast<HWND>(static_cast<INT_PTR>(_wcstoi64(row.handle.c_str(),nullptr,10)));
            auto found=previewCards.items.find(source);return found!=previewCards.items.end()&&bool(found->second.pixels);
        });
        if(retainedPreview)w=h=1;
        size_t bytes=static_cast<size_t>(w)*h*4;
        if((LocalPicker()||LocalContext())&&bytes>8*1024*1024){
            if(bytes>64*1024*1024)throw std::runtime_error("Transient sheet exceeds visible surface budget");
            visual.Brush(nullptr);surface=nullptr;
            int stripe=std::max(1,static_cast<int>((8*1024*1024)/(static_cast<size_t>(w)*4)));
            size_t count=(h+stripe-1)/stripe;
            while(pickerTiles.size()>count){popupRoot.Children().Remove(pickerTiles.back().visual);pickerTiles.pop_back();}
            while(pickerTiles.size()<count){PickerTile tile;tile.visual=app.graphics.compositor.CreateSpriteVisual();popupRoot.Children().InsertAtTop(tile.visual);pickerTiles.push_back(std::move(tile));}
            for(size_t i=0;i<count;i++){
                auto &tile=pickerTiles[i];int y=static_cast<int>(i)*stripe,th=std::min(stripe,h-y);
                tile.visual.Offset({contentX*dpi/96,contentY*dpi/96+y,0});tile.visual.Size({static_cast<float>(w),static_cast<float>(th)});
                if(!tile.surface||tile.width!=w||tile.height!=th){tile.surface=app.graphics.composition.CreateDrawingSurface({static_cast<float>(w),static_cast<float>(th)},Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);tile.visual.Brush(app.graphics.compositor.CreateSurfaceBrush(tile.surface));tile.width=w;tile.height=th;}
                auto interop=tile.surface.as<abiComposition::ICompositionDrawingSurfaceInterop>();com_ptr<ID2D1DeviceContext> c;POINT offset{};
                check_hresult(interop->BeginDraw(nullptr,__uuidof(ID2D1DeviceContext),c.put_void(),&offset));
                try{
                    c->SetDpi(dpi,dpi);c->SetTransform(D2D1::Matrix3x2F::Translation(offset.x*96/dpi,(offset.y-y)*96/dpi));c->Clear(D2D1::ColorF(0,0));
                    if(LocalPicker())PaintPicker(c.get(),y*96/dpi,(y+th)*96/dpi);
                    else PaintPreview70(c.get());
                }catch(...){interop->EndDraw();throw;}
                check_hresult(interop->EndDraw());
            }
            surfaceBytes=bytes;++redraws;return;
        }
        for(auto const &tile:pickerTiles)popupRoot.Children().Remove(tile.visual);pickerTiles.clear();
        auto budget=kind==L"@magic/apps-menu"?NativeAppsPanel::SurfaceBudget:8*1024*1024;
        if (w < 1 || h < 1 || bytes > budget)
            throw std::runtime_error("Popup surface exceeds its bound");
        auto currentSize=visual.Size();bool replace=!surface||surfaceBytes!=bytes||currentSize.x!=clientWidth||currentSize.y!=clientHeight;
        auto target=surface;
        if (replace)
        {
            target = PopupDrawingDevice().CreateDrawingSurface(
                {static_cast<float>(w), static_cast<float>(h)},
                Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        }
        auto interop = target.as<abiComposition::ICompositionDrawingSurfaceInterop>();
        com_ptr<ID2D1DeviceContext> c;
        POINT offset{};
        check_hresult(interop->BeginDraw(nullptr, __uuidof(ID2D1DeviceContext), c.put_void(), &offset));
        bool ended = false;
        try
        {
            c->SetDpi(rasterDpi,rasterDpi);
            c->SetTransform(D2D1::Matrix3x2F::Translation(offset.x*96/rasterDpi,offset.y*96/rasterDpi));
            c->Clear(D2D1::ColorF(0,0));
            PaintPreview70(c.get());
            if(layoutOpen)PaintLayoutChoices(c.get());
            HRESULT hr = interop->EndDraw();
            ended = true;
            check_hresult(hr);
            // Publish only a complete surface. A font/COM call can yield during
            // paint; never expose a newly allocated empty bitmap in that gap.
            if(replace){visual.Brush(PopupCompositor().CreateSurfaceBrush(target));surface=target;surfaceBytes=bytes;}
            visual.Size({static_cast<float>(clientWidth),static_cast<float>(clientHeight)});
            ++redraws;
        }
        catch (...)
        {
            if (!ended)
                interop->EndDraw();
            throw;
        }
    }
    virtual void Activate(int index)
    {
        if(dismissing||LocalDockPreview()&&opening)return;
        if (app.popupCycles)
        {
            if (!app.windows.empty())
                app.windows[0]->CancelBenchmark();
            return;
        }
        if (index < 0 || index >= static_cast<int>(rows.size()) || !rows[index].enabled || rows[index].offscreen)
            return;
        if(MusicView()&&MusicAction(rows[index]))return;
        if(kind==L"@magic/system-tray"){
            if(rows[index].action==L"tray-anchor-edit"){trayAnchorEditing=!trayAnchorEditing;BuildRows();Draw();return;}
            if(trayAnchorEditing&&rows[index].control==L"tray"){Command(rows[index],-1,6);return;}
        }
        if(CalendarActivate(rows[index]))return;
        if(ControlCenterEditing()&&rows[index].control==L"center-tile")return;
        if(ControlCenterHome()&&rows[index].control==L"center-tile"&&rows[index].handle==L"center.mobile-hotspot"&&rows[index].active){MobileHotspotMenu(index);return;}
        if (Flyout()){ActivateFlyout(rows[index]);return;}
        if (passive)
        {
            if (passiveClick)
                passiveClick();
            Hide(false);
            return;
        }
        auto row = rows[index];
        auto action = row.action;
        if(LocalConfirmation()){
            auto confirm=std::move(confirmationAction);
            Hide(false,true);
            if(row.id==L"confirm"&&confirm)confirm();
            return;
        }
        if(PowerTimerPanel()&&ActivatePowerTimer(row))return;
        if(LocalContext()){
            auto action=contextAction;if(action)action(row.id);return;
        }
        if(LocalPicker()){PickerActivate(row);return;}
        if(kind==L"@magic/apps-menu"&&row.id==L"apps-display"){ChooseGridLayout();return;}
        if(kind==L"@magic/apps-menu"&&(row.id==L"apps-display"||row.id==L"apps-index")){ShowAppsSelector(row);return;}
        if(kind==L"@magic/apps-menu"&&row.id==L"apps-folder-title"){BeginAppsRename(row);return;}
        if(kind==L"@magic/system-tray"&&(row.action==L"tray-grid"||row.action==L"tray-list")){
            bool next=row.action==L"tray-list";
            if(next!=trayList){
                if(!measurement)Command(row);
                trayList=next;scroll=0;focus=hover=-1;RelayoutDisclosure();
            }
            return;
        }
        if(row.action==L"bt-refresh"){for(auto const &r:rows)if(r.id==L"bt-discover"){Command(r);break;}return;}
        if(row.action==L"quick-devices"){
            quickDevices=!quickDevices;scroll=0;focus=hover=-1;interactionVisual.Release(popupRoot);RelayoutDisclosure();return;
        }
        if(kind==L"@magic/bluetooth-popup"&&row.id.rfind(L"device:",0)==0){
            bluetoothExpanded=bluetoothExpanded==row.id?L"":row.id;
            RelayoutDisclosure();return;
        }
        if(row.id.starts_with(L"wifi-group:")){armed.clear();armedUntil=0;KillTimer(hwnd,82);networkExpanded=networkExpanded==row.id?L"":row.id;RelayoutDisclosure();return;}
        if(row.id.starts_with(L"wifi-target:")){auto meta=RowMetadata(row.id);networkTargets[Str(meta,L"networkGroup")]=Str(meta,L"networkTarget");armed.clear();armedUntil=0;KillTimer(hwnd,82);RelayoutDisclosure();return;}
        if(row.action==L"password-reveal"){
            if(auto input=edits.find(row.handle);input!=edits.end()){
                bool show=!revealedInputs.contains(row.handle);if(show)revealedInputs.insert(row.handle);else revealedInputs.erase(row.handle);
                SendMessageW(input->second,EM_SETPASSWORDCHAR,show?0:0x25cf,0);InvalidateRect(input->second,nullptr,TRUE);if(IsWindowVisible(input->second))SetFocus(input->second);
                BuildRows();Draw();
            }return;
        }
        if(row.action==L"audio-advanced"){audioAdvanced=!audioAdvanced;RelayoutDisclosure();return;}
        if(NotificationDrawer()&&NativeNotificationLayout::TimeField(row.id)){BeginQuietInput(row);return;}
        if (generic&&!(kind==L"@magic/power-menu"&&action!=L"native-command"))
        {
            if (row.control != L"text" && row.control != L"password" && row.control != L"range")
                Command(row);
            return;
        }
        if (action == L"previous" || action == L"next")
        {
            int delta = action == L"next" ? 1 : -1;
            if (yearMode)
                year = std::clamp(year + delta, 1601, 9998);
            else NativeCalendarLayout::MoveMonth(year,month,delta);
            calendarGridOffset=0;
            BuildRows();
            Draw();
            return;
        }
        if (action == L"mode")
        {
            yearMode = !yearMode;
            BuildRows();
            Draw();
            return;
        }
        if (action == L"month")
        {
            month = _wtoi(row.id.c_str());
            yearMode = false;
            BuildRows();
            Draw();
            return;
        }
        if (action == L"day")
        {
            selectedYear = year;
            selectedMonth = month;
            selectedDay = _wtoi(row.id.c_str());
            BuildRows();
            Draw();
            return;
        }
        if (action == L"today")
        {
            SYSTEMTIME now{};
            GetLocalTime(&now);
            year = selectedYear = now.wYear;
            month = selectedMonth = now.wMonth;
            selectedDay = now.wDay;
            yearMode = false;
            BuildRows();
            Draw();
            return;
        }
        bool confirm = action == L"sleep" || action == L"restart" || action == L"shutdown" ||
                       (action == L"lock" && kind == L"@magic/power-menu") ||
                       (action == L"exit" && (kind == L"@magic/power-menu" || kind == L"@magic/user-menu"));
        if (confirm && (armed != action || !ConfirmationSeconds()))
        {
            armed = action;
            armedUntil = GetTickCount64() + 3000;
            SetTimer(hwnd, 82, 1000, nullptr);
            Draw();
            return;
        }
        JsonObject result;
        Put(result, L"id", row.id);
        Put(result, L"handle", row.handle);
        result.Insert(L"confirmed", JsonValue::CreateBooleanValue(confirm));
        auto currentToken = token;
        bool opensSettings=action==L"settings"||action==L"about"||action==L"update";
        if(opensSettings||action==L"keyboard-select")AllowSetForegroundWindow(app.parent);
        Hide(false, !opensSettings);
        token = currentToken;
        Emit(action, result);
    }
    virtual D2D1_RECT_F VisualRowBounds(int index)const{auto r=InteractionRegion(index).Visible();if(r.right<r.left||r.bottom<r.top)return {};return r;}
    bool DockFooterRow(PopupRow const &r)const{
        return dockFooter&&(NativeAppsPanel::IsShortcut(r)||r.id==L"apps-power");
    }
    NativeInteractionRegion InteractionRegion(int index)const{
        if(index<0||index>=static_cast<int>(rows.size()))return {};auto const &r=rows[index];
        D2D1_RECT_F viewport{6,6,width-6,height-6};
        if(LocalPicker()&&(r.action==L"pick"||r.action==L"size"))viewport=PickerViewport();
        else if(LocalContext()&&contextVertical)viewport={6,NativeContextLayout::Padding,width-12,height-NativeContextLayout::Padding};
        else if(LocalDockPreview()){float gap=NativePreviewMotion::Gap;viewport={gap,gap,width-gap,height-gap};}
        else if(kind==L"@magic/user-menu")viewport={22,100,width-22,height-20};
        else if(kind==L"@magic/keyboard-selector"&&r.key!=L"settings")viewport={22,58,width-22,height-50};
        else if(kind==L"@magic/apps-menu"&&NativeAppsPanel::IsTile(r))
            viewport=r.id.starts_with(L"app:recent-grid:")?r.rect:(NativeAppsPanel::IsChild(r)?appsChildGrid:appsRootGrid).viewport;
        else if(kind==L"@magic/apps-menu"&&r.id.starts_with(L"search-result:"))
            viewport={NativeAppsPanel::Inset,appearanceTop,appsSearchSplit-10,appearanceTop+appearanceView};
        else if(NotificationDrawer()&&NativeNotificationLayout::DrawerRow(r.id))viewport=quietDrawer;
        else if(FunctionalPanel()&&!functionalPinned.contains(r.id))viewport={14,functionalTop,width-14,functionalBottom};
        else if(!Flyout()&&!LocalContext()&&!LocalPicker()&&!LocalDockPreview()&&generic&&r.rect.top>=ContentTop())viewport={14,ContentTop(),width-14,height-16};
        bool enabled=r.enabled&&!r.offscreen&&r.control!=L"label"&&r.control!=L"separator";
        if(kind==L"@magic/apps-menu"&&AppsFolderOpen()&&NativeAppsPanel::IsTile(r)&&!NativeAppsPanel::IsChild(r))enabled=false;
        bool powerControl=PowerTimerFeedbackRow(r);
        float radius=kind==L"@magic/power-menu"||powerControl?PowerControlRadius(r):
            LocalContext()?NativeContextLayout::ItemRadius:r.action==L"pick"||r.control==L"tray"?NativeMetrics::PanelRadius:
            NativePanelLayout::Reference(kind)?NativeMetrics::PanelRadius:NativeMetrics::ControlRadius;
        // The aligned footer lives below the panel. Clip input and feedback to
        // each button instead of the panel mask, keeping gaps and the Dock clear.
        if(DockFooterRow(r)){
            auto button=NativeRegion(r.rect,r.rect,9.f,enabled);
            button.rounded=true;
            return button;
        }
        auto region=NativeRegion(r.rect,viewport,radius,enabled);
        if(Flyout()||kind==L"@magic/notifications"){
            region.radius=r.control==L"capture-preview"?CapturePreviewRadius(r.rect):NativeContour::NestedRadius(MaterialBounds(),MaterialRadius(),r.rect);
            region.rounded=region.constrained=true;region.parentMask=NativeContour::Inset(MaterialBounds(),MaterialRadius(),0);
        }
        if(NotificationDrawer()){
            // A list card is an independent inner surface, not a concentric
            // inset ring of the whole panel. Every state uses the panel token.
            if(r.id.starts_with(L"notification:"))region.radius=NativeMetrics::PanelRadius;
            else if(r.id==L"focus"||r.id==L"quiet-settings"||r.id==L"windows-notifications")region.radius=12;
            else if(r.id.starts_with(L"quiet-day:")||r.control==L"notification-step"||NativeNotificationLayout::TimeField(r.id))region.radius=7;
            else if(r.id==L"clear")region.radius=9;
        }
        // Geometry belongs here, never to an individual hover/pressed painter.
        // Deliberately flat list rows and shape-specific circles keep their style.
        bool file=kind==L"@magic/apps-menu"&&(r.id.starts_with(L"app:")||r.id.starts_with(L"search-result:"))||LocalPicker()&&(r.action==L"pick"||r.action==L"size");
        bool tile=r.control==L"center-tile"||r.control==L"center-catalog";
        if(file)region.radius=NativeFileSelection::Radius;
        else if(tile)region.radius=10;
        else if(DividerPanel()&&!region.constrained&&r.control!=L"center-edit"&&!powerControl)region.radius=0;
        if(!region.constrained){
            region.constrained=true;region.parentMask=NativeContour::Inset(MaterialBounds(),MaterialRadius(),0);
            if(MusicView())for(auto const &frame:functionalFrames)if(frame.label.starts_with(L"music-editor-")&&
                r.rect.left>=frame.rect.left&&r.rect.right<=frame.rect.right&&r.rect.top>=frame.rect.top&&r.rect.bottom<=frame.rect.bottom){
                region.parentMask=NativeContour::Inset(frame.rect,NativeMetrics::PanelRadius,0);break;
            }
        }
        region.rounded=region.radius>0;
        return region;
    }
    void SyncInteraction(int index){
        if((Flyout()||kind==L"@magic/notifications")&&(flyoutResize||resizeMotion)){interactionVisual.Release(popupRoot);return;}
        if(DockWindowPreview()){
            SyncDockPreviewPose();interactionVisual.Release(popupRoot);return;
        }
        auto region=kind==L"@magic/system-tray"?NativeInteractionRegion{}:InteractionRegion(index);
        bool powerFeedback=region.Valid()&&PowerTimerFeedbackRow(rows[index]);
        if(powerFeedback||(region.Valid()&&(rows[index].control==L"text"||rows[index].control==L"password")))region={};
        bool flat=DividerPanel(),file=index>=0&&index<static_cast<int>(rows.size())&&
            (kind==L"@magic/apps-menu"&&(rows[index].id.starts_with(L"app:")||rows[index].id.starts_with(L"search-result:"))||
             LocalPicker()&&(rows[index].action==L"pick"||rows[index].action==L"size"));
        if(region.Valid()&&(rows[index].control==L"center-edit"||rows[index].control==L"center-tile"||rows[index].control==L"center-catalog"))flat=false;
        if(file){
            if(appsGroupDragging||rows[index].active||index==focus||(index==pressedTray&&AppsTilePressed()))region={};
        }
        if(Modal()||AnimatedContext()||SpringPanel()){
            region.bounds.left+=contentX;region.bounds.right+=contentX;region.bounds.top+=contentY;region.bounds.bottom+=contentY;
            region.viewport.left+=contentX;region.viewport.right+=contentX;region.viewport.top+=contentY;region.viewport.bottom+=contentY;
            if(region.constrained){region.parentMask.rect.left+=contentX;region.parentMask.rect.right+=contentX;region.parentMask.rect.top+=contentY;region.parentMask.rect.bottom+=contentY;}
        }
        auto tint=file?NativeFileSelection::Film(false):flat?Preview70Theme{dark}.SectionFilm():NativeContextStyle::Hover(dark);
        interactionVisual.Sync(app.graphics.compositor,popupRoot,region,{interactionPoint.x+contentX,interactionPoint.y+contentY},dpi/96,
            !powerFeedback&&NativeMotion(app.model),dark,LocalContext()||flat||file,tint,file?NativeFileSelection::FadeMs:140);
    }
    bool PanelContains(float x,float y)const{
        if(dockFooter)for(auto const &row:rows)
            if(!row.offscreen&&DockFooterRow(row)&&Inside(row.rect,x-contentX,y-contentY))return true;
        return NativeContour::RoundedContains(MaterialBounds(),MaterialRadius(),x-contentX,y-contentY);}
    virtual int Hit(float x, float y) const
    {
        if(!PanelContains(x,y))return -1;
        x-=contentX;y-=contentY;
        if(DockWindowPreview()){
            for(int i=static_cast<int>(rows.size())-1;i>=0;--i)if(InteractionRegion(i).Contains(x,y)&&
                (rows[i].control!=L"dock-preview"||NativeContour::RoundedContains(rows[i].rect,NativePreviewMotion::CardRadius,x,y)))return i;
            return -1;
        }
        if(kind==L"@magic/apps-menu"&&AppsFolderOpen()&&Inside(appsFolderBounds,x,y)){
            for(int i=static_cast<int>(rows.size())-1;i>=0;--i)
                if((NativeAppsPanel::IsChild(rows[i])||NativeAppsPanel::FolderControl(rows[i]))&&InteractionRegion(i).Contains(x,y))return i;
            return -1;
        }
        if(FunctionalPanel()){
            for(int i=static_cast<int>(rows.size())-1;i>=0;--i)if(!rows[i].offscreen&&InteractionRegion(i).Contains(x,y))return i;
            return -1;
        }
        for (int i=static_cast<int>(rows.size())-1;i>=0;i--)
            if ((DockFooterRow(rows[i])||!generic||Flyout()||LocalDockPreview()||LocalPicker()||LocalContext()||y>=ContentTop()&&y<=height-18||rows[i].id==L"search"||rows[i].id==L"power-refresh"||rows[i].action==L"tray-anchor-edit"||rows[i].action==L"tray-grid"||rows[i].action==L"tray-list")&&!rows[i].offscreen && InteractionRegion(i).Contains(x,y))
                return i;
        return -1;
    }
    void RevealContextRow(int index){
        if(!ContextOverflows())return;
        auto rect=rows[index].rect;
        constexpr float inset=NativeContextLayout::Padding;
        float offset=std::min(0.f,rect.top-inset)+std::max(0.f,rect.bottom-height+inset);
        if(offset!=0)ScrollContext(contextScroll+offset);
    }
    bool ContextShortcut(UINT key,bool control,bool shift=false,bool alt=false){
        if(!LocalContext())return false;
        auto action=NativeContextStyle::ShortcutKey(key,control,shift,alt);
        if(action.empty())return false;
        for(int i=0;i<static_cast<int>(rows.size());++i){
            auto const &row=rows[i];
            if(row.enabled&&row.control.empty()&&row.detail==action&&
                (row.id.starts_with(L"shell:")||(action==L"refresh"&&row.id==L"desktop-refresh"))){
                RevealContextRow(i);Activate(i);return true;
            }
        }
        return false;
    }
    bool ContextMnemonic(wchar_t key){
        if(!LocalContext()||key<=L' ')return false;
        auto letter=static_cast<wchar_t>(towlower(key));
        int count=static_cast<int>(rows.size()),next=-1,matches=0;
        for(int step=0;step<count;++step){
            int index=(focus+1+step)%count;
            if(rows[index].enabled&&rows[index].mnemonic==letter){
                if(next<0)next=index;
                ++matches;
            }
        }
        if(matches==0)return false;
        if(matches==1){RevealContextRow(next);Activate(next);return true;}
        focus=next;
        RevealContextRow(focus);SyncInteraction(focus);Draw();
        return true;
    }
    void Key(UINT key)
    {
        if(layoutOpen&&key==VK_ESCAPE){ChooseGridLayout();return;}
        if (app.popupCycles)
        {
            if (!app.windows.empty())
                app.windows[0]->CancelBenchmark();
            return;
        }
        if(CalendarKey(key))return;
        if(PowerTimerPanel()&&key==VK_ESCAPE&&!powerTimerSelection.empty()){
            SetPowerTimerDrawer(L"");return;
        }
        if(MusicView()&&musicEditing&&key==VK_ESCAPE){FlushMusicSave();musicEditing=false;RelayoutDisclosure();return;}
        if(ContextShortcut(key,(GetKeyState(VK_CONTROL)&0x8000)!=0,(GetKeyState(VK_SHIFT)&0x8000)!=0,(GetKeyState(VK_MENU)&0x8000)!=0))return;
        if(Flyout()&&flyoutExpanded&&(key==VK_PRIOR||key==VK_NEXT)){flyoutScroll=std::clamp(flyoutScroll+(key==VK_PRIOR?-200.f:200.f),0.f,std::max(0.f,flyoutFullHeight-(flyoutBody.bottom-flyoutBody.top)));Draw();return;}
        if(Flyout()&&focus>=0&&focus<static_cast<int>(rows.size())&&rows[focus].control==L"range"&&(key==VK_LEFT||key==VK_RIGHT||key==VK_HOME||key==VK_END)){SetFlyoutValue(key==VK_HOME?0:key==VK_END?1:rows[focus].value+(key==VK_LEFT?-.01:.01));SendFlyoutValue();return;}
        if(focus>=0&&focus<static_cast<int>(rows.size())&&AdjustableRange(rows[focus])&&(key==VK_LEFT||key==VK_RIGHT||key==VK_HOME||key==VK_END)){auto row=rows[focus];SetRangeValue(row.id,key==VK_HOME?0:key==VK_END?1:row.value+(key==VK_LEFT?-.01:.01));return;}
        if(MusicView()&&(GetKeyState(VK_CONTROL)&0x8000)&&(key==VK_UP||key==VK_DOWN)&&focus>=0&&focus<static_cast<int>(rows.size())){
            std::vector<std::wstring> ids;for(auto const &r:rows)if(r.control==L"music-source")ids.push_back(r.id);
            auto id=rows[focus].id;auto split=id.find(L':');if(split!=id.npos){id=L"music-source:"+id.substr(split+1);auto it=std::find(ids.begin(),ids.end(),id);if(it!=ids.end()){int from=static_cast<int>(it-ids.begin()),to=from+(key==VK_UP?-1:1);if(to>=0&&to<static_cast<int>(ids.size()))MusicReorder(id,ids[to]);}}return;
        }
        if(kind==L"@magic/system-tray"&&key=='P' &&(GetKeyState(VK_CONTROL)&0x8000)&&focus>=0&&focus<static_cast<int>(rows.size())&&rows[focus].control==L"tray"){Command(rows[focus],-1,4);return;}
        if(LocalDockPreview()&&(key==VK_UP||key==VK_DOWN||key==VK_LEFT||key==VK_RIGHT||key==VK_TAB||key==VK_HOME||key==VK_END)){
            if(previewResize.Active())TickDockPreviewResize(previewResize.started+NativePreviewMotion::ResizeDuration);
            int count=static_cast<int>(rows.size());if(!count)return;
            int step=key==VK_UP||key==VK_LEFT?-2:key==VK_DOWN||key==VK_RIGHT?2:(GetKeyState(VK_SHIFT)&0x8000)?-1:1;
            if(key==VK_HOME)focus=0;
            else if(key==VK_END)focus=count-1;
            else if(DockWindowPreview()&&focus>=0&&static_cast<size_t>(focus/2)<previewLayout.cards.size()&&(key==VK_UP||key==VK_DOWN))
                focus=static_cast<int>(previewLayout.VerticalNeighbor(focus/2,key==VK_UP?-1:1))*2+focus%2;
            else focus=std::clamp(focus<0?0:focus+step,0,count-1);
            if(DockMediaPreview()){Draw();return;}
            auto rect=rows[focus].rect;
            float gap=NativePreviewMotion::Gap,scroll=previewScroll;
            if(rect.top<gap)scroll+=rect.top-gap;
            else if(rect.bottom>height-gap)scroll+=rect.bottom-height+gap;
            if(!ScrollDockPreview(scroll))Draw();
            return;
        }
        if(LocalContext()&&(key==VK_LEFT||key==VK_RIGHT)&&focus>=0&&focus<static_cast<int>(rows.size())&&rows[focus].control==L"folder-style"){
            int next=focus+(key==VK_LEFT?-1:1);
            if(next>=0&&next<static_cast<int>(rows.size())&&rows[next].enabled&&rows[next].control==L"folder-style"){
                focus=next;SyncInteraction(focus);Draw();
            }
            return;
        }
        if(LocalContext()&&ContextOverflows()&&(key==VK_UP||key==VK_DOWN||key==VK_PRIOR||key==VK_NEXT)){
            int step=key==VK_UP||key==VK_PRIOR?-1:1;
            if(key==VK_PRIOR||key==VK_NEXT){focus=-1;ScrollContext(contextScroll+step*ContextViewport());return;}
            for(int next=focus<0?(step>0?0:static_cast<int>(rows.size())-1):focus+step;next>=0&&next<static_cast<int>(rows.size());next+=step){
                if(!rows[next].enabled)continue;
                focus=next;
                auto r=rows[next].rect;
                float top=NativeContextLayout::Padding,bottom=height-top;
                float offset=r.top<top?r.top-top:r.bottom>bottom?r.bottom-bottom:0.f;
                ScrollContext(contextScroll+offset);SyncInteraction(focus);return;
            }
            return;
        }
        if(LocalContext()&&(key==VK_LEFT||key==VK_BACK)){
            auto back=contextBack;if(back)back();return;
        }
        if(LocalContext()&&key==VK_RIGHT){if(focus>=0&&focus<static_cast<int>(rows.size())&&rows[focus].control==L"submenu")Activate(focus);return;}
        if (key == VK_ESCAPE)
        {
            if(AiWeb()){PopupRow escape;escape.id=L"ai-escape";Command(escape);return;}
            if(LocalContext()&&contextBack){auto back=contextBack;back();return;}
            if(LocalPicker()&&BackPicker())return;
            if(kind==L"@magic/apps-menu"&&appsRenaming){FinishAppsRename(false);return;}
            if(kind==L"@magic/apps-menu"){
                if(CloseAppsFolder())return;
                auto back=std::find_if(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-search-back";});
                if(back!=rows.end()){Command(*back);return;}
            }
            Hide(true, true);
            return;
        }
        if(kind==L"@magic/apps-menu"){
            if(key==VK_APPS||(key==VK_F10&&(GetKeyState(VK_SHIFT)&0x8000))){
                if(focus>=0&&focus<static_cast<int>(rows.size())&&hwnd){
                    auto r=InteractionRegion(focus).Visible();
                    POINT anchor{static_cast<LONG>((contentX+r.left)*dpi/96),static_cast<LONG>((contentY+r.bottom)*dpi/96)};
                    ClientToScreen(hwnd,&anchor);
                    AppMenu(focus,anchor);
                }
                return;
            }
            if(key==VK_PRIOR||key==VK_NEXT){
                bool child=AppsFolderOpen();
                auto const &grid=child?appsChildGrid:appsRootGrid;
                ScrollApps((child?appsChildScroll:scroll)+(key==VK_PRIOR?-1:1)*grid.bands,child);return;
            }
            if(key==VK_RETURN){
                auto input=std::find_if(edits.begin(),edits.end(),[](auto const &field){return field.second==GetFocus();});
                if(input!=edits.end()){
                    if(input->first==L"apps-folder-title"){FinishAppsRename(true);return;}
                    auto row=std::find_if(rows.begin(),rows.end(),[&](auto const &item){
                        return item.id==(input->first==L"search"?L"search":L"apps-folder-save");});
                    if(row!=rows.end())Command(*row,-1,input->first==L"search"?NativeAppsPanel::SearchSubmit:0);
                    return;
                }
            }
        }
        if (key == VK_RETURN || key == VK_SPACE)
        {
            Activate(focus);
            return;
        }
        if(LocalPicker()&&(key==VK_PRIOR||key==VK_NEXT)){
            auto view=PickerViewport();
            ScrollPicker((key==VK_PRIOR?-1.f:1.f)*(view.bottom-view.top),false);
            return;
        }
        int step = key == VK_UP      ? -1
                   : key == VK_DOWN  ? 1
                   : key == VK_LEFT  ? -1
                   : key == VK_RIGHT ? 1
                   : key == VK_TAB   ? ((GetKeyState(VK_SHIFT) & 0x8000) ? -1 : 1)
                                     : 0;
        if (!step && key != VK_HOME && key != VK_END)
            return;
        int count = static_cast<int>(rows.size());
        if (count == 0)
            return;
        int next = key == VK_HOME ? 0 : key == VK_END ? count - 1 : focus;
        if (next < 0)
            next = step < 0 ? 0 : -1;
        for (int n = 0; n < count; n++)
        {
            if (step)
                next = (next + step + count) % count;
            if (rows[next].enabled&&(!CenterPanel()||rows[next].rect.right>0)&&
                (kind!=L"@magic/apps-menu"&&!LocalPicker()||(!rows[next].offscreen&&InteractionRegion(next).Valid())))
            {
                focus = next;
                break;
            }
            if (!step)
                next = (next + (key == VK_END ? -1 : 1) + count) % count;
        }
        if(kind==L"@magic/user-menu"&&focus>=0){auto r=rows[focus].rect;if(r.top<100)scroll=std::max(0,scroll-static_cast<int>(std::ceil((100-r.top)/34)));else if(r.bottom>height-20)scroll+=static_cast<int>(std::ceil((r.bottom-height+20)/34));BuildRows();}
        else if(FunctionalPanel()&&focus>=0&&!functionalPinned.contains(rows[focus].id)){
            auto r=rows[focus].rect;if(r.top<functionalTop)scroll=std::max(0,scroll-static_cast<int>(std::ceil((functionalTop-r.top)/56)));
            else if(r.bottom>functionalBottom)scroll+=static_cast<int>(std::ceil((r.bottom-functionalBottom)/56));BuildRows();
        }else if(LocalContext()&&focus>=0){
            // Every row is visible in its column; keyboard focus never scrolls.
        }else if(kind==L"@magic/system-tray"&&focus>=0){if(rows[focus].control==L"tray"){auto r=rows[focus].rect;float band=trayList?NativePanelLayout::TrayListBand:NativePanelLayout::TrayGridBand;if(r.top<54)scroll=std::max(0,scroll-static_cast<int>(std::ceil((54-r.top)/band)));else if(r.bottom>height-18)scroll+=static_cast<int>(std::ceil((r.bottom-height+18)/band));BuildRows();}}
        else if (kind!=L"@magic/power-menu" && !CenterPanel() && (generic || kind == L"@magic/keyboard-selector") && focus >= 0 &&
            (generic || rows[focus].action == L"keyboard-select"))
        {
            if (focus < scroll)
                scroll = focus;
            if (focus >= scroll + visibleRows)
                scroll = focus - visibleRows + 1;
            BuildRows();
        }
        if((AiWeb()||PowerTimerPanel())&&focus>=0)if(auto edit=edits.find(rows[focus].id);edit!=edits.end()&&IsWindowVisible(edit->second))
            SetFocus(edit->second);
        Draw();
        if (UiaClientsAreListening())
        {
            auto provider = PopupProvider(life, focus >= 0 ? rows[focus].key : L"");
            UiaRaiseAutomationEvent(provider, UIA_AutomationFocusChangedEventId);
            provider->Release();
        }
    }
    static LRESULT CALLBACK Proc(HWND window, UINT message, WPARAM w, LPARAM l)
    {
        auto self = reinterpret_cast<NativePopup *>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (message == WM_NCCREATE)
        {
            self = static_cast<NativePopup *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
            self->hwnd = window;
        }
        if (!self)
            return DefWindowProcW(window, message, w, l);
        try
        {
            if(message==WM_WINDOWPOSCHANGING){
                auto pos=reinterpret_cast<WINDOWPOS*>(l);
                auto dock=static_cast<HWND>(GetPropW(window,L"Magic.GridDock"));
                DWORD owner=0;
                if(dock&&!(pos->flags&SWP_NOZORDER)&&IsWindowVisible(dock)&&
                   GetWindowThreadProcessId(dock,&owner)&&owner==GetCurrentProcessId()&&
                   (pos->hwndInsertAfter==HWND_TOPMOST||pos->hwndInsertAfter==HWND_TOP))
                    pos->hwndInsertAfter=dock;
            }
            self->ObserveTrayHover(message,w);
            if(self->dismissing&&((message>=WM_MOUSEFIRST&&message<=WM_MOUSELAST)||message==WM_KEYDOWN||message==WM_CHAR))return 0;
            if((message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN||message==WM_KEYDOWN||message==WM_MOUSEWHEEL)&&self->MotionPanel()&&!self->LocalDockPreview()){
                bool entering=self->opening;
                if(!(self->SpringPanel()&&message==WM_KEYDOWN&&w==VK_ESCAPE))self->ResetPanelMotion();
                if(entering&&message==WM_KEYDOWN){self->FocusReadyInput();auto edit=GetFocus();if(edit!=window&&(IsChild(window,edit)||self->InputFamily(edit))&&w!=VK_RETURN&&w!=VK_ESCAPE&&w!=VK_TAB){SendMessageW(edit,message,w,l);return 0;}}
            }
            if(self->flyoutResize&&(message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN||message==WM_KEYDOWN||message==WM_MOUSEWHEEL)){POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(message!=WM_KEYDOWN&&message!=WM_MOUSEWHEEL)ClientToScreen(window,&point);self->FinishFlyoutResize();if(message!=WM_KEYDOWN&&message!=WM_MOUSEWHEEL){ScreenToClient(window,&point);l=MAKELPARAM(point.x,point.y);}}
            // A connectivity button commits on release. A press by itself
            // should not snap a disclosure already in flight.
            bool finishOnDown=message==WM_LBUTTONDOWN&&!self->ConnectivityPanel();
            if(self->resizeMotion&&(finishOnDown||message==WM_LBUTTONUP||message==WM_RBUTTONDOWN||message==WM_RBUTTONUP||message==WM_KEYDOWN||message==WM_MOUSEWHEEL)){POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};bool client=message!=WM_KEYDOWN&&message!=WM_MOUSEWHEEL;if(client)ClientToScreen(window,&point);self->FinishResize();if(client){ScreenToClient(window,&point);l=MAKELPARAM(point.x,point.y);}}
            if(self->GridPointer(message,l))return 0;
            if(self->CapturePreviewPointer(message,w,l))return 0;
            if(self->FlyoutPointer(message,w,l))return 0;
            if(self->RangePointer(message,w,l))return 0;
            if(self->MusicPointer(message,w,l))return 0;
            if(self->kind==L"@magic/apps-menu"&&(message==WM_LBUTTONDOWN||message==WM_RBUTTONDOWN||
                message==WM_KEYDOWN||message==WM_CANCELMODE||message==WM_DPICHANGED))
                self->StopAppsWheel();
            if(self->AppsScrollbarPointer(message,w,l))return 0;
            if(self->QuietPointer(message,w,l))return 0;
            if(self->InputMouse(message,w,l))return 0;
            switch (message)
            {
            case WM_NCHITTEST:if(self->dismissing||self->LocalDockPreview()&&self->opening)return HTTRANSPARENT;
                if(self->DockWindowPreview()){
                    POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
                    if(!ScreenToClient(window,&point)||self->Hit(point.x*96/self->dpi,point.y*96/self->dpi)<0)return HTTRANSPARENT;
                }
                if(!self->Modal()){POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};if(!ScreenToClient(window,&point)||!self->PanelContains(point.x*96/self->dpi,point.y*96/self->dpi))return HTTRANSPARENT;}break;
            case WM_MOUSEACTIVATE:if(self->DockMediaPreview())return MA_NOACTIVATE;break;
            case WM_CHAR: {
                auto edit=GetFocus();
                if(edit!=window&&(IsChild(window,edit)||self->InputFamily(edit))){SendMessageW(edit,message,w,l);return 0;}
                if(!(GetKeyState(VK_CONTROL)&0x8000)&&self->ContextMnemonic(static_cast<wchar_t>(w)))return 0;
                break;
            }
            case WM_LBUTTONDOWN:
                self->CancelTrayHover();
                if(self->kind==L"@magic/system-tray")TrayMenuAnchor().HostPressed(window);
                if(self->LocalContext()&&self->ContextOverflows()&&GET_X_LPARAM(l)*96/self->dpi-self->contentX>=self->width-14){self->contextDragging=true;self->contextDragY=GET_Y_LPARAM(l)*96/self->dpi-self->contentY;self->contextDragStart=self->contextScroll;SetCapture(window);return 0;}
                self->app.inputEpoch++;
                if(self->ControlCenterHome()&&self->PressCenter(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi))return 0;
                if(self->LocalDockPreview()){
                    int index=self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
                    self->previewPressed=index<0?L"":self->rows[index].id;self->SyncDockPreviewPose();
                    return 0;
                }
                if(self->kind==L"@magic/system-tray"&&self->trayDrag){if(self->trayDrag->awaiting)return 0;self->FinishTrayFeedback();}
                if(self->kind==L"@magic/apps-menu"){
                    if(self->appsDropPending)return 0;
                    if(self->appsRenaming)self->FinishAppsRename(true,false);
                    float x=GET_X_LPARAM(l)*96/self->dpi-self->contentX,y=GET_Y_LPARAM(l)*96/self->dpi-self->contentY;
                    if(self->AppsFolderOpen()&&y>=self->appsRootGrid.viewport.top&&y<self->height-NativeAppsPanel::Footer&&
                        !Inside(self->appsFolderBounds,x,y)&&self->CloseAppsFolder())return 0;
                }
                if(self->kind==L"@magic/system-tray"||self->kind==L"@magic/apps-menu"){
                    self->pressedTray=self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);self->trayPress={GET_X_LPARAM(l),GET_Y_LPARAM(l)};
                    self->trayDragging=false;SetCapture(window);
                    if(self->AppsTilePressed()){self->interactionVisual.Release(self->popupRoot);self->Draw();}
                }
                break;
            case WM_CAPTURECHANGED:
                if(self->DockWindowPreview()){self->previewPressed.clear();self->SyncDockPreviewPose();}
                if(self->centerDrag&&!self->centerDrag->waiting){self->CancelCenter();return 0;}
                if(self->appsDropPending)return 0;
                if(self->trayDrag&&self->trayDrag->moving)self->EndTrayDrag(false);
                if(self->kind==L"@magic/apps-menu"&&self->ResetAppsDrag())self->Draw();
                self->pressedTray=-1;self->trayDragging=false;self->contextDragging=false;return 0;
            case WM_CANCELMODE:
                if(self->DockWindowPreview()){self->previewPressed.clear();self->SyncDockPreviewPose();}
                if(self->centerDrag){self->CancelCenter();return 0;}
                if(self->trayDrag&&self->trayDrag->moving)self->EndTrayDrag(false);
                if(self->kind==L"@magic/apps-menu"&&self->ResetAppsDrag())self->Draw();
                if(GetCapture()==window)ReleaseCapture();self->pressedTray=-1;self->trayDragging=false;return 0;
            case WM_ERASEBKGND:
                return 1;
            case WM_PAINT: {
                PAINTSTRUCT paint{};
                BeginPaint(window, &paint);
                EndPaint(window, &paint);
                const bool retained=(self->SpringPanel()||self->DockWindowPreview())&&
                    (self->surface||!self->pickerTiles.empty())&&(self->springPresenting||self->opening);
                if(!retained)self->Draw();
                return 0;
            }
            case WM_KEYDOWN:
                if(w==VK_ESCAPE&&self->centerDrag){self->CancelCenter();return 0;}
                if(self->ControlCenterHome()&&self->focus>=0&&self->focus<static_cast<int>(self->rows.size())&&
                    self->rows[self->focus].control==L"center-tile"){
                    if(w==VK_DELETE&&self->ControlCenterEditing()){
                        self->ChangeCenter(L"remove",self->rows[self->focus].handle);return 0;
                    }
                    if(w==VK_APPS||(w==VK_F10&&(GetKeyState(VK_SHIFT)&0x8000))){
                        POINT p{};GetCursorPos(&p);self->CenterMenu(self->focus,p);return 0;
                    }
                }
                if(w==VK_ESCAPE&&self->trayDrag){if(self->trayDrag->moving)self->EndTrayDrag(false);else self->Hide();return 0;}
                if(self->trayDrag)return 0;
                if(self->appsDropPending)return 0;
                if(self->appsGroupDragging){
                    if(w==VK_ESCAPE){self->ResetAppsDrag();if(GetCapture()==window)ReleaseCapture();self->Draw();}
                    return 0;
                }
                self->Key(static_cast<UINT>(w));
                return 0;
            case WM_LBUTTONUP: {
                if(self->centerDrag&&self->ReleaseCenter(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi))return 0;
                if(self->contextDragging){self->contextDragging=false;if(GetCapture()==window)ReleaseCapture();self->Draw();return 0;}
                int index = self->Hit(GET_X_LPARAM(l) * 96 / self->dpi, GET_Y_LPARAM(l) * 96 / self->dpi);
                if(self->LocalDockPreview()){
                    auto pressed=std::exchange(self->previewPressed,L"");self->SyncDockPreviewPose();
                    if(index>=0&&self->rows[index].id==pressed)self->Activate(index);
                    return 0;
                }
                if(self->kind==L"@magic/apps-menu"&&self->ReleaseAppsPress(index,GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi))return 0;
                if(self->kind==L"@magic/system-tray"){
                    if(self->trayDrag&&self->trayDrag->moving){self->MoveTrayDrag(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);self->EndTrayDrag(true);return 0;}
                    int from=self->pressedTray;bool dragged=self->trayDragging;self->pressedTray=-1;self->trayDragging=false;if(GetCapture()==window)ReleaseCapture();
                    if(from<0)return 0;
                    if(dragged||index!=from)return 0;
                    if(index>=0){auto row=self->rows[index];float x=GET_X_LPARAM(l)*96/self->dpi,y=GET_Y_LPARAM(l)*96/self->dpi;
                        if(!self->trayAnchorEditing&&row.control==L"tray"&&Inside(NativePanelLayout::TrayPin(row.rect,self->trayList),x-self->contentX,y-self->contentY)){self->Command(row,-1,4);return 0;}}
                }
                if (self->generic && index >= 0 && self->rows[index].enabled && self->rows[index].control == L"range")
                {
                    auto row = self->rows[index];
                    double x = GET_X_LPARAM(l) * 96 / self->dpi;
                    auto track=self->RangeTrack(row);
                    self->Command(row,NativeSlider::Fraction(track,static_cast<float>(x-self->contentX)));
                }
                else if(index<0&&self->Modal()&&!Inside({10,10,self->width-10,self->height-10},GET_X_LPARAM(l)*96/self->dpi-self->contentX,GET_Y_LPARAM(l)*96/self->dpi-self->contentY))self->Hide(true,true);
                else
                    self->Activate(index);
            }
                return 0;
            case WM_NOTIFY: {
                auto header=reinterpret_cast<NMHDR *>(l);
                if(header->hwndFrom==self->tooltip&&header->code==TTN_GETDISPINFOW){auto info=reinterpret_cast<NMTTDISPINFOW *>(l);
                    self->tooltipText=self->hover>=0&&self->hover<static_cast<int>(self->rows.size())?self->rows[self->hover].label:L"";
                    if(self->ControlCenterHome()&&self->hover>=0&&self->hover<static_cast<int>(self->rows.size())){
                        auto const &row=self->rows[self->hover];
                        if(row.control==L"center-tile"&&!row.detail.empty())self->tooltipText=row.detail;
                    }
                    info->lpszText=self->tooltipText.data();return 0;}
                break;
            }
            case WM_MOUSEMOVE: {
                self->PointTrayHover(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
                if(self->centerDrag){
                    if(w&MK_LBUTTON)self->MoveCenter(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
                    return 0;
                }
                if(self->appsDropPending)return 0;
                if(self->LocalContext()){
                    float y=GET_Y_LPARAM(l)*96/self->dpi-self->contentY;
                    bool hoverBand=GET_X_LPARAM(l)*96/self->dpi-self->contentX>=self->width-14;
                    if(hoverBand!=self->contextScrollbarHover){self->contextScrollbarHover=hoverBand;self->Draw();}
                    if(self->contextDragging){float view=self->ContextViewport(),thumb=std::max(24.f,view*view/self->contextTotal);self->ScrollContext(self->contextDragStart+(y-self->contextDragY)*(self->contextTotal-view)/std::max(1.f,view-thumb));return 0;}
                }
                if(self->pressedTray>=0&&(w&MK_LBUTTON)&&
                    (std::abs(GET_X_LPARAM(l)-self->trayPress.x)>=GetSystemMetrics(SM_CXDRAG)||std::abs(GET_Y_LPARAM(l)-self->trayPress.y)>=GetSystemMetrics(SM_CYDRAG)))self->trayDragging=true;
                if(self->kind==L"@magic/system-tray"&&!self->trayAnchorEditing&&self->trayDragging&&self->pressedTray>=0&&self->rows[self->pressedTray].control==L"tray"){self->MoveTrayDrag(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);return 0;}
                if(self->kind==L"@magic/apps-menu"&&self->trayDragging&&self->AppsDragSource(self->pressedTray)){
                    self->MoveAppsDrag(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);return 0;
                }
                int next=self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi);
                self->interactionPoint={GET_X_LPARAM(l)*96/self->dpi-self->contentX,GET_Y_LPARAM(l)*96/self->dpi-self->contentY};
                if(self->DockWindowPreview()){
                    if(next!=self->hover){
                        self->hover=next;
                        self->SyncInteraction(next);
                    }
                    TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};
                    TrackMouseEvent(&track);
                    return 0;
                }
                self->SyncInteraction(next);
                if(next==self->hover&&self->menuDwell.limit)self->menuDwell.Move(GetTickCount64());
                if(next!=self->hover){
                    KillTimer(window,96);self->menuDwell.Cancel();self->hover=next;
                    if(self->LocalContext()&&next>=0&&self->contextPrepare&&self->rows[next].control==L"submenu"){
                        auto const &row=self->rows[next];
                        bool desktopRoot=row.enabled&&row.detail==L"new"&&!self->ContextChildView()&&Str(self->Data(),L"menuStyle")==L"desktop";
                        SetTimer(window,96,self->menuDwell.Begin(GetTickCount64(),row.id,desktopRoot,row.detail),nullptr);
                    }
                    if(self->tooltip)SendMessageW(self->tooltip,TTM_POP,0,0);if(!self->SpringPanel())self->Draw();if(self->LocalContext()&&next>=0&&self->contextHover){auto callback=self->contextHover;callback(self->rows[next].id);}}
                TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,window,0};TrackMouseEvent(&track);return 0;
            }
            case WM_MOUSELEAVE:
                self->CancelTrayHover();
                KillTimer(window,96);self->menuDwell.Cancel();if(self->DockWindowPreview())self->previewPressed.clear();self->hover=-1;self->SyncInteraction(-1);self->contextScrollbarHover=false;
                if(!self->DockWindowPreview()&&!self->SpringPanel())self->Draw();
                return 0;
            case WM_CTLCOLOREDIT:
            case WM_CTLCOLORSTATIC:
                if(self->InputFamily(reinterpret_cast<HWND>(l)))
                    return reinterpret_cast<LRESULT>(NativeInputChrome::EditBrush(reinterpret_cast<HDC>(w),self->dark));
                break;
            case WM_COMMAND:
                if(!l&&(LOWORD(w)==IDOK||LOWORD(w)==IDCANCEL)){self->Key(LOWORD(w)==IDOK?VK_RETURN:VK_ESCAPE);return 0;}
                if (self->visible && !self->closing && HIWORD(w) == EN_CHANGE)
                {
                    if(self->CalendarNormalize(reinterpret_cast<HWND>(l)))return 0;
                    if(self->NormalizeQuietInput(reinterpret_cast<HWND>(l)))return 0;
                    if(self->MusicView()){self->ScheduleMusicSave();return 0;}
                    if(self->PowerTimerPanel())return 0;
                    SetTimer(window, 83, 120, nullptr);
                    self->searchChoice.clear();
                    if(self->kind==L"@magic/apps-menu"&&self->edits.contains(L"search")&&
                       self->edits.at(L"search")==reinterpret_cast<HWND>(l)&&!self->dismissing)
                        self->Draw();
                    self->changedEdit=reinterpret_cast<HWND>(l);
                    return 0;
                }
                break;
            case WM_RBUTTONUP:
            case WM_MBUTTONUP:
                if(self->LocalDockPreview()){if(message==WM_MBUTTONUP)self->MiddleActivate(self->Hit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi));return 0;}
            case WM_LBUTTONDBLCLK: {
                if(self->trayDrag){if(self->trayDrag->moving)self->EndTrayDrag(false);return 0;}
                int index = self->Hit(GET_X_LPARAM(l) * 96 / self->dpi, GET_Y_LPARAM(l) * 96 / self->dpi);
                if(self->kind==L"@magic/apps-menu"&&message==WM_RBUTTONUP){POINT p{};GetCursorPos(&p);self->AppMenu(index,p);return 0;}
                if(self->LocalPicker()&&message==WM_RBUTTONUP){POINT p{};GetCursorPos(&p);self->PickerMenu(index,p);return 0;}
                if(self->ControlCenterHome()&&message==WM_RBUTTONUP){
                    POINT p{};GetCursorPos(&p);
                    self->CenterMenu(self->CenterTileHit(GET_X_LPARAM(l)*96/self->dpi,GET_Y_LPARAM(l)*96/self->dpi),p);return 0;
                }
                if (index >= 0 && self->rows[index].control == L"tray")
                    self->Command(self->rows[index], -1, message == WM_RBUTTONUP ? 2 : message == WM_MBUTTONUP ? 1 : 3);
                return 0;
            }
            case WM_SYSKEYUP:
                if (w == VK_MENU && self->kind == L"@magic/task-switcher")
                {
                    auto args = self->Data().GetNamedObject(L"taskArgs");
                    if (Bool(args, L"autoConfirm"))
                    {
                        self->Activate(self->focus);
                        self->Hide(true, true);
                        return 0;
                    }
                }
                break;
            case WM_SYSCHAR:
                if(!(GetKeyState(VK_CONTROL)&0x8000)&&self->ContextMnemonic(static_cast<wchar_t>(w)))return 0;
                break;
            case WM_SYSKEYDOWN:
                if (w == VK_TAB && self->kind == L"@magic/task-switcher")
                {
                    self->Key((GetKeyState(VK_SHIFT) & 0x8000) ? VK_UP : VK_DOWN);
                    return 0;
                }
                break;
            case WM_MOUSEHWHEEL:
                if(self->LocalPicker()){self->ScrollPicker(GET_WHEEL_DELTA_WPARAM(w)/120.f*72,true);return 0;}
                break;
            case WM_MOUSEWHEEL:
                if(self->trayDrag||self->centerDrag)return 0;
                if(self->kind==L"@magic/calendar-popup"){self->CalendarWheel(GET_WHEEL_DELTA_WPARAM(w)>0?1:-1);return 0;}
                if(self->LocalPicker()){
                    bool horizontal=!self->pickerDetail&&(GET_KEYSTATE_WPARAM(w)&MK_SHIFT)!=0;
                    self->ScrollPicker(-GET_WHEEL_DELTA_WPARAM(w)/120.f*72,horizontal);return 0;
                }
                if(self->LocalDockPreview()){
                    if(self->DockMediaPreview())return 0;
                    self->ScrollDockPreview(self->previewScroll-GET_WHEEL_DELTA_WPARAM(w)/120.f*96);
                    return 0;
                }
                if(self->LocalContext()){
                    if(self->ContextOverflows()){self->hover=self->focus=-1;self->SyncInteraction(-1);self->ScrollContext(self->contextScroll-GET_WHEEL_DELTA_WPARAM(w)/120.f*54);}
                    return 0;
                }
                if(self->kind==L"@magic/apps-menu"){
                    bool child=self->AppsFolderOpen();
                    if(child&&self->appsGroupDragging){
                        POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(window,&point);
                        child=Inside(self->appsFolderBounds,point.x*96/self->dpi-self->contentX,point.y*96/self->dpi-self->contentY);
                    }
                    self->WheelApps(GET_WHEEL_DELTA_WPARAM(w),child);
                    return 0;
                }
                if (self->generic || self->kind == L"@magic/keyboard-selector" || self->kind==L"@magic/user-menu")
                {
                    self->scroll += GET_WHEEL_DELTA_WPARAM(w)>0?-1:1;
                    self->BuildRows();
                    self->Draw();
                }
                return 0;
            case ContextOutsideMessage:
                if(auto callback=self->contextOutside)callback(static_cast<uint64_t>(w));
                return 0;
            case DockPreviewFrameMessage:
                if(auto frames=self->previewResize.frames;frames&&frames->generation==w){
                    frames->queued=false;
                    if(l){
                        self->previewResize.frames.reset();
                        if(!SetTimer(window,DockPreviewResizeTimer,16,nullptr)){
                            self->TickDockPreviewResize(self->previewResize.started+NativePreviewMotion::ResizeDuration);
                            return 0;
                        }
                    }
                    self->TickDockPreviewResize();
                }
                return 0;
            case DockPreviewFinishedMessage:
                if(self->previewCompletion.Accept(w)&&self->dismissing)self->FinishHide();
                return 0;
            case DockPreviewMeasureMessage:
                if(std::exchange(self->previewMeasureQueued,false)&&self->visible&&!self->dismissing&&
                   !self->opening&&!self->previewResize.Active()&&self->DockWindowPreview())
                    self->UpdateDockPreviewList(self->Data().GetNamedArray(L"windows"),
                        self->packet.GetNamedObject(L"payload"),self->previewWork);
                return 0;
            case OutsidePointerMessage:
                if(self->outsidePointer.Accept(static_cast<uint64_t>(w)))self->Hide();
                return 0;
            case WM_ACTIVATE:
                if (LOWORD(w) == WA_INACTIVE && !self->powerDrawerUpdating && !self->AiWebPinned() && !self->outsidePointer.hook && !self->closing&&!self->contextMenuOpen && !(self->contextFamily&&self->contextFamily(reinterpret_cast<HWND>(l))) && reinterpret_cast<HWND>(l) != self->hwnd &&
                    !IsChild(self->hwnd, reinterpret_cast<HWND>(l))&&!self->InputFamily(reinterpret_cast<HWND>(l)))
                    self->Hide();
                return 0;
            case WM_CLOSE:
                self->Hide();
                return 0;
            case WM_WTSSESSION_CHANGE:
                if(w==WTS_SESSION_LOCK){
                    if(self->LocalDockPreview())self->Hide(false);
                    self->FinishHide(!self->LocalDockPreview());
                }
                return 0;
            case WM_TIMER:
                if(w==LauncherRetryTimer){self->RetryLauncherIcons();return 0;}
                if(w==0x6131){
                    KillTimer(window,w);
                    if(self->visible&&!self->dismissing&&self->gridGame&&self->kind==L"@magic/apps-menu"){
                        MONITORINFO mi{sizeof(mi)};
                        if(self->DesktopGrid()&&GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi)){
                            auto r=mi.rcWork;
                            int pw=static_cast<int>(std::ceil(self->width*self->dpi/96)),ph=static_cast<int>(std::ceil(self->height*self->dpi/96));
                            int x=(r.left+r.right-pw)/2,y=(r.top+r.bottom-ph)/2;
                            self->ResizeSpringHost({x,y,x+pw,y+ph},r);
                        }
                        SetWindowPos(window,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);
                    }
                    return 0;
                }
                if(w==NativeTrayHover::Timer){self->TickTrayHover();return 0;}
                if(w==MusicSaveTimer){self->FlushMusicSave();return 0;}
                if(w==CenterDragTimer){self->TickCenterDrag();return 0;}
                if(w==DockPreviewResizeTimer){self->TickDockPreviewResize();return 0;}
                if(w==NativeAppsPanel::SettleTimer){self->FinishAppsDrop();return 0;}
                if(w==NativeAppsPanel::FolderTimer){self->ReleaseAppsFolderVisual();return 0;}
                if(w==NativeAppsPanel::ScrollTimer){self->FlushAppsScrollbar();return 0;}
                if(w==NativeAppsPanel::WheelTimer){self->TickAppsWheel();return 0;}
                if(w==PickerMotionTimer){self->StopPickerPaneMotion();if(self->visible&&!self->dismissing)self->Draw();return 0;}
                if(w==97){self->FinishTrayFeedback();return 0;}
                if(w==96){
                    KillTimer(window,96);
                    auto &dwell=self->menuDwell;
                    if(self->visible&&!self->dismissing&&self->LocalContext()&&self->hover>=0&&static_cast<size_t>(self->hover)<self->rows.size()&&self->contextPrepare){
                        auto const &row=self->rows[self->hover];
                        if(row.enabled&&row.control==L"submenu"&&!dwell.pending.empty()&&dwell.pending==row.id){
                            if(auto remaining=dwell.Remaining(GetTickCount64())){SetTimer(window,96,remaining,nullptr);return 0;}
                            auto prepare=self->contextPrepare;auto id=row.id;dwell.Cancel();prepare(id);return 0;
                        }
                    }
                    dwell.Cancel();return 0;
                }
                if(w==95){self->StopRefreshFeedback();self->Draw();return 0;}
                if(w==94){self->FinishResize(true,true,true);return 0;}
                if(w==91){self->FinishFlyoutResize();return 0;}
                if(w==90){KillTimer(window,90);if(self->Flyout())self->SendFlyoutValue();else self->SendRangeValue();return 0;}
                if(w==88){KillTimer(window,88);if(self->dismissing)self->FinishHide();return 0;}
                if(w==89){KillTimer(window,89);if(self->opening){self->ResetPanelMotion();self->FocusReadyInput();}return 0;}
                if (w == 84)
                {
                    KillTimer(window, 84);
                    self->Hide(false);
                }
                else if (w == 85)
                {
                    if (!(GetAsyncKeyState(VK_MENU) & 0x8000))
                    {
                        KillTimer(window, 85);
                        self->Activate(self->focus);
                        self->Hide(true, true);
                    }
                }
                else if (w == 83)
                {
                    KillTimer(window, 83);
                    if(self->LocalPicker()){self->PickerSearchChanged();return 0;}
                    for (auto const &row : self->rows)
                        if ((row.id==L"folder-name"||(row.id==L"search"&&Str(self->Data(),L"appsView")!=L"edit"))&&self->edits.contains(row.id)&&self->edits[row.id]==self->changedEdit)
                        {
                            if(!self->composingInputs.contains(self->changedEdit))self->Command(row);
                            break;
                        }
                }
                else if (w == PowerTimerPaint) { self->PowerTimerTick(true); }
                else if (w == 82)
                {
                    if(!self->ConfirmationSeconds()){KillTimer(window,82);self->armed.clear();self->armedUntil=0;}
                    self->Draw();
                }
                else if (w == 81) { KillTimer(window,81);self->CalendarTick(); }
                return 0;
            case WM_DPICHANGED: {
                if(self->dismissing){if(!self->DockWindowPreview())self->FinishHide();return 0;}
                self->FinishResize();self->FinishFlyoutResize();self->ResetPanelMotion();
                RECT previousPanel=self->ContentScreenRect();
                self->dpi = HIWORD(w);
                if(!self->visible&&self->SpringPanel())return 0;
                auto r = reinterpret_cast<RECT *>(l);
                if(self->trayHostFixed){
                    MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&monitor);float scale=self->dpi/96;
                    self->width=std::min(NativePanelLayout::TrayWidth(self->trayList),(monitor.rcWork.right-monitor.rcWork.left)/scale-20);self->BuildRows();self->height=self->FunctionalHeight(monitor.rcWork,scale);
                    int pw=static_cast<int>(std::ceil(self->width*scale)),ph=static_cast<int>(std::ceil(self->height*scale));
                    auto payload=self->packet.GetNamedObject(L"payload",JsonObject{}),anchor=payload.GetNamedObject(L"desiredPosition",JsonObject{});auto placed=NativePlacePopup(static_cast<int>(Num(anchor,L"x",previousPanel.left)),pw,monitor.rcWork,Str(payload,L"alignX"),scale);
                    int top=self->UpdatedPanelTop(previousPanel,monitor.rcWork,ph,scale);self->PlaceTrayPanel({placed.x,top,placed.x+pw,top+ph},monitor.rcWork);
                }else if(self->LocalDockPreview()&&self->visible&&self->packet){
                    MONITORINFO monitor{sizeof(monitor)};
                    if(GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&monitor)){
                        self->ResetDockPreviewResize();
                        self->previewLayout=self->DockPreviewLayout(self->packet.GetNamedObject(L"payload"),monitor.rcWork,
                            self->Data().GetNamedArray(L"windows"));
                        self->PositionDockPreview(self->previewLayout.bounds);
                    }
                }else if(self->SpringPanel()){
                    MONITORINFO monitor{sizeof(monitor)};
                    GetMonitorInfoW(MonitorFromRect(r,MONITOR_DEFAULTTONEAREST),&monitor);
                    float scale=self->dpi/96;
                    RECT pane{};
                    if(self->LocalPicker())pane=self->PickerPlacement(monitor);
                    else{
                        auto size=NativeAppsPanel::Size((monitor.rcWork.right-monitor.rcWork.left)/scale,(monitor.rcWork.bottom-monitor.rcWork.top)/scale,
                            scale,self->DesktopGrid());
                        self->width=size.width;self->height=size.height;
                        int pw=static_cast<int>(std::ceil(size.width*scale)),ph=static_cast<int>(std::ceil(size.height*scale));
                        int x=monitor.rcWork.left+(monitor.rcWork.right-monitor.rcWork.left-pw)/2;
                        int y=monitor.rcWork.top+(monitor.rcWork.bottom-monitor.rcWork.top-ph)/2;
                        pane={x,y,x+pw,y+ph};
                    }
                    self->ResizeSpringHost(pane,monitor.rcWork);
                }else NativeLayerPosition(window,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOACTIVATE);
                if(self->Modal()){
                    MONITORINFO monitor{sizeof(monitor)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&monitor);float scale=self->dpi/96;
                    if(self->kind==L"@magic/power-menu"){
                        auto size=PowerMenuSize(monitor.rcWork,scale,!self->powerTimerSelection.empty());
                        self->width=size.width;self->height=size.height;
                    }
                    int w=monitor.rcWork.right-monitor.rcWork.left,h=monitor.rcWork.bottom-monitor.rcWork.top;
                    self->contentX=(w/scale-self->width)/2;
                    self->contentY=self->kind==L"@magic/power-menu"?PowerMenuTop(monitor.rcWork,scale):(h/scale-self->height)/2;
                    NativeLayerPosition(window,monitor.rcWork.left,monitor.rcWork.top,w,h,SWP_NOACTIVATE);
                    if(self->popupRoot)self->popupRoot.Size({static_cast<float>(w),static_cast<float>(h)});if(self->popupScene)self->popupScene.Size({static_cast<float>(w),static_cast<float>(h)});
                    if(self->shade)self->shade.Size({static_cast<float>(w),static_cast<float>(h)});
                    self->visual.Offset({self->contentX*scale,self->contentY*scale,0});
                }
                self->Release();
                if(self->inputFont)DeleteObject(self->inputFont);
                self->inputFont=CreateFontW(-static_cast<int>(std::lround(13*self->dpi/96)),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,NativeUiFont::Family().c_str());
                self->inputLineHeight=0;
                if(self->kind==L"@magic/calendar-popup"){MONITORINFO m{sizeof(m)};GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&m);self->calendarMaxHeight=std::max(220.f,(m.rcWork.bottom-m.rcWork.top)*96.f/self->dpi-20);}
                self->BuildRows();if(self->AnimatedContext())self->visual.Offset({self->contentX*self->dpi/96,self->contentY*self->dpi/96,0});self->Draw();
                return 0;
            }
            case WM_DWMCOLORIZATIONCOLORCHANGED:
            case WM_THEMECHANGED:
            case WM_SETTINGCHANGE:
                self->FinishResize();self->FinishFlyoutResize();Preview70Theme::Refresh();self->SetDark(Preview70Theme::systemDark);if(self->dismissing)self->FinishHide();else {self->ResetPanelMotion();self->Draw();}return 0;
            case WM_POWERBROADCAST:
                if(self->dismissing)self->FinishHide();else {self->FinishResize();self->FinishFlyoutResize();self->ResetPanelMotion();self->Draw();}return TRUE;
            case WM_GETOBJECT:
                if (static_cast<LONG>(l) == UiaRootObjectId && self->life)
                {
                    auto provider = PopupProvider(self->life);
                    LRESULT result = UiaReturnRawElementProvider(window, w, l, provider);
                    provider->Release();
                    return result;
                }
                break;
            case WM_DESTROY:
                WTSUnRegisterSessionNotification(window);
                if (self->life)
                    self->life->owner = nullptr;
                self->Release();
                self->target = nullptr;
                self->visual = nullptr;
                self->hwnd = nullptr;
                return 0;
            }
        }
        catch (...)
        {
            JsonObject detail;Put(detail,L"kind",self->kind);
            Put(detail,L"hresult",static_cast<double>(static_cast<int32_t>(to_hresult())));
            Put(detail,L"messageId",static_cast<double>(message));
            self->Hide();
            self->app.Telemetry(L"popup-error",detail);
        }
        return DefWindowProcW(window, message, w, l);
    }
};

#include "native-calendar-panel.h"
#include "native-popup-input.h"
#include "native-capture-preview.h"
#include "native-flyout.h"
#include "native-range.h"
#include "native-tray-layout.h"
#include "native-power-menu.h"
#include "native-popup-appearance.h"
#include "native-apps-motion.h"
#include "native-apps-search.h"
#include "native-tray-drag.h"
#include "native-popup-resize.h"
#include "native-control-center-input.h"

#include "native-card-picker.h"
#include "native-popup-feedback.h"
#include "native-notification-panel.h"
