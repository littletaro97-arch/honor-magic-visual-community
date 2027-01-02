#include "trial-ole.h"
#include "trial-uia.h"
#include "trial.h"
#include "../shared/desktop-show-intent.h"
#include "native-appearance.h"
#include "native-folder-appearance.h"
#include "native-rename-layout.h"
#include "native-morph-frame.h"
#include "trial-cards.h"
#include "native-card-content-motion.h"
#include "native-popup.h"
#include "native-popup-uia.h"
#include "native-menus.h"
#include "native-start-search-card.h"
#include "native-shell.h"
inline float NativePopup::AlignDockFooter(){
    using namespace NativeAppsPanel;
    if(!app.shell||!hwnd)return 0;
    auto screen=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
    POINT origin{};ClientToScreen(hwnd,&origin);
    float count=float(std::count_if(rows.begin(),rows.end(),IsShortcut));
    for(auto const &[id,bar]:app.shell->bars){
        if(!bar||!bar->dock||!bar->visible||!bar->hwnd||bar->Vertical()||bar->gridSuppressed||bar->taskbarSuppressed||
           MonitorFromWindow(bar->hwnd,MONITOR_DEFAULTTONEAREST)!=screen)continue;
        auto b=bar->full;
        float k=96.f/dpi,y=((b.top+b.bottom)*.5f-origin.y)*k-contentY;
        float space=(b.left-origin.x)*k-contentX-Inset-8;
        float right=width-Inset;
        float side=std::min({std::clamp(bar->iconSize*bar->dpi/dpi,36.f,44.f),space/std::max(count,1.f)-8,
            right-((b.right-origin.x)*k-contentX)-8,(b.bottom-b.top)*k});
        if(side<22||y-side/2<height-Footer)return 0;
        float left=Inset;
        for(auto &row:rows){
            bool power=row.id==L"apps-power";
            if(!power&&!IsShortcut(row))continue;
            float x=power?right-side:left;
            row.rect={x,y-side/2,x+side,y+side/2};
            if(!power)left+=side+8;
        }
        return y+side/2+1;
    }
    return 0;
}
inline void NativePopup::PresentLauncherDock(){
    if(!app.shell||!hwnd)return;
    auto screen=MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST);
    for(auto const &[id,bar]:app.shell->bars){
        if(!bar||!bar->dock||!bar->visible||!bar->hwnd||bar->gridSuppressed||bar->taskbarSuppressed||
           MonitorFromWindow(bar->hwnd,MONITOR_DEFAULTTONEAREST)!=screen)continue;
        SetPropW(hwnd,L"Magic.GridDock",bar->hwnd);

        // Owned top-level windows remain above their owner when it is activated
        // or raised by DWM. Detach before hiding or disposing the launcher.
        if(!GetWindow(bar->hwnd,GW_OWNER)&&GetWindowThreadProcessId(bar->hwnd,nullptr)==GetCurrentThreadId())
            SetWindowLongPtrW(bar->hwnd,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(hwnd));
        bar->Reveal();
        SetWindowPos(bar->hwnd,HWND_TOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE|SWP_NOOWNERZORDER);
        break;
    }
}
#include "native-tray-hover-input.h"
#include "native-backdrop.h"
#include "native-desktop-menu.h"
#include "../shared/sparse-grid.h"
#include "native-grid-editor.h"
#include "native-grid-scene.h"
#include "native-folder-drag.h"
#include "native-file-selection.h"
#include "native-folder-morph.h"
#include "native-folder-drawer.h"
#include "native-folder-resize.h"
#include "native-recovery.h"
#include "native-power-policy.h"
#include "native-desktop-corners.h"
#include "native-file-hover.h"
#include "native-file-drop-hint.h"
#include "native-honor-service-menu.h"
#include "native-desktop-drop.h"
#include "native-card-lifecycle.h"
#include "native-folder-host.h"
// The active authenticated session remains singular. A bounded closing HWND
// retains pixels only; all commands, inputs and DWM thumbnail relations end now.
void App::ClearRetiringPopups(){if(relay)KillTimer(relay,RetiringPopupTimer);for(auto &old:retiringPopups)old->FinishHide();retiringPopups.clear();}
void App::RetirePopup(std::wstring const &nextKind){
    if(!popup||!popup->visible||popup->kind==L"@magic/task-switcher"&&nextKind==popup->kind&&!popup->dismissing)return;
    ClearRetiringPopups();
    const int closeMs=popup->PanelCloseMs();
    popup->Hide(!popup->dismissing);
    size_t bytes=popup->surfaceBytes+popup->previewCards.bytes+popup->glassSheet.bytes+popup->marqueeBytes+popup->refreshBytes;if(auto glass=NativeGlassStates().find(popup->hwnd);glass!=NativeGlassStates().end())bytes+=glass->second.bytes;
    if(popup->dismissing&&bytes<=24*1024*1024){
        for(auto const &[id,edit]:popup->edits){SetWindowTextW(edit,L"");DestroyWindow(edit);}popup->edits.clear();
        SetWindowLongPtrW(popup->hwnd,GWL_EXSTYLE,GetWindowLongPtrW(popup->hwnd,GWL_EXSTYLE)|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE);
        if(popup->life)popup->life->owner=nullptr;popup->appearanceIcons.Clear();popup->iconRequests.clear();
        retiringPopups.push_back(std::move(popup));
        if(!SetTimer(relay,RetiringPopupTimer,closeMs+32,nullptr))ClearRetiringPopups();
    }else popup->FinishHide();
}
void Window::ConfirmBilibiliLogout(JsonObject const &request,std::wstring const &key){
    if(!hwnd)return;
    auto card=RootBounds(key);
    POINT point{std::lround((card.left+card.right)*dpi/192),std::lround((card.top+card.bottom)*dpi/192)};
    if(!ClientToScreen(hwnd,&point))return;

    JsonObject packet,data,placement,anchor;
    Put(packet,L"kind",std::wstring(L"@magic/card-confirmation"));
    Put(packet,L"token",std::wstring(L"local-card-confirmation"));
    Put(data,L"title",std::wstring(L"B 站动态"));
    Put(data,L"text",std::wstring(L"退出此卡片的 B 站账号？"));
    data.Insert(L"rows",JsonArray{});
    data.Insert(L"dark",JsonValue::CreateBooleanValue(Preview70Theme::systemDark));
    Put(anchor,L"x",point.x);Put(anchor,L"y",point.y);
    placement.Insert(L"desiredPosition",anchor);
    Put(placement,L"alignX",std::wstring(L"Center"));
    Put(placement,L"alignY",std::wstring(L"Center"));
    packet.Insert(L"data",data);
    packet.Insert(L"account",JsonObject{});
    packet.Insert(L"payload",placement);

    app.RetirePopup(L"@magic/card-confirmation");
    if(!app.popup)app.popup=std::make_unique<NativePopup>(app);
    app.popup->Show(packet);
    auto state=providerState;
    app.popup->confirmationAction=[state,request]{
        if(auto source=Live(state)){
            request.Insert(L"confirmed",JsonValue::CreateBooleanValue(true));
            source->app.Request(request);
        }
    };
}
App::~App(){Shutdown();}
Window::~Window()
{
    MagicDesktopShowClear(hwnd);
    EndPressLift(false,false);
    ClearMediaTitles();HideFileHover();fileTooltip.reset();EndStartSearch();EndRename();
    NativeGlassStates().erase(hwnd);
    if (editFont)
        DeleteObject(editFont);
}
void Window::Create(int index)
{
    auto b = app.model.Find(boardId);
    int x = b ? b->x + 32 + index * 24 : CW_USEDEFAULT, y = b ? b->y + 36 + index * 24 : CW_USEDEFAULT;
    bool live=app.model.desktopRuntime;
    if(live){x=b->x;y=b->y;}
    if(foregroundFolder){static bool registered=[](){WNDCLASSEXW cls{sizeof(cls)};cls.style=CS_DBLCLKS;cls.lpfnWndProc=Window::WndProc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"MagicCompositionFolderHost";if(!RegisterClassExW(&cls))throw_last_error();return true;}();}
    hwnd = CreateWindowExW(foregroundFolder?WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP:live?WS_EX_TOOLWINDOW:0, foregroundFolder?L"MagicCompositionFolderHost":L"MagicCompositionTrialWindow", foregroundFolder?L"Magic 视界 · 展开文件夹":live?L"Magic 视界 · 桌面收纳":L"Magic Composition · 原生桌面隔离试点",
                           (live?WS_POPUP:WS_OVERLAPPEDWINDOW) | WS_CLIPCHILDREN, x, y, live?b->width:1280, live?b->height:850, nullptr, nullptr,
                           GetModuleHandleW(nullptr), this);
    if (!hwnd)
        throw_last_error();
    if(live)return; // Existing bridge attaches/shows only verified ready windows.
    dpi = static_cast<float>(GetDpiForWindow(hwnd));
    RECT r{0, 0, static_cast<LONG>((app.cycles ? 1280 : 1000) * dpi / 96),
           static_cast<LONG>((app.cycles ? 850 : 700) * dpi / 96)};
    AdjustWindowRectExForDpi(&r, WS_OVERLAPPEDWINDOW, FALSE, 0, static_cast<UINT>(dpi));
    if (b)
        SetWindowPos(hwnd, nullptr, x, y,
                     std::max(640, std::min(static_cast<int>(r.right - r.left), b->width - 64)),
                     std::max(480, std::min(static_cast<int>(r.bottom - r.top), b->height - 80)),
                     SWP_NOZORDER | SWP_NOACTIVATE);
    ShowWindow(hwnd, SW_SHOWNORMAL);
    UpdateWindow(hwnd);
}
void Window::Initialize()
{
    providerState->hwnd = hwnd;
    auto &g = app.graphics;
    check_hresult(
        g.compositor.as<abiComposition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
            hwnd, FALSE,
            reinterpret_cast<abiComposition::Desktop::IDesktopWindowTarget **>(put_abi(target))));
    root = g.compositor.CreateContainerVisual();
    target.Root(root);
    desktop = g.compositor.CreateSpriteVisual();
    pageLayer=g.compositor.CreateContainerVisual();pageLayer.IsVisible(!foregroundFolder&&!app.stageDesktopHidden);root.Children().InsertAtBottom(pageLayer);pageLayer.Children().InsertAtTop(desktop);
    scrim = g.compositor.CreateSpriteVisual();
    scrim.Brush(g.compositor.CreateColorBrush({116, 16, 16, 16}));
    scrim.IsVisible(false);
    root.Children().InsertAtTop(scrim);
    folderMotion=g.compositor.CreateContainerVisual();root.Children().InsertAtTop(folderMotion);
    panel = g.compositor.CreateSpriteVisual();
    folderMotion.IsVisible(false);
    folderMotion.Opacity(0);
    folderMotion.Children().InsertAtTop(panel);
    InstallDrop(*this);
    WTSRegisterSessionNotification(hwnd,NOTIFY_FOR_THIS_SESSION);
    Layout();
    Draw();
    Register();
}
void Window::Register(bool reset)
{
    if(foregroundFolder||!hwnd||!app.model.components||app.stopping)return;
    if(reset){registerAttempts=0;frameReported=false;KillTimer(hwnd,104);}
    if(registering){registerAgain=true;return;}
    registering=true;++registerAttempts;
    JsonObject request;Put(request,L"op",std::wstring(L"register"));Put(request,L"board",boardId);
    Put(request,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));Put(request,L"dpi",static_cast<double>(GetDpiForWindow(hwnd)));
    auto state=providerState;
    app.Request(request,[state](JsonObject const &response){
        auto self=Live(state);if(!self||self->app.stopping)return;
        self->registering=false;
        // A detached surface is superseded by the topology snapshot. Never
        // mark it visible or retry it against the replacement monitor.
        if(Bool(response,L"detached")){self->registerAgain=false;return;}
        if(self->registerAgain){self->registerAgain=false;self->Register(false);return;}
        if(Bool(response,L"ok")){
            RECT client{};GetClientRect(self->hwnd,&client);float currentDpi=static_cast<float>(GetDpiForWindow(self->hwnd));
            if(currentDpi>0&&(self->dpi!=currentDpi||std::abs(self->width*currentDpi/96-client.right)>1||std::abs(self->height*currentDpi/96-client.bottom)>1))self->Layout();
            // Explorer can reveal/attach a surface without WM_SHOWWINDOW. Publish
            // the actual post-registration state so visible cards get their data.
            if(self->app.model.desktopRuntime)self->SyncDesktopVisibility(IsWindowVisible(self->hwnd)!=FALSE,true);
            else{
                JsonObject visibility;Put(visibility,L"op",std::wstring(L"visibility"));Put(visibility,L"board",self->boardId);
                visibility.Insert(L"visible",JsonValue::CreateBooleanValue(!self->sessionPaused&&IsWindowVisible(self->hwnd)));self->app.Request(visibility);
            }
            self->Draw();self->VerifyDesktopFrame();
        }
        else{
            JsonObject detail;Put(detail,L"board",self->boardId);Put(detail,L"attempt",self->registerAttempts);Put(detail,L"error",Str(response,L"error"));
            self->app.Telemetry(L"desktop-registration-rejected",detail);
            if(self->app.model.desktopRuntime&&self->registerAttempts<3)SetTimer(self->hwnd,104,250*self->registerAttempts,nullptr);
        }
    });
}
void Window::VerifyDesktopFrame()
{
    if(foregroundFolder||!hwnd||!app.model.desktopRuntime||sessionPaused||app.stopping)return;
    auto board=app.model.Find(boardId);if(!board)return;
    RECT actual{};bool bounds=GetWindowRect(hwnd,&actual)&&std::abs(actual.left-board->x)<=2&&std::abs(actual.top-board->y)<=2&&
        std::abs(actual.right-actual.left-board->width)<=2&&std::abs(actual.bottom-actual.top-board->height)<=2;
    bool shown=IsWindowVisible(hwnd)!=FALSE,projection=ProjectionReady();
    bool submitted=shown&&bounds&&projection&&desktopSurface&&desktopStamp.valid;
    if(submitted&&frameReported)return;
    JsonObject detail;Put(detail,L"board",boardId);Put(detail,L"window",static_cast<double>(reinterpret_cast<UINT_PTR>(hwnd)));
    Put(detail,L"workspaceVersion",static_cast<double>(app.model.workspaceVersion));Put(detail,L"attempt",registerAttempts);
    Put(detail,L"dpi",dpi);Put(detail,L"projectionScale",board->projectionScale);Put(detail,L"tiles",static_cast<double>(board->tiles.size()));
    detail.Insert(L"visible",JsonValue::CreateBooleanValue(shown));detail.Insert(L"boundsMatch",JsonValue::CreateBooleanValue(bounds));detail.Insert(L"projectionReady",JsonValue::CreateBooleanValue(projection));
    Put(detail,L"left",actual.left);Put(detail,L"top",actual.top);Put(detail,L"width",actual.right-actual.left);Put(detail,L"height",actual.bottom-actual.top);
    app.Telemetry(submitted?L"desktop-frame-submitted":L"desktop-frame-pending",detail);
    if(submitted){frameReported=true;KillTimer(hwnd,104);}
    else if(registerAttempts<3)SetTimer(hwnd,104,250*std::max(1,registerAttempts),nullptr);
    // Submission is not proof of DWM presentation or lack of occlusion. A real
    // desktop observation is still required; no resident recovery poll is added.
}
void Window::Layout()
{
    ResetFolderMorph();ResetFolderAvoidance();
    if (!hwnd || !root)
        return;
    RECT r;
    GetClientRect(hwnd, &r);
    dpi = static_cast<float>(GetDpiForWindow(hwnd));
    if (!dpi)
        dpi = 96;
    width = r.right * 96 / dpi;
    height = r.bottom * 96 / dpi;
    float w=std::min(560.0f,std::max(280.0f,width-32));
    D2D1_RECT_F cover{};bool hasCover=false;
    if(!folderId.empty())if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(tile.folder==folderId){cover=RootBounds(tile.key);hasCover=cover.right>cover.left;break;}
    if(hasCover){float side=std::max(cover.left-32,width-cover.right-32);if(side>=280)w=std::min(w,side);}
    columns=std::max(1,static_cast<int>((w-25)/107));
    float cell=(w-40-(columns-1)*15)/columns,step=cell+15;
    folderLayoutCount=static_cast<int>(Tiles().size());
    int itemRows=std::max(1,(folderLayoutCount+columns-1)/columns);
    float maxHeight=std::min(818.f,std::max(84.f+cell,height-32));
    if(hasCover&&std::max(cover.left-32,width-cover.right-32)<280){
        float vertical=std::max(cover.top-32,height-cover.bottom-32);
        if(vertical>=84+cell)maxHeight=std::min(maxHeight,vertical);
    }
    maxHeight=std::min(maxHeight,NativeGlassHeightLimit(w,dpi/96,NativeMaterial::Panel,Preview70Theme::systemDark,app.graphics.translucency));
    // Keep the row count from layout. Remeasuring translated floating-point
    // edges during painting can round a complete last row down.
    folderVisibleRows=FolderShownRows(folderLayoutCount,columns,maxHeight,step);
    float h=84+folderVisibleRows*step-15;
    std::vector<NativeFolderGroup> groups;
    if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(tile.folder==folderId){groups=tile.folderGroups;break;}
    NativeFolderGroupLayout measure;measure.Build({0,0,w-40,0},columns,folderLayoutCount,groups);
    if(measure.active)h=84+std::min(measure.total,std::max(cell,std::min(maxHeight-84,4*step-15)));
    panelRect={(width-w)/2,(height-h)/2,(width+w)/2,(height+h)/2};
    if(!folderId.empty())if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(tile.folder==folderId){
        auto anchor=RootBounds(tile.key);constexpr float gap=16;
        if(anchor.left<panelRect.right&&anchor.right>panelRect.left&&anchor.top<panelRect.bottom&&anchor.bottom>panelRect.top){
            if(anchor.right+gap+w<=width-16){panelRect.left=anchor.right+gap;panelRect.right=panelRect.left+w;}
            else if(anchor.left-gap-w>=16){panelRect.right=anchor.left-gap;panelRect.left=panelRect.right-w;}
            else if(anchor.top-gap-h>=16){panelRect.bottom=anchor.top-gap;panelRect.top=panelRect.bottom-h;}
            else if(anchor.bottom+gap+h<=height-16){panelRect.top=anchor.bottom+gap;panelRect.bottom=panelRect.top+h;}
            else {panelRect.left=Clamp(anchor.right+gap,16,std::max(16.f,width-w-16));panelRect.right=panelRect.left+w;}
        }break;
    }
    contentRect={panelRect.left+20,panelRect.top+64,panelRect.right-20,panelRect.bottom-20};
    bool wasGrouped=folderGroupLayout.active;int priorFirst=wasGrouped?folderGroupLayout.Visible(scrollRow).first:scrollRow*columns;
    folderGroupLayout.Build(contentRect,columns,folderLayoutCount,groups);
    if(wasGrouped!=folderGroupLayout.active)scrollRow=folderGroupLayout.active?folderGroupLayout.Reveal(std::clamp(priorFirst,0,std::max(0,folderLayoutCount-1)),0):priorFirst/columns;
    folderGroupRevision=app.model.revision;
    scrollRow=std::clamp(scrollRow,0,GroupedFolder()?folderGroupLayout.MaxScroll():std::max(0,itemRows-folderVisibleRows));
    root.Size({static_cast<float>(r.right), static_cast<float>(r.bottom)});
    if(!desktopSurface)desktop.Size(root.Size());
    if(pageLayer){pageLayer.Size(root.Size());pageLayer.Clip(app.graphics.compositor.CreateInsetClip());}
    scrim.Size(root.Size());
    panel.Size({w * dpi / 96, h * dpi / 96});folderMotion.Size(panel.Size());
    folderMotion.CenterPoint({w * dpi / 192, h * dpi / 192, 0});
    if (!batch)
        folderMotion.Offset({panelRect.left * dpi / 96, panelRect.top * dpi / 96, 0});
    if (edit)
        EndRename();
    FolderHostRegion();
}
std::vector<Tile> const &Window::Tiles()
{
    if(GridEditing())return gridControls;
    if(app.stageDesktopHidden){static const std::vector<Tile> empty;return empty;}
    static const std::vector<Tile> empty;
    auto b = app.model.Find(boardId);
    if (!b)
        return empty;
    if (folderId.empty())
        return b->tiles;
    auto i =
        std::find_if(b->tiles.begin(), b->tiles.end(), [&](auto const &t) { return t.folder == folderId; });
    return i == b->tiles.end() ? empty : i->items;
}
Tile const *Window::Find(std::wstring const &key)
{
    auto const &t = Tiles();
    auto i = std::find_if(t.begin(), t.end(), [&](auto const &x) { return x.key == key; });
    return i == t.end() ? nullptr : &*i;
}
D2D1_RECT_F Window::RootBounds(std::wstring const &key)
{
    auto b = gridPreview?&*gridPreview:app.model.Find(boardId);
    if (!b)
        return {};
    auto i = b->positions.find(key);
    if (i == b->positions.end())
        return {};
    auto p = i->second;
    return NativeDesktopPlacement::Cell(*b,p);
}
D2D1_RECT_F Window::CardBounds(std::wstring const &key){
    auto rect=RootBounds(key);auto board=gridPreview?&*gridPreview:app.model.Find(boardId);if(!board)return rect;
    auto tile=std::find_if(board->tiles.begin(),board->tiles.end(),[&](auto const &v){return v.key==key;});return tile!=board->tiles.end()&&tile->card?NativeCardGeometry::FromAllocated(*tile,rect):rect;
}
D2D1_RECT_F Window::RootSurfaceBounds(std::wstring const &key){
    auto rect=RootBounds(key);auto board=gridPreview?&*gridPreview:app.model.Find(boardId);if(!board)return rect;
    for(auto const &tile:board->tiles)if(tile.key==key){if(tile.card)return NativeCardGeometry::FromAllocated(tile,rect);if(!tile.folder.empty())return CoverLayout(tile,rect).bounds;break;}return rect;
}
float Window::RootUnit()const
{
    auto b=gridPreview?&*gridPreview:app.model.Find(boardId);return b?b->stepX/96:1;
}
D2D1_RECT_F Window::Bounds(std::wstring const &key)
{
    if(GridEditing())for(auto const &button:gridButtons)if(button.first==key)return button.second;
    if (folderId.empty())
        return RootBounds(key);
    if(folderPreviewActive){auto at=std::find(folderPreviewOrder.begin(),folderPreviewOrder.end(),key);if(at!=folderPreviewOrder.end())return FolderMemberBounds(static_cast<int>(at-folderPreviewOrder.begin()));}
    auto const &t = Tiles();
    auto i = std::find_if(t.begin(), t.end(), [&](auto const &x) { return x.key == key; });
    if (i == t.end())
        return {};
    return FolderMemberBounds(static_cast<int>(std::distance(t.begin(), i)));
}
NativeFolderCover::Layout<D2D1_RECT_F> Window::CoverLayout(Tile const &tile,D2D1_RECT_F rect,int cols,int rows)
{
    if(cols==0||rows==0){
        cols=rows=2;
        if(auto board=gridPreview?&*gridPreview:app.model.Find(boardId))
            if(auto found=board->positions.find(tile.key);found!=board->positions.end()){
                cols=found->second.w;rows=found->second.h;
            }
    }
    auto body=NativeCardGeometry::FromAllocated(rect,static_cast<float>(cols),static_cast<float>(rows));
    bool drawer=tile.coverLayout==NativeFolderCover::AppDrawer&&cols>=2&&cols%2==0;
    bool memberNames=drawer||(tile.coverLayout!=NativeFolderCover::Dense&&tile.coverLayout!=NativeFolderCover::Hero&&
        Bool(app.model.preferences,L"collapsedFolderIconNames"));
    float unit=(rect.right-rect.left)/(cols*96-8.f);
    float verticalUnit=(rect.bottom-rect.top)/(rows*96-8.f);
    NativeFolderCover::Layout<D2D1_RECT_F> result{body,cols,rows,memberNames,true,tile.coverLayout,std::max(.01f,std::min(unit,verticalUnit))};
    result.radius=NativeCardGeometry::Radius(body.right-body.left,static_cast<float>(cols))*(cols==1||rows==1?.88f:1.f);
    if(drawer){
        auto offsets=drawerScrolls.find(tile.key);
        result.Drawer(offsets==drawerScrolls.end()?std::span<float const>{}:std::span<float const>{offsets->second},static_cast<int>(tile.items.size()),cols,rows);
    }
    result.caption={body.left,body.bottom+NativeCardGeometry::CaptionGap*unit,body.right,
        body.bottom+(NativeCardGeometry::CaptionGap+NativeCardGeometry::CaptionLine)*unit};
    return result;
}
D2D1_RECT_F Window::NameBounds(Tile const &tile,D2D1_RECT_F r,bool inFolder,float unit)
{
    if(!tile.folder.empty())return CoverLayout(tile,r).Caption();
    float cy=r.top+(inFolder?std::min(34.f,std::max(10.f,(r.bottom-r.top-19)/2)):(r.bottom-r.top-20*unit)/2);
    // Recover half a DIP per side for whole words in the desktop caption
    // without changing the grid, icon, hit target or folder geometry.
    float inset=(inFolder?3.f:2.5f)*unit;
    return {r.left+inset,inFolder?std::min(cy+25,r.bottom-17):cy+25*unit,r.right-inset,std::min(r.bottom,cy+59*unit)};
}
Tile const *Window::RenameItem()
{
    if(auto tile=Find(renameKey))return tile;
    if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(tile.key==renameKey&&!tile.folder.empty())return &tile;
    return nullptr;
}
D2D1_RECT_F Window::RenameBounds()
{
    if(GridNumberEditing())return Bounds(renameKey);
    auto tile=RenameItem();if(!tile)return {};
    if(!folderId.empty()&&tile->folder==folderId)return NativeFolderSort::Header(panelRect).title;
    return NameBounds(*tile,Bounds(renameKey),!folderId.empty(),folderId.empty()?RootUnit():1);
}
bool Window::IsOnscreen(std::wstring const &key)
{
    if (!Find(key))
        return false;
    auto r = Bounds(key);
    auto clip = folderId.empty() ? D2D1_RECT_F{0, 0, width, height} : contentRect;
    return r.right > clip.left && r.left < clip.right && r.bottom > clip.top && r.top < clip.bottom;
}
std::wstring Window::Hit(float x, float y)
{
    if(GridEditing()){for(auto const &button:gridButtons)if(Inside(button.second,x,y))return button.first;return L"";}
    if (!folderId.empty())
    {
        auto const &tiles = Tiles();
        int index = GroupedFolder()?folderGroupLayout.Hit(x,y,scrollRow):FolderHitIndex(contentRect, columns, scrollRow, static_cast<int>(tiles.size()), x, y);
        return index >= 0 ? tiles[index].key : L"";
    }
    for (auto const &tile : Tiles())
        if (cardLifecycleHidden!=tile.key && !folderLifecycleHidden.contains(tile.key) && IsOnscreen(tile.key) && (Inside(RootSurfaceBounds(tile.key),x,y)||tile.HasFolderCaption()&&Inside(NameBounds(tile,RootBounds(tile.key),false,RootUnit()),x,y)))
            return tile.key;
    return L"";
}
ID2D1SolidColorBrush *Window::ColorBrush(ID2D1DeviceContext *context, D2D1_COLOR_F color)
{
    if (!paintBrush)
        check_hresult(context->CreateSolidColorBrush(color, paintBrush.put()));
    else
        paintBrush->SetColor(color);
    return paintBrush.get();
}
void Window::TextDraw(ID2D1DeviceContext *c, std::wstring const &text, D2D1_RECT_F r, float size,
                      D2D1_COLOR_F color, bool center)
{
    auto brush = ColorBrush(c, color);
    c->DrawTextW(text.c_str(), static_cast<UINT32>(text.size()), app.graphics.Format(size, center), r, brush,
                 D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
// Keep the caption and selection outline readable while ghosting either
// icon source (embedded artwork or the native Shell bitmap).
struct CutIconLayer {
    ID2D1DeviceContext *dc;
    CutIconLayer(ID2D1DeviceContext *c,D2D1_RECT_F box,float opacity):dc(opacity<1?c:nullptr){
        if(dc)dc->PushLayer(D2D1::LayerParameters1(NativeContour::Padded(box),nullptr,
            D2D1_ANTIALIAS_MODE_PER_PRIMITIVE,D2D1::IdentityMatrix(),opacity),nullptr);
    }
    CutIconLayer(CutIconLayer const &)=delete;
    CutIconLayer &operator=(CutIconLayer const &)=delete;
    ~CutIconLayer(){if(dc)dc->PopLayer();}
};

void Window::PaintIcon(ID2D1DeviceContext *c,Tile const &item,D2D1_RECT_F box)
{
    float opacity=app.cutFeedback.IconOpacity(item.key);
    auto scheme=HonorScheme(app.model.preferences);
    app.honor.Scheme(scheme);
    if(!app.honor.Draw(app.graphics,c,HonorDesktopFile(item,scheme,app.model.recycleFull),box,Preview70Theme::systemDark,true,opacity))
        PaintShellIcon(c,item,box,opacity);
}
void Window::PaintShellIcon(ID2D1DeviceContext *c,Tile const &item,D2D1_RECT_F box,float opacity)
{
    auto cached=icons.find(item.key);
    if(cached!=icons.end()){
        cached->second.age=++iconAge;
        NativeContainedRasterIcon(c,cached->second.bitmap.get(),box,opacity);
    }else{
        CutIconLayer fade(c,box,opacity);
        NativePaint p(c,app.graphics,Preview70Theme::systemDark);
        p.Icon(item.isFolder?L"folder":L"file",box,item.isFolder?D2D1::ColorF(0xeeb52c):p.theme.MaterialMuted());
    }
}
void Window::PaintFolderMember(NativePaint &p,Tile const &item,D2D1_RECT_F box,std::wstring const &scheme){
    float opacity=app.cutFeedback.IconOpacity(item.key);
    app.honor.Scheme(scheme);
    auto asset=HonorDesktopFile(item,scheme,app.model.recycleFull);
    if(app.honor.Draw(app.graphics,p.c,asset,box,p.theme.dark,true,opacity))return;
    auto frame=HonorIconFrame(box);
    app.honor.DrawPlate(app.graphics,p.c,frame,scheme,opacity);
    PaintShellIcon(p.c,item,HonorIconGlyph(frame),opacity);
}
void Window::PaintSurfaceSelection(ID2D1DeviceContext *c,Tile const &tile,NativeInteractionRegion const &region){
    if(GridEditing()||!region.Valid()||(!selected.contains(tile.key)&&focusKey!=tile.key))return;
    c->PushAxisAlignedClip(region.Visible(),D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    NativeFileSelection::PaintOutline(c,region.bounds,region.radius);
    c->PopAxisAlignedClip();
}
void Window::PaintTile(ID2D1DeviceContext *c, Tile const &tile, D2D1_RECT_F r, int index,bool inFolder,bool detached,DragTileAppearance const *drag)
{
    if((detached?pendingDragKeys.contains(tile.key):DragSourceHidden(tile.key))||
       (!inFolder&&!tile.folder.empty()&&tile.folder==folderId))return;
    if(!inFolder&&!detached&&(FolderResizeOwns(tile.key)||DropMotionOwns(tile.key)))return;
    auto allocated=r;std::optional<NativeFolderCover::Layout<D2D1_RECT_F>> folderCover;
    if(tile.card&&!detached&&folderResize&&folderResize->key==tile.key&&!folderResize->cardType.empty()){
        // Shallow JSON projection only: do not mutate settings or the live board.
        Tile preview;preview.key=tile.key;preview.card=JsonObject{};
        for(auto const &field:tile.card)preview.card.Insert(field.Key(),field.Value());
        Put(preview.card,L"columns",static_cast<double>(folderResize->target.w));
        Put(preview.card,L"rows",static_cast<double>(folderResize->target.h));
        auto bounds=NativeCardGeometry::FromAllocated(preview,FolderResizeAllocated());
        PaintCard(c,preview,bounds,NativeCardRenderPurpose::Detached);
        NativePaint grip(c,app.graphics,Preview70Theme::systemDark);
        PaintResizeCorner(grip,bounds,18.f);return;
    }
    if(tile.card)r=NativeCardGeometry::FromAllocated(tile,r);
    else if(!inFolder&&!tile.folder.empty()){
        folderCover=detached?CoverLayout(tile,r):PreviewFolderCover(tile,r);
        if(!detached&&folderResize&&folderResize->key==tile.key)allocated=FolderResizeAllocated();
        r=folderCover->bounds;
    }
    drawnTiles++;
    float unit=inFolder?1:RootUnit();
    // Drag/avoidance surfaces use tile-local coordinates, not the folder's
    // content viewport. Applying that viewport clips their top/left borders.
    bool file=!tile.card&&tile.folder.empty();bool retained=file&&!detached&&RetainedFileSelection()&&fileSelection&&fileSelection->items.contains(tile.key);
    float radius=tile.card?NativeCardGeometry::Radius(r.right-r.left,static_cast<float>(Num(tile.card,L"columns",2))):folderCover?folderCover->radius:NativeFileSelection::Radius*unit;
    auto interaction=NativeRegion(r,detached?r:inFolder?FolderLocalViewport(contentRect,panelRect):D2D1::RectF(0,0,width,height),radius);
    auto paintSelection=[&]{if(!file&&!folderCover&&(inFolder||folderId.empty()))PaintSurfaceSelection(c,tile,interaction);};
    if(file&&!retained&&!GridEditing())NativeFileSelection::Paint(c,r,radius,selected.contains(tile.key),false,focusKey==tile.key);
    if(tile.card){
        PaintCard(c,tile,r,detached?NativeCardRenderPurpose::Detached:NativeCardRenderPurpose::Desktop);
        paintSelection();
        if(!detached&&folderId.empty()&&!GridEditing()&&!renaming&&
           ((tile.key==folderResizeGrip&&tile.key==focusKey)||tile.key==activityHover)){
            NativePaint grip(c,app.graphics,Preview70Theme::systemDark);
            PaintResizeCorner(grip,r,18.f,tile.key==folderResizeGrip||activityEdge?1.f:.34f);
        }
        return;
    }
    // Selection and the eventual hover treatment share the logical hit geometry.
    NativePaint p(c,app.graphics,Preview70Theme::systemDark);
    auto drawIcon=[&](Tile const &item,D2D1_RECT_F box){PaintIcon(c,item,box);};
    if(inFolder&&folderMorph){p.FileLabel(tile.name,NameBounds(tile,r,true));paintSelection();return;}
    if(!tile.folder.empty()&&!inFolder){
        bool effects=!NativeLowPower(app.model);
        bool glass=effects&&p.theme.translucency!=NativeTranslucency::Low&&
            (detached?drag&&drag->folderGlass:cardBackdrops.contains(tile.key)||materialPreview);
        bool active=!GridEditing()&&folderId.empty()&&(selected.contains(tile.key)||focusKey==tile.key);
        auto const &cover=*folderCover;
        if(effects&&!(drag&&drag->separateShadow))
            NativePanelShadow::Paint(app.graphics,c,r,radius,p.theme.dark,NativePanelShadow::Style::Folder);
        NativeContour::RoundedLayer edge(app.graphics,c,r,radius);
        c->FillRectangle(NativeContour::Padded(r),p.Color(NativeFolderAppearance::Tint(p.theme,glass)));
        if(cover.drawer)PaintDrawer(c,tile,cover);
        else{
            auto scheme=HonorScheme(app.model.preferences);app.honor.Scheme(scheme);
            int count=static_cast<int>(tile.items.size());
            for(int i=0;i<cover.VisibleCount(count);i++){
                auto const &item=tile.items[i];
                if(DragSourceHidden(item.key))continue;
                PaintFolderMember(p,item,cover.Item(i,count),scheme);
                if(cover.names&&i<cover.MainCount(count))p.FileLabel(item.name,cover.Name(i),11*cover.scale);
            }
            if(count<cover.Capacity())NativeFolderAppearance::OpenButton(p,cover.Corner(),false);
        }
        NativeFolderAppearance::DrawBorder(p,r,radius,active);
        edge.Close();
        if(!renaming||renameKey!=tile.key||folderId==tile.folder)
            PaintDesktopName(c,tile,allocated,unit,cover.Caption());
    }else{
        float cx=(r.left+r.right)/2,cy=r.top+(!inFolder?(r.bottom-r.top-20*unit)/2:std::min(34.f,std::max(10.f,(r.bottom-r.top-19)/2)));
        float size=inFolder?std::min(44.f,std::max(16.f,r.bottom-r.top-22)):44*unit;
        D2D1_RECT_F icon{cx-size/2,cy-size/2,cx+size/2,cy+size/2};
        if(inFolder)PaintFolderMember(p,tile,icon,HonorScheme(app.model.preferences));
        else drawIcon(tile,icon);
        if(renaming&&renameKey==tile.key)return;
        auto bounds=NameBounds(tile,r,inFolder,unit);
        if(!inFolder){
            if(Bool(app.model.preferences,L"desktopIconNames",true))PaintDesktopName(c,tile,r,unit);
        }else p.FileLabel(tile.name,bounds);
    }
    paintSelection();
    if(folderCover&&!detached&&folderId.empty()&&!GridEditing()&&!renaming&&tile.key==folderResizeGrip&&tile.key==focusKey)
        PaintFolderResizeGrip(p,*folderCover);
}
void Window::PaintDesktopName(ID2D1DeviceContext *c,Tile const &tile,D2D1_RECT_F r,float unit,std::optional<D2D1_RECT_F> caption){
    std::wstring captionText;
    if(!tile.folder.empty())captionText=tile.DesktopCaption();
    auto const& name=tile.folder.empty()?tile.name:captionText;if(name.empty())return;
    NativePaint p(c,app.graphics,Preview70Theme::systemDark);
    auto bounds=caption?*caption:NameBounds(tile,r,false,unit);
    // Reserve one physical pixel around the folder label for its contrast edge.
    float edge=96/std::max(48.f,dpi);
    D2D1_POINT_2F textOrigin{bounds.left,bounds.top};
    com_ptr<IDWriteTextLayout> label;
    if(!tile.folder.empty()){
        // Resized or detached folders may use a different scale from the board.
        float captionUnit=(bounds.bottom-bounds.top)/NativeCardGeometry::CaptionLine;
        D2D1_RECT_F inner{bounds.left+edge,bounds.top+edge,bounds.right-edge,bounds.bottom-edge};
        label=p.CardTextLayout(name,inner,std::max(8.5f,12*captionUnit),400,DWRITE_TEXT_ALIGNMENT_CENTER);
        if(!label)return;
        textOrigin=NativePaint::CardTextOrigin(label.get(),inner);
    }else{
        float font=std::max(8.5f,12*unit),line=font*1.2f;
        auto rows=std::max(1,static_cast<int>(std::floor((bounds.bottom-bounds.top+.001f)/line)));
        label=NativeFileLabel::Layout(app.graphics.fileLabels,app.graphics.text.get(),app.graphics.Format(font,true),name,
                                      bounds.right-bounds.left,line,font*.95f,rows);
        if(!label)return;
    }
    bool light=true;
    if(Bool(app.model.preferences,L"desktopIconAdaptiveText",true)){
        DWRITE_TEXT_METRICS metrics{};check_hresult(label->GetMetrics(&metrics));
        auto sample=NativeLabelSampleBounds({textOrigin.x,textOrigin.y,bounds.right,bounds.bottom},metrics);
        auto origin=RootBounds(tile.key);
        if(origin.right>origin.left){sample.left+=origin.left-r.left;sample.right+=origin.left-r.left;sample.top+=origin.top-r.top;sample.bottom+=origin.top-r.top;}
        light=labelBackground.LightInk(app.graphics,hwnd,sample,dpi);
    }
    for(auto offset:{D2D1_POINT_2F{-edge,0},D2D1_POINT_2F{edge,0},D2D1_POINT_2F{0,-edge},D2D1_POINT_2F{0,edge}})
        c->DrawTextLayout({textOrigin.x+offset.x,textOrigin.y+offset.y},label.get(),p.Color(D2D1::ColorF(light?0x000000:0xffffff,.65f)),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    c->DrawTextLayout(textOrigin,label.get(),p.Color(D2D1::ColorF(light?0xffffff:0x000000)),D2D1_DRAW_TEXT_OPTIONS_CLIP);

}
void Window::ClearDesktopName(){
    if(desktopNameVisual&&desktopNameVisual.Parent())desktopNameVisual.Parent().Children().Remove(desktopNameVisual);
    desktopNameVisual=nullptr;desktopNameSurface=nullptr;desktopNameKey.clear();desktopNameStamp.clear();desktopNameBytes=0;
}
void Window::SyncDesktopName(std::wstring const &requested,bool withinDraw){
    NativeRenderScope rendering(app.relay);if(!rendering&&!withinDraw)return;
    std::wstring key=requested;auto tile=Find(key);
    if(!pageLayer||!folderId.empty()||dragging||marquee||renaming||GridEditing()||Bool(app.model.preferences,L"desktopIconNames",true)||!tile||tile->card||!tile->folder.empty()){
        ClearDesktopName();return;
    }
    auto tileRect=RootBounds(key);auto r=NameBounds(*tile,tileRect,false,RootUnit());r.left-=1;r.top-=1;r.right+=1;r.bottom+=1;
    float scale=dpi/96;
    // The cached text surface must land on whole output pixels; otherwise the
    // compositor resamples already antialiased glyphs a second time.
    r.left=std::floor(r.left*scale)/scale;r.top=std::floor(r.top*scale)/scale;
    r.right=std::ceil(r.right*scale)/scale;r.bottom=std::ceil(r.bottom*scale)/scale;
    int w=std::max(1,static_cast<int>(std::lround((r.right-r.left)*scale))),h=std::max(1,static_cast<int>(std::lround((r.bottom-r.top)*scale)));
    size_t bytes=static_cast<size_t>(w)*h*4;
    if(bytes>512*1024){ClearDesktopName();return;}
    auto stamp=key+L"|"+tile->name+L"|"+std::to_wstring(dpi)+L"|"+std::to_wstring(Preview70Theme::revision)+L"|"+std::to_wstring(r.left)+L"|"+std::to_wstring(r.top)+L"|"+std::to_wstring(w)+L"|"+std::to_wstring(h);
    if(desktopNameStamp==stamp)return;
    auto &g=app.graphics;labelBackground.Load(g,hwnd);
    auto surface=g.composition.CreateDrawingSurface({static_cast<float>(w),static_cast<float>(h)},Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
    auto interop=surface.as<abiComposition::ICompositionDrawingSurfaceInterop>();com_ptr<ID2D1DeviceContext> c;POINT offset{};
    check_hresult(interop->BeginDraw(nullptr,__uuidof(ID2D1DeviceContext),c.put_void(),&offset));
    try{c->SetDpi(dpi,dpi);c->SetTransform(D2D1::Matrix3x2F::Translation(offset.x/scale-r.left,offset.y/scale-r.top));c->Clear(D2D1::ColorF(0,0));PaintDesktopName(c.get(),*tile,tileRect,RootUnit());}
    catch(...){interop->EndDraw();throw;}
    check_hresult(interop->EndDraw());
    if(!desktopNameVisual){desktopNameVisual=g.compositor.CreateSpriteVisual();pageLayer.Children().InsertAtTop(desktopNameVisual);}
    desktopNameVisual.Offset({r.left*scale,r.top*scale,0});desktopNameVisual.Size({static_cast<float>(w),static_cast<float>(h)});desktopNameVisual.Brush(g.compositor.CreateSurfaceBrush(surface));
    desktopNameSurface=surface;desktopNameKey=key;desktopNameStamp=stamp;desktopNameBytes=bytes;++desktopNameDraws;
}
void Window::SyncInteraction(float x,float y,bool leave){
    filePointerKnown=!leave;if(!leave)filePointerPoint={x,y};
    if(!root)return;auto key=leave||dragging||marquee?std::wstring{}:Hit(x,y);auto tile=Find(key);NativeInteractionRegion region;
    bool file=tile&&!tile->card&&tile->folder.empty();
    if(app.model.components&&!pressed&&!folderResize&&(tile&&tile->card||!activityHover.empty())){
        bool active=tile&&tile->card&&folderId.empty()&&!GridEditing()&&!renaming&&NativeActivity::Handles(Str(tile->card,L"type"));
        unsigned axes=active?ActivityResizeAxes(app.model,*tile,CardBounds(key),x,y):0;
        if(axes)SetCursor(LoadCursorW(nullptr,NativeActivityData::Cursor(axes)));
        if((active?activityHover!=key:!activityHover.empty())||activityEdge!=bool(axes)){
            auto old=Find(activityHover);
            auto oldType=old&&old->card?Str(old->card,L"type"):L"";
            auto newType=active?Str(tile->card,L"type"):L"";
            activityHover=active?key:L"";activityEdge=axes!=0;
            if(!NativeRenderScope::busy&&desktopStamp.valid&&desktopSurface){
                if(!oldType.empty()&&oldType!=newType)DrawCards(true,oldType);
                if(!newType.empty())DrawCards(true,newType);
            }
        }
    }
    // Cards and folder covers use a selection frame only. The moving glass
    // hover is reserved for ordinary desktop/expanded-folder file icons.
    if(file&&(!folderId.empty()||!DropMotionOwns(key))){auto bounds=folderId.empty()?RootSurfaceBounds(key):Bounds(key);region=NativeRegion(bounds,folderId.empty()?D2D1::RectF(0,0,width,height):contentRect,NativeFileSelection::Radius*(folderId.empty()?RootUnit():1.f),!selected.contains(key)&&focusKey!=key);}
    if(interactionHover&&(dragging||tile&&!file)){interactionHover->Release(root);interactionHover.reset();}
    if(!interactionHover&&file)interactionHover=std::make_shared<NativeHoverVisual>();
    if(!folderId.empty()){
        region.bounds.left-=panelRect.left;region.bounds.right-=panelRect.left;region.bounds.top-=panelRect.top;region.bounds.bottom-=panelRect.top;
        region.viewport.left-=panelRect.left;region.viewport.right-=panelRect.left;region.viewport.top-=panelRect.top;region.viewport.bottom-=panelRect.top;
        x-=panelRect.left;y-=panelRect.top;
    }
    if(interactionHover)interactionHover->Sync(app.graphics.compositor,file&&fileSelection?fileSelection->layer:folderId.empty()?pageLayer:folderMotion,region,{x,y},dpi/96,NativeMotion(app.model),Preview70Theme::systemDark,file,NativeFileSelection::Film(false),file?NativeFileSelection::FadeMs:140);
    SyncDesktopName(key);
}
int Window::AvailablePageEdge(int direction)const
{
    auto b=app.model.Find(boardId);
    if(!direction||!b||b->pages.size()<2||!folderId.empty())return 0;
    auto at=std::find(b->pages.begin(),b->pages.end(),b->pageId);
    if(at==b->pages.end())return 0;
    auto index=std::distance(b->pages.begin(),at);
    return direction<0?(index>0?-1:0):(index+1<static_cast<ptrdiff_t>(b->pages.size())?1:0);
}
D2D1_RECT_F Window::PageCueBounds()const
{
    if(GridEditing()||!AvailablePageEdge(pageEdge))return {};
    float x=pageEdge<0?6.f:width-112.f,y=height/2-24;
    return {x,y,x+106,y+48};
}
bool Window::HitPageCue(float x,float y)const
{
    auto cue=PageCueBounds();
    return pageCue&&cue.right>cue.left&&NativeContextMotion::Contains({x-cue.left,y-cue.top},{cue.right-cue.left,cue.bottom-cue.top},24);
}
void Window::PaintPageDots(ID2D1DeviceContext *c)
{
    auto b=app.model.Find(boardId);
    if(!b||b->pages.size()<2||!folderId.empty()||app.model.desktopRuntime)return;
    NativePaint p(c,app.graphics,Preview70Theme::systemDark);int n=std::min(14,static_cast<int>(b->pages.size()));
    float w=20+n*28.f,left=(width-w)/2,top=height-54;
    p.Fill({left,top,left+w,top+36},p.theme.Folder(),18);
    for(int i=0;i<n;i++){auto ink=p.theme.Ink();ink.a=b->pages[b->PageStart()+i]==b->pageId?1.f:.34f;c->FillEllipse({{left+24+i*28.f,top+18},4,4},p.Color(ink));}
}
void Window::PaintPageCue(ID2D1DeviceContext *c,D2D1_RECT_F cue)
{
    if(cue.right<=cue.left)return;
    NativePaint p(c,app.graphics,Preview70Theme::systemDark);
    bool previous=pageEdge<0;float x=cue.left,y=cue.top;
    p.Material(cue,NativeMaterial::Card,!NativeLowPower(app.model)&&(pageBackdrop||materialPreview),24);
    p.Fill({x+10,y+11,x+36,y+37},p.theme.Gray(100,.35f),13);
    p.Icon(previous?L"previous":L"next",{x+15,y+16,x+31,y+32},p.theme.Ink());
    p.Text(previous?L"上一页":L"下一页",{x+44,y,x+100,y+48},13,p.theme.Ink());
}
void Window::ReleasePageCue()
{
    if(root){
        ReleaseNativeGlass(root,pageBackdrop);
        if(pageCue)root.Children().Remove(pageCue);
    }
    pageCue=nullptr;pageCueSurface=nullptr;pageCueStamp.clear();pageCueBytes=0;
}
void Window::SyncPageCue()
{
    pageEdge=AvailablePageEdge(pageEdge);
    auto cue=PageCueBounds();
    if(!root||!scrim||sessionPaused||cue.right<=cue.left){ReleasePageCue();return;}
    float scale=dpi/96,widthDip=cue.right-cue.left,heightDip=cue.bottom-cue.top;
    float w=std::ceil(widthDip*scale),h=std::ceil(heightDip*scale);
    size_t bytes=static_cast<size_t>(w)*static_cast<size_t>(h)*4;
    if(bytes>SurfaceLimit||estimatedSurfaceBytes>SurfaceLimit-bytes){ReleasePageCue();return;}
    auto &g=app.graphics;
    if(!pageCue){
        pageCue=g.compositor.CreateSpriteVisual();
        // The cue sits above both page scenes and beneath modal folder chrome.
        root.Children().InsertBelow(pageCue,scrim);
    }
    pageCue.Offset({cue.left*scale,cue.top*scale,0});
    if(!pageCueSurface||pageCue.Size().x!=w||pageCue.Size().y!=h){
        pageCueSurface=g.composition.CreateDrawingSurface({w,h},Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        pageCue.Size({w,h});pageCue.Brush(g.compositor.CreateSurfaceBrush(pageCueSurface));pageCueStamp.clear();
    }
    bool dark=Preview70Theme::systemDark;
    float blur=0;
    auto estimate=[&](float candidate){return NativeLiquidGlass::Estimate(g,w,h,scale,candidate);};
    if(hwnd&&app.model.desktopRuntime&&!NativeLowPower(app.model)){
        auto preferred=NativeLiquidGlass::Preferred(g,NativeMaterial::Card,dark,cardBlurRadius);
        auto occupied=estimatedSurfaceBytes+AdditionalSurfaceBytes()-cardBackdropBytes-pageCueBytes+bytes;
        auto capacity=NativeLiquidGlass::PageBudget(NativeLiquidGlass::Active(g),size_t(rootPixelWidth)*rootPixelHeight*4,occupied);
        blur=NativeGlassMaterial::FitBlur(preferred,6.f,capacity,[&](float candidate){
            return cardBackdropBytes+estimate(candidate);
        });
    }
    bool glass=blur>0&&SyncNativeGlass(g,hwnd,root,pageBackdrop,cue,scale,24,NativeMaterial::Card,true,pageCue,blur,dark);
    if(!glass)ReleaseNativeGlass(root,pageBackdrop);
    pageCueBytes=bytes+(glass?estimate(blur):0);
    auto stamp=std::to_wstring(pageEdge)+L":"+std::to_wstring(dpi)+L":"+std::to_wstring(Preview70Theme::revision)+L":"+std::to_wstring(glass)+L":"+std::to_wstring(static_cast<int>(g.translucency));
    if(stamp==pageCueStamp)return;
    auto drawing=pageCueSurface.as<abiComposition::ICompositionDrawingSurfaceInterop>();
    com_ptr<ID2D1DeviceContext> canvas;POINT offset{};
    check_hresult(drawing->BeginDraw(nullptr,__uuidof(ID2D1DeviceContext),canvas.put_void(),&offset));
    try{
        canvas->SetDpi(dpi,dpi);
        canvas->SetTransform(D2D1::Matrix3x2F::Translation(offset.x/scale,offset.y/scale));
        canvas->Clear(D2D1::ColorF(0,0));
        PaintPageCue(canvas.get(),{0,0,widthDip,heightDip});
    }catch(...){drawing->EndDraw();throw;}
    check_hresult(drawing->EndDraw());
    pageCueStamp=std::move(stamp);
}
bool Window::ClickPage(float x,float y)
{
    auto b=app.model.Find(boardId);if(!b||b->pages.size()<2||!folderId.empty())return false;
    int n=std::min(14,static_cast<int>(b->pages.size())),index=-1;float w=20+n*28.f,left=(width-w)/2;
    if(!app.model.desktopRuntime&&y>=height-54&&y<=height-18&&x>=left&&x<=left+w)index=b->PageStart()+std::clamp(static_cast<int>((x-left-10)/28),0,n-1);
    if(HitPageCue(x,y)){
        auto at=std::find(b->pages.begin(),b->pages.end(),b->pageId);index=static_cast<int>(std::distance(b->pages.begin(),at))+(pageEdge<0?-1:1);
        if(index<0||index>=static_cast<int>(b->pages.size()))return false;}
    if(index<0)return false;JsonObject r;Put(r,L"op",std::wstring(L"page"));Put(r,L"board",boardId);Put(r,L"page",b->pages[index]);app.Request(r);return true;
}
void Window::PaintFolder(ID2D1DeviceContext *c)
{
            float w = panelRect.right - panelRect.left, h = panelRect.bottom - panelRect.top;
            com_ptr<ID2D1SolidColorBrush> brush;
            check_hresult(c->CreateSolidColorBrush(D2D1::ColorF(0xfafcff), brush.put()));
            NativePaint appearance(c,app.graphics,Preview70Theme::systemDark);
            if(!folderMorph&&(!fileSelection||!fileSelection->folderFrame.root))appearance.Material({0,0,w,h},NativeMaterial::Panel,folderBackdrop||materialPreview,FolderOpenRadius());
            auto b = app.model.Find(boardId);
            std::wstring title = L"文件夹";
            if (b)
                for (auto const &t : b->tiles)
                    if (t.folder == folderId)
                        title = t.name;
            auto header=NativeFolderSort::Header({0,0,w,h});
            if(!renaming||renameKey!=L"folder:"+folderId)appearance.Text(title,header.title,18,appearance.theme.Ink(),600);
            appearance.Fill(header.sort,appearance.theme.Gray(200,.22f),6);
            NativeLucide::Draw(app.graphics,c,L"list-ordered",{header.sort.left+7,header.sort.top+7,header.sort.right-7,header.sort.bottom-7},appearance.theme.Ink());
            appearance.Fill({w-54,20,w-24,50},appearance.theme.Gray(200,.22f),6);
            appearance.Icon(L"close",{w-47,27,w-31,43},appearance.theme.Ink());
            auto clip = contentRect;
            clip.left -= panelRect.left;
            clip.right -= panelRect.left;
            clip.top -= panelRect.top;
            clip.bottom -= panelRect.top;
            c->PushAxisAlignedClip(clip, D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
            auto const &t = Tiles();
            if(t.empty())appearance.Text(L"文件夹为空",{24,76,w-24,h-24},13,appearance.theme.Muted(),400,DWRITE_TEXT_ALIGNMENT_CENTER);
            if(GroupedFolder())for(auto const &header:folderGroupLayout.headers){auto r=header.rect;float offset=folderGroupLayout.Offset(scrollRow);r.top-=offset;r.bottom-=offset;if(r.bottom<=contentRect.top||r.top>=contentRect.bottom)continue;r.left-=panelRect.left;r.right-=panelRect.left;r.top-=panelRect.top;r.bottom-=panelRect.top;appearance.Text(header.group.label+L"（"+std::to_wstring(header.group.count)+L"）",{r.left+2,r.top+3,r.right-6,r.bottom-5},13,appearance.theme.Muted(),600);}
            auto [first, last] = FolderMemberVisibleRange(static_cast<int>(t.size()));
            for (int i = first; i < last; i++)
            {
                auto r = FolderMemberBounds(i);
                if (r.bottom <= contentRect.top || r.top >= contentRect.bottom)
                    continue;
                r.left -= panelRect.left;
                r.right -= panelRect.left;
                r.top -= panelRect.top;
                r.bottom -= panelRect.top;
                if(folderAvoidance)continue;
                auto const *item=&t[i];if(folderPreviewActive&&i<static_cast<int>(folderPreviewOrder.size())){auto found=std::find_if(t.begin(),t.end(),[&](auto const &v){return v.key==folderPreviewOrder[i];});if(found!=t.end())item=&*found;}
                if(folderPreviewActive&&folderPreviewKeys.contains(item->key))continue;
                PaintTile(c, *item, r, static_cast<int>(i),true);
            }
            c->PopAxisAlignedClip();
            int rows = (static_cast<int>(t.size()) + columns - 1) / columns;
            float view = contentRect.bottom - contentRect.top;
            if (GroupedFolder()?folderGroupLayout.Overflow()>0:rows>folderVisibleRows)
            {
                float thumb = std::clamp(GroupedFolder()?view*view/folderGroupLayout.total:view*folderVisibleRows/rows,std::min(28.f,view),view);
                float top=64+(view-thumb)*(GroupedFolder()?folderGroupLayout.Offset(scrollRow)/folderGroupLayout.Overflow():static_cast<float>(scrollRow)/(rows-folderVisibleRows));
                brush->SetColor(D2D1::ColorF(0x8291a6, .55f));
                NativeCornerGeometry::FillRounded(c,D2D1::RoundedRect(D2D1::RectF(w - 9, top, w - 5, top + thumb), 2, 2),
                                        brush.get());
            }
}
// Callers paint in desktop coordinates even when the surface retains only
// the occupied rectangle. Only BeginDraw expects surface-local pixels.
RECT Window::RootDirtyPixels(D2D1_RECT_F bounds) const
{
    float scale=dpi/96;
    return {std::max(rootPixelOrigin.x,static_cast<LONG>(std::floor(bounds.left*scale))),
            std::max(rootPixelOrigin.y,static_cast<LONG>(std::floor(bounds.top*scale))),
            std::min(rootPixelOrigin.x+rootPixelWidth,static_cast<LONG>(std::ceil(bounds.right*scale))),
            std::min(rootPixelOrigin.y+rootPixelHeight,static_cast<LONG>(std::ceil(bounds.bottom*scale)))};
}
RECT Window::ToRootRaster(RECT pixels) const
{
    return {pixels.left-rootPixelOrigin.x,pixels.top-rootPixelOrigin.y,
            pixels.right-rootPixelOrigin.x,pixels.bottom-rootPixelOrigin.y};
}
void Window::DrawSurface(CompositionDrawingSurface surface, bool folder, RECT const *dirty)
{
    if(!surface){if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);return;}
    auto interop = surface.as<abiComposition::ICompositionDrawingSurfaceInterop>();
    com_ptr<ID2D1DeviceContext> c;
    POINT offset{};
    RECT region{};
    if(dirty)region=folder?*dirty:ToRootRaster(*dirty);
    // Rebuilds already paint current readings. Only publish them after a
    // successful full root draw, never while a separate visual owns a tile.
    NativeResourceFrame readings;
    struct RestoreCapture {
        Window &owner;NativeResourceFrame *previous;
        ~RestoreCapture(){owner.collectingResources=previous;}
    } capture{*this,collectingResources};
    collectingResources=nullptr;
    if(!folder&&!dirty&&surface==desktopSurface&&app.model.desktopRuntime&&!GridEditing()&&
       !gridPreview&&!folderResize&&!dropSettle&&!dragging&&pendingDragKeys.empty()&&pressLiftKeys.empty()&&
       cardLifecycleHidden.empty()&&folderLifecycleHidden.empty()&&!cardContentMotion.root){
        readings.dpi=dpi;readings.signedIn=app.model.honorSignedIn;
        collectingResources=&readings;
    }
    check_hresult(interop->BeginDraw(dirty?&region:nullptr, __uuidof(ID2D1DeviceContext), c.put_void(), &offset));
    bool ended = false;
    try
    {
        c->SetDpi(dpi, dpi);
        float unit=96/dpi;
        if(!folder&&!dirty){offset.x-=rootPixelOrigin.x;offset.y-=rootPixelOrigin.y;}
        c->SetTransform(D2D1::Matrix3x2F::Translation((offset.x-(dirty?dirty->left:0))*unit,(offset.y-(dirty?dirty->top:0))*unit));
        D2D1_RECT_F clip{};
        if(dirty){
            clip={dirty->left*unit,dirty->top*unit,dirty->right*unit,dirty->bottom*unit};
            c->PushAxisAlignedClip(clip,D2D1_ANTIALIAS_MODE_ALIASED);
        }
        c->Clear(D2D1::ColorF(folder ? 0xffffff : 0xf1f4fb, folder||app.model.desktopRuntime ? 0.0f : 1.0f));
        if (folder)
        {
            PaintFolder(c.get());
        }
        else
        {
            auto b = app.model.Find(boardId);
            if(!app.model.desktopRuntime)TextDraw(c.get(), L"Magic · Composition", {22, 15, width - 24, 43}, 23, D2D1::ColorF(0x202938));
            if(!app.model.desktopRuntime)TextDraw(c.get(), b ? b->name : L"正在连接隔离后端…", {24, 47, width - 24, 68}, 12,
                     D2D1::ColorF(0x677387));
            D2D1_MATRIX_3X2_F originalTransform;c->GetTransform(&originalTransform);
            if(gridEdit)PaintGridLines(c.get());
            if (b)
                for (size_t i = 0; i < b->tiles.size(); i++){
                    auto bounds=RootBounds(b->tiles[i].key);
                    if(dirty&&(bounds.left>clip.right+32||bounds.right<clip.left-32||
                               bounds.top>clip.bottom+32||bounds.bottom<clip.top-32))continue;
                    PaintTile(c.get(),b->tiles[i],bounds,static_cast<int>(i));
                }
            if(gridEdit)c->SetTransform(originalTransform);
            if(!GridEditing())PaintPageDots(c.get());
            // Grid editor is a separate bounded retained layer.
            if(!app.model.desktopRuntime)TextDraw(c.get(), status, {18, height - 36, width - 18, height - 6}, 11, D2D1::ColorF(0x5d6d84));
        }
        if(dirty)c->PopAxisAlignedClip();
        HRESULT hr = interop->EndDraw();
        ended = true;
        check_hresult(hr);
        redraws++;
        if (folder)
            panelRedraws++;
        else{
            ++rootRedraws;
            if(collectingResources&&(readings.status||readings.storage)){
                readings.root=rootRedraws;
                if(!resourceFrame)resourceFrame=std::make_unique<NativeResourceFrame>();
                *resourceFrame=std::move(readings);
            }
        }
    }
    catch (...)
    {
        if (!ended)
            interop->EndDraw();
        throw;
    }
}
void Window::DrawIfChanged(CompositionDrawingSurface surface, bool folder)
{
    if(!surface){if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);return;}
    static std::set<std::wstring> const empty;
    auto &stamp = folder ? panelStamp : desktopStamp;
    auto const &selection = folder || folderId.empty() ? selected : empty;
    std::wstring const dir = folder ? boardId + L"/" + folderId : boardId;
    std::wstring const focus = folder || folderId.empty() ? focusKey : L"";
    std::wstring const message = folder ? L"" : status;
    int row = folder ? scrollRow : 0;
    auto paintedIcons=iconVersion;
    if (stamp.Matches(app.model.revision,paintedIcons,row,dir,focus,message,selection))
    {
        surfaceCacheHits++;
        return;
    }
    stamp.valid = false;
    DrawSurface(surface,folder);
    stamp.Capture(app.model.revision,paintedIcons,row,dir,focus,message,selection);
}
bool Window::ProjectionReady()
{
    auto board=app.model.Find(boardId);
    return !app.model.desktopRuntime||!board||board->projectionScale==0||std::abs(board->projectionScale-dpi/96)<.001f;
}
SIZE Window::RootSurfacePixels(POINT *origin)
{
    if(origin)*origin={};
    if(foregroundFolder)return {1,1};
    float scale=dpi/96;
    SIZE full{std::max(1,static_cast<int>(std::ceil(width*scale))),std::max(1,static_cast<int>(std::ceil(height*scale)))};
    auto board=app.model.Find(boardId);
    if(!app.model.desktopRuntime||!board||GridEditing()||gridPreview)return full;
    if(board->tiles.empty())return board->pages.size()>1?full:SIZE{1,1};

    // Page input, overlays, drag previews and transition containers stay full
    // size. A resize preview can paint beyond its old allocation. Liquid glass
    // uses a screen-sized budget independent of the ordinary raster.
    // Translating the D2D origin changes DWrite baseline rounding at
    // fractional scale. Keep the physical row width and orientation, too.
    // Changing either can move a surface into a different compositor atlas.
    bool fixedOrigin=dpi!=96&&dpi!=192;
    if(fixedOrigin&&((dpi!=120&&dpi!=144&&dpi!=168&&dpi!=240)||full.cx<2048||full.cx<=full.cy||full.cy<=1024))return full;
    if(!origin||board->tiles.size()>128||board->stepX<24||board->stepY<24||
       folderResize||NativeLiquidGlass::Active(app.graphics))return full;
    RECT area{full.cx,full.cy,0,0};
    for(auto const &tile:board->tiles){
        auto place=board->positions.find(tile.key);
        if(place==board->positions.end())return full;
        auto r=NativeDesktopPlacement::Cell(*board,place->second);
        // A file's label is clipped to the cell. Include the actual icon
        // even for nonsquare grids, plus ample room for focus and outlines.
        float unit=board->stepX/96,cy=(r.top+r.bottom)*.5f-10*unit;
        r.top=std::min(r.top,cy-22*unit);r.bottom=std::max(r.bottom,cy+22*unit);
        if(!(r.left>=0&&r.top>=0&&r.right>r.left&&r.bottom>r.top&&r.right<=width&&r.bottom<=height))return full;
        // The allocation includes the caption. Allow for panel shadows,
        // scaled gutters and resize grips outside the interactive bounds.
        LONG pad=16;
        if(tile.card||!tile.folder.empty())
            pad=static_cast<LONG>(std::ceil((32+std::max(board->stepX,board->stepY)/6)*scale));
        area.left=std::min(area.left,static_cast<LONG>(std::floor(r.left*scale))-pad);
        area.top=std::min(area.top,static_cast<LONG>(std::floor(r.top*scale))-pad);
        area.right=std::max(area.right,static_cast<LONG>(std::ceil(r.right*scale))+pad);
        area.bottom=std::max(area.bottom,static_cast<LONG>(std::ceil(r.bottom*scale))+pad);
    }
    area.left=fixedOrigin?0:std::max(0L,area.left);
    area.top=fixedOrigin?0:std::max(0L,area.top);
    SIZE size{std::min(full.cx,area.right)-area.left,std::min(full.cy,area.bottom)-area.top};
    if(fixedOrigin){size.cx=full.cx;size.cy=std::max(1024L,size.cy);}
    // Retain a single surface for dense layouts too. A modest strip on
    // a high-resolution display can still reclaim several MiB per page.
    auto pixels=1LL*full.cx*full.cy,saved=pixels-1LL*size.cx*size.cy;
    if(4*saved<=pixels&&(board->tiles.size()<=16||10*saved<=pixels||saved<262144))return full;
    *origin={area.left,area.top};
    return size;
}
bool Window::EnsureRootSurface(SIZE extent,POINT origin)
{
    bool allocate=!desktopSurface||extent.cx!=rootPixelWidth||extent.cy!=rootPixelHeight;
    if(!allocate&&origin.x==rootPixelOrigin.x&&origin.y==rootPixelOrigin.y)return false;
    if(allocate){
        auto &g=app.graphics;
        auto next=g.composition.CreateDrawingSurface(
            {static_cast<float>(extent.cx),static_cast<float>(extent.cy)},
            Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        desktop.Brush(g.compositor.CreateSurfaceBrush(next));
        desktopSurface=next;
        rootPixelWidth=extent.cx;rootPixelHeight=extent.cy;
    }
    desktop.Size({static_cast<float>(extent.cx),static_cast<float>(extent.cy)});
    desktop.Offset({static_cast<float>(origin.x),static_cast<float>(origin.y),0});
    rootPixelOrigin=origin;
    desktopStamp.valid=false;
    return true;
}
void Window::SyncDesktopVisibility(bool shown,bool force)
{
    if(foregroundFolder||!app.model.desktopRuntime||app.stopping||!hwnd)return;
    bool visible=shown&&!sessionPaused&&!IsIconic(hwnd);
    bool changed=!desktopVisibility||*desktopVisibility!=visible;
    desktopVisibility=visible;
    if(!visible)EndStartSearch();
    if(!visible)for(auto const &view:app.windows)if(view->foregroundFolder&&view->folderDesktop==providerState)view->RetireFolderHost();
    if(visible)everShown=true;
    // Owner/Shell placement can restore WS_VISIBLE without WM_SHOWWINDOW and
    // with SWP_NOREDRAW. A hit-testable HWND can otherwise retain a null brush
    // after the previous hide released its Composition surfaces.
    if(visible&&root&&target&&(changed||!desktopSurface||surfaceReleasePending))
        InvalidateRect(hwnd,nullptr,FALSE);
    if(!changed&&!force)return;
    if(!visible&&everShown)ReleaseSurfaces();
    UpdateCardClock();
    if(app.model.components){
        JsonObject request;Put(request,L"op",std::wstring(L"visibility"));Put(request,L"board",boardId);
        request.Insert(L"visible",JsonValue::CreateBooleanValue(visible));app.Request(request);
        JsonObject detail;Put(detail,L"board",boardId);detail.Insert(L"visible",JsonValue::CreateBooleanValue(visible));
        detail.Insert(L"surfaceMissing",JsonValue::CreateBooleanValue(!desktopSurface));
        detail.Insert(L"stageHidden",JsonValue::CreateBooleanValue(app.stageDesktopHidden));
        app.Telemetry(L"desktop-visibility-observed",detail);
    }
}
void Window::Draw(bool rootChanged)
{
    SyncStartSearch();
    if(!hwnd||!root||folderHostRetiring)return;
    app.ValidateCardLifecycle(*this);
    if(!KeepCardContentMotion())ResetCardContentMotion();
    if(refreshMotion.Active()&&(!pageLayer||!pageLayer.IsVisible()||app.stageDesktopHidden||!NativeMotion(app.model)))ResetRefreshFeedback();
    NativeRenderScope rendering(app.relay);if(!rendering){InvalidateRect(hwnd,nullptr,FALSE);return;}
    // A grid reply carries page contents and draft coordinates together. An
    // earlier snapshot may already select another page; every draw participant
    // must keep using the complete previous preview until that reply installs it.
    struct RestoreBoard{Model &model;Board *previous;~RestoreBoard(){model.overlay=previous;}}restoreBoard{app.model,app.model.overlay};
    if(GridEditing()&&gridPreview)app.model.overlay=&*gridPreview;
    if(surfaceReleasePending)ReleaseSurfaces(true);
    if(!ProjectionReady()){ReleaseSurfaces(true);return;}
    if (!hwnd || !root || IsIconic(hwnd) || sessionPaused || (everShown&&(!IsWindowVisible(hwnd)||(app.model.desktopRuntime&&desktopVisibility==false))))
        return;
    if(dropSettle){
        auto board=app.model.Find(boardId);
        if(!board||board->pageId!=dropSettlePage)ClearDropMotion();
    }
    SyncMediaTitles();SyncMediaSliders();SyncEncoSliders();float scale = dpi / 96;
    POINT origin{};
    auto rootPixels=RootSurfacePixels(&origin);
    int rw = rootPixels.cx,
        rh = rootPixels.cy,
        pw = std::max(1, static_cast<int>(std::ceil((panelRect.right - panelRect.left) * scale))),
        ph = std::max(1, static_cast<int>(std::ceil((panelRect.bottom - panelRect.top) * scale)));
    size_t rootBytes = static_cast<size_t>(rw) * rh * 4, panelBytes = static_cast<size_t>(pw) * ph * 4;
    if (rootBytes + (folderId.empty()?(panelSurface?static_cast<size_t>(panelPixelWidth)*panelPixelHeight*4:0):panelBytes) + outgoingPageBytes > SurfaceLimit)
        throw std::runtime_error("Per-window 64 MiB surface bound exceeded");
    auto &g = app.graphics;
    if(EnsureRootSurface(rootPixels,origin))rootChanged=true;
    if (!folderId.empty() && (!panelSurface || pw != panelPixelWidth || ph != panelPixelHeight))
    {
        panelSurface = g.composition.CreateDrawingSurface(
            {static_cast<float>(pw), static_cast<float>(ph)},
            Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
        auto brush = g.compositor.CreateSurfaceBrush(panelSurface);
        panel.Brush(brush);
        panel.Shadow(nullptr);
        panelStamp.valid = false;
        panelPixelWidth = pw;
        panelPixelHeight = ph;
    }
    estimatedSurfaceBytes =
        rootBytes + (panelSurface ? static_cast<size_t>(panelPixelWidth) * panelPixelHeight * 4 : 0) + outgoingPageBytes+gridSurfaceBytes+gridDockBytes;
    if(SyncCardBackdrops())rootChanged=true;
    SyncPageCue();
    bool folderHadGlass=static_cast<bool>(folderBackdrop);
    auto folderLocal=D2D1::RectF(0,0,panel.Size().x/scale,panel.Size().y/scale);
    bool folderGlass=folderMorph?static_cast<bool>(folderBackdrop):SyncNativeGlass(g,hwnd,folderMotion,folderBackdrop,folderLocal,scale,FolderOpenRadius(),NativeMaterial::Panel,!folderId.empty()&&!sessionPaused&&!NativeLowPower(app.model),panel,0,Preview70Theme::systemDark);
    if(folderHadGlass!=folderGlass)panelStamp.valid=false;
    SyncFileSelectionScene();
    if(!GridEditing()&&filePointerKnown)SyncInteraction(filePointerPoint.x,filePointerPoint.y);
    // Wallpaper COM is warmed outside BeginDraw; nested paints are deferred.
    labelBackground.Load(app.graphics,hwnd);
    if (rootChanged&&!foregroundFolder)
        DrawIfChanged(desktopSurface, false);
    if (!folderId.empty())
        DrawIfChanged(panelSurface, true);
    SyncDesktopName(desktopNameKey,true);SyncGridScene();RequestIcons();ScheduleBilibiliRotation();
}
void Window::ReleaseSurfaces(bool force,bool preserveGridBars)
{
    countdownImages.clear();
    minutePaint.root=-1;
    resourceFrame.reset();
    app.InvalidateCardLifecycle(*this);
    ResetRefreshFeedback(true);
    ResetCardContentMotion();
    if(hwnd)KillTimer(hwnd,BilibiliRotateTimer);
    for(auto &[_,state]:bilibiliStates)state.rotateAt=0;
    HideFileHover(true);HideFileDropHint();ClearMediaTitles();ClearMediaSliders();ClearEncoSliders();
    if(NativeRenderScope::busy&&!force){surfaceReleasePending=true;if(hwnd)InvalidateRect(hwnd,nullptr,FALSE);return;}
    CancelCardPress(false);
    surfaceReleasePending=false;EndFolderResize(false);EndFolderStyleMotion();EndDrawerScrollbar();StopDrawerWheel();ClearDesktopName();ReleaseGridScene(!preserveGridBars);ClearFileSelectionScene();
    if(interactionHover){interactionHover->Release(root);interactionHover.reset();}
    ResetFolderMorph();ResetFolderAvoidance();ResetPageMotion();
    EndPressLift(false,false);
    HideDropGuide(true);ClearDropMotion();dropPointer={};
    KillTimer(hwnd,98);renameClickKey.clear();
    if(pageLayer)for(auto const &[key,visual]:cardBackdrops)pageLayer.Children().Remove(visual);
    cardBackdrops.clear();cardBackdropBytes=0;cardBlurRadius=0;
    ReleasePageCue();
    if(root)ReleaseNativeGlass(folderMotion,folderBackdrop);
    paintBrush = nullptr;
    desktopStamp.valid = panelStamp.valid = false;
    if (panel)
    {
        panel.Brush(nullptr);
        panel.Shadow(nullptr);
    }
    if (desktop)
        desktop.Brush(nullptr);
    panelSurface = nullptr;
    desktopSurface = nullptr;
    rootPixelOrigin={};
    panelPixelWidth = panelPixelHeight = rootPixelWidth = rootPixelHeight = 0;
    estimatedSurfaceBytes = 0;
}
void Window::ClearIcons()
{
    iconVersion++;
    icons.clear();
    desktopIconHints={};
    ResetIconRequests();
    iconBytes = 0;
}
void Window::RequestIcons()
{
    if(GridEditing()&&!gridEdit)return;
    if (app.model.synthetic || !hwnd)
        return;
    JsonArray keys;
    // Tiles() exposes editor controls to input/UIA while editing, not files.
    auto const &tiles = GridEditing()&&gridPreview?gridPreview->tiles:Tiles();
    auto board = GridEditing()&&gridPreview?&*gridPreview:app.model.Find(boardId);
    std::set<std::wstring> demand;
    if(folderId.empty()&&!GridEditing())SyncCountdownImages(tiles);
    if(folderId.empty()){
        for(auto const &tile:tiles)if(tile.folder.empty()&&!tile.card&&demand.size()<128)demand.insert(tile.key);
        for(auto const &tile:tiles){if(tile.folder.empty()||!board||!board->positions.contains(tile.key))continue;
            auto cover=PreviewFolderCover(tile,RootBounds(tile.key));
            for(int lane=0;lane<cover.lanes;lane++){
                auto [first,last]=cover.VisibleRange(static_cast<int>(tile.items.size()),lane);
                for(int i=first;i<last&&demand.size()<128;i++)demand.insert(tile.items[i].key);
            }
        }
        // A view's demand also fits the icon-count bound, preventing repeated
        // eviction/re-request cycles when many folder covers are visible.
        for(auto it=icons.begin();it!=icons.end();)if(!demand.contains(it->first)){iconBytes-=it->second.bytes;it=icons.erase(it);}else ++it;
    }
    auto range = folderId.empty() ? std::make_pair(0, static_cast<int>(tiles.size()))
                                  : FolderMemberVisibleRange(static_cast<int>(tiles.size()));
    for (int i = range.first; i < range.second; i++)
    {
        auto const &t = tiles[i];
        if (HonorDesktopFile(t,HonorScheme(app.model.preferences),app.model.recycleFull).empty() && t.folder.empty() && !t.card && (!folderId.empty()||demand.contains(t.key)) && !icons.count(t.key) && !pendingIcons.count(t.key))
        {
            keys.Append(Text(t.key));
            pendingIcons.insert(t.key);
            if (keys.Size() == 16)
                break;
        }
    }
    std::wstring coverFolder;
    if(!keys.Size()&&folderId.empty())for(auto const &folder:tiles){
        if(folder.folder.empty()||!board||!board->positions.contains(folder.key))continue;
        auto cover=PreviewFolderCover(folder,RootBounds(folder.key));
        for(int lane=0;lane<cover.lanes&&keys.Size()<16;lane++){
            auto [first,last]=cover.VisibleRange(static_cast<int>(folder.items.size()),lane);
            for(int i=first;i<last&&keys.Size()<16;i++){
                auto const &child=folder.items[i];
                if(HonorDesktopFile(child,HonorScheme(app.model.preferences),app.model.recycleFull).empty()&&demand.contains(child.key)&&!icons.count(child.key)&&!pendingIcons.count(child.key)){
                    keys.Append(Text(child.key));pendingIcons.insert(child.key);coverFolder=folder.folder;
                }
            }
        }
        if(keys.Size())break;
    }
    if (!keys.Size())return;
    JsonObject r;
    Put(r, L"op", std::wstring(L"icons"));
    Put(r, L"board", boardId);
    if (!folderId.empty()||!coverFolder.empty())
        Put(r, L"folder", folderId.empty()?coverFolder:folderId);
    Put(r, L"dpi", dpi / 96);
    r.Insert(L"keys", keys);
    app.Request(r, [state=providerState,epoch=iconRequestEpoch](JsonObject const &response) {
        if(auto self=Live(state))self->CompleteIcons(epoch,response);
    });
}
void Window::CompleteIcons(unsigned long long epoch,JsonObject const &response)
{
    // A late batch must not rehydrate a released view or clear newer requests.
    if(epoch!=iconRequestEpoch||folderHostRetiring)return;
    if(Bool(response,L"ok")){
        auto v=response.TryLookup(L"result");
        if(v&&v.ValueType()==JsonValueType::Object)ReceiveIcons(v.GetObject());
    }else pendingIcons.clear();
}
void Window::ReceiveIcons(JsonObject const &result)
{
    // One device context per response. No encoded desktop image survives the batch.
    com_ptr<ID2D1DeviceContext> c;
    std::vector<BYTE> bytes,upload; // Scratch storage lives only for this reply.
    auto decode = [&](winrt::hstring const &png) -> Icon {
        DWORD size = 0;
        if (!CryptStringToBinaryW(png.c_str(), static_cast<DWORD>(png.size()), CRYPT_STRING_BASE64, nullptr,
                                  &size, nullptr, nullptr) ||
            size > 65536)
            return {};
        bytes.resize(size);
        if (!CryptStringToBinaryW(png.c_str(), static_cast<DWORD>(png.size()), CRYPT_STRING_BASE64,
                                  bytes.data(), &size, nullptr, nullptr))
            return {};
        // All desktop views and expanded folders in this App use the same
        // device and NativeIconRaster policy. Only share a live, exact match;
        // the receiving view retains its own key, budget and eviction age.
        Icon icon;
        DWORD length=static_cast<DWORD>(icon.desktopStamp.size());
        if(CryptHashCertificate2(L"SHA256",0,nullptr,bytes.data(),size,icon.desktopStamp.data(),&length)&&
           length==icon.desktopStamp.size()&&icon.desktopStamp!=decltype(icon.desktopStamp){}){
            icon.desktopDeviceGeneration=app.graphics.recoveries;
            auto bucket=icon.desktopStamp[0]&15;
            auto bit=uint64_t{1}<<(icon.desktopStamp[1]&63);
            auto find=[&](Window const &view)->Icon const *{
                if(view.desktopIconHints[bucket]&bit)
                    for(auto const &[_,prior]:view.icons)
                        if(prior.desktopDeviceGeneration==icon.desktopDeviceGeneration&&
                           prior.desktopStamp==icon.desktopStamp&&prior.bitmap)return &prior;
                return nullptr;
            };
            auto prior=find(*this);
            desktopIconHints[bucket]|=bit;
            if(prior)return *prior;
            for(auto const &view:app.windows)
                if(view&&view.get()!=this&&!view->folderHostRetiring)
                    if(auto shared=find(*view))return *shared;
        }else icon.desktopStamp={}; // Digest unavailable: always decode normally.
        // The decoder and converter finish before the borrowed buffer leaves scope.
        com_ptr<IWICStream> stream;
        if(!size||FAILED(app.graphics.wic->CreateStream(stream.put()))||
           FAILED(stream->InitializeFromMemory(bytes.data(),size)))return {};
        com_ptr<IWICBitmapDecoder> decoder;
        check_hresult(app.graphics.wic->CreateDecoderFromStream(stream.get(), nullptr,
                                                                WICDecodeMetadataCacheOnLoad, decoder.put()));
        com_ptr<IWICBitmapFrameDecode> frame;
        check_hresult(decoder->GetFrame(0, frame.put()));
        UINT w, h;
        check_hresult(frame->GetSize(&w, &h));
        if (!w || !h || w > 512 || h > 512)
            return {};
        upload.clear();
        auto raster=NativeIconRaster(app.graphics.wic.get(),frame.get(),w,h,NativeIconEdge,&upload);
        size_t allocation = static_cast<size_t>(w) * h * 4;
        if (!c) check_hresult(app.graphics.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE, c.put()));
        // The coverage pass has already converted the full square to PBGRA.
        // Do not materialize another WIC bitmap and converter just to upload it.
        if(raster.get()==static_cast<IWICBitmapSource*>(frame.get())&&upload.size()==allocation){
            double x=0,y=0;
            if(SUCCEEDED(frame->GetResolution(&x,&y))&&x>0&&y>0){
                auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                    D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
                    static_cast<float>(x),static_cast<float>(y));
                if(SUCCEEDED(c->CreateBitmap({w,h},upload.data(),w*4,&props,icon.bitmap.put()))){
                    icon.bytes=allocation;
                    return icon;
                }
            }
        }
        com_ptr<IWICFormatConverter> converter;
        check_hresult(app.graphics.wic->CreateFormatConverter(converter.put()));
        check_hresult(converter->Initialize(raster.get(), GUID_WICPixelFormat32bppPBGRA,
                                            WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom));
        check_hresult(c->CreateBitmapFromWicBitmap(converter.get(), nullptr, icon.bitmap.put()));
        icon.bytes = allocation;
        return icon;
    };
    std::map<winrt::hstring, Icon> batch;
    bool updated = false;
    for (auto const &row : result.GetNamedArray(L"icons"))
    {
        auto value = row.GetObject();
        auto key = Str(value, L"key");
        auto encoded = value.TryLookup(L"png");
        if (!encoded || encoded.ValueType() != JsonValueType::String)
            continue;
        auto png = encoded.GetString();
        if (png.empty())
            continue;
        Icon icon;
        if (auto found = batch.find(png); found != batch.end())
            icon = found->second;
        else {
            icon = decode(png);
            if (!icon.bitmap) continue;
            if (batch.size() < 16) batch.emplace(std::move(png), icon);
        }
        // Only the immutable bitmap is shared. Budget and evict each key as before.
        auto allocation = icon.bytes;
        icon.age = ++iconAge;
        auto previous = icons.find(key);
        if (previous != icons.end()){
            iconBytes -= previous->second.bytes;icons.erase(previous);
        }
        while (!icons.empty() && (icons.size() >= NativeIconEntries || iconBytes + allocation > IconLimit)){
            auto oldest=std::min_element(icons.begin(),icons.end(),[](auto const &a,auto const &b){return a.second.age<b.second.age;});
            iconBytes-=oldest->second.bytes;icons.erase(oldest);
        }
        icons[key] = std::move(icon);
        if(folderMorph)folderMorph->RefreshIcon(*this,key);
        if(folderStyleScene)if(auto folder=Find(folderStyleKey))folderStyleScene->RefreshIcon(*this,*folder,key);
        if(folderResize&&folderResize->scene)if(auto folder=Find(folderResize->key))
            folderResize->scene->RefreshIcon(*this,*folder,key);
        iconBytes += allocation;
        pendingIcons.erase(key);
        updated = true;
    }
    if (updated)
    {
        iconVersion++;
        Draw(folderId.empty());
    }
    RequestIcons();
}
void Window::ResetPageMotion()
{
    ResetRefreshFeedback();
    if(hwnd)KillTimer(hwnd,108);if(outgoingPage&&root)root.Children().Remove(outgoingPage);outgoingPage=nullptr;outgoingPageBytes=0;estimatedSurfaceBytes=static_cast<size_t>(rootPixelWidth)*rootPixelHeight*4+(panelSurface?static_cast<size_t>(panelPixelWidth)*panelPixelHeight*4:0)+gridSurfaceBytes+gridDockBytes;if(!pageLayer)return;
    pageLayer.StopAnimation(L"Offset");pageLayer.StopAnimation(L"Opacity");pageLayer.Offset({0,0,0});pageLayer.Opacity(1);
    ScheduleBilibiliRotation();
}
void Window::SyncPageMotion()
{
    auto b=app.model.Find(boardId);if(!b)return;
    int index=static_cast<int>(std::find(b->pages.begin(),b->pages.end(),b->pageId)-b->pages.begin());
    bool changed=!presentedPage.empty()&&presentedPage!=b->pageId;int direction=index>=presentedPageIndex?1:-1;
    presentedPage=b->pageId;presentedPageIndex=index;
    if(changed){EndPressLift(false,false);EndFolderStyleMotion();}
    if(!changed||!pageLayer||!folderId.empty()||sessionPaused||app.stageDesktopHidden||!NativeMotion(app.model)||!IsWindowVisible(hwnd)){if(app.stageDesktopHidden||!NativeMotion(app.model))ResetPageMotion();return;}
    StartPageTransition(direction,dragging||!app.activeDragLease.empty()||GetCapture()==hwnd||!dropStamp.empty());
}
void Window::StartPageTransition(int direction,bool stationary)
{
    ResetCardContentMotion();ClearMediaTitles();ClearEncoSliders();
    ResetPageMotion();
    size_t previousBytes=static_cast<size_t>(rootPixelWidth)*rootPixelHeight*4+cardBackdropBytes;
    // The incoming page can occupy more space than the retiring page.
    POINT nextOrigin{};auto nextSize=RootSurfacePixels(&nextOrigin);
    size_t incoming=static_cast<size_t>(nextSize.cx)*nextSize.cy*4;
    if(desktopSurface&&estimatedSurfaceBytes+incoming+cardBackdropBytes<=SurfaceLimit){
        outgoingPage=pageLayer;outgoingPageBytes=previousBytes;
        ClearFileSelectionScene();pageLayer=app.graphics.compositor.CreateContainerVisual();pageLayer.Size(root.Size());pageLayer.Clip(app.graphics.compositor.CreateInsetClip());root.Children().InsertAbove(pageLayer,outgoingPage);
        desktop=app.graphics.compositor.CreateSpriteVisual();desktop.Size(root.Size());pageLayer.Children().InsertAtTop(desktop);desktopSurface=nullptr;rootPixelWidth=rootPixelHeight=0;desktopStamp.valid=false;
        cardBackdrops.clear();cardBackdropBytes=0;
        if(interactionHover){interactionHover->Release(root);interactionHover.reset();}
        NativeInteractionMotion::Vector(app.graphics.compositor,outgoingPage,L"Offset",{stationary?0.f:-direction*NativeInteractionMotion::PageTravel*dpi/96,0,0},NativeInteractionMotion::PageMs);
        NativeInteractionMotion::Opacity(app.graphics.compositor,outgoingPage,0,NativeInteractionMotion::PageMs);
    }
    auto pose=NativeInteractionMotion::Page(direction,stationary,0);pageLayer.Offset({pose.offset.x*dpi/96,0,0});pageLayer.Opacity(pose.opacity);
    NativeInteractionMotion::Vector(app.graphics.compositor,pageLayer,L"Offset",{},NativeInteractionMotion::PageMs);
    NativeInteractionMotion::Opacity(app.graphics.compositor,pageLayer,1,NativeInteractionMotion::PageMs);
    if(hwnd)SetTimer(hwnd,108,NativeInteractionMotion::PageMs+16,nullptr);
}
void Window::Apply()
{
    if (!hwnd) return;
    if(foregroundFolder&&!FolderHostValid()){RetireFolderHost();return;}
    ValidateFileHover();
    ValidateFolderResize();
    PruneDrawers();
    if(GridEditing()&&app.model.workspaceVersion!=gridWorkspace)GridRequest(L"cancel");
    if (!app.model.Find(boardId))
    {
        if(app.model.desktopRuntime)return;
        boardId = app.model.boards.front().id;
        folderId.clear();
    }
    if (!folderId.empty())
    {
        auto b = app.model.Find(boardId);
        if (std::none_of(b->tiles.begin(), b->tiles.end(),
                         [&](auto const &t) { return t.folder == folderId; }))
            CloseFolder(true);
    }
    if(!folderId.empty()&&!closing&&(folderLayoutCount!=static_cast<int>(Tiles().size())||folderGroupRevision!=app.model.revision))Layout();
    for (auto i = selected.begin(); i != selected.end();)
        if (!Find(*i))
            i = selected.erase(i);
        else
            ++i;
    if (!Find(focusKey))
        focusKey.clear();
    if(pressLift&&std::any_of(pressLiftKeys.begin(),pressLiftKeys.end(),[&](auto const &key){return Find(key)==nullptr;}))EndPressLift(false,false);
    if(!folderPreviewCommitted||folderPreviewRevision!=app.model.revision)ResetFolderAvoidance();
    auto board=app.model.Find(boardId);
    if(edit){if(GridNumberEditing()||RenameItem())ResizeRename();else if(!(GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY))EndRename();}
    if(!pendingCreatedKeys.empty()&&board&&(pendingCreatedPage.empty()||board->pageId==pendingCreatedPage)&&std::all_of(pendingCreatedKeys.begin(),pendingCreatedKeys.end(),[&](auto const &key){return Find(key)!=nullptr;})){selected=std::move(pendingCreatedKeys);pendingCreatedKeys.clear();focusKey=*selected.begin();NotifySelection();NotifyFocus();}
    if(!foregroundFolder&&!GridEditing())SyncPageMotion();
    Draw();
    UpdateCardClock();
    ScheduleBilibiliRotation();
    if (UiaClientsAreListening())
    {
        auto p = MakeProvider(providerState);
        UiaRaiseStructureChangedEvent(p, StructureChangeType_ChildrenInvalidated, nullptr, 0);
        p->Release();
    }
}
void Window::Select(std::wstring const &key, bool control, bool extend)
{
    if(GridEditing()){focusKey=key;desktopStamp.valid=false;Draw();NotifyFocus();return;}
    auto const &t = Tiles();
    if (extend && !focusKey.empty())
    {
        auto a = std::find_if(t.begin(), t.end(), [&](auto const &v) { return v.key == focusKey; }),
             b = std::find_if(t.begin(), t.end(), [&](auto const &v) { return v.key == key; });
        if (a != t.end() && b != t.end())
        {
            if (!control)
                selected.clear();
            if (a > b)
                std::swap(a, b);
            for (; a <= b; ++a)
                selected.insert(a->key);
        }
    }
    else
    {
        if (!control)
            selected.clear();
        if (control && selected.count(key))
            selected.erase(key);
        else
            selected.insert(key);
    }
    Focus(key);
    NotifySelection();
}
void Window::Focus(std::wstring const &key)
{
    if(key!=drawerFocusKey){drawerFocusKey.clear();drawerFocusIndex=-1;}
    if (!Find(key))
        return;
    focusKey = key;
    if (!folderId.empty())
    {
        auto const &t = Tiles();
        int index = static_cast<int>(std::distance(
            t.begin(), std::find_if(t.begin(), t.end(), [&](auto const &v) { return v.key == key; })));
        int row = index / columns;
        if(GroupedFolder())scrollRow=folderGroupLayout.Reveal(index,scrollRow);
        else if (row < scrollRow)
            scrollRow = row;
        else if (row >= scrollRow + folderVisibleRows)
            scrollRow = row - folderVisibleRows + 1;
    }
    Draw(folderId.empty());
    NotifyFocus();
}
void Window::Activate(std::wstring const &key)
{
    if(GridEditing()){GridAction(key);return;}
    auto t = Find(key);
    if (!t)
        return;
    if(t->card){if(Str(t->card,L"type")==NativeStartSearchCard::Type){BeginStartSearch(key);return;}if(Str(t->card,L"type")==L"system.handoff"){CardAction(key,L"handoff-copy");return;}if(Str(t->card,L"type")==L"system.todo"||Str(t->card,L"type")==L"system.week"){CardAction(key,L"todo-edit",-1);return;}if(Str(t->card,L"type")==L"system.clipboard-image"){CardAction(key,L"image-copy");return;}if(Str(t->card,L"type")==L"system.storage"){CardAction(key,L"cleanup");return;}auto custom=t->card.TryLookup(L"custom");if(custom&&custom.ValueType()==JsonValueType::Object&&Str(custom.GetObject(),L"kind")==L"shortcut")CardAction(key,L"shortcut",0);return;}
    if (!t->folder.empty())
    {
        OpenFolder(key);
        return;
    }
    JsonObject r;
    Put(r, L"op", std::wstring(L"open"));
    Put(r, L"board", boardId);
    Put(r, L"key", key);
    if (!folderId.empty())
        Put(r, L"folder", folderId);
    if(app.model.desktopRuntime){
        // Input belongs to this renderer, while ShellExecute runs in the
        // adapter. Transfer that input right before opening an existing app.
        bool granted=AllowSetForegroundWindow(app.parent)!=FALSE;
        bool lowered=false;if(foregroundFolder)RetireFolderHost();else lowered=SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)!=FALSE;
        JsonObject detail;detail.Insert(L"foregroundGranted",JsonValue::CreateBooleanValue(granted));detail.Insert(L"desktopLowered",JsonValue::CreateBooleanValue(lowered));detail.Insert(L"folderOpen",JsonValue::CreateBooleanValue(!folderId.empty()));app.Telemetry(L"external-open-handoff",detail);
    }
    app.Request(r);
}
void Window::OpenFolder(std::wstring const &key)
{
    if(app.model.desktopRuntime){app.OpenFolderHost(*this,key);return;}
    OpenFolderContents(key);
}
void Window::OpenFolderContents(std::wstring const &key)
{
    auto b = app.model.Find(boardId);
    if (!b)
        return;
    auto t = std::find_if(b->tiles.begin(), b->tiles.end(), [&](auto const &v) { return v.key == key; });
    if (t == b->tiles.end() || t->folder.empty())
        return;
    long long start = Clock();
    EndFolderStyleMotion();ResetPageMotion();freshOpen = folderId.empty();
    if(interactionHover){interactionHover->Release(root);interactionHover.reset();}
    EndRename();
    folderId = t->folder;
    selected.clear();
    scrollRow = 0;
    focusKey.clear();
    Layout();
    folderMotion.IsVisible(true);
    scrim.IsVisible(!foregroundFolder);
    Draw();
    Animate(false);
    JsonObject detail;
    Put(detail, L"items", static_cast<double>(t->items.size()));
    Put(detail, L"inputToSurfaceCommitMs", Millis(start));
    Put(detail, L"scope", std::wstring(L"CPU command/EndDraw only; not input-to-present latency"));
    app.Telemetry(L"folder-open", detail);
}
void Window::Animate(bool close)
{
    FolderHostRegion(true);
    ++animationGeneration;closing=close;if(batch){batch.Completed(batchToken);batch=nullptr;}
    if(!NativeMotion(app.model,true)){ResetFolderMorph();closing=close;if(close)AnimationDone(animationGeneration);else{folderMotion.Scale({1,1,1});folderMotion.Offset({panelRect.left*dpi/96,panelRect.top*dpi/96,0});folderMotion.Opacity(1);scrim.Opacity(1);FolderHostRegion();}return;}
    if(!folderMorph){auto motion=std::make_shared<NativeFolderMorph>();if(!motion->Prepare(*this,close)){closing=close;AnimationDone(animationGeneration);return;}folderMorph=motion;panelStamp.valid=false;Draw(false);}
    closing=close;auto &c=app.graphics.compositor;batch=c.CreateScopedBatch(CompositionBatchTypes::Animation);folderMorph->Animate(*this,close);NativeInteractionMotion::Opacity(c,scrim,close?0.f:1.f,NativeFolderMorph::Duration);
    int generation=animationGeneration;auto token=providerState;batchToken=batch.Completed([token,generation](auto const&,auto const&){if(token->alive)PostMessageW(token->hwnd,AnimationMessage,generation,0);});batch.End();
}
void Window::AnimationDone(int generation)
{
    if (generation != animationGeneration || !hwnd)
        return;
    if (batch)
    {
        batch.Completed(batchToken);
        batch = nullptr;
    }
    bool finishClosing=closing;ResetFolderMorph();closing=finishClosing;
    folderMotion.StopAnimation(L"Scale");
    folderMotion.StopAnimation(L"Offset");
    folderMotion.StopAnimation(L"Opacity");
    scrim.StopAnimation(L"Opacity");
    if (closing)
    {
        ResetFolderAvoidance();
        if(interactionHover){interactionHover->Release(root);interactionHover.reset();}
        folderId.clear();
        folderGroupLayout.Clear();folderGroupRevision=-1;
        selected.clear();
        focusKey.clear();
        folderMotion.IsVisible(false);
        ReleaseNativeGlass(folderMotion,folderBackdrop);
        scrim.IsVisible(false);
        folderMotion.Opacity(0);
        ResetIconRequests();
        SetTimer(app.relay,75,15000,nullptr);
        closing = false;
        desktopStamp.valid = panelStamp.valid = false;
        if(foregroundFolder)RetireFolderHost();else Draw(); NotifySelection(); NotifyFocus();
    }
    else
    {
        folderMotion.Scale({1, 1, 1});
        folderMotion.Offset({panelRect.left * dpi / 96, panelRect.top * dpi / 96, 0});
        folderMotion.Opacity(1);
        scrim.Opacity(1);panelStamp.valid=false;Draw(false);FolderHostRegion();
    }
}
void Window::CloseFolder(bool immediate)
{
    if(!foregroundFolder&&app.model.desktopRuntime)for(auto const &view:app.windows)if(view->foregroundFolder&&view->folderDesktop==providerState)view->CloseFolder(immediate);
    if (folderId.empty())
        return;
    EndRename();
    if (immediate)
    {
        animationGeneration++;
        closing = true;
        AnimationDone(animationGeneration);
    }
    else
        Animate(true);
}
void Window::Scroll(int delta)
{
    ResetFolderMorph();ResetFolderAvoidance();
    if (folderId.empty())
        return;
    EndRename();
    int rows = (static_cast<int>(Tiles().size()) + columns - 1) / columns;
    scrollRow = std::clamp(scrollRow + delta,0,GroupedFolder()?folderGroupLayout.MaxScroll():std::max(0,rows-folderVisibleRows));
    Draw(false);
}
void Window::RefreshDesktop()
{
    JsonObject request;
    Put(request,L"op",std::wstring(L"desktop-action"));
    Put(request,L"board",boardId);
    Put(request,L"kind",std::wstring(L"refresh"));
    if(!app.Request(request))return;
    if(!pageLayer||!pageLayer.IsVisible()||sessionPaused){ResetRefreshFeedback();return;}
    if(!NativeMotion(app.model)){
        ResetRefreshFeedback();
        if(app.shell&&app.shell->authoritative)
            app.shell->Toast(app.shell->authoritative,L"桌面",-1,L"正在刷新桌面",L"",boardId);
        return;
    }

    PlayRefreshFeedback();
}
void Window::ResetRefreshFeedback(bool releaseVeil)
{
    refreshMotion.Reset();
    if(refreshVeil){
        try{refreshVeil.StopAnimation(L"Opacity");refreshVeil.Opacity(0);}catch(...){}
        if(releaseVeil){try{if(auto parent=refreshVeil.Parent())parent.Children().Remove(refreshVeil);}catch(...){}refreshVeil=nullptr;}
    }
}
void Window::PlayRefreshFeedback()
{
    if(!pageLayer||!pageLayer.IsVisible()||sessionPaused||app.stageDesktopHidden||!NativeMotion(app.model)){ResetRefreshFeedback();return;}
    auto style=NativeDesktopRefresh::ReadStyle(Str(app.model.preferences,L"desktopRefreshStyle"));
    if(style==NativeDesktopRefresh::Style::LegacyVeil){
        if(!refreshMotion.Active()||refreshMotion.target!=refreshVeil)ResetPageMotion();
        try{LegacyRefreshFeedback();}catch(winrt::hresult_error const &){ResetRefreshFeedback();}
        return;
    }
    auto board=app.model.Find(boardId);
    if(GridEditing()||!board||board->tiles.empty()){ResetRefreshFeedback();return;}
    // Refresh and page movement share pageLayer. Explicitly finish a previous
    // page transition before taking the opacity channel; new input/page motion
    // restores refresh through ResetPageMotion.
    if(!refreshMotion.Active()||refreshMotion.target!=pageLayer)ResetPageMotion();
    if(!refreshMotion.Begin(hwnd,pageLayer,1))return;
    try{NativeDesktopRefresh::Items(app.graphics.compositor,pageLayer);}
    catch(winrt::hresult_error const &){ResetRefreshFeedback();}
}
void Window::LegacyRefreshFeedback()
{
    // Retained old full-page white-veil implementation, available only through
    // the explicit low-level desktopRefreshStyle=legacy-veil preference.
    auto compositor=app.graphics.compositor;
    if(!refreshVeil){
        refreshVeil=compositor.CreateSpriteVisual();
        refreshVeil.RelativeSizeAdjustment({1,1});
        refreshVeil.Brush(compositor.CreateColorBrush({255,255,255,255}));
        refreshVeil.Opacity(0);
        pageLayer.Children().InsertAtTop(refreshVeil);
    }
    if(!refreshMotion.Begin(hwnd,refreshVeil,0))return;
    auto flash=compositor.CreateScalarKeyFrameAnimation();
    flash.Duration(std::chrono::milliseconds(180));
    flash.InsertExpressionKeyFrame(0,L"this.StartingValue");
    flash.InsertKeyFrame(.16f,.15f);
    flash.InsertKeyFrame(1,0);
    refreshVeil.StartAnimation(L"Opacity",flash);
}

void Window::Key(UINT key)
{
    if((key==VK_RETURN||key==VK_SPACE)&&!(GetKeyState(VK_CONTROL)&0x8000))if(auto tile=Find(focusKey);tile&&tile->card&&Str(tile->card,L"type")==NativeStartSearchCard::Type){BeginStartSearch(tile->key);return;}
    if((key==VK_RETURN||key==VK_SPACE)&&!(GetKeyState(VK_CONTROL)&0x8000))if(auto tile=Find(focusKey);tile&&tile->card&&Str(tile->card,L"type")==L"system.handoff"){CardAction(tile->key,L"handoff-copy");return;}
    if(folderMorph&&key!=VK_ESCAPE){ResetFolderMorph();Draw(false);}
    if(GridEditing()){GridKey(key);return;}
    if(marquee&&key==VK_ESCAPE){marquee=false;MarqueePreview();selected=marqueeBase;marqueeBase.clear();if(GetCapture()==hwnd)ReleaseCapture();Draw();NotifySelection();return;}
    KillTimer(hwnd,98);renameClickKey.clear();
    if(edit){if(key==VK_ESCAPE||key==VK_F5){EndRename();if(key==VK_ESCAPE)return;}else return;}
    bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
    if(key==VK_ESCAPE&&app.model.desktopRuntime)app.CancelCutFeedback();
    if(DrawerKey(key))return;
    if(app.model.components&&ctrl&&!shift&&key=='Z')if(auto tile=Find(focusKey);tile&&tile->card&&(Str(tile->card,L"type")==L"system.todo"||Str(tile->card,L"type")==L"system.week")){CardAction(tile->key,L"todo-undo");return;}
    if(app.model.components&&key==VK_F5){RefreshDesktop();return;}
    if(app.model.components&&key==VK_DELETE&&!selected.empty()){
        if(selected.size()>1&&std::any_of(selected.begin(),selected.end(),[](auto const &key){return key.rfind(L"item:",0)!=0;})){status=L"批量删除请选择普通文件；卡片和大文件夹请使用各自菜单。";Draw();return;}
        POINT p{};GetCursorPos(&p);NativeDesktopMenu::Open(*this,p,L"delete",shift&&std::all_of(selected.begin(),selected.end(),[](auto const &key){return key.starts_with(L"item:");}));return;
    }
    if(app.model.components&&ctrl&&!shift&&(key=='C'||key=='X'||key=='V'||key=='Z')){
        JsonObject request;Put(request,L"op",std::wstring(L"clipboard"));Put(request,L"board",boardId);Put(request,L"action",std::wstring(key=='C'?L"copy":key=='X'?L"cut":key=='Z'?L"undo":L"paste"));JsonArray keys;for(auto const &k:selected)keys.Append(Text(k));request.Insert(L"keys",keys);app.Request(request);return;
    }
    if(app.model.components&&folderId.empty()&&!ctrl&&!shift&&(key==VK_PRIOR||key==VK_NEXT||key==VK_HOME||key==VK_END||key==VK_LEFT||key==VK_RIGHT)&&app.model.Find(boardId)&&app.model.Find(boardId)->pages.size()>1){
        auto board=app.model.Find(boardId);if(board&&!board->pages.empty()){auto found=std::find(board->pages.begin(),board->pages.end(),board->pageId);int index=static_cast<int>(std::distance(board->pages.begin(),found));index=key==VK_HOME?0:key==VK_END?static_cast<int>(board->pages.size())-1:std::clamp(index+(key==VK_NEXT||key==VK_RIGHT?1:-1),0,static_cast<int>(board->pages.size())-1);JsonObject request;Put(request,L"op",std::wstring(L"page"));Put(request,L"board",boardId);Put(request,L"page",board->pages[index]);app.Request(request);}return;
    }
    if (key == VK_ESCAPE)
    {
        if (!folderId.empty())
            CloseFolder();
        else
        {
            selected.clear();focusKey.clear();
            Draw();NotifySelection();
        }
        return;
    }
    if (key == VK_F8)
    {
        Snapshot(L"manual-snapshot");
        return;
    }
    if (key == VK_F9)
    {
        ClearIcons();
        if (folderId.empty() && panel)
        {
            panel.Brush(nullptr);
            panel.Shadow(nullptr);
            panelSurface = nullptr;
        }
        app.graphics.Trim();
        Draw();
        return;
    }
    if (key == VK_F6 && !app.model.desktopRuntime)
    {
        CloseFolder(true);
        EndRename();
        auto b = std::find_if(app.model.boards.begin(), app.model.boards.end(),
                              [&](auto const &board) { return board.id == boardId; });
        if (b != app.model.boards.end())
            boardId =
                app.model.boards[(std::distance(app.model.boards.begin(), b) + 1) % app.model.boards.size()]
                    .id;
        selected.clear();
        focusKey.clear();
        ClearIcons();
        Draw();
        return;
    }
    if(app.model.components&&key==VK_RETURN&&(GetKeyState(VK_MENU)&0x8000)&&!selected.empty()){POINT p{};GetCursorPos(&p);NativeDesktopMenu::Open(*this,p,L"properties");return;}
    if (key == VK_RETURN)
    {
        if (!focusKey.empty())
            Activate(focusKey);
        return;
    }
    if (key == VK_F2)
    {
        Rename();
        return;
    }
    if (key == VK_APPS || (key == VK_F10 && shift))
    {
        POINT p{0, 0};
        if (!focusKey.empty())
        {
            auto r = Bounds(focusKey);
            p = {static_cast<LONG>(r.left * dpi / 96), static_cast<LONG>(r.bottom * dpi / 96)};
        }
        ClientToScreen(hwnd, &p);
        if(app.model.components&&shift)NativeDesktopMenu::Open(*this,p,L"native");else Menu(p);
        return;
    }
    auto const &t = Tiles();
    if (t.empty())
        return;
    if (folderId.empty() && (key == VK_LEFT || key == VK_RIGHT || key == VK_UP || key == VK_DOWN))
    {
        if (!Find(focusKey))
        {
            Select(t.front().key, ctrl, shift);
            return;
        }
        auto origin = RootBounds(focusKey);
        float ox = (origin.left + origin.right) / 2, oy = (origin.top + origin.bottom) / 2, best = 1e30f;
        std::wstring next;
        for (auto const &tile : t)
        {
            if (tile.key == focusKey)
                continue;
            auto r = RootBounds(tile.key);
            float x = (r.left + r.right) / 2 - ox, y = (r.top + r.bottom) / 2 - oy;
            bool eligible = key == VK_LEFT ? x < 0 : key == VK_RIGHT ? x > 0 : key == VK_UP ? y < 0 : y > 0;
            float score = (key == VK_LEFT || key == VK_RIGHT) ? std::abs(y) * 1000 + std::abs(x)
                                                              : std::abs(x) * 1000 + std::abs(y);
            if (eligible && score < best)
            {
                best = score;
                next = tile.key;
            }
        }
        if (!next.empty())
            Select(next, ctrl, shift);
        return;
    }
    if (ctrl && key == 'A')
    {
        selected.clear();
        for (auto const &tile : t)
            if (tile.folder.empty()&&!tile.card)
                selected.insert(tile.key);
        Draw();
        NotifySelection();
        return;
    }
    int index = -1;
    auto i = std::find_if(t.begin(), t.end(), [&](auto const &tile) { return tile.key == focusKey; });
    if (i != t.end())
        index = static_cast<int>(std::distance(t.begin(), i));
    int step = key == VK_LEFT    ? -1
               : key == VK_RIGHT ? 1
               : key == VK_UP    ? -columns
               : key == VK_DOWN  ? columns
               : key == VK_PRIOR ? -columns * 4
               : key == VK_NEXT  ? columns * 4
               : key == VK_TAB   ? (shift ? -1 : 1)
                                 : 0;
    if(index<0&&(step||key==VK_HOME||key==VK_END)){Select(key==VK_END?t.back().key:t.front().key,ctrl,shift);return;}
    if (step || key == VK_HOME || key == VK_END)
    {
        int n = key == VK_HOME  ? 0
                : key == VK_END ? static_cast<int>(t.size()) - 1
                                : std::clamp(index + step, 0, static_cast<int>(t.size()) - 1);
        Select(t[n].key, ctrl, shift);
    }
}
// The open card already has its configured variant. Only prepare the other
// choices after showing a real cover selector, outside its input/paint stack.
static bool MusicChoicesVisible(App const &app)
{
    if(!app.menus||!app.menus->visibleLevels||app.menus->levels.empty()||app.menus->style!=L"desktop")return false;
    for(auto const &row:app.menus->levels.front().values)
        if(Str(row.GetObject(),L"id")==L"media-cover")return true;
    return false;
}
static void QueueMusicChoices(App &app)
{
    constexpr unsigned all=(1u<<NativeMusicPresets.size())-1;
    if(!app.mediaArtwork||app.mediaOpticsPrepared==all||!MusicChoicesVisible(app)||NativeLowPower(app.model))return;
    auto generation=app.menus->outsideGeneration;
    if(app.pendingMusicChoices==generation)return;
    app.pendingMusicChoices=generation;
    app.QueueRenderWork();
}
static void PrepareQueuedMusicChoices(App &app)
{
    auto generation=std::exchange(app.pendingMusicChoices,std::nullopt);
    if(!generation||!app.mediaArtwork||!app.menus||app.menus->outsideGeneration!=*generation||
       !MusicChoicesVisible(app)||NativeLowPower(app.model))return;
    for(unsigned i=0;i<NativeMusicPresets.size();++i)PrepareNativeMusicVariant(app,i);
}
void Window::Menu(POINT p)
{
    if(GridEditing())return;
    if(app.model.components){NativeDesktopMenu::Open(*this,p);QueueMusicChoices(app);return;}
    HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, 1, L"打开");
    AppendMenuW(menu, MF_STRING, 2, L"重命名");
    if (!folderId.empty())AppendMenuW(menu, MF_STRING, 3, L"移出到桌面");
    int id = 100;
    std::map<int, std::wstring> targets;
    for (auto const &b : app.model.boards)
        if (b.id != boardId)
        {
            targets[id] = b.id;
            AppendMenuW(menu, MF_STRING, id++, (L"移到 " + b.name).c_str());
        }
    int command = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, p.x, p.y, 0, hwnd, nullptr);
    DestroyMenu(menu);
    if (command == 1)
        Activate(focusKey);
    else if (command == 2)
        Rename();
    else if (command == 3)
        MoveTo(boardId, true);
    else if(targets.count(command))MoveTo(targets[command]);
}
void Window::MarqueePreview(float x,float y)
{
    if(!marquee){if(marqueeVisual){root.Children().Remove(marqueeVisual);marqueeVisual=nullptr;}return;}
    float sx=pressedPoint.x*96/dpi,sy=pressedPoint.y*96/dpi;
    auto clip=folderId.empty()?D2D1::RectF(0,0,width,height):contentRect;
    D2D1_RECT_F r{Clamp(std::min(x,sx),clip.left,clip.right),Clamp(std::min(y,sy),clip.top,clip.bottom),Clamp(std::max(x,sx),clip.left,clip.right),Clamp(std::max(y,sy),clip.top,clip.bottom)};
    auto next=marqueeControl?marqueeBase:std::set<std::wstring>{};
    if(r.right-r.left>2||r.bottom-r.top>2)for(auto const &tile:Tiles()){
        auto b=Bounds(tile.key);if(IsOnscreen(tile.key)&&b.left<r.right&&b.right>r.left&&b.top<r.bottom&&b.bottom>r.top){if(marqueeControl&&marqueeBase.contains(tile.key))next.erase(tile.key);else next.insert(tile.key);}}
    if(next!=selected){selected=std::move(next);Draw();NotifySelection();}
    if(!marqueeVisual){marqueeVisual=app.graphics.compositor.CreateShapeVisual();root.Children().InsertAtTop(marqueeVisual);}
    marqueeVisual.Size({width,height});marqueeVisual.Scale({dpi/96,dpi/96,1});marqueeVisual.Shapes().Clear();
    auto geometry=app.graphics.compositor.CreateRectangleGeometry();geometry.Offset({r.left,r.top});geometry.Size({std::max(0.f,r.right-r.left),std::max(0.f,r.bottom-r.top)});
    auto shape=app.graphics.compositor.CreateSpriteShape(geometry);auto accent=Preview70Theme{Preview70Theme::systemDark}.Accent();
    auto color=Windows::UI::Color{255,static_cast<BYTE>(accent.r*255),static_cast<BYTE>(accent.g*255),static_cast<BYTE>(accent.b*255)};
    shape.StrokeBrush(app.graphics.compositor.CreateColorBrush(color));shape.StrokeThickness(1);color.A=36;shape.FillBrush(app.graphics.compositor.CreateColorBrush(color));marqueeVisual.Shapes().Append(shape);
}
LRESULT CALLBACK Window::RenameHostProc(HWND window,UINT message,WPARAM w,LPARAM l)
{
    auto self=reinterpret_cast<Window*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){self=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
    if(self){
        if(message==WM_COMMAND&&self->edit==reinterpret_cast<HWND>(l)&&HIWORD(w)==EN_CHANGE){self->ResizeRename();return 0;}
        if((message==WM_CTLCOLOREDIT||message==WM_CTLCOLORSTATIC)&&self->edit==reinterpret_cast<HWND>(l))
            return reinterpret_cast<LRESULT>(NativeInputChrome::EditBrush(reinterpret_cast<HDC>(w),self->renameDark));
        if(message==WM_ERASEBKGND){NativeInputChrome::Erase(window,reinterpret_cast<HDC>(w),self->renameDark);return 1;}
        if(message==WM_ACTIVATE){if(LOWORD(w)==WA_INACTIVE&&self->edit&&!(GetWindowLongPtrW(self->edit,GWL_STYLE)&ES_READONLY))PostMessageW(self->hwnd,WM_APP+47,self->renameGeneration,0);else if(self->edit)SetFocus(self->edit);return 0;}
        if(message==WM_CLOSE){self->EndRename();return 0;}
    }
    return DefWindowProcW(window,message,w,l);
}
void Window::Rename(std::wstring key)
{
    if(key.empty())key=focusKey;
    bool number=GridEditing()&&(key==L"grid:columns"||key==L"grid:rows");
    std::wstring editKey=key,itemFolder,targetPath,displayName;bool isFolder=false;
    if(number){if(gridBusy)return;displayName=std::to_wstring(static_cast<int>(Num(gridEdit,key==L"grid:columns"?L"columns":L"rows")));}
    else{
        auto t=Find(key);
        if(!t)if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(tile.key==key&&!tile.folder.empty()){t=&tile;break;}
        if(!t||t->card||t->isVirtual)return;
        // Copy immutable labels before drawing can replace the model snapshot.
        editKey=t->key;itemFolder=t->folder;targetPath=t->target;displayName=t->name;isFolder=t->isFolder;
    }
    EndStartSearch();EndRename();
    renameKey = editKey;
    renaming = true;
    if(!number){selected.clear();focusKey.clear();NotifySelection();}
    desktopStamp.valid = panelStamp.valid = false; Draw();
    auto initial=!number&&itemFolder.empty()&&!targetPath.empty()?std::wstring(PathFindFileNameW(targetPath.c_str())):displayName;
    renameOriginal=initial;
    bool title=!number&&!folderId.empty()&&itemFolder==folderId;
    // Create hidden at the final label anchor. Painting a full-cell EDIT first
    // leaves stale GDI/non-client borders over the Composition surface.
    static bool registered=[](){WNDCLASSEXW cls{sizeof(cls)};cls.lpfnWndProc=RenameHostProc;cls.hInstance=GetModuleHandleW(nullptr);cls.lpszClassName=L"MagicCompositionRenameHost";if(!RegisterClassExW(&cls))throw_last_error();return true;}();
    (void)registered;
    renameHost=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"MagicCompositionRenameHost",number?(key==L"grid:columns"?L"列数":L"行数"):L"重命名",WS_POPUP|WS_CLIPCHILDREN,0,0,1,1,nullptr,nullptr,GetModuleHandleW(nullptr),this);
    if(!renameHost)throw_last_error();
    renameDark=Preview70Theme::systemDark;
    NativeInputChrome::Layer(renameHost,renameDark);
    DWORD inputStyle=!number&&folderId.empty()?NativeRenameLayout::Style:
        ES_AUTOHSCROLL|(number?ES_NUMBER:0)|(title?ES_LEFT:ES_CENTER);
    edit=CreateWindowExW(0,L"EDIT",initial.c_str(),WS_CHILD|inputStyle,0,0,1,1,renameHost,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!edit){SetWindowLongPtrW(renameHost,GWLP_USERDATA,0);DestroyWindow(renameHost);renameHost=nullptr;throw_last_error();}
    float font=number?15.f:title?18.f:folderId.empty()?std::max(8.5f,(itemFolder.empty()?12.f:11.f)*RootUnit()):12.f;
    editFont = CreateFontW(-static_cast<int>(font * dpi / 96), 0, 0, 0, title?FW_SEMIBOLD:FW_NORMAL, FALSE, FALSE, FALSE,
                           DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                           DEFAULT_PITCH, NativeUiFont::Family().c_str());
    if(number)SendMessageW(edit,EM_SETLIMITTEXT,10,0);
    SendMessageW(edit, WM_SETFONT, reinterpret_cast<WPARAM>(editFont), TRUE);
    SetWindowSubclass(edit, EditProc, 1, reinterpret_cast<DWORD_PTR>(this));
    ResizeRename();ShowWindow(edit,SW_SHOW);ShowWindow(renameHost,SW_SHOWNORMAL);SetForegroundWindow(renameHost);SetFocus(edit);
    JsonObject opened;opened.Insert(L"folderTitle",JsonValue::CreateBooleanValue(title));opened.Insert(L"focusAcquired",JsonValue::CreateBooleanValue(GetFocus()==edit));app.Telemetry(L"rename-editor-opened",opened);
    SendMessageW(edit, EM_SETSEL, 0, NativeRenameLayout::SelectionEnd(initial,!targetPath.empty()&&!isFolder));
}
void Window::SaveRename()
{
    if(!edit||(GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY))return;
    // A focus-loss commit can be queued before IME end-composition. Defer it
    // until that notification instead of silently discarding the only commit.
    if(composing){renameCommitPending=true;return;}
    HIMC context = ImmGetContext(edit);
    bool composition = context && ImmGetCompositionStringW(context, GCS_COMPSTR, nullptr, 0) > 0;
    if (context)
        ImmReleaseContext(edit, context);
    if(composition){renameCommitPending=true;return;}
    if(GridNumberEditing()){
        int size=GetWindowTextLengthW(edit);std::wstring value(size+1,L'\0');GetWindowTextW(edit,value.data(),size+1);value.resize(size);
        auto count=NativeGridCount::Parse(value);
        if(!count){gridError=L"请输入正整数。";desktopStamp.valid=false;Draw();SetFocus(edit);return;}
        auto field=renameKey==L"grid:columns"?L"columns":L"rows";
        Put(gridEdit,field,*count);EndRename();gridError.clear();GridRequest(L"update");return;
    }
    int size = GetWindowTextLengthW(edit);
    if (size < 1 || size > 200)
    {
        status = L"名称长度应为 1–200 个字符";
        SetForegroundWindow(renameHost);SetFocus(edit);Draw();
        return;
    }
    std::wstring text(size + 1, L'\0');
    GetWindowTextW(edit, text.data(), size + 1);
    text.resize(size);
    if(text==renameOriginal){EndRename();return;}
    JsonObject r;
    Put(r, L"op", std::wstring(L"rename"));
    Put(r, L"board", boardId);
    Put(r, L"key", renameKey);
    Put(r, L"name", text);
    if (!folderId.empty())
        Put(r, L"folder", folderId);
    SendMessageW(edit, EM_SETREADONLY, TRUE, 0);
    int generation = renameGeneration;
    JsonObject submitted;Put(submitted,L"nameLength",static_cast<double>(size));app.Telemetry(L"rename-submitted",submitted);
    app.Request(r, [state=providerState, generation](JsonObject const &response) {
        auto self=Live(state);
        if (!self||self->folderHostRetiring||generation != self->renameGeneration)
            return;
        JsonObject receipt;receipt.Insert(L"ok",JsonValue::CreateBooleanValue(Bool(response,L"ok")));self->app.Telemetry(L"rename-replied",receipt);
        if (Bool(response, L"ok"))
        {
            auto result = response.GetNamedObject(L"result");
            auto key = Str(result, L"key");
            bool title=!self->folderId.empty()&&self->renameKey==L"folder:"+self->folderId;
            self->EndRename();
            if(title){self->Draw();return;}
            self->selected.clear();
            self->selected.insert(key);
            self->Focus(key);
        }
        else if (self->edit)
        {
            SendMessageW(self->edit, EM_SETREADONLY, FALSE, 0);
            SetForegroundWindow(self->renameHost);SetFocus(self->edit);
        }
    });
}
void Window::ResizeRename()
{
    if(!edit)return; auto r=RenameBounds();if(r.right<=r.left||r.bottom<=r.top)return;
    int n=GetWindowTextLengthW(edit);std::wstring value(n+1,L'\0');GetWindowTextW(edit,value.data(),n+1);
    HDC dc=GetDC(edit);auto old=SelectObject(dc,editFont);SIZE size{};GetTextExtentPoint32W(dc,value.c_str(),n,&size);SelectObject(dc,old);ReleaseDC(edit,dc);
    int padding=std::max(1,static_cast<int>(std::lround(5*dpi/96)));
    auto margins=SendMessageW(edit,EM_GETMARGINS,0,0);
    int cap=std::max(24,static_cast<int>(std::min(240.f,r.right-r.left)*dpi/96));
    int textWidth=static_cast<int>(size.cx)+LOWORD(margins)+HIWORD(margins)+2*padding+2;
    int w=std::clamp(textWidth,std::min(cap,static_cast<int>(40*dpi/96)),cap);
    auto tile=RenameItem();bool title=tile&&!folderId.empty()&&tile->folder==folderId;
    POINT anchor{title?static_cast<int>(r.left*dpi/96):static_cast<int>((r.left+r.right)*dpi/192)-w/2,static_cast<int>((r.top-2)*dpi/96)};
    int h=static_cast<int>(std::max(24.f,r.bottom-r.top+4)*dpi/96);
    const bool wrap=(GetWindowLongPtrW(edit,GWL_STYLE)&ES_MULTILINE)!=0;
    int lineHeight=std::max(1,NativeInputChrome::LineHeight(edit));
    if(wrap){
        RECT work{};GetClientRect(hwnd,&work);
        POINT origin{};if(!ClientToScreen(hwnd,&origin))return;
        MONITORINFO monitor{sizeof(monitor)};
        if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&monitor)){
            RECT clipped{};OffsetRect(&monitor.rcWork,-origin.x,-origin.y);
            if(IntersectRect(&clipped,&work,&monitor.rcWork))work=clipped;
        }
        if(work.right<=work.left||work.bottom<=work.top)return;
        auto px=[&](float v){return std::lround(v*dpi/96);};
        RECT label{px(r.left),anchor.y,px(r.right),anchor.y+h};
        std::vector<RECT> neighbors;
        if(auto board=app.model.Find(boardId)){
            neighbors.reserve(board->positions.size());
            for(auto const &[key,slot]:board->positions){
                if(key==renameKey)continue;
                auto box=NativeDesktopPlacement::Cell(*board,slot);
                neighbors.push_back({px(box.left),px(box.top),px(box.right),px(box.bottom)});
            }
        }
        auto box=NativeRenameLayout::Fit(edit,label,work,textWidth,lineHeight,padding,neighbors);
        anchor={box.left,box.top};w=box.right-box.left;h=box.bottom-box.top;
    }
    POINT screen=anchor;
    if(!ClientToScreen(hwnd,&screen))return;
    RECT current{};GetWindowRect(renameHost,&current);
    bool resized=current.right-current.left!=w||current.bottom-current.top!=h;
    if(resized||current.left!=screen.x||current.top!=screen.y){
        int line=std::clamp(lineHeight+2,1,h);
        if(wrap&&SendMessageW(edit,EM_GETLINECOUNT,0,0)>1)line=std::max(1,h-2*padding);
        SetWindowPos(renameHost,nullptr,screen.x,screen.y,w,h,SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
        SetWindowPos(edit,nullptr,padding,(h-line)/2,std::max(1,w-2*padding),line,
            SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOCOPYBITS);
    }
    if(wrap){
        int first=static_cast<int>(SendMessageW(edit,EM_GETFIRSTVISIBLELINE,0,0));
        if(first>0&&SendMessageW(edit,EM_GETLINECOUNT,0,0)*lineHeight<=h-2*padding)
            SendMessageW(edit,EM_LINESCROLL,0,-first);
    }
    try{
        auto &g=app.graphics;
        if(!renameChrome){
            renameChrome=g.compositor.CreateSpriteVisual();
            root.Children().InsertAtTop(renameChrome);
            resized=true;
        }
        if(resized){
            auto plate=g.composition.CreateDrawingSurface({static_cast<float>(w),static_cast<float>(h)},
                Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
            auto drawing=plate.as<abiComposition::ICompositionDrawingSurfaceInterop>();
            com_ptr<ID2D1DeviceContext> dc;POINT offset{};
            check_hresult(drawing->BeginDraw(nullptr,__uuidof(ID2D1DeviceContext),dc.put_void(),&offset));
            try{
                dc->SetDpi(dpi,dpi);
                dc->SetTransform(D2D1::Matrix3x2F::Translation(offset.x*96/dpi,offset.y*96/dpi));
                dc->Clear(D2D1::ColorF(0,0));
                NativePaint p(dc.get(),g,renameDark);
                D2D1_RECT_F box{0,0,w*96/dpi,h*96/dpi};
                // The wallpaper can be any color. Give the groove the same tint
                // that its parent panel would supply to the other input fields.
                p.Fill(box,p.theme.Material(NativeMaterial::Panel,true),NativeMetrics::ControlRadius);
                NativeInputChrome::Paint(p,box,NativeMetrics::ControlRadius,true);
            }catch(...){drawing->EndDraw();throw;}
            check_hresult(drawing->EndDraw());
            renameChrome.Size({static_cast<float>(w),static_cast<float>(h)});
            renameChrome.Brush(g.compositor.CreateSurfaceBrush(plate));
        }
        renameChrome.Offset({static_cast<float>(anchor.x),static_cast<float>(anchor.y),0});
    }catch(...){
        // A graphics reset must not interrupt native editing or lose the name.
        auto style=GetWindowLongPtrW(renameHost,GWL_EXSTYLE);
        SetWindowLongPtrW(renameHost,GWL_EXSTYLE,style&~WS_EX_LAYERED);
        RedrawWindow(renameHost,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN);
    }
}
void Window::EndRename()
{
    bool hadEdit=edit!=nullptr,ownedFocus=edit&&GetFocus()==edit;
    if(GridNumberEditing())gridError.clear();
    renameGeneration++;
    if (edit)
    {
        auto old=std::exchange(edit,nullptr);ShowWindow(old,SW_HIDE);
        RemoveWindowSubclass(old, EditProc, 1);
        DestroyWindow(old);
    }
    if(renameHost){auto host=std::exchange(renameHost,nullptr);SetWindowLongPtrW(host,GWLP_USERDATA,0);ShowWindow(host,SW_HIDE);DestroyWindow(host);}
    if (editFont)
    {
        DeleteObject(editFont);
        editFont = nullptr;
    }
    if(renameChrome&&renameChrome.Parent())renameChrome.Parent().Children().Remove(renameChrome);
    renameChrome=nullptr;
    renaming = false;
    composing = false;renameCommitPending=false;
    renameKey.clear();renameOriginal.clear();
    if (hwnd&&hadEdit){if(ownedFocus)SetFocus(hwnd);desktopStamp.valid=panelStamp.valid=false;InvalidateRect(hwnd,nullptr,FALSE);Draw();}
}
LRESULT CALLBACK Window::EditProc(HWND edit, UINT m, WPARAM w, LPARAM l, UINT_PTR, DWORD_PTR data)
{
    auto self = reinterpret_cast<Window *>(data);
    if(m==WM_ERASEBKGND){NativeInputChrome::Erase(edit,reinterpret_cast<HDC>(w),self->renameDark);return 1;}
    if (m == WM_IME_STARTCOMPOSITION)
        self->composing = true;
    else if (m == WM_IME_ENDCOMPOSITION)
    {self->composing=false;if(self->renameCommitPending||GetFocus()!=edit){self->renameCommitPending=false;PostMessageW(self->hwnd,WM_APP+47,self->renameGeneration,0);}}
    else if (m == WM_GETDLGCODE)
        return DLGC_WANTALLKEYS;
    else if(m==WM_KILLFOCUS&&!(GetWindowLongPtrW(edit,GWL_STYLE)&ES_READONLY))PostMessageW(self->hwnd,WM_APP+47,self->renameGeneration,0);
    else if (m == WM_KEYDOWN && !self->composing)
    {
        if (w == VK_RETURN)
        {
            self->SaveRename();
            return 0;
        }
        if (w == VK_ESCAPE){self->EndRename();return 0;}
        if(w==VK_F5){self->EndRename();self->Key(VK_F5);return 0;}
    }
    // TranslateMessage can queue the character before VK_RETURN commits.
    const bool input=m==WM_CHAR||m==WM_PASTE||m==WM_CUT||m==WM_UNDO;
    const bool wrapped=input&&(GetWindowLongPtrW(edit,GWL_STYLE)&ES_MULTILINE)!=0;
    if(wrapped&&m==WM_CHAR&&(w==VK_RETURN||w==L'\n')&&!self->composing)return 0;
    auto result=DefSubclassProc(edit,m,w,l);
    // EN_CHANGE covers interactive edits. Multiline EDIT omits it for WM_SETTEXT.
    if(self->edit==edit&&(m==WM_SETTEXT||(input&&!wrapped)))self->ResizeRename();
    return result;
}
JsonObject Window::DragPayload(std::wstring const &key)
{
    JsonObject out;
    Put(out, L"session", app.model.session);
    Put(out, L"revision", static_cast<double>(app.model.revision));
    Put(out, L"board", boardId);
    Put(out, L"anchor", key);
    if (!folderId.empty())
        Put(out, L"folder", folderId);
    else
        out.Insert(L"folder", JsonValue::CreateNullValue());
    JsonArray keys;
    if(Find(key)){
        // Selection is already scoped to this desktop or open folder. Keep
        // every root tile, including differently sized folders and cards.
        // A visual capture budget must never truncate the business selection.
        if(selected.contains(key))for(auto const &value:selected){
            if(Find(value))keys.Append(Text(value));
        }else keys.Append(Text(key));
    }
    out.Insert(L"keys", keys);
    JsonArray places;if(auto board=app.model.Find(boardId))for(auto const &key:keys){auto k=std::wstring(key.GetString());if(auto found=board->positions.find(k);found!=board->positions.end()){auto p=found->second;JsonObject row;Put(row,L"key",k);Put(row,L"x",static_cast<double>(p.x));Put(row,L"y",static_cast<double>(p.y));Put(row,L"w",static_cast<double>(p.w));Put(row,L"h",static_cast<double>(p.h));places.Append(row);}}out.Insert(L"placements",places);
    return out;
}
std::vector<std::wstring> Window::DragFiles(JsonObject const &payload)
{
    std::vector<std::wstring> paths;auto members=payload.GetNamedArray(L"keys");
    if(members.Size()<1||members.Size()>256)return paths;
    for(auto const &value:members){
        if(value.ValueType()!=JsonValueType::String)return {};
        auto key=std::wstring(value.GetString());auto tile=Find(key);
        // CF_HDROP describes the complete gesture. Advertising only the files
        // from a mixed selection would silently discard its folders/cards.
        if(!key.starts_with(L"item:")||!tile||tile->card||!tile->folder.empty()||tile->isVirtual||tile->target.empty())return {};
        paths.push_back(tile->target);
    }
    return paths;
}
void Window::CancelCardPress(bool redraw)
{
    if(!cardPressGesture||dragging)return;
    cardPressGesture=false;
    activityButton.clear();
    ++app.inputEpoch; // A cancelled pending prepare reply cannot take over.
    pressed=false;renameClick=false;
    EndPressLift(false,redraw);
    if(GetCapture()==hwnd)ReleaseCapture();
    if(redraw)SyncFileSelectionScene();
}
void Window::StartPressLift(std::wstring const &key)
{
    if(!hwnd||pressLift||!folderId.empty()||pendingDragKeys.contains(key)||!selected.contains(key)||!NativeMotion(app.model))return;
    try{
        auto payload=DragPayload(key);
        auto members=payload.GetNamedArray(L"keys");
        if(!members.Size()||members.Size()>16)return;
        auto anchor=Bounds(key);
        Put(payload,L"grabX",pressedPoint.x*96.0/dpi-anchor.left);
        Put(payload,L"grabY",pressedPoint.y*96.0/dpi-anchor.top);
        POINT start=pressedPoint;
        if(!ClientToScreen(hwnd,&start))return;
        if(cardPressGesture){POINT pointer{};if(GetCursorPos(&pointer))start=pointer;}
        auto lift=std::make_unique<TrialDragImage>(*this,payload,start);
        if(!lift->Surface()||!lift->Captured(key))return;
        pressLift=std::move(lift);
        for(auto const &member:members){
            std::wstring id(member.GetString());
            if(pressLift->Captured(id))pressLiftKeys.insert(std::move(id));
        }
        // A fresh source owns these pixels; a previous landing must not
        // keep drawing the same card while this lift follows the pointer.
        if(std::any_of(pressLiftKeys.begin(),pressLiftKeys.end(),[&](auto const &id){return DropMotionOwns(id);}))ClearDropMotion();
        desktopStamp.valid=false;
        NativeDropFeedbackPaint(*this,L"press-lift-paint");
    }catch(...){EndPressLift(false);NativeOleFailure(app,L"press-lift",E_FAIL);}
}
void Window::EndPressLift(bool animate,bool redraw)
{
    if(hwnd)KillTimer(hwnd,PressLiftTimer);
    pressLiftPreparing=false;
    if(!pressLift)return;
    if(animate&&hwnd&&NativeMotion(app.model)&&SetTimer(hwnd,PressLiftTimer,TrialDragImage::ReturnMs+16,nullptr)){
        pressLift->ReturnToOrigin();
        return;
    }
    if(redraw&&hwnd&&NativeRenderScope::busy&&SetTimer(hwnd,PressLiftTimer,16,nullptr))return;
    auto previous=std::move(pressLift);
    pressLiftKeys.clear();
    desktopStamp.valid=panelStamp.valid=false;
    if(redraw){
        NativeDropFeedbackPaint(*this,L"press-lift-release");
        try{previous->RetireAfterHandoff();}catch(...){NativeOleFailure(app,L"press-lift-handoff",E_FAIL);}
    }
}
void Window::BeginDrag(std::wstring const &key)
{
    ResetPageMotion();
    if (dragging || pendingDragKeys.contains(key) || !Find(key)){
        CancelCardPress();
        EndPressLift();
        return;
    }
    if (!selected.count(key))
        Select(key);
    auto payload = DragPayload(key);auto anchorRect=Bounds(key);
    Put(payload,L"grabX",static_cast<double>(pressedPoint.x*96/dpi-anchorRect.left));Put(payload,L"grabY",static_cast<double>(pressedPoint.y*96/dpi-anchorRect.top));
    auto files=DragFiles(payload);
    JsonObject r;Put(r,L"op",std::wstring(L"prepareOutbound"));r.Insert(L"drag",payload);
    auto owner=providerState;
    auto gesture=app.inputEpoch;
    auto board=app.model.Find(boardId);std::wstring page=board?board->pageId:L"";
    const bool queued=app.Request(r,[owner,payload,files,gesture,page](JsonObject const &response){
        auto window=Live(owner);
        if(!window)return;
        auto &runtime=window->app;
        const bool sameGesture=runtime.inputEpoch==gesture;
        auto board=runtime.model.Find(window->boardId);
        auto keys=payload.GetNamedArray(L"keys");
        const bool current=sameGesture&&window->boardId==Str(payload,L"board")&&board&&board->pageId==page&&
            runtime.model.session==Str(payload,L"session")&&window->folderId==Str(payload,L"folder")&&
            std::all_of(keys.begin(),keys.end(),[&](auto const &key){return window->Find(std::wstring(key.GetString()))!=nullptr;});
        if(!Bool(response,L"ok")){if(sameGesture){window->CancelCardPress();window->EndPressLift();}return;}
        auto result=response.GetNamedObject(L"result");auto intents=result.GetNamedArray(L"intents");
        auto lease=Str(result,L"lease");Put(payload,L"lease",lease);Put(payload,L"page",Str(result,L"page"));
        try{
            if(current&&(GetAsyncKeyState(VK_LBUTTON)&0x8000)){
                window->cardPressGesture=false; // OLE now owns cancellation.
                runtime.activeDragLease=lease;
                OleDrag(*window,payload,files);
            }else if(sameGesture){window->CancelCardPress();window->EndPressLift(current);}
        }catch(...){if(auto source=Live(owner))source->EndPressLift();JsonObject notice;Put(notice,L"type",std::wstring(L"card-notice"));Put(notice,L"title",std::wstring(L"文件拖放"));Put(notice,L"text",std::wstring(L"Windows 未完成此次拖放，正在核对实际文件状态；未移动的项目保留原位。"));runtime.Packet(to_string(notice.Stringify()));}
        if(runtime.activeDragLease==lease)runtime.activeDragLease.clear();
        // The source HWND may close during OLE's nested message loop. The
        // backend lease still needs its own completion even without that HWND.
        if(!runtime.stopping){JsonObject finish;Put(finish,L"op",std::wstring(L"finishOutbound"));Put(finish,L"board",Str(payload,L"board"));Put(finish,L"lease",lease);finish.Insert(L"intents",intents);runtime.Request(finish);}
    });
    if(!queued)CancelCardPress();
}
bool Window::AcceptDrag(JsonObject const &drag)
{
    if(foregroundFolder&&(closing||!FolderHostValid()))return false;
    if(GridEditing())return false;
    if(app.activeDragLease.empty())ResetPageMotion();
    return Str(drag, L"session") == app.model.session &&
           (static_cast<long long>(Num(drag,L"revision"))==app.model.revision||(!app.activeDragLease.empty()&&Str(drag,L"lease")==app.activeDragLease));
}
Tile const *Window::DropTarget(float x,float y)
{
    // A closing folder remains alive only for rendering. Drop hit testing must
    // already use desktop covers, even before its compositor batch completes.
    if(FolderDropOpen())return Find(Hit(x,y));
    if(auto board=app.model.Find(boardId))for(auto const &tile:board->tiles)if(Inside(RootSurfaceBounds(tile.key),x,y)||tile.HasFolderCaption()&&Inside(NameBounds(tile,RootBounds(tile.key),false,RootUnit()),x,y))return &tile;
    return nullptr;
}
static bool FileDrag(JsonObject const &drag)
{
    auto keys=drag.GetNamedArray(L"keys",JsonArray{});
    return keys.Size()&&std::all_of(keys.begin(),keys.end(),[](auto const &key){
        return key.ValueType()==JsonValueType::String&&std::wstring_view(key.GetString()).starts_with(L"item:");
    });
}
Tile const *Window::DropContainerTarget(JsonObject const &drag,float x,float y)
{
    if(!FileDrag(drag))return nullptr;
    auto hit=DropTarget(x,y);
    auto members=drag.GetNamedArray(L"keys");
    if(!hit||hit->card||std::any_of(members.begin(),members.end(),
        [&](auto const &key){return std::wstring_view(key.GetString())==hit->key;}))return nullptr;
    return !hit->folder.empty()||hit->isFolder||hit->target.find(L"645FF040")!=std::wstring::npos?hit:nullptr;
}
std::optional<std::wstring> Window::ExternalDropFolder(float x,float y)
{
    if(FolderDropOpen())return Inside(contentRect,x,y)?std::optional(folderId):std::nullopt;
    auto hit=DropTarget(x,y);
    if(hit&&!hit->folder.empty())return hit->folder;
    if(hit&&!hit->target.empty()&&_wcsicmp(std::filesystem::path(hit->target).extension().c_str(),L".lnk")==0)return std::nullopt;
    return std::wstring{};
}
void Window::DragPreview(bool outside)
{
    if(dragOutPreview==outside)return;
    dragOutPreview=outside;
    if(outside&&!folderId.empty()&&!closing){ResetFolderAvoidance();CloseFolder();}
    // DragLeave / Drop / cancellation clear only the gesture flag. They never
    // reopen the panel or interrupt a shrink already in flight.
}
std::wstring Window::DropFolder(JsonObject const &drag,float x,float y)
{
    if(FolderDropOpen()&&Inside(panelRect,x,y))return folderId;
    auto tile=DropContainerTarget(drag,x,y);
    return tile?tile->folder:L"";
}
bool Window::CanDrop(JsonObject const &drag,float x,float y,bool forecast)
{
    if(foregroundFolder&&(closing||!FolderHostValid()))return false;
    if(GridEditing())return false;
    if (DropScope(FolderDropOpen(), panelRect, x, y) == FolderDropScope::Desktop){
        auto board=app.model.Find(boardId);if(!board)return false;
        if(DropContainerTarget(drag,x,y))return true;
        auto places=DropPlaces(drag,x,y,forecast);if(places.empty())return false;
        std::set<std::wstring> ignored;if(Str(drag,L"board")==boardId&&Str(drag,L"folder").empty()&&(Str(drag,L"page").empty()||Str(drag,L"page")==board->pageId))for(auto const &k:drag.GetNamedArray(L"keys"))ignored.insert(std::wstring(k.GetString()));
        for(auto const &p:places){if(p.x<0||p.y<0||static_cast<long long>(p.x)+p.w>board->gridColumns||static_cast<long long>(p.y)+p.h>board->gridRows)return false;
            for(auto const &[key,q]:board->positions)if(!ignored.contains(key)&&static_cast<long long>(p.x)<static_cast<long long>(q.x)+q.w&&static_cast<long long>(p.x)+p.w>q.x&&static_cast<long long>(p.y)<static_cast<long long>(q.y)+q.h&&static_cast<long long>(p.y)+p.h>q.y)return false;}
        return true;
    }
    if (!Inside(contentRect, x, y))return false;
    if (Str(drag,L"board")==boardId&&Str(drag,L"folder")==folderId)return !Tiles().empty();
    return FileDrag(drag);
}
std::vector<Place> Window::DropPlaces(JsonObject const &drag,float x,float y,bool forecast)
{
    auto destination=app.model.Find(boardId),source=app.model.Find(Str(drag,L"board"));
    if(!destination||!source)return {};
    auto keys=drag.GetNamedArray(L"keys");
    if(keys.Size()<1||keys.Size()>256)return {};
    std::vector<Place> places;
    auto anchor=Str(drag,L"anchor");
    Place origin{};
    bool fromFolder=!Str(drag,L"folder").empty();
    int cols=std::max(1,std::min({4,destination->gridColumns,static_cast<int>(std::ceil(std::sqrt(keys.Size())))}));
    for(UINT i=0;i<keys.Size();++i){
        auto key=std::wstring(keys.GetAt(i).GetString());
        Place p{};
        if(fromFolder){p.x=i%cols;p.y=i/cols;}
        else {
            // The source page may have changed during dwell navigation. Keep
            // the geometry captured at drag start, just like the adapter lease.
            bool found=false;
            if(auto captured=drag.TryLookup(L"placements");captured&&captured.ValueType()==JsonValueType::Array){
                for(auto const &v:captured.GetArray()){
                    auto row=v.GetObject();
                    if(Str(row,L"key")!=key)continue;
                    p={static_cast<int>(Num(row,L"x")),static_cast<int>(Num(row,L"y")),
                       static_cast<int>(Num(row,L"w",1)),static_cast<int>(Num(row,L"h",1))};
                    found=true;break;
                }
            }
            if(!found){
                auto it=source->positions.find(key);
                if(it==source->positions.end())return {};
                p=it->second;
            }
        }
        places.push_back(p);
        if(key==anchor)origin=p;
    }
    float2 point{x-static_cast<float>(Num(drag,L"grabX")),y-static_cast<float>(Num(drag,L"grabY"))};
    const NativeDesktopPlacement::Pointer idle;
    auto const &pointer=dropPointer.page==destination->pageId?dropPointer:idle;
    auto candidate=pointer.Predict(point,*destination,origin,GetTickCount64(),forecast);
    int cx=candidate.x,cy=candidate.y;
    // Reuse one resolved plan for preview, eligibility and commit within this grid cell.
    auto stamp=std::to_wstring(app.model.revision)+L":"+boardId+L":"+destination->pageId+L":"+std::to_wstring(destination->gridColumns)+L":"+std::to_wstring(destination->gridRows)+L":"+std::to_wstring(cx)+L":"+std::to_wstring(cy)+L":"+std::wstring(drag.Stringify());
    if(stamp==dropPlanStamp)return dropPlanPlaces;
    dropPlanStamp=stamp;dropPlanPlaces.clear();
    int columns=destination->gridColumns,rows=destination->gridRows;
    std::set<std::wstring> ignored;
    if(Str(drag,L"board")==boardId&&!fromFolder&&(Str(drag,L"page").empty()||Str(drag,L"page")==destination->pageId))
        for(auto const &key:keys)ignored.insert(std::wstring(key.GetString()));
    std::vector<MagicSparseGrid::Rect> members,occupied;
    for(auto p:places)members.push_back({static_cast<long long>(p.x)-origin.x,static_cast<long long>(p.y)-origin.y,p.w,p.h});
    for(auto const &[key,q]:destination->positions)if(!ignored.contains(key))occupied.push_back({q.x,q.y,q.w,q.h});
    auto resolved=MagicSparseGrid::Find(columns,rows,std::move(members),occupied,cx,cy,true);
    if(!resolved)return {};
    int ax=resolved->x,ay=resolved->y;
    for(auto &p:places){p.x=static_cast<int>(static_cast<long long>(p.x)+ax-origin.x);p.y=static_cast<int>(static_cast<long long>(p.y)+ay-origin.y);}
    dropPlanPlaces=places;
    return places;
}
void Window::Drop(JsonObject const &drag, POINTL point, DWORD *effect, DWORD keys,DWORD offered)
{
    POINT p{point.x, point.y};
    ScreenToClient(hwnd, &p);
    float x = p.x * 96 / dpi, y = p.y * 96 / dpi;
    uint64_t settleSerial=0;
    auto image=app.dragImage?app.dragImage->get():nullptr;
    // Drop may carry a newer pointer position than the last DragOver.
    if(FolderDropOpen()&&DropScope(true,panelRect,x,y)==FolderDropScope::Desktop)DragPreview(true);
    if(!CanDrop(drag,x,y,false))return;
    bool inside = DropScope(FolderDropOpen(), panelRect, x, y) == FolderDropScope::Folder;
    auto destination=DropFolder(drag,x,y);
    bool fileFolder=app.model.desktopRuntime&&FileDrag(drag)&&!destination.empty();
    DWORD selectedEffect=fileFolder?NativeFolderDragEffect(*this,drag,destination,keys,offered):(offered&DROPEFFECT_MOVE);
    if(!selectedEffect)return;
    if(fileFolder&&(!NativeOrdinaryDragFiles(*this,drag)||!selectedEffect))return;
    bool sameFolder = inside&&NativeFolderReorderContext(*this,drag,destination)&&selectedEffect==DROPEFFECT_MOVE;
    JsonObject r;
    r.Insert(L"drag", drag);
    r.Insert(L"control",JsonValue::CreateBooleanValue((keys&MK_CONTROL)!=0));
    r.Insert(L"shift",JsonValue::CreateBooleanValue((keys&MK_SHIFT)!=0));
    Put(r,L"allowedEffects",static_cast<double>(offered&(DROPEFFECT_COPY|DROPEFFECT_MOVE)));
    if(app.model.desktopRuntime&&!FolderDropOpen()){
        auto target=DropContainerTarget(drag,x,y);
        if(target&&target->folder.empty()){
            Put(r,L"op",std::wstring(L"physical-drop"));Put(r,L"board",boardId);Put(r,L"target",target->key);
            if(image&&image->AwaitingLanding())image->Hide();
            CommitDrop(r,drag,false);*effect=DROPEFFECT_MOVE;return;
        }
    }
    if (sameFolder)
    {
        Put(r, L"op", std::wstring(L"reorder"));
        std::set<std::wstring> keys;for(auto const &key:drag.GetNamedArray(L"keys"))keys.insert(std::wstring(key.GetString()));auto plan=NativeFolderPlan::Build(Tiles(),keys,Str(drag,L"anchor"),FolderDropIndex(drag,x,y));if(plan.insertion<0)return;
        Put(r,L"target",Tiles()[plan.nearest].key);Put(r,L"insertionIndex",static_cast<double>(plan.insertion));folderPreviewCommitted=folderPreviewActive;
    }
    else
    {
        Put(r, L"op", std::wstring(L"move"));
        Put(r, L"destination", boardId);
        if (!destination.empty())
            Put(r, L"destinationFolder", destination);
        if(destination.empty()){
            auto plan=DropPlaces(drag,x,y,false);
            auto members=drag.GetNamedArray(L"keys");
            if(plan.size()!=members.Size())return;
            for(UINT i=0;i<members.Size();++i)if(std::wstring(members.GetAt(i).GetString())==Str(drag,L"anchor")){
                Put(r,L"x",static_cast<double>(plan[i].x));Put(r,L"y",static_cast<double>(plan[i].y));break;
            }
            try{
                if(dropGuideVisible)DropPreview(&drag,x,y,true,false);
                settleSerial=StartDropMotion(drag,plan,x,y);
            }catch(...){ClearDropMotion();}
            if(ReturnsToDropOrigin(drag,plan)){
                if(settleSerial)FinishDropMotion(settleSerial,true);
                else if(image)image->HoldUntilSourceRestored();
                *effect=DROPEFFECT_MOVE;
                return;
            }
        }
    }
    bool leaving = !folderId.empty() && !inside;
    if(image&&image->AwaitingLanding())image->Hide();
    // Our authenticated native source never deletes from its returned effect.
    // Keep this existing asynchronous layout feedback path; the broker owns the
    // Shell transaction and serializes finishOutbound behind its real receipt.
    CommitDrop(r,drag,leaving,settleSerial);
    *effect = selectedEffect;
}
void Window::CommitDrop(JsonObject const &r,JsonObject const &drag,bool leaving,uint64_t settleSerial)
{
    auto owner = providerState;
    std::shared_ptr<ProviderState> sourceState;
    std::set<std::wstring> pending;for(auto const &k:drag.GetNamedArray(L"keys"))pending.insert(std::wstring(k.GetString()));
    long long feedbackBegin=Clock();double feedbackMs=0;
    for(auto const &source:app.windows)if(source->boardId==Str(drag,L"board")&&source->folderId==Str(drag,L"folder")){sourceState=source->providerState;source->pendingDragKeys.insert(pending.begin(),pending.end());source->desktopStamp.valid=source->panelStamp.valid=false;NativeDropFeedbackPaint(*source,L"drop-feedback-paint");feedbackMs=Millis(feedbackBegin);break;}
    try{app.Request(r, [owner, leaving,sourceState,pending,feedbackMs,feedbackBegin,settleSerial](JsonObject const &response) {
        if(auto window=Live(owner);window&&settleSerial)window->FinishDropMotion(settleSerial,Bool(response,L"ok"));
        if(auto source=Live(sourceState)){NativeDropFeedbackEnd(sourceState,pending,!Bool(response,L"ok")||source->folderPreviewRevision!=source->app.model.revision);JsonObject timing;Put(timing,L"feedbackDrawMs",feedbackMs);Put(timing,L"replyAfterFeedbackMs",Millis(feedbackBegin)-feedbackMs);timing.Insert(L"accepted",JsonValue::CreateBooleanValue(Bool(response,L"ok")));source->app.Telemetry(L"drop-feedback-completed",timing);}
        if (auto window = Live(owner); window && leaving && Bool(response, L"ok"))
        {
            try{if(!window->closing)window->CloseFolder();}catch(...){NativeOleFailure(window->app,L"drop-feedback-folder-close",E_FAIL);}
            NativeDropFeedbackPaint(*window,L"drop-feedback-target-paint");
        }
    });}catch(...){if(settleSerial)FinishDropMotion(settleSerial,false);NativeDropFeedbackEnd(sourceState,pending,true);throw;}
}
void Window::MoveTo(std::wstring const &destination, bool)
{
    if (focusKey.empty())
        return;
    if (!selected.count(focusKey))
        Select(focusKey);
    JsonObject r;
    Put(r, L"op", std::wstring(L"moveAuto"));
    r.Insert(L"drag", DragPayload(focusKey));
    Put(r, L"destination", destination);
    app.Request(r);
}
void Window::Snapshot(std::wstring const &phase)
{
    auto d = app.graphics.Metrics();
    Put(d, L"board", boardId);
    Put(d, L"folder", folderId);
    Put(d, L"items", static_cast<double>(Tiles().size()));
    if(auto board=app.model.Find(boardId))Put(d,L"cardCount",static_cast<double>(std::count_if(board->tiles.begin(),board->tiles.end(),[](auto const &tile){return static_cast<bool>(tile.card);})));
    Put(d, L"dpi", dpi);
    Put(d, L"clientWidthDip", width);
    Put(d, L"clientHeightDip", height);
    Put(d, L"redraws", static_cast<double>(redraws));
    Put(d, L"drawnTiles", static_cast<double>(drawnTiles));
    Put(d, L"rootRedraws", static_cast<double>(rootRedraws));
    Put(d, L"panelRedraws", static_cast<double>(panelRedraws));
    Put(d,L"cardRedraws",static_cast<double>(cardRedraws));Put(d,L"cardUpdatePixels",static_cast<double>(cardUpdatePixels));
    Put(d, L"textFormatCount", static_cast<double>(app.graphics.formats.size()));
    Put(d, L"surfaceCacheHits", static_cast<double>(surfaceCacheHits));
    Put(d, L"iconCount", static_cast<double>(icons.size()));
    Put(d, L"decodedIconBytes", static_cast<double>(iconBytes));
    Put(d, L"surfacePixelBytesEstimate", static_cast<double>(estimatedSurfaceBytes+AdditionalSurfaceBytes()+(folderAvoidance?folderAvoidance->bytes:0)+(folderMorph?folderMorph->bytes:0)));Put(d,L"gridSurfaceBytes",static_cast<double>(gridSurfaceBytes));Put(d,L"gridDockBytes",static_cast<double>(gridDockBytes));Put(d,L"folderMorphBytes",static_cast<double>(folderMorph?folderMorph->bytes:0));Put(d,L"folderAvoidanceBytes",static_cast<double>(folderAvoidance?folderAvoidance->bytes:0));Put(d,L"outgoingPageBytes",static_cast<double>(outgoingPageBytes));
    app.Telemetry(phase, d);
}
void Window::CancelBenchmark()
{
    if (benchmark)
    {
        benchmark = false;
        KillTimer(app.relay, 71);
        app.Telemetry(L"benchmark-cancelled");
        status = L"检测到交互，自动对照已取消";
    }
}
// A nested WM_SIZE can arrive while another surface is drawing. Only skip
// a restored, unchanged desktop with a completed frame. Explicit topology
// changes and failed/in-flight paints always keep the full recovery path.
bool Window::RepeatDesktopSize(WPARAM kind,LPARAM extent,UINT currentDpi) const
{
    return kind==SIZE_RESTORED&&currentDpi&&currentDpi==dpi&&
        LOWORD(extent)&&HIWORD(extent)&&LOWORD(extent)*96/dpi==width&&HIWORD(extent)*96/dpi==height&&
        app.model.desktopRuntime&&!foregroundFolder&&folderId.empty()&&!closing&&!sessionPaused&&
        !displayChangePending&&!dpiChangePending&&!surfaceReleasePending&&desktopSurface&&!cardPaintFailed&&
        !GridEditing()&&!edit&&!dragging&&!pressed&&!folderResize&&!outgoingPage&&
        desktopStamp.Matches(app.model.revision,iconVersion,0,boardId,focusKey,status,selected);
}
void Window::QueueDisplayChange(RECT const *dpiRect)
{
    if(!hwnd||app.stopping)return;
    if(dpiRect){pendingDpiRect=*dpiRect;dpiChangePending=true;}
    bool queued=displayChangePending;displayChangePending=true;
    if(!queued)app.QueueRenderWork();
}
void Window::RefreshDisplay()
{
    if(!hwnd||app.stopping||!displayChangePending)return;
    if(NativeRenderScope::busy){app.QueueRenderWork();return;}
    bool dpiChanged=dpiChangePending;auto bounds=pendingDpiRect;
    displayChangePending=dpiChangePending=false;
    JsonObject detail;Put(detail,L"board",boardId);detail.Insert(L"dpiChanged",JsonValue::CreateBooleanValue(dpiChanged));app.Telemetry(L"display-refresh-start",detail);
    // Do not call wallpaper COM, rebuild visuals or cancel a grid draft from
    // inside WM_DISPLAYCHANGE / WM_DPICHANGED (both may be sent reentrantly).
    {
        NativeRenderScope updating(app.relay);
        if(GridEditing())GridRequest(L"cancel");
        labelBackground.Invalidate();ClearIcons();
        if(dpiChanged){EndRename();CloseFolder(true);}
        ReleaseSurfaces(true);
        if(dpiChanged){
            applyingDisplayChange=true;
            SetWindowPos(hwnd,nullptr,bounds.left,bounds.top,bounds.right-bounds.left,bounds.bottom-bounds.top,SWP_NOZORDER|SWP_NOACTIVATE);
            applyingDisplayChange=false;
        }
        Layout();
    }
    Draw();if(dpiChanged)Register();
    Snapshot(dpiChanged?L"dpi-changed":L"display-changed");
}
void Window::ClearDesktopShowIntentGroup()
{
    auto owner=GetParent(hwnd);
    for(auto const &view:app.windows)if(view&&view->hwnd&&GetParent(view->hwnd)==owner){
        MagicDesktopShowClear(view->hwnd);view->desktopShowIntentPending=0;
    }
    MagicDesktopShowClear(hwnd);desktopShowIntentPending=0;
}
void Window::FocusFromPointer()
{
    if(app.model.desktopRuntime&&!foregroundFolder)ClearDesktopShowIntentGroup();
    struct Scope {unsigned &depth;Scope(unsigned &value):depth(value){++depth;}~Scope(){--depth;}} scope(desktopPointerFocusDepth);
    SetFocus(hwnd);
}
LRESULT Window::Message(UINT m, WPARAM w, LPARAM l)
{
    if(auto result=FolderHostMessage(m,w,l))return *result;
    if(app.cardLifecycle&&app.cardLifecycle->destination==providerState&&(m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK||m==WM_RBUTTONDOWN||m==WM_MBUTTONDOWN||m==WM_KEYDOWN||m==WM_MOUSEWHEEL||m==WM_MOVE))app.CancelCardLifecycle();
    if(renameHost&&edit&&(m==WM_MOUSEACTIVATE||m==WM_SETCURSOR||m==WM_LBUTTONDOWN||m==WM_LBUTTONDBLCLK||m==WM_RBUTTONUP)){
        POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        bool screen=m==WM_MOUSEACTIVATE||m==WM_SETCURSOR;
        if(screen)GetCursorPos(&point);else ClientToScreen(hwnd,&point);
        RECT area{};
        if(GetWindowRect(renameHost,&area)&&PtInRect(&area,point)){
            if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
            if(m==WM_SETCURSOR){SetCursor(LoadCursorW(nullptr,IDC_IBEAM));return TRUE;}
            NativeInputChrome::ForwardMouse(edit,m,w,point);
            return 0;
        }
    }
    if(FolderResizeInput(m,w,l)||DrawerScrollbarInput(m,w,l))return 0;
    if(m==WM_DISPLAYCHANGE){QueueDisplayChange();return 0;}
    if(m==WM_DPICHANGED){CancelCardPress();QueueDisplayChange(reinterpret_cast<RECT const*>(l));return 0;}
    if(m==WM_SIZE&&(applyingDisplayChange||displayChangePending||NativeRenderScope::busy)){
        if(!applyingDisplayChange&&!displayChangePending&&!RepeatDesktopSize(w,l,GetDpiForWindow(hwnd)))QueueDisplayChange();
        return 0;
    }
    if(gridClosing&&(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_KEYDOWN))FinishGridMotion();
    if(GridPointer(m,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi))return 0;
    // Geometry changes invalidate only this draft; saved layout remains intact.
    if(m==WM_SETTINGCHANGE||m==WM_WTSSESSION_CHANGE||m==WM_THEMECHANGED)app.CheckGlassEnvironment();
    if(GridEditing()&&m==WM_WTSSESSION_CHANGE)GridRequest(L"cancel");
    if(m==WM_LBUTTONDOWN||m==WM_RBUTTONDOWN||m==WM_MBUTTONDOWN||m==WM_KEYDOWN||m==WM_MOUSEWHEEL||m==WM_SIZE||m==WM_DPICHANGED||m==WM_SETTINGCHANGE)ResetPageMotion();
    switch (m)
    {
    case DesktopPointerActivationCleanup:
        if(w==desktopPointerRaiseSerial)desktopPointerRaisePending=false;
        return 0;
    case WM_MOUSEACTIVATE:
        if(app.model.desktopRuntime&&!foregroundFolder){
            ClearDesktopShowIntentGroup();
            desktopPointerRaisePending=true;
            // Cleanup covers MA_NOACTIVATE/ANDEAT and missing button messages.
            // It need not stay queued until LBUTTONDOWN: its SetFocus has its
            // own synchronous scope, so posted-message ordering is irrelevant.
            auto serial=++desktopPointerRaiseSerial;
            if(!PostMessageW(hwnd,DesktopPointerActivationCleanup,serial,0))desktopPointerRaisePending=false;
        }
        break;
    case WM_APP+47:
        if(edit&&static_cast<int>(w)==renameGeneration)SaveRename();return 0;
    case StartSearchBlurMessage:
        if(w==startSearchGeneration&&startSearchEdit){if(startSearchComposing){startSearchDeferredBlur=true;return 0;}if(GetFocus()!=startSearchEdit&&GetForegroundWindow()!=startSearchHost){EndStartSearch();Draw();}}return 0;
    case WM_COMMAND:
        if(edit&&reinterpret_cast<HWND>(l)==edit&&HIWORD(w)==EN_CHANGE){ResizeRename();return 0;}break;
    case WM_CREATE:
        Initialize();
        return 0;
    case WM_TIMER:
        if(w==NativeDesktopRefresh::CleanupTimer){refreshMotion.Tick();return 0;}
        if(w==NativeCardContentMotion::Timer){ResetCardContentMotion(true);return 0;}
        if(w==BilibiliRotateTimer){TickBilibiliRotation();return 0;}
        if(w==NativeDesktopPlacement::GuideIdleTimer){RecheckDropGuide();return 0;}
        if(w==NativeDesktopPlacement::GuideHideTimer){if(!dropGuideVisible)HideDropGuide(true);return 0;}
        if(w==NativeDesktopPlacement::SettleTimer){TickDropMotion();return 0;}
        if(w==PressLiftTimer){EndPressLift();return 0;}
        if(w==DrawerWheelTimer){TickDrawerWheel();return 0;}
        if(w==NativeFileSelection::CleanupTimer){KillTimer(hwnd,NativeFileSelection::CleanupTimer);SyncFileSelectionScene();return 0;}
        if(w==111){ShowFileHover();return 0;}
        if(w==109){FinishGridMotion();return 0;}
        if(w==108){ResetPageMotion();return 0;}
        if(w==104){KillTimer(hwnd,104);if(!sessionPaused&&!app.stopping)Register(false);return 0;}
        if(w==98){KillTimer(hwnd,98);if(!renameClickKey.empty()&&selected.size()==1&&selected.contains(renameClickKey)&&focusKey==renameClickKey&&!dragging)Rename();renameClickKey.clear();return 0;}
        if(w==97){if(hwnd)KillTimer(hwnd,97);auto fire=std::move(dragPageDwell);dragPageDwell={};if(fire)fire();return 0;}
        if(w==73){if(app.model.todoData&&!Str(app.model.todoData,L"todayDate").empty()&&Str(app.model.todoData,L"todayDate")!=NativeTodoToday()){JsonObject r;Put(r,L"op",std::wstring(L"snapshot"));app.Request(r);}
            SYSTEMTIME tick{};GetLocalTime(&tick);
            if(countdownDay&&countdownDay!=NativeActivityData::Day(tick))DrawCards(true,NativeActivity::Countdown);
            DrawCards(false,L"",&tick);UpdateCardClock();return 0;}break;
    case WM_WTSSESSION_CHANGE:
        if(w==WTS_SESSION_LOCK||w==WTS_SESSION_UNLOCK){
            sessionPaused=w==WTS_SESSION_LOCK;
            if(app.model.desktopRuntime){SyncDesktopVisibility(IsWindowVisible(hwnd)!=FALSE);return 0;}
            UpdateCardClock();ScheduleBilibiliRotation();
            if(app.model.components){JsonObject request;Put(request,L"op",std::wstring(L"visibility"));Put(request,L"board",boardId);request.Insert(L"visible",JsonValue::CreateBooleanValue(!sessionPaused&&IsWindowVisible(hwnd)));app.Request(request);}
            if(sessionPaused)ReleaseSurfaces();else DrawCards(false);
        }return 0;
    case WM_SHOWWINDOW:
        if(!w){CancelCardPress();EndStartSearch();}
        HideFileHover();
        if(app.model.desktopRuntime){if(!w){MagicDesktopShowClear(hwnd);desktopShowIntentPending=0;}SyncDesktopVisibility(w!=0);break;}
        if(w)everShown=true;
        if(!w)ReleaseSurfaces();else PostMessageW(hwnd,WM_PAINT,0,0);
        UpdateCardClock();
        if(app.model.components){JsonObject request;Put(request,L"op",std::wstring(L"visibility"));Put(request,L"board",boardId);request.Insert(L"visible",JsonValue::CreateBooleanValue(w!=0&&!sessionPaused));app.Request(request);}
        break;
    case WM_SIZE:
        HideFileHover();
        if (w == SIZE_MINIMIZED)
        {
            EndStartSearch();
            ClearIcons();
            ReleaseSurfaces();
            app.graphics.Trim();
        }
        else if (root)
        {
            Layout();
            Draw();
        }
        return 0;
    case WM_POWERBROADCAST:
        if(w==PBT_APMPOWERSTATUSCHANGE&&app.CheckPowerStatus())return TRUE;
        // Retain the recovery path for suspend/resume and failed status reads.
        desktopStamp.valid=false;panelStamp.valid=false;ReleaseSurfaces();Draw();return TRUE;
    case WM_TIMECHANGE:{
        if(countdownDay)DrawCards(true,NativeActivity::Countdown);
        minutePaint.root=-1;
        SYSTEMTIME tick{};GetLocalTime(&tick);DrawCards(false,L"",&tick);UpdateCardClock();return 0;}
    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_THEMECHANGED:
    case WM_SETTINGCHANGE:
        minutePaint.root=-1;
        labelBackground.Invalidate();Preview70Theme::Refresh();desktopStamp.valid=false;panelStamp.valid=false;InvalidateRect(hwnd,nullptr,FALSE);return 0;
    case WM_PAINT: {
        PAINTSTRUCT p;
        BeginPaint(hwnd, &p);
        EndPaint(hwnd, &p);
        Draw();
        return 0;
    }
    case WM_ERASEBKGND:
        return 1;
    case WM_GETDLGCODE:
        return DLGC_WANTALLKEYS;
    case WM_GETOBJECT:
        if (static_cast<LONG>(l) == UiaRootObjectId)
        {
            auto p = MakeProvider(providerState);
            LRESULT result = UiaReturnRawElementProvider(hwnd, w, l, p);
            p->Release();
            return result;
        }
        break;
    case WM_WINDOWPOSCHANGED:
        if(app.model.desktopRuntime&&!foregroundFolder&&l){
            auto const &position=*reinterpret_cast<WINDOWPOS const*>(l);
            // Revoke a tentative request when USER32 reports it was not an
            // accepted Z-order change; explicit lowering/hiding always wins.
            if(MagicDesktopShowCancels(&position)||(desktopShowIntentPending&&
                !MagicDesktopShowRequest(hwnd,&position,false)&&MagicDesktopShowRead(hwnd)==desktopShowIntentPending))
                MagicDesktopShowClear(hwnd);
            desktopShowIntentPending=0;
            SyncDesktopVisibility(!(position.flags&SWP_HIDEWINDOW)&&IsWindowVisible(hwnd));
        }
        // Keep DefWindowProc: it generates WM_SIZE/WM_MOVE when geometry changes.
        break;
    case WM_WINDOWPOSCHANGING:
        if(app.model.desktopRuntime&&!foregroundFolder&&l){
            auto &position=*reinterpret_cast<WINDOWPOS*>(l);
            constexpr UINT noGeometry=SWP_NOMOVE|SWP_NOSIZE;
            constexpr UINT explicitPosition=SWP_NOZORDER|SWP_NOACTIVATE|SWP_SHOWWINDOW|SWP_HIDEWINDOW|SWP_FRAMECHANGED;
            // A mouse activation may focus a desktop on the other monitor
            // without raising the whole owned group over foreground apps.
            // Consume that origin once; Shell/gesture activation without a
            // mouse origin must keep its placement (including flags 0x3).
            if((position.flags&noGeometry)==noGeometry&&!(position.flags&explicitPosition)&&
                (desktopPointerRaisePending||desktopPointerFocusDepth)){
                desktopPointerRaisePending=false;
                position.flags|=SWP_NOZORDER;
            }
            desktopShowIntentPending=0;
            if(MagicDesktopShowCancels(&position))MagicDesktopShowClear(hwnd);
            else if(MagicDesktopShowRequest(hwnd,&position,desktopPointerRaisePending||desktopPointerFocusDepth))
                desktopShowIntentPending=MagicDesktopShowPublish(hwnd);
        }
        break;
    case WM_SETFOCUS:
        // The event-driven desktop guard owns depth policy. Unconditionally
        // lowering on focus undoes Windows Show Desktop for borderless games.
        // Explicit external-app launch handoffs still lower the owned group.
        if(app.model.desktopRuntime)SyncDesktopVisibility(IsWindowVisible(hwnd)!=FALSE);
        NotifyFocus();return 0;
    case WM_SYSKEYDOWN:
        if(w==VK_RETURN&&(GetKeyState(VK_MENU)&0x8000)){app.inputEpoch++;Key(VK_RETURN);return 0;}
        if(w==VK_F10&&(GetKeyState(VK_SHIFT)&0x8000)&&!(GetKeyState(VK_MENU)&0x8000)){
            app.inputEpoch++;Key(VK_F10);return 0;
        }
        break;
    case WM_KEYDOWN:
        if((w==VK_RETURN||w==VK_SPACE)&&app.model.components&&!GridEditing()&&!renaming&&folderId.empty()&&
           !(GetKeyState(VK_CONTROL)&0x8000)){
            if(auto tile=Find(focusKey);tile&&tile->card){
                auto type=Str(tile->card,L"type");
                if(NativeActivity::Handles(type)){
                    if(!(l&(1LL<<30))){
                        auto action=NativeActivityData::KeyAction(type,app.model.activity.Get(type,tile->card),
                            (GetKeyState(VK_SHIFT)&0x8000)!=0);
                        if(!action.empty())CardAction(tile->key,action);
                    }
                    return 0;
                }
            }
        }
        if(w==VK_ESCAPE)CancelCardPress();
        HideFileHover();if(EncoKey(static_cast<UINT>(w))||MediaKey(static_cast<UINT>(w))||HonorKey(static_cast<UINT>(w))||WeiboKey(static_cast<UINT>(w))||BilibiliKey(static_cast<UINT>(w)))return 0;
        CancelBenchmark();
        Key(static_cast<UINT>(w));
        return 0;
    case WM_MOUSEWHEEL:
        {POINT cursor{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&cursor);if(auto tile=Find(Hit(cursor.x*96/dpi,cursor.y*96/dpi));tile&&tile->card&&Str(tile->card,L"type")==L"system.bilibili"){BilibiliWheel(*tile,GET_WHEEL_DELTA_WPARAM(w));return 0;}}
        if(GridEditing()){gridPanelScroll=std::clamp(gridPanelScroll-GET_WHEEL_DELTA_WPARAM(w)/120.f*48,0.f,gridPanelScrollMax);desktopStamp.valid=false;Draw();return 0;}
        HideFileHover();
        {POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&point);if(DrawerWheel(point.x*96/dpi,point.y*96/dpi,static_cast<float>(GET_WHEEL_DELTA_WPARAM(w))))return 0;}
        {POINT cursor{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&cursor);if(auto tile=Find(Hit(cursor.x*96/dpi,cursor.y*96/dpi));tile&&tile->card&&Str(tile->card,L"type")==L"system.honor-service"){HonorPage(*tile,GET_WHEEL_DELTA_WPARAM(w)>0?-1:1);return 0;}}

        if(folderId.empty()&&!pressed){POINT point{GET_X_LPARAM(l),GET_Y_LPARAM(l)};ScreenToClient(hwnd,&point);auto tile=Find(Hit(point.x*96/dpi,point.y*96/dpi));
            if(tile&&tile->card&&(Str(tile->card,L"type")==L"system.todo"||Str(tile->card,L"type")==L"system.week")){
                auto size=NativeCardGeometry::RenderContent(*tile,CardBounds(tile->key));float tw=size.x,th=size.y;bool week=Str(tile->card,L"type")==L"system.week";
                auto body=week?NativeWeekBody(tw,th):NativeTodoBody(tw,th);auto data=NativeTodoData(*this,*tile);float maximum=NativeTodoScrollMax(data,body,week?31.f:32.f,week?NativeWeekSelected(*this,*tile):L"");
                if(!week){
                    if(NativeResponsive::Todo(tw,th,Num(tile->card,L"columns")==1).overview)return 0;
                    auto local=NativeCardGeometry::Point(*tile,CardBounds(tile->key),point.x*96/dpi,point.y*96/dpi);
                    if(!NativeCardLayout::Present(body)||!Inside(body,local.x,local.y)||!Str(data,L"error").empty())return 0;
                }
                todoScrolls[tile->key]=std::clamp(todoScrolls[tile->key]-GET_WHEEL_DELTA_WPARAM(w)/120.f*32,0.f,maximum);DrawCards(true,Str(tile->card,L"type"));return 0;}}
        CancelBenchmark();
        Scroll(-GET_WHEEL_DELTA_WPARAM(w) / WHEEL_DELTA * 2);
        return 0;
    case WM_LBUTTONDOWN: {
        CancelCardPress();
        ResetCardContentMotion(true);
        float x = GET_X_LPARAM(l) * 96 / dpi, y = GET_Y_LPARAM(l) * 96 / dpi;
        EndPressLift();
        HideFileHover();
        if(!HitPageCue(x,y)&&StartSearchPointer(x,y))return 0;
        if(!HitPageCue(x,y)&&(HandoffPointer(WM_LBUTTONDOWN,x,y)||MediaPointer(WM_LBUTTONDOWN,x,y)||EncoPointer(WM_LBUTTONDOWN,x,y)))return 0;
        app.inputEpoch++;if(app.menus)app.menus->Close();
        KillTimer(hwnd,98);renameClickKey.clear();renameClick=false;
        CancelBenchmark();
        if(edit){SaveRename();return 0;}
        FocusFromPointer();
        if(!folderId.empty()&&Inside(NativeFolderSort::Header(panelRect).sort,x,y)){OpenFolderSort();return 0;}
        if (!folderId.empty() &&
            (!Inside(panelRect, x, y) || (x > panelRect.right - 56 && y < panelRect.top + 55)))
        {
            CloseFolder();
            return 0;
        }
        if(!folderId.empty()&&Inside(NativeFolderSort::Header(panelRect).title,x,y)){Rename(L"folder:"+folderId);return 0;}
        if(folderMorph){ResetFolderMorph();Draw(false);}
        if(ClickPage(x,y))return 0;
        auto key = Hit(x, y);
        if (key.empty())
        {
            marqueeBase=selected;marqueeControl=(GetKeyState(VK_CONTROL)&0x8000)!=0;
            if(!marqueeControl)selected.clear();focusKey.clear();NotifySelection();
            marquee=true;pressedPoint={GET_X_LPARAM(l),GET_Y_LPARAM(l)};SetCapture(hwnd);
            Draw();
            return 0;
        }
        auto clickedFolder=Find(key);
        if(clickedFolder&&!clickedFolder->folder.empty()&&folderId.empty()){
            auto r=RootBounds(key);
            if(clickedFolder->showFolderName&&Inside(NameBounds(*clickedFolder,r,false,RootUnit()),x,y)&&selected.contains(key)&&focusKey==key){Rename(key);return 0;}
            auto cover=CoverLayout(*clickedFolder,r);
            if((cover.drawer||cover.ExpandSlot(static_cast<int>(clickedFolder->items.size())))&&
                Inside(cover.drawer?cover.OpenButton():cover.Corner(),x,y)){OpenFolder(key);return 0;}
            DrawerPress(*clickedFolder,x,y);
        }
        bool ctrl = (GetKeyState(VK_CONTROL) & 0x8000) != 0, shift = (GetKeyState(VK_SHIFT) & 0x8000) != 0;
        auto clicked=Find(key);
        renameClick=!ctrl&&!shift&&selected.size()==1&&selected.contains(key)&&focusKey==key&&(!selectedClickAt||GetTickCount64()-selectedClickAt>GetDoubleClickTime())&&clicked&&!clicked->card&&clicked->folder.empty()&&!clicked->isVirtual;
        selectedClickAt=GetTickCount64();
        if (!selected.count(key) || ctrl || shift)
            Select(key, ctrl, shift);
        else
            Focus(key);
        pressed = true;
        pressedPoint = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        pressedKey = key;
        activityButton.clear();
        if(clicked&&clicked->card&&app.model.components&&Str(clicked->card,L"type")!=NativeActivity::Countdown)
            activityButton=ActivityAction(app.model,*clicked,CardBounds(key),x,y);
        SetCapture(hwnd);
        if(clickedFolder&&clickedFolder->coverLayout==L"app-drawer"){desktopStamp.valid=false;Draw();}
        // A card click remains a click, even when held stationary. Confirm
        // the existing Windows drag distance before lifting the whole group.
        auto const &tiles=Tiles();
        cardPressGesture=(clicked&&clicked->card)||(selected.size()>1&&std::any_of(tiles.begin(),tiles.end(),[&](auto const &tile){return tile.card&&selected.contains(tile.key);}));
        if(!cardPressGesture)StartPressLift(key);
        SyncFileSelectionScene();
        return 0;
    }
    case WM_LBUTTONUP:
        if(HandoffPointer(WM_LBUTTONUP,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi))return 0;
        if(EncoPointer(WM_LBUTTONUP,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi)||MediaPointer(WM_LBUTTONUP,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi))return 0;
        if(marquee){marquee=false;MarqueePreview();marqueeBase.clear();if(GetCapture()==hwnd)ReleaseCapture();NotifySelection();return 0;}
        if(pressed&&!dragging&&renameClick&&Hit(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi)==pressedKey){renameClickKey=pressedKey;SetTimer(hwnd,98,GetDoubleClickTime(),nullptr);}renameClick=false;
        if(pressed&&!dragging&&app.model.components){
            auto tile=Find(pressedKey);
            if(tile&&tile->card&&Hit(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi)==pressedKey){auto rect=CardBounds(tile->key);auto content=NativeCardGeometry::RenderContent(*tile,rect);auto point=NativeCardGeometry::Point(*tile,rect,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);float x=point.x,y=point.y;
                if(auto type=Str(tile->card,L"type");NativeActivity::Handles(type)){
                    auto action=ActivityAction(app.model,*tile,rect,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);
                    if(!action.empty()&&(type==NativeActivity::Countdown||activityButton==action))
                        CardAction(tile->key,action);
                }
                else if(Str(tile->card,L"type")==L"system.handoff"){
                    CardAction(tile->key,NativeHandoffAction(*this,*tile,x,y,content.x,content.y));
                }
                else if(Str(tile->card,L"type")==L"system.bilibili"&&Hit(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi)==pressedKey){
                    BilibiliClick(*tile,x,y,content.x,content.y);
                }
                else if(Str(tile->card,L"type")==L"system.media"){
                    auto size=NativeCardGeometry::RenderContent(*tile,rect);
                    int action=NativeMediaActionAt(x,y,size.x,size.y,Num(tile->card,L"rows",2)==1);MediaSend(tile->key,action==1?L"media-previous":action==2?L"media-toggle":action==3?L"media-next":L"media-open");
                }
                else if(Str(tile->card,L"type")==L"system.honor-service"){
                    int index=NativeServiceHit(*this,*tile,x,y,content.x);
                    if(index==-2||index==-3)HonorPage(*tile,index==-2?-1:1);else if(index>=0)CardAction(tile->key,L"honor-open",index);
                }
                else if(Str(tile->card,L"type")==L"system.weather"&&Hit(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi)==pressedKey){
                    NativeWeatherTurn(*this,*tile,NativeWeatherHours::Hit(x,y,content.x,content.y),content.x,content.y);
                }
                else if(Str(tile->card,L"type")==L"system.weibo"){
                    auto data=app.model.weiboData;
                    int entries=data?static_cast<int>(data.GetNamedArray(L"entries",JsonArray{}).Size()):0;
                    int action=NativeWeiboCard::Hit(x,y,content.x,content.y,entries,Num(tile->card,L"columns")==1);
                    if(action==-2)CardAction(tile->key,L"weibo-refresh");else if(action==-3)CardAction(tile->key,L"weibo-more");else if(action>=0)CardAction(tile->key,L"weibo-open",action);
                }
                else if(Str(tile->card,L"type")==L"system.clipboard-image")CardAction(tile->key,L"image-copy");
                else if(Str(tile->card,L"type")==L"system.storage"&&app.model.honorSignedIn&&x>=14&&x<=128&&y>=142&&y<=165)CardAction(tile->key,L"cleanup");
                else if(Str(tile->card,L"type")==L"system.todo"||Str(tile->card,L"type")==L"system.week"){
                    float tw=content.x,th=content.y;
                    float tx=x,ty=y;
                    auto state=NativeTodoData(*this,*tile);bool week=Str(tile->card,L"type")==L"system.week";
                    auto action=week?NativeWeekHit(state,tx,ty,tw,th,todoScrolls[tile->key],NativeWeekSelected(*this,*tile)):NativeTodoHit(state,tx,ty,tw,th,todoScrolls[tile->key],Num(tile->card,L"columns")==1);
                    if(action.first==L"todo-select-day"){auto dates=NativeWeekDates(state);todoSelectedDays[tile->key]=dates[action.second];todoScrolls[tile->key]=0;DrawCards(true,L"system.week");}
                    else if(!action.first.empty())CardAction(tile->key,action.first,action.second);
                }
                else if(Str(tile->card,L"type")==L"system.encodeck"){
                    auto action=EncoAction(app.model.encodeckData,x,y,content.x);
                    if(!action.first.empty())CardAction(tile->key,action.first,action.second);
                }
                else if(auto custom=tile->card.TryLookup(L"custom");custom&&custom.ValueType()==JsonValueType::Object&&Str(custom.GetObject(),L"kind")==L"shortcut"&&y>=39)CardAction(tile->key,L"shortcut",std::clamp(static_cast<int>((y-39)/22),0,5));
            }
        }
        activityButton.clear();
        if(!pressed)CancelCardPress();else cardPressGesture=false;
        pressed = false;
        EndPressLift(!pressLiftPreparing);
        if (GetCapture() == hwnd)
            ReleaseCapture();
        if(!drawerFocusKey.empty()){desktopStamp.valid=false;Draw();}
        SyncFileSelectionScene();
        return 0;
    case WM_CAPTURECHANGED:
        if(HandoffPointer(WM_CAPTURECHANGED,0,0))return 0;
        if(EncoPointer(WM_CAPTURECHANGED,0,0)||MediaPointer(WM_CAPTURECHANGED,0,0))return 0;
        if(marquee){marquee=false;MarqueePreview();marqueeBase.clear();}
        if(pressed&&!pressLiftPreparing){CancelCardPress();EndPressLift(true);}
        pressed = false;
        SyncFileSelectionScene();
        return 0;
    case WM_CANCELMODE:
        if(cardPressGesture&&!dragging){CancelCardPress();return 0;}
        break;
    case WM_MOUSELEAVE:
        HideFileHover(true);SyncInteraction(0,0,true);if(pageEdge){pageEdge=0;Draw(false);}return 0;
    case WM_MOUSEMOVE: {
        if(pressed&&!activityButton.empty())return 0;
        if(!handoffPressKey.empty())return 0;
        if(!encoVolumeKey.empty()){EncoPointer(WM_MOUSEMOVE,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);return 0;}
        if(!mediaSeekKey.empty()){MediaPointer(WM_MOUSEMOVE,GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);return 0;}
        FileHover(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);SyncInteraction(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);TRACKMOUSEEVENT hoverTrack{sizeof(hoverTrack),TME_LEAVE,hwnd,0};TrackMouseEvent(&hoverTrack);
        if(marquee){MarqueePreview(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);return 0;}
        if(folderId.empty()&&!pressed&&!dragging){float x=GET_X_LPARAM(l)*96/dpi,y=GET_Y_LPARAM(l)*96/dpi;
            int edge=std::abs(y-height/2)<80?(x<112?-1:x>width-112?1:0):0;
            edge=AvailablePageEdge(edge);
            if(edge!=pageEdge){pageEdge=edge;Draw(false);}
            TRACKMOUSEEVENT track{sizeof(track),TME_LEAVE,hwnd,0};TrackMouseEvent(&track);}
        if (pressed && !dragging &&
            ((std::abs(GET_X_LPARAM(l) - pressedPoint.x) > GetSystemMetrics(SM_CXDRAG)) ||
             (std::abs(GET_Y_LPARAM(l) - pressedPoint.y) > GetSystemMetrics(SM_CYDRAG))))
        {
            if(cardPressGesture)StartPressLift(pressedKey);
            pressed = false;
            pressLiftPreparing=static_cast<bool>(pressLift);
            if(pressLiftPreparing)SetTimer(hwnd,PressLiftTimer,600,nullptr);
            ReleaseCapture();
            BeginDrag(pressedKey);
        }
        return 0;
    }
    case WM_LBUTTONDBLCLK: {
        CancelCardPress();
        EndPressLift();
        if(HitPageCue(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi))return 0;
        HideFileHover();
        KillTimer(hwnd,98);renameClickKey.clear();renameClick=false;
        CancelBenchmark();
        auto key=Hit(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);auto cover=Find(key);
        if(cover&&cover->card&&Str(cover->card,L"type")==NativeStartSearchCard::Type){
            StartSearchPointer(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi);
            return 0;
        }
        if(folderId.empty()&&cover&&!cover->folder.empty()){
            int child=CoverLayout(*cover,RootBounds(key)).HitMain(GET_X_LPARAM(l)*96/dpi,GET_Y_LPARAM(l)*96/dpi,static_cast<int>(cover->items.size()));
            if(child>=0){JsonObject request;Put(request,L"op",std::wstring(L"open"));Put(request,L"board",boardId);Put(request,L"folder",cover->folder);Put(request,L"key",cover->items[child].key);
                pressed=false;if(GetCapture()==hwnd)ReleaseCapture();
                if(app.model.desktopRuntime){AllowSetForegroundWindow(app.parent);SetWindowPos(hwnd,HWND_BOTTOM,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE);}app.Request(request);return 0;
            }
        }
        Activate(key);
        return 0;
    }
    case WM_CONTEXTMENU: {
        HideFileHover();
        KillTimer(hwnd,98);renameClickKey.clear();renameClick=false;
        CancelBenchmark();
        POINT p{GET_X_LPARAM(l), GET_Y_LPARAM(l)};
        if(p.x==-1&&p.y==-1){Key((GetKeyState(VK_SHIFT)&0x8000)?VK_F10:VK_APPS);return 0;}
        POINT client=p;
        ScreenToClient(hwnd, &client);
        auto key = Hit(client.x * 96 / dpi, client.y * 96 / dpi);
        // Blank space in an expanded folder is that folder's background,
        // regardless of a previous member selection.
        if(key.empty()){selected.clear();focusKey.clear();}
        if (!key.empty())
        {
            if (!selected.count(key))
                Select(key);
            else
                Focus(key);
        }
        if(!HonorContext(p))Menu(p);
        return 0;
    }
    case AnimationMessage:
        AnimationDone(static_cast<int>(w));
        return 0;
    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;
    case WM_DESTROY:
        MagicDesktopShowClear(hwnd);desktopShowIntentPending=0;
        EndFolderResize(false);
        displayChangePending=dpiChangePending=false;
        HideFileHover();fileTooltip.reset();KillTimer(hwnd,104);
        WTSUnRegisterSessionNotification(hwnd);
        EndStartSearch();
        CancelBenchmark();
        EndRename();
        providerState->alive = false;
        KillTimer(hwnd,97);dragPageDwell={};
        RemoveDrop(*this);
        if (batch)
        {
            batch.Completed(batchToken);
            batch = nullptr;
        }
        ClearIcons();
        ReleaseSurfaces();
        if (target)
            target.Root(nullptr);
        target = nullptr;
        root = nullptr;
        pageLayer = nullptr;
        folderMotion = nullptr;
        desktop = nullptr;
        panel = nullptr;
        scrim = nullptr;
        NativeGlassStates().erase(hwnd);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, 0);
        hwnd = nullptr;
        // A removed display must retire its owner too. Defer until the
        // current window callback, packet iteration and any OLE loop unwind.
        if(!foregroundFolder&&!app.stopping)app.folderHostDrainPending=true;
        if (std::none_of(app.windows.begin(), app.windows.end(),
                         [](auto const &x) { return x->hwnd != nullptr; }))
            PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, m, w, l);
}
LRESULT CALLBACK Window::WndProc(HWND hwnd, UINT m, WPARAM w, LPARAM l)
{
    auto self = reinterpret_cast<Window *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (m == WM_NCCREATE)
    {
        self = static_cast<Window *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        self->hwnd = hwnd;
        self->providerState->hwnd = hwnd;
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(hwnd, m, w, l);
    NativeWindowDispatch dispatch(self->app);
    try
    {
        return self->Message(m, w, l);
    }
    catch (hresult_error const &error)
    {
        self->status = L"图形错误：" + std::wstring(error.message());
        try
        {
            if (error.code() == DXGI_ERROR_DEVICE_REMOVED || error.code() == DXGI_ERROR_DEVICE_RESET ||
                error.code() == D2DERR_RECREATE_TARGET)
                self->app.Recover();
            else {
                JsonObject detail;Put(detail,L"error",std::wstring(error.message()));Put(detail,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Put(detail,L"message",static_cast<double>(m));self->app.Telemetry(L"render-failure",detail);
                self->Snapshot(L"render-error");
            }
        }
        catch (...)
        {
            PostQuitMessage(2);
        }
        return m == WM_CREATE ? -1 : 0;
    }
    catch (std::exception const &error)
    {
        self->status = std::wstring(to_hstring(error.what()));
        try
        {
            self->Snapshot(L"render-error");
        }
        catch (...)
        {
        }
        return m == WM_CREATE ? -1 : 0;
    }
}
void App::Recover()
{
    if(NativeRenderScope::busy){deviceRecoveryPending=true;QueueRenderWork();return;}
    deviceRecoveryPending=false;CancelCardLifecycle(false);CloseFolderHosts();FlushFolderHosts();
    if(shell&&shell->captionClose)shell->captionClose->Reset();
    if(recovery)recovery->Close();recovery.reset();
    honor.Clear();usageIcons.reset();
    startIcons.Clear();
    if(menus)menus->Close();
    ClearRetiringPopups();if(popup){
        popup->captureImages.Clear();
        if(popup->kind==L"@magic/apps-menu"){
            popup->appearanceIcons.Clear();popup->iconRequests.clear();popup->pendingAppearanceIcons.clear();++popup->appearanceIconGeneration;
        }
        popup->Release();
    }
    if(aiWebPopup)aiWebPopup->Release();
    if(shell){
        if(shell->stage)shell->stage->HideRail();
        if(shell->preview){
            if(auto bar=std::exchange(shell->preview->owner,nullptr))bar->menuOpen=false;
            shell->preview->FinishHide();
        }
        shell->ClearIcons();
        for(auto const &[id,bar]:shell->bars)bar->Release();
        if(shell->toast){shell->toast->captureImages.Clear();shell->toast->Release();}
    }
    userAvatar={};clipboardBitmap=nullptr;mediaArtwork=nullptr;mediaArtworkBytes=0;ResetNativeMusicOptics(*this);mediaArtworkLuma=-1;mediaArtworkEncoded.clear();
    graphics.Recover();
    if(!userAvatarPng.empty()){auto encoded=userAvatarPng;LoadNativeUserAvatar(*this,encoded);}
    RestoreClipboardTexture(*this);
    if(model.mediaData)LoadNativeMediaArtwork(*this,model.mediaData);
    if(shell){
        if(shell->stage)shell->stage->Refresh();
        for(auto const &[id,bar]:shell->bars)bar->Draw();
        if(shell->toast&&shell->toast->visible){
            if(shell->toast->Data().HasKey(L"capture"))shell->toast->BuildFlyout();
            shell->toast->Draw();
        }
        shell->RequestIcons();
    }
    if(popup&&popup->visible){
        if(!popup->captureNoticeRows.empty())popup->BuildRows();
        popup->Draw();
        if(popup->kind==L"@magic/apps-menu")popup->RequestAppearanceIcons();
    }
    if(aiWebPopup&&aiWebPopup->visible)aiWebPopup->Draw();
    for (auto const &w : windows)
        if (w->hwnd)
        {
            w->ClearIcons();
            w->ReleaseSurfaces();
            w->Draw();
            w->Snapshot(L"device-recreated");
        }
}
void NativeDesktopCornersChanged(App &app){if(app.desktopCorners)app.desktopCorners->Refresh();}
void App::StartWindows()
{
    if(model.desktopRuntime&&Bool(model.preferences,L"desktopCorners")){if(!desktopCorners)desktopCorners=std::make_unique<NativeDesktopCorners>(this);desktopCorners->Sync(model.boards,model.preferences);}else desktopCorners.reset();
    if (started || model.boards.empty())
        return;
    started = true;
    graphics.Start();graphicsReady=true;
    RestoreClipboardTexture(*this);
    if(model.mediaData)LoadNativeMediaArtwork(*this,model.mediaData);
    int count = model.desktopRuntime?std::min(64,static_cast<int>(model.boards.size())):allDisplays?std::min(4,static_cast<int>(model.boards.size())):1;
    for (int i = 0; i < count; i++)
    {
        windows.push_back(std::make_unique<Window>(*this, model.boards[i].id));
        windows.back()->Create(i);
    }
    if(popupCycles&&!model.desktopRuntime){
        RECT r{};GetWindowRect(windows[0]->hwnd,&r);JsonObject snapshot,screen,rect,toolbar,dock,tbSettings,dockSettings,focused,flyouts;JsonArray monitors;
        Put(rect,L"left",static_cast<double>(r.left));Put(rect,L"top",static_cast<double>(r.top));Put(rect,L"right",static_cast<double>(r.right));Put(rect,L"bottom",static_cast<double>(r.bottom));Put(screen,L"id",std::wstring(L"fixture"));Put(screen,L"scale",GetDpiForWindow(windows[0]->hwnd)/96.0);screen.Insert(L"rect",rect);screen.Insert(L"toolbar",JsonValue::CreateBooleanValue(true));screen.Insert(L"dock",JsonValue::CreateBooleanValue(true));monitors.Append(screen);snapshot.Insert(L"monitors",monitors);snapshot.Insert(L"preview",JsonValue::CreateBooleanValue(true));
        for(auto section:{L"left",L"center",L"right"}){JsonArray tbItems,dockItems;if(std::wstring(section)==L"center"){JsonObject clock;Put(clock,L"id",std::wstring(L"fixture-clock"));Put(clock,L"label",std::wstring(L"clock"));clock.Insert(L"clock",JsonValue::CreateBooleanValue(true));tbItems.Append(clock);for(int i=0;i<4;i++){JsonObject item;Put(item,L"key",L"fixture-dock-"+std::to_wstring(i));Put(item,L"type",std::wstring(L"AppOrFile"));Put(item,L"label",L"应用 "+std::to_wstring(i+1));item.Insert(L"windows",JsonArray{});dockItems.Append(item);}}toolbar.Insert(section,tbItems);dock.Insert(section,dockItems);}
        Put(tbSettings,L"itemSize",16.0);Put(tbSettings,L"padding",4.0);Put(tbSettings,L"hideMode",std::wstring(L"Never"));Put(dockSettings,L"size",28.0);Put(dockSettings,L"padding",6.0);Put(dockSettings,L"hideMode",std::wstring(L"Never"));snapshot.Insert(L"toolbar",toolbar);snapshot.Insert(L"dock",dock);snapshot.Insert(L"toolbarSettings",tbSettings);snapshot.Insert(L"dockSettings",dockSettings);snapshot.Insert(L"focused",focused);snapshot.Insert(L"flyouts",flyouts);snapshot.Insert(L"dark",JsonValue::CreateBooleanValue(false));shell=std::make_unique<NativeShell>(*this);shell->Update(snapshot);
    }
    if (cycles || popupCycles)
    {
        windows.front()->benchmark = true;
        if(popupCycles)PopupSnapshot(L"benchmark-popup-idle-before");else windows.front()->Snapshot(L"benchmark-idle-before");
        SetTimer(relay, 71, model.components?15000:5000, nullptr);
    }
    Telemetry(L"ready", graphics.Metrics());
}
void App::SetCutFeedback(DWORD sequence,std::set<std::wstring> keys,DWORD token)
{
    if(sequence&&!cutFeedback.sequence){
        if(!relay||!AddClipboardFormatListener(relay))return;
        // Read again after subscribing so a replacement during subscription
        // cannot leave a stale batch marked until the next clipboard change.
        auto current=GetClipboardSequenceNumber();
        if(!DesktopCutFeedback::Matches(sequence,current,token,token&&sequence!=current?DesktopCutFeedback::ReadToken():0)){
            RemoveClipboardFormatListener(relay);
            return;
        }
        sequence=current;
    }else if(!sequence&&cutFeedback.sequence&&relay)RemoveClipboardFormatListener(relay);
    cutFeedback.sequence=sequence;
    cutFeedback.token=token;
    keys.swap(cutFeedback.keys);
    if(keys==cutFeedback.keys||stopping)return;
    auto changed=[&](Tile const &tile){return keys.contains(tile.key)!=cutFeedback.keys.contains(tile.key);};
    auto affected=[&](Tile const &tile){return changed(tile)||std::any_of(tile.items.begin(),tile.items.end(),changed);};
    for(auto const &window:windows){
        auto board=model.Find(window->boardId);
        if(!window->hwnd||!board||!std::any_of(board->tiles.begin(),board->tiles.end(),affected))continue;
        ++window->iconVersion;
        window->desktopStamp.valid=window->panelStamp.valid=false;
        window->Draw();
    }
}

void App::ApplyCutReply(JsonObject const &reply,JsonArray const &keys,uint64_t generation)
{
    if(!Bool(reply,L"ok"))return;
    auto result=reply.GetNamedObject(L"result",JsonObject{});
    auto cut=static_cast<DWORD>(Num(result,L"cutSequence"));
    auto token=static_cast<DWORD>(Num(result,L"cutToken"));
    auto pasted=static_cast<DWORD>(Num(result,L"pasteCutSequence"));
    if(pasted&&pasted==cutFeedback.sequence)SetCutFeedback(0);
    auto current=cut?GetClipboardSequenceNumber():0;
    if(cut&&cutFeedback.Accepts(cut,current,generation,token,token&&cut!=current?DesktopCutFeedback::ReadToken():0)){
        auto files=DesktopCutFeedback::FileKeys(keys);
        if(!files.empty())SetCutFeedback(current,std::move(files),token);
    }
}

// Model::Read replaces these immutable payloads. A missing field keeps the
// same WinRT instance. For replacements compare the complete JSON exactly once.
template<class T>
static bool NativeSnapshotChanged(T const &before,T const &after)
{
    if(get_abi(before)==get_abi(after))return false;
    return !before||!after||before.Stringify()!=after.Stringify();
}
void App::Packet(std::string const &bytes)
{
    NativeWindowDispatch dispatch(*this);
    auto p = JsonObject::Parse(to_hstring(bytes));
    CardLifecycleReply(p);
    if(Str(p,L"type")==L"preferences"){
        auto update=p.TryLookup(L"preferences");
        if(update&&update.ValueType()==JsonValueType::Object&&
           NativeLiquidOptions::ApplyAppearance(model.preferences,update.GetObject()))
            RefreshRenderPolicy();
        return;
    }
    if(Str(p,L"type")==L"recovery-view"){if(recovery&&recovery->hwnd)recovery->Set(p.GetNamedObject(L"data"));return;}
    if(Str(p,L"type")==L"resource-probe"){
        JsonObject data;JsonObject packets;for(auto const &[kind,count]:packetCounts)Put(packets,kind.c_str(),static_cast<double>(count));data.Insert(L"packetCounts",packets);Put(data,L"waitWakes",static_cast<double>(waitWakes));JsonObject counts;for(auto const &[id,count]:messageCounts)Put(counts,std::to_wstring(id).c_str(),static_cast<double>(count));data.Insert(L"messageCounts",counts);auto epoch=p.TryLookup(L"expectedInputEpoch");bool interrupted=epoch&&epoch.ValueType()==JsonValueType::Number&&static_cast<long long>(epoch.GetNumber())!=inputEpoch;
        data.Insert(L"liquidRequested",JsonValue::CreateBooleanValue(graphics.liquid.enabled));
        data.Insert(L"liquidAvailable",JsonValue::CreateBooleanValue(NativeLiquidGlass::Active(graphics)));
        Put(data,L"liquidFieldsBuilt",static_cast<double>(graphics.liquidFieldBuilds));
        Put(data,L"liquidFactoryCount",static_cast<double>(graphics.liquidFactories.size()));
        Put(data,L"liquidLastError",static_cast<double>(static_cast<int32_t>(graphics.liquidError)));
        Put(data,L"popupTrayReorderBytes",static_cast<double>(popup&&popup->trayDrag?popup->trayDrag->bytes:0));
        if(!interrupted){auto action=Str(p,L"action");if(action==L"open-folder"||action==L"close-folder")for(auto const &window:windows)if(window->boardId==Str(p,L"board")){if(action==L"open-folder"){auto board=model.Find(window->boardId);if(board)for(auto const &tile:board->tiles)if(tile.folder==Str(p,L"folder")){window->OpenFolder(tile.key);break;}}else window->CloseFolder();break;}}
        if(!interrupted&&shell){auto action=Str(p,L"action");if(action==L"hide-dock-preview")shell->HidePreview();else if(action==L"show-dock-preview"){bool shown=false;for(auto const &[id,bar]:shell->bars){if(!bar->dock)continue;for(int i=0;i<static_cast<int>(bar->entries.size());i++)if(bar->entries[i].HasKey(L"windows")&&bar->entries[i].GetNamedArray(L"windows").Size()){bar->Reveal();shell->ShowPreview(*bar,i);shown=true;break;}if(shown)break;}}else if(action==L"show-flyout"&&!shell->bars.empty()){auto snapshot=shell->bars.begin()->second->data;shell->Toast(snapshot,L"音量",Num(snapshot,L"volume",0));}}
        Put(data,L"previewThumbnails",shell&&shell->preview?static_cast<double>(shell->preview->previewThumbnails.LiveCount()):0);Put(data,L"previewNominalBytes",shell&&shell->preview?static_cast<double>(shell->preview->surfaceBytes):0);data.Insert(L"flyoutVisible",JsonValue::CreateBooleanValue(shell&&shell->toast&&shell->toast->visible));Put(data,L"flyoutResizeBytes",shell&&shell->toast?static_cast<double>(shell->toast->FlyoutResizeBytes()):0);Put(data,L"flyoutSurfaceBytes",shell&&shell->toast?static_cast<double>(shell->toast->surfaceBytes):0);
        data.Insert(L"interrupted",JsonValue::CreateBooleanValue(interrupted));Put(data,L"inputEpoch",static_cast<double>(inputEpoch));Put(data,L"popupSurfaceBytes",popup?static_cast<double>(popup->surfaceBytes):0);Put(data,L"popupResizeBytes",popup?static_cast<double>(popup->FlyoutResizeBytes()+popup->ResizeBytes()):0);Put(data,L"popupGlassSheetBytes",popup?static_cast<double>(popup->glassSheet.bytes):0);Put(data,L"popupMediaMarqueeBytes",popup&&popup->kind==L"@magic/media-popup"?static_cast<double>(popup->marqueeBytes):0);Put(data,L"popupTrayMarqueeBytes",popup&&popup->kind==L"@magic/system-tray"?static_cast<double>(popup->marqueeBytes):0);Put(data,L"popupRefreshFeedbackBytes",popup?static_cast<double>(popup->refreshBytes):0);data.Insert(L"popupVisible",JsonValue::CreateBooleanValue(popup&&popup->visible));Put(data,L"popupKind",popup&&popup->visible?popup->kind:L"");Put(data,L"popupRedraws",popup?static_cast<double>(popup->redraws):0);Put(data,L"retiringPopupCount",static_cast<double>(retiringPopups.size()));size_t retiringBytes=0;for(auto const &old:retiringPopups){retiringBytes+=old->surfaceBytes+old->previewCards.bytes+old->glassSheet.bytes+old->marqueeBytes+old->refreshBytes;if(auto glass=NativeGlassStates().find(old->hwnd);glass!=NativeGlassStates().end())retiringBytes+=glass->second.bytes;}Put(data,L"retiringPopupBytes",static_cast<double>(retiringBytes));Put(data,L"nativeEditCount",popup?static_cast<double>(popup->edits.size()):0);Put(data,L"popupIconBytes",popup?static_cast<double>(popup->appearanceIcons.bytes):0);Put(data,L"taskPreviewCount",popup?static_cast<double>(popup->taskThumbnails.size()):0);Put(data,L"taskPreviewNominalBytes",popup?static_cast<double>(popup->taskPreviewBytes):0);Put(data,L"textFormats",static_cast<double>(graphics.formats.size()));Put(data,L"mediaArtworkBytes",static_cast<double>(mediaArtworkBytes));Put(data,L"mediaOpticsBytes",static_cast<double>(mediaOpticsBytes));Put(data,L"lucideDocuments",static_cast<double>(graphics.lucide.size()));
        Put(data,L"startIconCacheBytes",static_cast<double>(startIcons.bytes));
        Put(data,L"startIconCacheEntries",static_cast<double>(startIcons.values.size()));
        size_t retainedStartBytes=startIcons.bytes;
        if(popup)for(auto const &[key,entry]:startIcons.values){
            auto visible=popup->appearanceIcons.values.find(key);
            if(visible!=popup->appearanceIcons.values.end()&&visible->second.bitmap.get()==entry.icon.bitmap.get())
                retainedStartBytes-=entry.icon.bytes;
        }
        size_t menuBytes=0,menuIconBytes=0; if(menus)for(auto const &level:menus->levels){menuBytes+=level.popup->surfaceBytes;menuIconBytes+=level.popup->appearanceIcons.bytes;}Put(data,L"menuSurfaceBytes",static_cast<double>(menuBytes));Put(data,L"menuIconBytes",static_cast<double>(menuIconBytes));Put(data,L"menuLevels",menus?static_cast<double>(menus->visibleLevels):0);
        Put(data,L"recoverySurfaceBytes",recovery?static_cast<double>(recovery->surfaceBytes):0);Put(data,L"recoveryIconBytes",recovery?static_cast<double>(recovery->icons.bytes):0);data.Insert(L"recoveryVisible",JsonValue::CreateBooleanValue(recovery&&recovery->hwnd));
        size_t previewCardBytes=shell&&shell->preview?shell->preview->previewCards.bytes:0,stageCardBytes=shell&&shell->stage?shell->stage->cardVisuals.bytes+(shell->stage->scrollPrevious?shell->stage->scrollPrevious->cards.bytes:0):0;
        Put(data,L"previewCardBytes",static_cast<double>(previewCardBytes));Put(data,L"stageCardBytes",static_cast<double>(stageCardBytes));Put(data,L"popupPreviewCardBytes",popup?static_cast<double>(popup->previewCards.bytes):0);
        JsonArray desktops;size_t surfaces=CardLifecycleBytes()+previewCardBytes+stageCardBytes+(popup?popup->previewCards.bytes:0)+menuBytes+retiringBytes+(recovery?recovery->surfaceBytes:0),iconBytes=retainedStartBytes+menuIconBytes+(recovery?recovery->icons.bytes:0);for(auto const &window:windows){JsonObject item;Put(item,L"board",window->boardId);Put(item,L"surfaceBytes",static_cast<double>(window->estimatedSurfaceBytes+window->AdditionalSurfaceBytes()));Put(item,L"panelSurfaceBytes",window->panelSurface?static_cast<double>(window->panelPixelWidth)*window->panelPixelHeight*4:0);Put(item,L"iconBytes",static_cast<double>(window->iconBytes));Put(item,L"openFolder",window->folderId);Put(item,L"rootRedraws",static_cast<double>(window->rootRedraws));Put(item,L"panelRedraws",static_cast<double>(window->panelRedraws));Put(item,L"cardRedraws",static_cast<double>(window->cardRedraws));Put(item,L"cardBackdrops",static_cast<double>(window->cardBackdrops.size()));Put(item,L"cardBackdropBytes",static_cast<double>(window->cardBackdropBytes));Put(item,L"cardBlurRadius",window->cardBlurRadius);Put(item,L"gridSurfaceBytes",static_cast<double>(window->gridSurfaceBytes));Put(item,L"gridDockBytes",static_cast<double>(window->gridDockBytes));Put(item,L"folderMorphBytes",static_cast<double>(window->folderMorph?window->folderMorph->bytes:0));Put(item,L"folderAvoidanceBytes",static_cast<double>(window->folderAvoidance?window->folderAvoidance->bytes:0));Put(item,L"outgoingPageBytes",static_cast<double>(window->outgoingPageBytes));surfaces+=window->estimatedSurfaceBytes+window->AdditionalSurfaceBytes()+(window->folderAvoidance?window->folderAvoidance->bytes:0)+(window->folderMorph?window->folderMorph->bytes:0);iconBytes+=window->iconBytes+(window->fileTooltip?window->fileTooltip->appearanceIcons.bytes:0);desktops.Append(item);}data.Insert(L"desktops",desktops);Put(data,L"cardLifecycleBytes",static_cast<double>(CardLifecycleBytes()));
        JsonArray barRows;if(shell){for(auto const &[key,bar]:shell->bars){JsonObject item;Put(item,L"kind",bar->kind);Put(item,L"monitor",bar->monitor);Put(item,L"surfaceBytes",static_cast<double>(bar->SurfaceBytes()));Put(item,L"dissolveMaskBytes",static_cast<double>(bar->dockDissolve.maskBytes));Put(item,L"dissolveLayerBytes",static_cast<double>(bar->dockDissolve.layerBytes));Put(item,L"dissolveError",static_cast<double>(bar->dockDissolve.error));Put(item,L"iconScheme",HonorScheme(model.preferences));Put(item,L"honorCacheBytes",static_cast<double>(honor.bytes));Put(item,L"honorCacheEntries",static_cast<double>(honor.entries.size()));Put(item,L"itemRedraws",static_cast<double>(bar->itemRedraws));Put(item,L"redraws",static_cast<double>(bar->redraws));item.Insert(L"hidden",JsonValue::CreateBooleanValue(bar->edge||!bar->visible));surfaces+=bar->SurfaceBytes();barRows.Append(item);}iconBytes+=shell->iconBytes;}iconBytes+=honor.bytes;for(auto const &[_,icon]:handoffImages)iconBytes+=icon.bytes;for(auto const &[_,icon]:honorServiceIcons)iconBytes+=icon.bytes;for(auto const &[_,icon]:bilibiliIcons)iconBytes+=icon.bytes;iconBytes+=bilibiliLogo.bytes;iconBytes+=userAvatar.bytes;Put(data,L"userAvatarBytes",static_cast<double>(userAvatar.bytes));data.Insert(L"bars",barRows);if(shell&&!shell->bars.empty()){auto snapshot=shell->bars.begin()->second->data;if(snapshot.HasKey(L"webviews"))data.Insert(L"webviews",snapshot.GetNamedArray(L"webviews"));}Put(data,L"surfaceBytes",static_cast<double>(surfaces));Put(data,L"iconBytes",static_cast<double>(iconBytes+(popup?popup->appearanceIcons.bytes:0)));data.Insert(L"graphics",graphics.Metrics());data.Insert(L"lowPowerRendering",JsonValue::CreateBooleanValue(NativeLowPower(model)));data.Insert(L"batterySaverKnown",JsonValue::CreateBooleanValue(model.saverKnown));data.Insert(L"batterySaverActive",JsonValue::CreateBooleanValue(model.saverActive));Put(data,L"powerNotificationSubscriptions",static_cast<double>(powerNotifications.size()));JsonObject request;Put(request,L"op",std::wstring(L"resource-report"));Put(request,L"nonce",Str(p,L"nonce"));request.Insert(L"data",data);Request(request);return;
    }
    lastPacketKind=Str(p,L"type");if(auto found=packetCounts.find(lastPacketKind);found!=packetCounts.end())++found->second;else if(packetCounts.size()<32)packetCounts.emplace(lastPacketKind,1);
    if(stopping)return;
    if(Str(p,L"type")==L"shell-data"&&!graphicsReady){pendingShellData=p;return;}
    if(Str(p,L"type")==L"shell-data"){if(!shell)shell=std::make_unique<NativeShell>(*this);shell->Update(p.GetNamedObject(L"data"));return;}
    auto type=Str(p,L"type");
    if(type==L"grid-settings-open"){
        auto settings=reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(p,L"window")));
        DWORD owner=0;GetWindowThreadProcessId(settings,&owner);
        // MonitorFromWindow uses the previous bounds if Explorer has minimized it.
        auto monitor=owner==parent?MonitorFromWindow(settings,MONITOR_DEFAULTTONEAREST):nullptr;
        auto visible=[](auto const &window){return window->hwnd&&IsWindowVisible(window->hwnd);};
        auto target=std::find_if(windows.begin(),windows.end(),[&](auto const &window){
            return visible(window)&&MonitorFromWindow(window->hwnd,MONITOR_DEFAULTTONULL)==monitor;
        });
        if(target==windows.end())target=std::find_if(windows.begin(),windows.end(),visible);
        bool opened=false;
        if(monitor&&model.desktopRuntime&&target!=windows.end()){
            auto &window=**target;
            if(menus)menus->Close();
            SetForegroundWindow(window.hwnd);
            if(!window.GridEditing()){
                window.CloseFolder(true);
                window.BeginGridEdit();
            }
            opened=window.GridEditing();
        }
        JsonObject reply,result;
        Put(reply,L"op",std::wstring(L"resource-report"));Put(reply,L"nonce",Str(p,L"nonce"));
        result.Insert(L"opened",JsonValue::CreateBooleanValue(opened));reply.Insert(L"data",result);
        Request(reply);
        return;
    }
    if(type==L"settings-close-motion"){
        auto target=reinterpret_cast<HWND>(static_cast<UINT_PTR>(Num(p,L"window")));
        auto deadline=static_cast<ULONGLONG>(Num(p,L"deadline"));
        auto reply=[this,nonce=Str(p,L"nonce")]{
            JsonObject response;
            Put(response,L"op",std::wstring(L"resource-report"));
            Put(response,L"nonce",nonce);
            response.Insert(L"data",JsonObject{});
            Request(response);
        };
        if(!shell||!shell->captionClose||!shell->captionClose->QueueOwnedClose(target,deadline,reply))reply();
        return;
    }
    if(type==L"popup-update"||type==L"popup-hide"||type==L"popup-activate"){
        auto token=Str(p,L"token");
        auto *panel=aiWebPopup&&aiWebPopup->token==token?aiWebPopup.get():popup&&popup->token==token?popup.get():nullptr;
        if(panel){
            if(type==L"popup-update")panel->Update(p);
            else if(type==L"popup-hide")panel->Hide(false);
            else if(panel->visible&&panel->hwnd)SetForegroundWindow(panel->hwnd);
        }
        return;
    }
    if(type==L"popup"){
        auto kind=CanonicalNativePopupId(Str(p,L"kind"));
        Put(p,L"kind",kind);
        bool ai=kind==L"@magic/ai-web";
        auto &panel=ai?aiWebPopup:popup;
        try{if(menus)menus->Close();if(!ai)RetirePopup(kind);if(!panel)panel=std::make_unique<NativePopup>(*this);panel->Show(p);}
        catch(...){if(panel)panel->Hide(false);JsonObject ready;Put(ready,L"op",std::wstring(L"popup-shown"));Put(ready,L"token",Str(p,L"token"));Put(ready,L"window",0.0);ready.Insert(L"shown",JsonValue::CreateBooleanValue(false));Request(ready);Telemetry(L"popup-fallback");}return;
    }
    if(Str(p,L"type")==L"images-invalidated"){
        auto path=Str(p,L"path");
        if(recovery&&recovery->hwnd)recovery->InvalidateImage(path);
        auto matches=[&](std::wstring const &source){return source.size()>=path.size()&&CompareStringOrdinal(source.c_str(),static_cast<int>(path.size()),path.c_str(),static_cast<int>(path.size()),TRUE)==CSTR_EQUAL;};
        startIcons.Invalidate(path);
        if(popup&&popup->visible){
            bool changed=false;
            for(auto const &v:popup->Data().GetNamedArray(L"rows",JsonArray{})){
                auto item=v.GetObject();if(!matches(Str(item,L"image")))continue;
                auto key=Str(item,L"id");
                popup->appearanceIcons.Erase(key);popup->resolvedExecutables.erase(key);changed=true;
            }
            if(changed){
                ++popup->appearanceIconGeneration;popup->iconRequests.clear();popup->pendingAppearanceIcons.clear();
                popup->RequestAppearanceIcons();popup->Draw();
            }
        }
        if(shell){for(auto const &[key,source]:shell->iconSources)if(matches(source)){auto found=shell->icons.find(key);if(found!=shell->icons.end()){shell->iconBytes-=found->second.bytes;shell->icons.erase(found);}shell->pending.erase(key);}shell->RequestIcons();for(auto const &[id,bar]:shell->bars)bar->Draw();}
        return;
    }
    if(Str(p,L"type")==L"icons-invalidated"){
        if(recovery&&recovery->hwnd)recovery->InvalidateIcons(p.GetNamedArray(L"keys"));
        for(auto const &window:windows)if(window->hwnd){
            for(auto const &value:p.GetNamedArray(L"keys")){auto key=std::wstring(value.GetString());auto found=window->icons.find(key);if(found!=window->icons.end()){window->iconBytes-=found->second.bytes;window->icons.erase(found);}window->pendingIcons.erase(key);}
            window->iconVersion++;window->Draw();window->RequestIcons();
        }return;
    }
    if (Str(p, L"type") == L"icons-ready")
    {
        if(recovery&&recovery->hwnd)recovery->IconsReady();
        if(popup&&popup->visible)popup->AppearanceIconsReady();
        if(shell){shell->pending.clear();shell->RequestIcons();}
        for (auto const &w : windows)
            if (w->hwnd)
            {
                w->pendingIcons.clear();
                w->RequestIcons();
            }
        return;
    }
    if(Str(p,L"type")==L"desktop-pages-menu"){
        POINT anchor{static_cast<LONG>(Num(p,L"x")),static_cast<LONG>(Num(p,L"y"))};
        for(auto const &board:model.boards)if(anchor.x>=board.x&&anchor.x<board.x+board.width&&
            anchor.y>=board.y&&anchor.y<board.y+board.height){ShowNativePageMenu(*this,board,anchor);break;}
        return;
    }
    if(Str(p,L"type")==L"notification-capture"){
        if(shell&&shell->authoritative&&Bool(p,L"saved")){
            shell->Toast(shell->authoritative,Str(p,L"title"),-1,Str(p,L"text"),L"@magic/notifications",L"",
                         Str(p,L"id"),Str(p,L"appId"),false,p);
        }else if(shell&&shell->toast)shell->toast->UpdateCapturePreview(p);
        return;
    }
    if(type==L"snip-dock"){
        if(shell)shell->SnipDock(Str(p,L"token"),Bool(p,L"begin"));
        return;
    }
    if(Str(p,L"type")==L"windows-taskbar-visibility"){
        if(shell)shell->SetWindowsTaskbarVisibility(Bool(p,L"shown"));
        return;
    }
    if(Str(p,L"type")==L"user-avatar"){
        LoadNativeUserAvatar(*this,Str(p,L"png"));
        if(shell)for(auto const &[id,bar]:shell->bars)bar->Draw();
        if(popup&&popup->visible&&(popup->kind==L"@magic/user-menu"||popup->kind==L"@magic/power-menu"))popup->Draw();return;
    }
    if(auto activity=model.activity.Update(Str(p,L"type"),p)){
        if(std::wstring_view(activity)==NativeActivity::Usage)usageIcons.reset();
        for(auto const &window:windows){
            if(!window->hwnd||window->foregroundFolder)continue;
            auto board=model.Find(window->boardId);
            if(!board||std::none_of(board->tiles.begin(),board->tiles.end(),[&](auto const &tile){
                return tile.card&&Str(tile.card,L"type")==activity;
            }))continue;
            window->DrawCards(true,activity);
        }
        if(recovery&&recovery->hwnd&&IsWindowVisible(recovery->hwnd))recovery->Draw();
        return;
    }
    if(Str(p,L"type")==L"bilibili-data"){
        model.ReadBilibili(p.GetNamedObject(L"data"));NativeBiliLoadImages(*this);for(auto const &window:windows)if(window->hwnd){window->ResetCardContentMotion(true);window->DrawCards(true,L"system.bilibili");window->ScheduleBilibiliRotation();}if(recovery&&recovery->hwnd)recovery->Draw();return;
    }
    if(Str(p,L"type")==L"weibo-data"){
        model.weiboData=p.GetNamedObject(L"data");if(recovery&&recovery->hwnd)recovery->Draw();
        for(auto const &window:windows)if(window->hwnd)window->DrawCards(true,L"system.weibo");return;
    }
    if(Str(p,L"type")==L"media-data"){
        model.mediaData=p.GetNamedObject(L"data");LoadNativeMediaArtwork(*this,model.mediaData);QueueMusicChoices(*this);for(auto const &window:windows)if(window->hwnd){if(!window->mediaSeekKey.empty()&&!window->MediaSeekCurrent())window->CancelMediaSeek();window->SyncMediaTitles();window->DrawCards(true,L"system.media");window->UpdateCardClock();}return;
    }
    if(type==L"peripheral-notice"){
        // A connection edge is delivered once, never projected into later shell snapshots.
        // Follow the notification policy and its duration without the card timer override.
        if(shell&&shell->hintsInitialized&&shell->authoritative)
            shell->Info(shell->authoritative,Str(p,L"title"),Str(p,L"text"),L"@magic/notifications",p);
        return;
    }
    if(type==L"card-notice"||type==L"dock-pin-result"){
        auto pinToken=static_cast<uint64_t>(Num(p,L"dockPinToken"));
        if(shell&&pinToken)shell->DockPinResult(pinToken,Num(p,L"dockPinRevision",-1));
        if(type==L"dock-pin-result")return;
        if(shell&&!shell->bars.empty()){
            shell->Info(shell->bars.begin()->second->data,Str(p,L"title"),Str(p,L"text"),L"");
            if(shell->toast&&shell->toast->hwnd)SetTimer(shell->toast->hwnd,84,Str(p,L"title")==L"天气"?2000:1400,nullptr);
        }
        return;
    }
    if(Str(p,L"type")==L"weather-data"||Str(p,L"type")==L"clipboard-image"){
        if(Str(p,L"type")==L"weather-data")model.weatherData=p.GetNamedObject(L"data");else LoadClipboardTexture(*this,p.GetNamedObject(L"data"));
        if(recovery&&recovery->hwnd)recovery->Draw();
        for(auto const &window:windows)if(window->hwnd){try{window->DrawCards(true,Str(p,L"type")==L"weather-data"?L"system.weather":L"system.clipboard-image");}catch(hresult_error const&error){JsonObject d;Put(d,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Put(d,L"source",Str(p,L"type"));Telemetry(L"card-update-failed",d);}}return;
    }
    if(Str(p,L"type")==L"encodeck-audio-data"){
        model.encodeckAudioData=p.GetNamedObject(L"data",JsonObject{});for(auto const &window:windows)if(window->hwnd){window->SyncEncoSliders();window->DrawCards(true,L"system.encodeck");}return;
    }
    if(Str(p,L"type")==L"encodeck-data"){
        auto state=p.TryLookup(L"data");if(!state||state.ValueType()!=JsonValueType::Object)return;
        auto previous=model.encodeckData,next=state.GetObject();model.encodeckData=next;
        if(recovery&&recovery->hwnd)recovery->Draw();
        for(auto const &w:windows)if(w->hwnd&&IsWindowVisible(w->hwnd)){try{
            auto board=model.Find(w->boardId);auto tile=board?std::find_if(board->tiles.begin(),board->tiles.end(),[&](auto const &t){return t.card&&Str(t.card,L"type")==L"system.encodeck"&&w->IsOnscreen(t.key)&&!w->DragSourceHidden(t.key);}):std::vector<Tile>::iterator{};
            if(board&&tile!=board->tiles.end()){model.encodeckData=previous;w->ChangeCardContent(*tile,[&]{model.encodeckData=next;});}else model.encodeckData=next;
            w->SyncEncoSliders();w->DrawCards(true,L"system.encodeck");}catch(hresult_error const&error){JsonObject d;Put(d,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Put(d,L"source",Str(p,L"type"));Telemetry(L"card-update-failed",d);}}
        return;
    }
    if(Str(p,L"type")==L"card-data"){
        // The packet owns one immutable current resource snapshot.
        model.cardData=p.GetNamedObject(L"data");
        if(popup&&popup->visible&&popup->pickerShowsStatus&&!popup->dismissing)popup->Draw();
        if(recovery&&recovery->hwnd)recovery->Draw();
        for(auto const &w:windows)if(w->hwnd){try{w->RefreshResourceCards();}catch(hresult_error const&error){JsonObject d;Put(d,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Telemetry(L"card-update-failed",d);}}
        return;
    }
    auto snapshot = p.TryLookup(L"snapshot");
    if (snapshot && snapshot.ValueType() == JsonValueType::Object && model.AcceptsSnapshot(snapshot.GetObject()))
    {
        auto previousHonor=model.honorData;
        auto previousHandoff=model.handoffData;
        auto previousScheme=HonorScheme(model.preferences);bool previousRecycleFull=model.recycleFull,previousHonorSignedIn=model.honorSignedIn;auto previousIconIdentity=model.iconIdentityVersion;
        auto previousPreferences=model.preferences;
        auto previousWorkspace=model.workspaceVersion,previousCatalog=model.cardCatalogVersion;int previousRecovery=model.recoveryCount;
        model.Read(snapshot.GetObject());
        const bool honorChanged=previousHonorSignedIn!=model.honorSignedIn||NativeSnapshotChanged(previousHonor,model.honorData);
        const bool handoffChanged=NativeSnapshotChanged(previousHandoff,model.handoffData);
        const bool preferencesChanged=NativeSnapshotChanged(previousPreferences,model.preferences);
        previousHonor=nullptr;previousHandoff=nullptr;previousPreferences=nullptr;
        // Overlap dictionary startup with first-window setup. Never walk closed
        // folders or issue a warm-up on animation frames / subsequent snapshots.
        if(!started&&Bool(model.preferences,L"desktopIconNames",true)) {
            for(auto const& board:model.boards) {
                if(std::any_of(board.tiles.begin(),board.tiles.end(),[](Tile const& tile) {
                    return tile.folder.empty()&&!tile.card&&NativeFileLabel::MightNeedWords(tile.name);
                })) {
                    graphics.fileLabels.PrepareDictionary();
                    break;
                }
            }
        }
        if(previousRecovery!=model.recoveryCount&&shell&&shell->authoritative)shell->Update(shell->authoritative);
        if(model.recoveryCount==0&&recovery)recovery->Close();
        if(previousScheme!=HonorScheme(model.preferences)){honor.Scheme(HonorScheme(model.preferences));if(shell)for(auto const &[id,bar]:shell->bars){bar->toolbarSvg.documents.clear();for(auto &[key,v]:bar->toolbarVisuals)v.rasterKey.clear();}}
        if(preferencesChanged||
           graphics.translucency!=NativeTranslucencyFor(model)||graphics.liquid!=NativeLiquidOptions::Read(model.preferences)){
            RefreshRenderPolicy();
        }
        if(previousCatalog!=model.cardCatalogVersion||previousIconIdentity!=model.iconIdentityVersion||previousHonorSignedIn!=model.honorSignedIn)for(auto const &window:windows){window->desktopStamp.valid=false;window->panelStamp.valid=false;}
        if(previousScheme!=HonorScheme(model.preferences)&&popup&&popup->visible)popup->Draw();
        bool wasStarted=started;
        StartWindows();
        if(started&&pendingShellData){auto pending=pendingShellData;pendingShellData=nullptr;Packet(to_string(pending.Stringify()));}
        if(wasStarted&&model.desktopRuntime&&previousWorkspace!=model.workspaceVersion){
            for(auto const &board:model.boards){
                auto found=std::find_if(windows.begin(),windows.end(),[&](auto const &window){return !window->foregroundFolder&&window->hwnd&&window->boardId==board.id;});
                if(found==windows.end()){windows.push_back(std::make_unique<Window>(*this,board.id));windows.back()->Create(0);}
                else{auto &window=**found;SetWindowPos(window.hwnd,nullptr,board.x,board.y,board.width,board.height,SWP_NOZORDER|SWP_NOACTIVATE);window.Register();}
            }
            for(auto const &window:windows)if(window->hwnd&&!model.Find(window->boardId)){if(window->foregroundFolder)window->RetireFolderHost();else DestroyWindow(window->hwnd);}
        }
        for (auto const &w : windows){
            w->Apply();
            if(previousHonorSignedIn!=model.honorSignedIn)w->DrawCards(true,L"system.storage");
            if(honorChanged)w->DrawCards(true,L"system.honor-service");
            if(handoffChanged)w->DrawCards(true,L"system.handoff");
        }
        CardLifecycleSnapshot();
        TrimNativeHandoffImages(*this);
        if(!model.honorData||!model.honorData.GetNamedArray(L"items",JsonArray{}).Size()){honorServiceIcons.clear();honorServicePng.clear();}
        for(auto const &window:windows){std::erase_if(window->honorServicePages,[&](auto const &v){return !window->Find(v.first);});std::erase_if(window->honorServiceFocus,[&](auto const &v){return !window->Find(v.first);});std::erase_if(window->weiboFocus,[&](auto const &v){return !window->Find(v.first);});std::erase_if(window->todoScrolls,[&](auto const &v){return !window->Find(v.first);});std::erase_if(window->todoSelectedDays,[&](auto const &v){return !window->Find(v.first);});std::erase_if(window->weatherHourPages,[&](auto const &v){return !window->Find(v.first);});}
        if(shell)for(auto const &[id,bar]:shell->bars)if(!bar->dock||previousScheme!=HonorScheme(model.preferences)||previousRecycleFull!=model.recycleFull){bar->Layout();bar->Draw();}
    }
    if (p.HasKey(L"ok") && !Bool(p, L"ok") && !Bool(p,L"background"))
    {
        auto error = Str(p, L"error");
        HWND owner=nullptr;
        for (auto const &w : windows)
            if (w->hwnd)
            {
                w->status = error;
                w->Draw();
                if(w->renameHost)owner=w->renameHost;else if(!owner)owner=w->hwnd;
            }
        // Errors must not enter a modal nested message loop on the render/IPC
        // thread. A stale Shell menu can fail while other panels are active.
        if(model.desktopRuntime&&owner&&shell&&shell->authoritative)
            shell->Info(shell->authoritative,L"桌面操作",error,L"");
    }
    long long id = static_cast<long long>(Num(p, L"id"));
    auto callback = callbacks.find(id);
    if (callback != callbacks.end())
    {
        auto action = std::move(callback->second);
        callbacks.erase(callback);
        action(p);
    }
}
void App::BenchmarkTick()
{
    if(popupCycles){PopupBenchmarkTick();return;}
    if (windows.empty() || !windows[0]->hwnd || !windows[0]->benchmark)
    {
        KillTimer(relay, 71);
        return;
    }
    auto &w = *windows[0];
    if (!tick)
    {
        SetTimer(relay, 71, 450, nullptr);
        w.Snapshot(L"benchmark-cycles");
    }
    if (tick < cycles * 2)
    {
        if (tick % 2 == 0)
        {
            auto b = model.Find(w.boardId);
            auto folder = std::find_if(b->tiles.begin(), b->tiles.end(),
                                       [](auto const &t) { return t.items.size() == 240; });
            if (folder != b->tiles.end())
                w.OpenFolder(folder->key);
        }
        else
            w.CloseFolder();
        tick++;
        return;
    }
    if (tick == cycles * 2)
    {
        w.Snapshot(L"benchmark-idle-after");
        tick++;
        SetTimer(relay, 71, model.components?30000:5000, nullptr);
        return;
    }
    KillTimer(relay, 71);
    w.benchmark = false;
    w.Snapshot(L"benchmark-complete");
    SetTimer(relay, 72, 500, nullptr);
}
void App::PopupSnapshot(std::wstring const &phase)
{
    auto value=graphics.Metrics();Put(value,L"shows",popup?static_cast<double>(popup->shows):0);Put(value,L"hides",popup?static_cast<double>(popup->hides):0);Put(value,L"popupRedraws",popup?static_cast<double>(popup->redraws):0);Put(value,L"popupSurfaceBytes",popup?static_cast<double>(popup->surfaceBytes):0);Put(value,L"textFormatCount",static_cast<double>(graphics.formats.size()));Put(value,L"shellBars",shell?static_cast<double>(shell->bars.size()):0);Put(value,L"nativeEdits",popup?static_cast<double>(popup->edits.size()):0);Telemetry(phase,value);
}
void App::PopupBenchmarkTick()
{
    if(windows.empty()||!windows[0]->hwnd||!windows[0]->benchmark){KillTimer(relay,71);if(popup)popup->Hide(false);return;}
    if(tick==0){SetTimer(relay,71,700,nullptr);PopupSnapshot(L"benchmark-popup-cycles");}
    if(tick<popupCycles*2){
        if(tick%2==0){
            if(!popup)popup=std::make_unique<NativePopup>(*this);JsonObject packet,payload,position,data,account;
            std::wstring kinds[]={L"@magic/calendar-popup",L"@magic/keyboard-selector",L"@magic/user-menu",L"@magic/quick-settings",L"@magic/media-popup",L"@magic/network-popup",L"@magic/bluetooth-popup",L"@magic/notifications",L"@magic/system-tray",L"@magic/apps-menu",L"@magic/task-switcher",L"@magic/power-menu"};Put(packet,L"kind",kinds[(tick/2)%12]);Put(packet,L"token",L"fixture-"+std::to_wstring(tick));
            RECT window{};GetWindowRect(windows[0]->hwnd,&window);Put(position,L"x",static_cast<double>(window.right-60));Put(position,L"y",static_cast<double>(window.top+60));payload.Insert(L"desiredPosition",position);Put(payload,L"alignX",std::wstring(L"End"));Put(payload,L"alignY",std::wstring(L"Start"));packet.Insert(L"payload",payload);
            Put(data,L"language",std::wstring(L"zh-CN"));Put(data,L"startOfWeek",std::wstring(L"Monday"));data.Insert(L"preview",JsonValue::CreateBooleanValue(true));JsonArray layouts;
            for(int i=0;i<2;i++){JsonObject row;Put(row,L"language",std::wstring(i?L"英语（美国）":L"简体中文（中国大陆）"));Put(row,L"name",std::wstring(i?L"美式键盘":L"微软拼音"));Put(row,L"id",i?std::wstring(L"00000409"):std::wstring(L"00000804"));Put(row,L"handle",i?std::wstring(L"0409:00000409"):std::wstring(L"0804:00000804"));row.Insert(L"active",JsonValue::CreateBooleanValue(i==0));layouts.Append(row);}data.Insert(L"layouts",layouts);if((tick/2)%12>=3){JsonArray entries;for(int i=0;i<14;i++){JsonObject row;Put(row,L"id",L"fixture-row-"+std::to_wstring(i));Put(row,L"label",L"原生控件 "+std::to_wstring(i+1));Put(row,L"detail",std::wstring(L"隔离样本，不执行系统操作"));Put(row,L"control",std::wstring(i==0?L"range":i==1?L"text":L"button"));Put(row,L"value",0.6);row.Insert(L"enabled",JsonValue::CreateBooleanValue(i!=1));entries.Append(row);}data.Insert(L"rows",entries);Put(data,L"title",kinds[(tick/2)%12]);data.Insert(L"taskArgs",JsonObject{});}packet.Insert(L"data",data);
            Put(account,L"version",model.frontendVersion);Put(account,L"name",std::wstring(L"隔离样本"));account.Insert(L"accountAvailable",JsonValue::CreateBooleanValue(false));packet.Insert(L"account",account);popup->Show(packet);
        }else if(popup)popup->Hide();
        ++tick;return;
    }
    if(tick==popupCycles*2){++tick;PopupSnapshot(L"benchmark-popup-idle-after");SetTimer(relay,71,30000,nullptr);return;}
    KillTimer(relay,71);windows[0]->benchmark=false;PopupSnapshot(L"benchmark-popup-complete");SetTimer(relay,72,500,nullptr);
}
void App::Shutdown()
{
    CancelCardLifecycle(false);
    bilibiliLogo={};bilibiliLogoTried=false;bilibiliIcons.clear();bilibiliPng.clear();honor.Clear();usageIcons.reset();handoffImages.clear();handoffImageKeys.clear();honorServiceIcons.clear();honorServicePng.clear();
    if(stopping)return;
    stopping=true;
    SetCutFeedback(0);
    recovery.reset();desktopCorners.reset();
    for(auto token:powerNotifications)UnregisterPowerSettingNotification(token);powerNotifications.clear();
    // Stop producers first. No packet/callback may re-enter a partly destroyed
    // popup, bar or desktop window during synchronous User32 destruction.
    pipe.Stop();callbacks.clear();
    menus.reset();ClearRetiringPopups();if(popup)popup->Hide(false);popup.reset();aiWebPopup.reset();shell.reset();
    KillTimer(relay, 71);
    KillTimer(relay, 72);
    for (auto const &w : windows)
        if (w->hwnd)
            DestroyWindow(w->hwnd);
    windows.clear();clipboardBitmap=nullptr;mediaArtwork=nullptr;mediaArtworkBytes=0;ResetNativeMusicOptics(*this);mediaArtworkLuma=-1;mediaArtworkEncoded.clear();pendingShellData=nullptr;
}
LRESULT CALLBACK App::RelayProc(HWND hwnd, UINT m, WPARAM w, LPARAM l)
{
    auto self = reinterpret_cast<App *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    if (m == WM_NCCREATE)
    {
        self = static_cast<App *>(reinterpret_cast<CREATESTRUCTW *>(l)->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    if (!self)
        return DefWindowProcW(hwnd, m, w, l);
    try
    {
        if (m == PacketMessage)
        {
            if (w)
            {
                self->shutdownRequested=true;self->QueueRenderWork();
                return 0;
            }
            std::unique_ptr<std::string> bytes(reinterpret_cast<std::string *>(l));
            if(NativeRenderScope::busy||self->mutatingFolderHosts||!self->deferredRenderPackets.empty()){
                if(self->deferredRenderPackets.size()>=128||self->deferredRenderBytes+bytes->size()>8*1024*1024)throw std::runtime_error("Deferred render packet bound");
                self->deferredRenderBytes+=bytes->size();self->deferredRenderPackets.push_back(std::move(bytes));
                if(NativeRenderScope::busy)NativeRenderScope::needsDrain=true;else PostMessageW(hwnd,DeferredRenderPackets,0,0);
                return 0;
            }
            self->Packet(*bytes);
            return 0;
        }
        if(m==DeferredRenderPackets){
            if(NativeRenderScope::busy){NativeRenderScope::needsDrain=true;return 0;}
            if(self->mutatingFolderHosts)return 0;
            if(self->shutdownRequested){self->Shutdown();PostQuitMessage(1);return 0;}
            if(self->stopping)return 0;
            if(self->cardLifecycle&&self->cardLifecycle->finishRequested)self->CancelCardLifecycle();
            if(self->deviceRecoveryPending)self->Recover();
            if((std::exchange(self->glassEnvironmentPending,false)&&self->graphics.liquid.enabled&&
               self->graphics.liquidPermitted!=NativeGlassAvailable())||self->powerPolicyPending)self->RefreshRenderPolicy();
            PrepareQueuedMusicChoices(*self);
            self->FlushFolderHosts();
            if(self->recovery&&self->recovery->closePending)self->recovery->FlushClose();
            if(self->shell){
                std::vector<std::wstring> dragBars;
                for(auto const &[key,bar]:self->shell->bars){
                    if(bar->dpiRefreshPending)bar->RefreshDpi();
                    if(!bar->deferredDragInput.empty())dragBars.push_back(key);
                }
                for(auto const &key:dragBars){
                    auto bar=self->shell->bars.find(key);
                    if(bar!=self->shell->bars.end())bar->second->FlushDragInput();
                }
                if(self->shell->geometryDeferred)self->shell->RefreshGeometry();
            }
            for(auto const &window:self->windows)if(window->displayChangePending)window->RefreshDisplay();
            if(!self->deferredRenderPackets.empty()){auto bytes=std::move(self->deferredRenderPackets.front());self->deferredRenderPackets.pop_front();self->deferredRenderBytes-=bytes->size();self->Packet(*bytes);if(!self->deferredRenderPackets.empty())PostMessageW(hwnd,DeferredRenderPackets,0,0);}
            return 0;
        }
        if(m==WM_CLIPBOARDUPDATE){
            auto &cut=self->cutFeedback;
            auto current=GetClipboardSequenceNumber();
            if(cut.sequence&&cut.sequence!=current){
                if(DesktopCutFeedback::Matches(cut.sequence,current,cut.token,cut.token?DesktopCutFeedback::ReadToken():0))cut.sequence=current;
                else self->SetCutFeedback(0);
            }
            return 0;
        }
        if(m==WM_POWERBROADCAST){
            if(w==PBT_POWERSETTINGCHANGE&&l){if(NativePowerPolicy::Accept(self->model,*reinterpret_cast<POWERBROADCAST_SETTING const*>(l)))self->QueuePowerPolicy();}
            else if(w==PBT_APMPOWERSTATUSCHANGE)self->CheckPowerStatus();
            return TRUE;
        }
        if(m==NativeClockPreferenceMessage){if(self->shell)self->shell->ClockPreferenceChanged();return 0;}
        if(m==WM_APP+22){SetTimer(hwnd,76,32,nullptr);return 0;}
        if(m==WM_TIMER&&w==76){KillTimer(hwnd,76);if(self->shell)self->shell->RefreshGeometry();return 0;}
        if(m==WM_TIMER&&w==NativeTopEdgeWindows::Timer){if(self->shell)self->shell->topEdgeWindows.Settle();else KillTimer(hwnd,w);return 0;}
        if(m==WM_TIMER&&w==75){KillTimer(hwnd,75);for(auto const &window:self->windows)if(window->folderId.empty()&&!window->closing&&window->panelSurface){window->panel.Brush(nullptr);window->panel.Shadow(nullptr);window->panelSurface=nullptr;window->panelStamp.valid=false;window->estimatedSurfaceBytes=static_cast<size_t>(window->rootPixelWidth)*window->rootPixelHeight*4;}self->graphics.Trim();return 0;}
        if(m==CardLifecycleComplete){if(self->CardLifecycleRunning(static_cast<uint64_t>(w)))self->CancelCardLifecycle();return 0;}
        if(m==WM_TIMER&&w==CardLifecycleTimer){if(self->cardLifecycle&&GetTickCount64()>=self->cardLifecycle->deadline){KillTimer(hwnd,CardLifecycleTimer);self->CancelCardLifecycle();}return 0;}
        if(m==WM_TIMER&&w==RetiringPopupTimer){self->ClearRetiringPopups();return 0;}
        if(m==WM_TIMER&&w==74){KillTimer(hwnd,74);if(!self->popup||!self->popup->visible)self->graphics.Trim();return 0;}
        if(m==WM_TIMER&&w==NativeStartIconCache::IdleTimer){
            KillTimer(hwnd,w);
            if(!self->popup||!self->popup->visible||self->popup->kind!=L"@magic/apps-menu"){
                self->startIcons.Clear();
                if(!self->popup||!self->popup->visible)self->graphics.Trim();
            }
            return 0;
        }
        if (m == WM_TIMER && w == 71)
        {
            self->BenchmarkTick();
            return 0;
        }
        if (m == WM_TIMER && w == 72)
        {
            self->Shutdown();
            return 0;
        }
    }
    catch (hresult_error const &error)
    {
        try
        {
            JsonObject d;
            Put(d, L"error", std::wstring(error.message()));Put(d,L"hresult",static_cast<double>(static_cast<int32_t>(error.code())));Put(d,L"packetKind",self->lastPacketKind);Put(d,L"rendererPid",static_cast<double>(GetCurrentProcessId()));Put(d,L"message",static_cast<double>(m));
            if(self->shell&&self->lastPacketKind==L"shell-data")Put(d,L"shellUpdatePhase",std::wstring(self->shell->updatePhase));
            self->Telemetry(L"fatal", d);
        }
        catch (...)
        {
        }
        self->Shutdown();
        PostQuitMessage(2);
    }
    catch (std::exception const &error)
    {
        try
        {
            JsonObject detail;
            Put(detail, L"error", std::wstring(to_hstring(error.what())));
            Put(detail,L"packetKind",self->lastPacketKind);Put(detail,L"rendererPid",static_cast<double>(GetCurrentProcessId()));Put(detail,L"message",static_cast<double>(m));
            self->Telemetry(L"fatal-std", detail);
        }
        catch (...)
        {
        }
        self->Shutdown();
        PostQuitMessage(2);
    }
    return DefWindowProcW(hwnd, m, w, l);
}
// Pure geometry checks: no windows, file transactions, devices, or simulated input.
int CheckFolderGeometry()
{
    int checked = 0, failed = 0;
    auto check = [&](bool pass) {
        checked++;
        if (!pass)
            failed++;
    };
    D2D1_RECT_F panel{100, 100, 660, 918}, content{120, 164, 640, 898};
    for(int columns:{2,4})for(int rows:{2,3}){
        NativeFolderCover::Layout<D2D1_RECT_F> cover({0,0,400,300},columns,rows);
        for(int index=0;index<cover.MainCount(50);++index){auto r=cover.Cell(index);check(cover.HitMain((r.left+r.right)/2,(r.top+r.bottom)/2,50)==index);}
        auto corner=cover.Corner();check(cover.HitMain((corner.left+corner.right)/2,(corner.top+corner.bottom)/2,50)==-1);
        auto caption=cover.Caption();check(cover.HitMain((caption.left+caption.right)/2,(caption.top+caption.bottom)/2,50)==-1);
        auto first=cover.Cell(0);check(cover.HitMain((first.left+first.right)/2,(first.top+first.bottom)/2,0)==-1);
    }
    check(DropScope(true, panel, 100, 100) == FolderDropScope::Folder);
    check(DropScope(true, panel, 659.9f, 917.9f) == FolderDropScope::Folder);
    check(DropScope(true, panel, 660, 500) == FolderDropScope::Desktop);
    check(DropScope(true, panel, 99.9f, 500) == FolderDropScope::Desktop);
    check(DropScope(true, panel, 500, 99.9f) == FolderDropScope::Desktop);
    check(DropScope(true, panel, 500, 918) == FolderDropScope::Desktop);
    check(DropScope(false, panel, 300, 300) == FolderDropScope::Desktop);
    check(DropScope(true, panel, 110, 110) == FolderDropScope::Folder); // header is not outside
    check(FolderHitIndex(content, 5, 0, 240, 130, 170) == 0);
    check(FolderHitIndex(content, 5, 0, 240, 220, 170) == -1); // column gap
    check(FolderHitIndex(content, 5, 0, 240, 130, content.top+FolderRowStep(content,5)-7) == -1); // row gap
    check(FolderHitIndex(content, 5, 0, 240, 130, 150) == -1); // header
    auto cell = FolderCellBounds(content, 5, 44, 239);
    check(FolderHitIndex(content, 5, 44, 240, (cell.left + cell.right) / 2, (cell.top + cell.bottom) / 2) ==
          239);
    check(FolderVisibleRange(240, 5, 44, 7) == std::make_pair(220, 240));
    check(FolderVisibleRange(0, 5, 0, 7) == std::make_pair(0, 0));
    check(FolderVisibleRange(24000, 5, 10, 7) == std::make_pair(50, 85)); // independent of total count
    check(FolderHitIndex(content, 5, 0, 0, 130, 170) == -1);
    SurfaceStamp stamp; std::set<std::wstring> selected{L"a"};
    check(!stamp.Matches(1,1,0,L"folder",L"a",L"",selected));
    stamp.Capture(1,1,0,L"folder",L"a",L"",selected);
    check(stamp.Matches(1,1,0,L"folder",L"a",L"",selected));
    check(!stamp.Matches(2,1,0,L"folder",L"a",L"",selected));
    check(!stamp.Matches(1,2,0,L"folder",L"a",L"",selected));
    check(!stamp.Matches(1,1,1,L"folder",L"a",L"",selected));
    check(!stamp.Matches(1,1,0,L"other",L"a",L"",selected));
    check(!stamp.Matches(1,1,0,L"folder",L"b",L"",selected));
    check(!stamp.Matches(1,1,0,L"folder",L"a",L"error",selected));
    check(!stamp.Matches(1,1,0,L"folder",L"a",L"",{}));
    stamp.valid=false;
    check(!stamp.Matches(1,1,0,L"folder",L"a",L"",selected));
    for (float dpi : {96.0f, 144.0f, 192.0f})
        check(DropScope(true, panel, 660 * dpi / 96 * 96 / dpi, 500) == FolderDropScope::Desktop);
    for(float scale:{1.f,1.5f,2.f})for(float grab:{0.f,45.25f,184.f})for(int distance:{100,300}){
        auto first=DragImageOrigin(900,grab,scale),last=DragImageOrigin(900+static_cast<long>(distance*scale),grab,scale);
        check(std::abs((last-first)/scale-distance)<=1.f);check(std::abs(first+grab*scale-900)<=.5f);
    }
    std::printf("{\"allPass\":%s,\"checks\":%d,\"failed\":%d}\n", failed ? "false" : "true", checked, failed);
    return failed ? 1 : 0;
}
#include "native-appearance-gallery.h"
#include "../../tools/review/native-grid-settings-checks.h"
#include "../../tools/review/native-flyout-checks.h"
#include "../../tools/review/native-notification-corner-checks.h"
#include "../../tools/review/native-toolbar-volume-wheel-checks.h"
#include "../../tools/review/native-folder-sort-menu-checks.h"
#include "../../tools/review/native-folder-context-checks.h"
#include "../../tools/review/native-card-lifecycle-checks.h"
#include "../../tools/review/native-folder-lifecycle-checks.h"
#include "../../tools/review/native-nov04-feature-checks.h"
#include "../../tools/review/native-v040-acceptance-checks.h"
#include "../../tools/review/native-toolbar-extension-checks.h"
#include "../../tools/review/native-nov04-resource-checks.h"
#include "../../tools/review/native-empty-desktop-checks.h"
#include "../../tools/review/native-contour-motion-checks.h"
#include "../../tools/review/native-folder-return-checks.h"
#include "../../tools/review/native-clock-notify-check.h"
#include "../../tools/review/native-nov07-toolbar-checks.h"
#include "../../tools/review/native-v071-bilibili-checks.h"
#include "../../tools/review/native-v071-handoff-checks.h"
#include "../../tools/review/native-v071-enco-checks.h"
#include "../../tools/review/native-v071-media-checks.h"
#include "../../tools/review/native-handoff-hover-checks.h"
#include "../../tools/review/native-media-follow-checks.h"
#include "../../tools/review/native-card-menu-settings-checks.h"
#include "../../tools/review/native-v073-preview-motion-checks.h"
#include "../../tools/review/native-music-names-checks.h"
#include "../../tools/review/native-nov08-feature-checks.h"
#include "../../tools/review/native-nov09-details-checks.h"
#include "../../tools/review/native-nov08-bug-checks.h"
#include "../../tools/review/native-music-sources-checks.h"
#include "../../tools/review/native-application-audio-ui-checks.h"
#include "../../tools/review/native-panel-title-checks.h"
#include "../../tools/review/native-music-width-checks.h"
#include "../../tools/review/native-music-application-audio-checks.h"
#include "../../tools/review/native-panel-design-rules-checks.h"
#include "../../tools/review/native-card-responsive-checks.h"
#include "../../tools/review/native-high-translucency-checks.h"
#include "../../tools/review/native-panel-corner-actions-checks.h"
#include "../../tools/review/native-continuous-corner-policy-checks.h"
#include "../../tools/review/native-continuous-corner-backend-checks.h"
#include "../../tools/review/native-continuous-corner-performance-checks.h"
#include "../../tools/review/native-settings-ui-checks.h"
#include "../../tools/review/native-ole-feedback-checks.h"
#include "../../tools/review/native-context-motion-checks.h"
#include "../../tools/review/native-desktop-more-checks.h"
#include "../../tools/review/native-dock-menu-checks.h"
#include "../../tools/review/native-card-dependency-checks.h"
#include "../../tools/review/native-grid-motion-checks.h"
#include "../../tools/review/native-center-panel-checks.h"
#include "../../tools/review/native-topbar-compact-checks.h"
#include "../../tools/review/native-preview17-ui-checks.h"
#include "../../tools/review/native-preview18-feature-checks.h"
#include "../../tools/review/native-display-recovery-checks.h"
#include "../../tools/review/native-display-lifecycle-checks.h"
#include "../../tools/review/native-ui-batch-checks.h"
#include "../../tools/review/native-dock-followup-checks.h"
#include "../../tools/review/native-oct29-followup-checks.h"
#include "../../tools/review/native-start-menu-checks.h"
#include "../../tools/review/native-nov10-ui-checks.h"
#include "../../tools/review/native-close-fixture-checks.h"
#include "../../tools/review/native-tray-motion-checks.h"
#include "../../tools/review/native-card-redesign-checks.h"
#include "../../tools/review/native-panel-redesign-checks.h"
#include "../../tools/review/native-panel-edge-checks.h"
#include "../../tools/review/native-surface-quality-checks.h"
#include "../../tools/review/native-folder-selection-checks.h"
#include "../../tools/review/native-mixed-selection-checks.h"
#include "../../tools/review/native-folder-types-checks.h"
#include "../../tools/review/native-folder-sort-checks.h"
#include "../../tools/review/native-app-drawer-checks.h"
#include "../../tools/review/native-context-redesign-checks.h"
#include "../../tools/review/native-v052-ui-feedback-checks.h"
#include "../../tools/review/native-ui-regression-checks.h"
#include "../../tools/review/native-lucide-pack.h"
#include "native-transition.h"
int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    INITCOMMONCONTROLSEX controls{sizeof(controls),ICC_WIN95_CLASSES};InitCommonControlsEx(&controls);
    HRESULT initialized = OleInitialize(nullptr);
    if (FAILED(initialized))
        return 3;
    // Locale JSON objects hold Windows.Web COM implementations. Empty these
    // static maps while OLE is live; CRT onexit runs after OleUninitialize and
    // otherwise releases vtables from the already unloaded Windows.Web.dll.
    struct ApartmentScope {~ApartmentScope(){NativeShellLocaleCache().clear();NativeClockLocaleCache().clear();winrt::clear_factory_cache();OleUninitialize();}} apartmentScope;
    int result = 0;
    Preview70Theme::Refresh();
    try
    {
        int count = 0;
        auto args = CommandLineToArgvW(GetCommandLineW(), &count);
        if(count==3&&std::wstring(args[1])==L"--export-lucide-pack"){std::wstring output=args[2];LocalFree(args);return ExportLucidePack(output);}
        if(count==4&&std::wstring(args[1])==L"--ui-regression-checks"){std::wstring catalog=args[2],output=args[3];LocalFree(args);try{return CheckUiRegressions(catalog,output);}catch(hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT 0x"<<std::hex<<static_cast<unsigned>(e.code().value)<<" "<<to_string(e.message());return 3;}catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 3;}}
        if(count==3&&std::wstring(args[1])==L"--cards-redesign-checks"){std::wstring output=args[2];LocalFree(args);return CheckCardRedesign(output);}
        if(count==2&&std::wstring(args[1])==L"--nov10-close-fixture"){LocalFree(args);return Nov10CloseFixture::Target();}
        if(count==3&&std::wstring(args[1])==L"--nov10-close-checks"){std::wstring output=args[2];LocalFree(args);try{return Nov10CloseFixture::Check(output);}catch(std::exception const &e){std::ofstream file(std::filesystem::path(output)/L"error.txt");file<<e.what();throw;}catch(hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"error.txt");file<<std::hex<<static_cast<unsigned>(e.code())<<" "<<to_string(e.message());throw;}}
        if(count==3&&std::wstring(args[1])==L"--nov10-ui-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckNov10Ui(output);}catch(hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"error.txt");file<<std::hex<<static_cast<unsigned>(e.code())<<" "<<to_string(e.message());throw;}}
        if (count == 2 && std::wstring(args[1]) == L"--check-geometry")
        {
            LocalFree(args);
            int checked = CheckFolderGeometry();

            return checked;
        }
        if(count==3&&std::wstring(args[1])==L"--start-layout-checks"){std::wstring output=args[2];LocalFree(args);return CheckStartMenuLayout(output);}
        if(count==3&&std::wstring(args[1])==L"--oct29-followup-checks"){std::wstring output=args[2];LocalFree(args);return CheckOct29Followup(output);}
        if(count==3&&std::wstring(args[1])==L"--display-recovery-checks"){std::wstring output=args[2];LocalFree(args);return CheckDisplayRecovery(output);}
        if(count==3&&std::wstring(args[1])==L"--display-lifecycle-checks"){std::wstring output=args[2];LocalFree(args);
            try{return CheckDisplayLifecycle(output);}catch(hresult_error const &error){std::ofstream log{std::filesystem::path(output+L"/failure.txt")};log<<std::hex<<static_cast<uint32_t>(error.code())<<" "<<to_string(error.message());throw;}catch(std::exception const &error){std::ofstream log{std::filesystem::path(output+L"/failure.txt")};log<<error.what();throw;}}
        if(count==3&&std::wstring(args[1])==L"--ui-batch-checks"){std::wstring output=args[2];LocalFree(args);return CheckUiBatch(output);}
        if(count==3&&std::wstring(args[1])==L"--notification-corner-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckNotificationCorners(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--toolbar-volume-wheel-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckToolbarVolumeWheel(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value;return 1;}catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--card-lifecycle-checks"){std::wstring output=args[2];LocalFree(args);return CheckCardLifecycle(output);}
        if(count==3&&std::wstring(args[1])==L"--folder-lifecycle-checks"){std::wstring output=args[2];LocalFree(args);return CheckFolderLifecycle(output);}
        if(count==3&&std::wstring(args[1])==L"--folder-sort-menu-checks"){std::wstring output=args[2];LocalFree(args);return CheckFolderSortMenus(output);}
        if(count==3&&std::wstring(args[1])==L"--folder-context-checks"){std::wstring output=args[2];LocalFree(args);return CheckFolderContexts(output);}
        if(count==3&&std::wstring(args[1])==L"--dock-followup-checks"){std::wstring output=args[2];LocalFree(args);return CheckDockFollowup(output);}
        if(count==3&&std::wstring(args[1])==L"--preview18-feature-checks"){std::wstring output=args[2];LocalFree(args);return CheckPreview18Features(output);}
        if(count==3&&std::wstring_view(args[1])==L"--desktop-appearance-checks"){
            std::filesystem::path output=args[2];LocalFree(args);
            std::filesystem::create_directories(output);
            try{
                App fixture;fixture.graphics.Start();fixture.model.saverKnown=true;
                int materials=CheckOct28Materials(fixture);
                int desktopMenu=CheckDesktopCreationRows(fixture);
                std::ofstream report(output/L"checks.json");
                report<<"{\"allPass\":true,\"materialChecks\":"<<materials<<",\"desktopMenuChecks\":"<<desktopMenu<<"}";
                return 0;
            }catch(winrt::hresult_error const &e){
                std::ofstream(output/L"failure.txt")<<std::hex<<e.code().value<<" "<<to_string(e.message());
            }catch(std::exception const &e){std::ofstream(output/L"failure.txt")<<e.what();}
            return 1;
        }
        if(count==3&&std::wstring(args[1])==L"--context-motion-checks"){std::wstring output=args[2];LocalFree(args);return CheckContextMotion(output);}
        if(count==3&&std::wstring(args[1])==L"--apps-input-checks"){std::wstring output=args[2];LocalFree(args);return CheckAppsInputFixture(output);}
        if(count==3&&std::wstring(args[1])==L"--apps-wheel-checks"){std::wstring output=args[2];LocalFree(args);return CheckAppsInputFixture(output,true);}
        if(count==4&&std::wstring(args[1])==L"--desktop-more-checks"){std::wstring replies=args[2],output=args[3];LocalFree(args);return CheckDesktopMore(replies,output);}
        if(count==3&&std::wstring(args[1])==L"--dock-menu-checks"){std::wstring output=args[2];LocalFree(args);return CheckDockMenus(output);}
        if(count==4&&std::wstring(args[1])==L"--card-dependency-checks"){std::wstring catalog=args[2],output=args[3];LocalFree(args);
            try{return CheckCardDependencies(catalog,output);}catch(winrt::hresult_error const &e){std::ofstream log{std::filesystem::path(output+L"/failure.txt")};log<<winrt::to_string(e.message());throw;}catch(std::exception const &e){std::ofstream log{std::filesystem::path(output+L"/failure.txt")};log<<e.what();throw;}}
        if(count==3&&std::wstring(args[1])==L"--contour-motion-checks"){std::wstring output=args[2];LocalFree(args);return CheckContourMotion(output);}
        if(count==3&&std::wstring(args[1])==L"--folder-return-checks"){std::wstring output=args[2];LocalFree(args);return CheckFolderDragReturn(output);}
        if(count==3&&std::wstring(args[1])==L"--mixed-selection-checks"){std::wstring output=args[2];LocalFree(args);return CheckMixedSelection(output);}
        if(count==3&&std::wstring(args[1])==L"--nov04-resource-platform-cache"){std::wstring output=args[2];LocalFree(args);return CheckNov04Resources(output,true);}
        if(count==3&&std::wstring(args[1])==L"--nov04-resource-checks"){std::wstring output=args[2];LocalFree(args);return CheckNov04Resources(output);}
        if(count==3&&std::wstring(args[1])==L"--empty-desktop-checks"){std::wstring output=args[2];LocalFree(args);return CheckEmptyDesktopResources(output,false);}
        if(count==3&&std::wstring(args[1])==L"--empty-desktop-baseline"){std::wstring output=args[2];LocalFree(args);return CheckEmptyDesktopResources(output,true);}
        if(count==3&&std::wstring(args[1])==L"--toolbar-extension-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckToolbarExtensions(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--v040-acceptance-checks"){std::wstring output=args[2];LocalFree(args);return CheckV040Acceptance(output);}
        if(count==3&&std::wstring(args[1])==L"--nov04-feature-checks"){std::wstring output=args[2];LocalFree(args);return CheckNov04Features(output);}
        if(count==3&&std::wstring(args[1])==L"--clock-notify-check"){std::wstring output=args[2];LocalFree(args);return CheckNativeClockNotify(output);}
        if(count==3&&std::wstring(args[1])==L"--app-drawer-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckAppDrawer(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--folder-selection-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckFolderSelection(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--folder-types-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckFolderTypes(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--folder-sort-geometry-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckFolderSortGeometry(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--context-redesign-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckContextRedesign(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--v052-ui-feedback-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckV052UiFeedback(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"error.txt")<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"error.txt")<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--surface-quality-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckSurfaceQuality(output);}
            catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"error.txt")<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"error.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--panel-edge-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckPanelEdges(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--panel-redesign-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckPanelRedesign(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--tray-motion-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckTrayMotion(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--settings-ui-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckSettingsUi(output);}catch(winrt::hresult_error const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}catch(std::exception const&e){std::ofstream f(std::filesystem::path(output)/L"error.txt");f<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--continuous-corner-performance-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckContinuousCornerPerformance(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"startup-error.txt")<<std::hex<<static_cast<unsigned>(e.code().value)<<" "<<to_string(e.message());return 2;}}
        if(count==3&&std::wstring(args[1])==L"--continuous-corner-backend-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckContinuousCornerBackend(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"startup-error.txt")<<std::hex<<static_cast<unsigned>(e.code().value)<<" "<<to_string(e.message());return 2;}}
        if(count==3&&std::wstring(args[1])==L"--continuous-corner-policy-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckContinuousCornerPolicy(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"startup-error.txt")<<std::hex<<static_cast<unsigned>(e.code().value)<<" "<<to_string(e.message());return 2;}}
        if(count==3&&std::wstring(args[1])==L"--panel-corner-actions-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckPanelCornerActions(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"startup-error.txt")<<std::hex<<static_cast<unsigned>(e.code().value)<<" "<<to_string(e.message());return 2;}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"startup-error.txt")<<e.what();return 2;}}
        if(count==3&&(std::wstring(args[1])==L"--music-sources-checks"||std::wstring(args[1])==L"--toolbar-contrast-sampling")){std::wstring command=args[1],output=args[2];LocalFree(args);
            try{return command==L"--music-sources-checks"?CheckMusicSources(output):CheckToolbarContrastSampling(output);}catch(winrt::hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<std::hex<<static_cast<unsigned long>(e.code().value)<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<e.what();return 1;}}
        if(count==3&&std::wstring(args[1])==L"--card-responsive-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckCardResponsive(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt",std::ios::app)<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--high-translucency-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckHighTranslucency(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt",std::ios::app)<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--panel-design-rules-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckPanelDesignRules(output);}catch(winrt::hresult_error const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<std::hex<<static_cast<unsigned long>(e.code().value)<<" "<<to_string(e.message());return 2;}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--music-application-audio-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckMusicApplicationAudio(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt",std::ios::app)<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--music-width-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckMusicWidth(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt",std::ios::app)<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--panel-title-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckPanelTitles(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--application-audio-ui-checks"){std::wstring output=args[2];LocalFree(args);try{return CheckApplicationAudioUi(output);}catch(std::exception const&e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--music-names-checks"){std::wstring output=args[2];LocalFree(args);
            try{return CheckMusicNames(output);}catch(winrt::hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<std::hex<<static_cast<unsigned long>(e.code().value)<<" "<<to_string(e.message());throw;}
            catch(std::exception const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<e.what();throw;}}
        if(count==3&&std::wstring(args[1])==L"--nov09-details-checks"){std::wstring output=args[2];LocalFree(args);
            try{return CheckNov09Details(output);}catch(winrt::hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<std::hex<<static_cast<unsigned long>(e.code().value)<<" "<<to_string(e.message());return 2;}
            catch(std::exception const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<e.what();return 2;}}
        if(count==3&&std::wstring(args[1])==L"--nov08-feature-checks"){std::wstring output=args[2];LocalFree(args);return CheckNov08Features(output);}
        if(count==3&&std::wstring(args[1])==L"--nov08-bug-checks"){std::wstring output=args[2];LocalFree(args);
            try{return CheckNov08Bugs(output);}catch(winrt::hresult_error const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<std::hex<<static_cast<unsigned long>(e.code().value)<<" "<<to_string(e.message());throw;}
            catch(std::exception const &e){std::ofstream file(std::filesystem::path(output)/L"native-error.txt");file<<e.what();throw;}}
        if(count==3&&std::wstring(args[1])==L"--v073-preview-motion-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckV073PreviewMotion(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--card-menu-settings-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckCardMenuSettings(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--v071-media-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckV071Media(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--media-follow-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckMediaFollow(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--handoff-hover-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckHandoffHover(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--v071-enco-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckV071Enco(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--v071-handoff-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckV071Handoff(output);}catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--v071-bilibili-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckV071Bilibili(output);}
            catch(winrt::hresult_error const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<"HRESULT "<<std::hex<<e.code().value<<" "<<to_string(e.message());return 1;}
            catch(std::exception const &e){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<e.what();return 1;}
        }
        if(count==3&&std::wstring(args[1])==L"--nov07-toolbar-checks"){std::wstring output=args[2];LocalFree(args);return CheckNov07Toolbar(output);}
        if(count==3&&std::wstring(args[1])==L"--ole-feedback-checks"){std::wstring output=args[2];LocalFree(args);return CheckOleReleaseFeedback(output);}
        if(count==3&&std::wstring(args[1])==L"--flyout-checks"){
            std::wstring output=args[2];LocalFree(args);
            try{return CheckFlyouts(output);}
            catch(hresult_error const &error){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<std::hex<<static_cast<unsigned>(error.code())<<" "<<to_string(error.message());return 3;}
            catch(std::exception const &error){std::ofstream(std::filesystem::path(output)/L"failure.txt")<<error.what();return 3;}
        }
        if(count==3&&std::wstring(args[1])==L"--grid-motion-checks"){std::wstring output=args[2];LocalFree(args);return CheckGridMotion(output);}
        if(count==3&&std::wstring(args[1])==L"--center-panel-checks"){std::wstring output=args[2];LocalFree(args);return CheckCenterPanels(output);}
        if(count==3&&std::wstring(args[1])==L"--topbar-compact-checks"){std::wstring output=args[2];LocalFree(args);return CheckTopbarCompact(output);}
        if(count==3&&std::wstring(args[1])==L"--preview17-ui-checks"){std::wstring output=args[2];LocalFree(args);return CheckPreview17Ui(output);}
        if(count==3&&std::wstring(args[1])==L"--grid-settings-checks"){std::wstring output=args[2];LocalFree(args);return CheckGridSettings(output);}
        if(count==4&&(std::wstring(args[1])==L"--appearance-gallery"||std::wstring(args[1])==L"--appearance-gallery-checks"||std::wstring(args[1])==L"--desktop-selection-checks"||std::wstring(args[1])==L"--ui-correction-checks"||std::wstring(args[1])==L"--honor-icon-checks")){
            bool honorOnly=std::wstring(args[1])==L"--honor-icon-checks";bool correctionsOnly=std::wstring(args[1])==L"--ui-correction-checks";bool selectionOnly=std::wstring(args[1])==L"--desktop-selection-checks";bool checks=honorOnly||correctionsOnly||selectionOnly||std::wstring(args[1])==L"--appearance-gallery-checks";std::wstring fixture=args[2],output=args[3];LocalFree(args);
            try{return ExportAppearanceGallery(fixture,output,checks,selectionOnly,correctionsOnly,honorOnly);}
            catch(winrt::hresult_error const &error){std::fprintf(stderr,"Gallery HRESULT %08lx: %s\n",static_cast<unsigned long>(error.code().value),winrt::to_string(error.message()).c_str());throw;}
            catch(std::exception const &error){std::fprintf(stderr,"Gallery: %s\n",error.what());throw;}
        }
        if(count>=2&&std::wstring_view(args[1])==L"--desktop-transition"){
            if(count!=7||(std::wstring_view(args[2])!=L"entrance"&&std::wstring_view(args[2])!=L"exit")){LocalFree(args);return 2;}
            bool entrance=std::wstring_view(args[2])==L"entrance";
            std::wstring marker=args[3],nonce=args[4];
            DWORD owner=wcstoul(args[5],nullptr,10);bool reduce=std::wstring_view(args[6])!=L"0";
            LocalFree(args);
            NativeTransition transition;
            return transition.Run(entrance,std::move(marker),std::move(nonce),owner,reduce);
        }
        std::wstring pipe;
        long long birth = 0;
        App app;
        for (int i = 1; i < count; i++)
        {
            std::wstring arg = args[i];
            if (arg == L"--all-displays")
                app.allDisplays = true;
            else if(arg==L"--interconnect-topdrop")NativeTopDropExperiment=true;
            else if (i + 1 < count)
            {
                auto value = args[++i];
                if (arg == L"--pipe")
                    pipe = value;
                else if (arg == L"--parent")
                    app.parent = wcstoul(value, nullptr, 10);
                else if (arg == L"--parent-created")
                    birth = _wcstoi64(value, nullptr, 10);
                else if (arg == L"--cycles")
                    app.cycles = _wtoi(value);
                else if(arg==L"--popup-cycles")app.popupCycles=_wtoi(value);
            }
        }
        LocalFree(args);
        if (pipe.rfind(L"MagicCompositionTrial-", 0) != 0 || !app.parent || !birth || app.cycles < 0 ||
            app.cycles > 100 || app.popupCycles<0 || app.popupCycles>100 || (app.cycles&&app.popupCycles))
            throw std::runtime_error("Invalid isolated launch");
        app.parentHandle = OpenProcess(SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, app.parent);
        if (!app.parentHandle)
            throw_last_error();
        FILETIME created{}, exit{}, kernel{}, user{};
        if (!GetProcessTimes(app.parentHandle, &created, &exit, &kernel, &user) ||
            static_cast<long long>((static_cast<unsigned long long>(created.dwHighDateTime) << 32) |
                                   created.dwLowDateTime) != birth)
            throw std::runtime_error("Parent identity changed");
        WNDCLASSEXW type{sizeof(type)};
        type.hInstance = instance;
        type.lpfnWndProc = App::RelayProc;
        type.lpszClassName = L"MagicCompositionTrialRelay";
        RegisterClassExW(&type);
        app.relay =
            CreateWindowExW(0, type.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, instance, &app);
        if (!app.relay)
            throw_last_error();
        app.SubscribePower();
        type.style = CS_DBLCLKS;
        type.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        type.lpfnWndProc = Window::WndProc;
        type.lpszClassName = L"MagicCompositionTrialWindow";
        RegisterClassExW(&type);
        app.pipe.Start(pipe, app.parent, app.relay);
        MSG message;
        bool quit = false;
        while (!quit)
        {
            HANDLE handles[2] = {app.parentHandle, app.graphics.budgetEvent};
            DWORD n = app.graphics.budgetEvent ? 2 : 1,
                  wait = MsgWaitForMultipleObjectsEx(n, handles, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            ++app.waitWakes;
            if (wait == WAIT_OBJECT_0)
            {
                app.Shutdown();
                break;
            }
            if (n == 2 && wait == WAIT_OBJECT_0 + 1 && app.graphics.MaintainBudget())
            {
                app.startIcons.Clear();
                for (auto const &w : app.windows)
                    if (w->hwnd)
                    {
                        w->ClearIcons();
                        if (w->folderId.empty())
                        {
                            w->panel.Brush(nullptr);
                            w->panel.Shadow(nullptr);
                            w->panelSurface = nullptr;
                        }
                    }
                app.graphics.Trim();
            }
            while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE))
            {
                app.CountMessage(message.message);
                if (message.message == WM_QUIT)
                {
                    result = static_cast<int>(message.wParam);
                    quit = true;
                    break;
                }
                if(app.popup&&app.popup->visible&&!app.popup->edits.empty()&&IsDialogMessageW(app.popup->hwnd,&message))continue;
                TranslateMessage(&message);
                DispatchMessageW(&message);
            }
        }
        app.Shutdown();
        if(app.relay){MSG pending{};while(PeekMessageW(&pending,app.relay,PacketMessage,PacketMessage,PM_REMOVE))if(!pending.wParam)delete reinterpret_cast<std::string*>(pending.lParam);
            SetWindowLongPtrW(app.relay,GWLP_USERDATA,0);DestroyWindow(app.relay);app.relay=nullptr;}
        if (app.parentHandle)
            CloseHandle(app.parentHandle);
    }
    catch (...)
    {
        result = 3;
    }

    return result;
}
