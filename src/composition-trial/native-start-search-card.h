#pragma once
#include "native-start-search-layout.h"
#include "native-input-chrome.h"
#include "native-card-results.h"
inline void Window::RememberStartSearch(){
    if(!startSearchEdit||startSearchKey.empty())return;
    auto tile=Find(startSearchKey);if(!tile||!tile->card||Str(tile->card,L"type")!=NativeStartSearchCard::Type)return;
    std::wstring text(static_cast<size_t>(std::min(NativeStartSearchCard::QueryLimit,GetWindowTextLengthW(startSearchEdit)))+1,L'\0');
    text.resize(GetWindowTextW(startSearchEdit,text.data(),static_cast<int>(text.size())));
    startSearchDrafts[startSearchKey]=std::move(text);
}
inline void Window::EndStartSearch(bool cancel,bool restoreFocus){
    searchLife.reset();searchRows.clear();searchTicket.clear();searchQuery.clear();
    CardResultSurface::Close(*this);resultIcons.clear();
    if(startSearchHost)KillTimer(startSearchHost,1);
    bool owned=startSearchEdit&&(GetFocus()==startSearchEdit||GetForegroundWindow()==startSearchHost);
    if(cancel&&!startSearchKey.empty())startSearchDrafts[startSearchKey]=startSearchBefore;
    else RememberStartSearch();
    ++startSearchGeneration;startSearchComposing=false;startSearchDeferredBlur=false;
    auto field=std::exchange(startSearchEdit,nullptr),host=std::exchange(startSearchHost,nullptr);
    if(field){RemoveWindowSubclass(field,StartSearchEditProc,1);ShowWindow(field,SW_HIDE);DestroyWindow(field);}
    if(host){SetWindowLongPtrW(host,GWLP_USERDATA,0);ShowWindow(host,SW_HIDE);DestroyWindow(host);}
    if(startSearchFont){DeleteObject(startSearchFont);startSearchFont=nullptr;}startSearchFontPixels=0;
    startSearchKey.clear();startSearchPage.clear();startSearchBefore.clear();
    desktopStamp.valid=false;
    if(restoreFocus&&owned&&hwnd&&IsWindowVisible(hwnd)){SetForegroundWindow(hwnd);SetFocus(hwnd);}
}
inline void Window::SyncStartSearch(){
    // The map is session-only and bounded by this board's maximum 64 cards.
    std::erase_if(startSearchDrafts,[&](auto const&entry){auto tile=Find(entry.first);return !tile||!tile->card||Str(tile->card,L"type")!=NativeStartSearchCard::Type;});
    if(startSearchDrafts.size()>64)startSearchDrafts.clear();
    if(!startSearchHost)return;
    auto tile=Find(startSearchKey);auto board=app.model.Find(boardId);
    if(!tile||!tile->card||Str(tile->card,L"type")!=NativeStartSearchCard::Type||!board||board->pageId!=startSearchPage||
       !hwnd||!IsWindowVisible(hwnd)||IsIconic(hwnd)||sessionPaused||GridEditing()||!folderId.empty()||app.stageDesktopHidden||
       !NativeStartSearchCard::Size(static_cast<int>(Num(tile->card,L"columns")),static_cast<int>(Num(tile->card,L"rows")))||cardLifecycleHidden==startSearchKey||(app.model.desktopRuntime&&desktopVisibility==false)){
        EndStartSearch();return;
    }
    auto bounds=CardBounds(tile->key);auto content=NativeCardGeometry::RenderContent(*tile,bounds);
    auto local=NativeStartSearchCard::Layout(content.x,content.y).field;
    float scale=(bounds.right-bounds.left)/content.x;
    RECT r{static_cast<LONG>(std::lround((bounds.left+local.left*scale)*dpi/96)),static_cast<LONG>(std::lround((bounds.top+local.top*scale)*dpi/96)),
           static_cast<LONG>(std::lround((bounds.left+local.right*scale)*dpi/96)),static_cast<LONG>(std::lround((bounds.top+local.bottom*scale)*dpi/96))};
    RECT client{};GetClientRect(hwnd,&client);
    if(r.left<0||r.top<0||r.right>client.right||r.bottom>client.bottom||r.right-r.left<24||r.bottom-r.top<12){EndStartSearch();return;}
    POINT at{r.left,r.top};if(!ClientToScreen(hwnd,&at)){EndStartSearch();return;}
    bool dark=Preview70Theme::systemDark;
    if(startSearchDark!=dark){startSearchDark=dark;NativeInputChrome::Layer(startSearchHost,dark);RedrawWindow(startSearchEdit,nullptr,nullptr,RDW_INVALIDATE);}
    int height=r.bottom-r.top,width=r.right-r.left;
    float body=NativeCardType::Font(NativeCardType::Body,NativeCardType::ReadabilityFloor(RootUnit()),scale);
    int pixels=std::max(1,static_cast<int>(std::lround(std::min(body*scale*dpi/96,height*.72f))));
    if(startSearchFontPixels!=pixels){
        SendMessageW(startSearchEdit,WM_SETFONT,reinterpret_cast<WPARAM>(GetStockObject(DEFAULT_GUI_FONT)),FALSE);
        if(startSearchFont)DeleteObject(startSearchFont);
        startSearchFont=CreateFontW(-pixels,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,NativeUiFont::Family().c_str());
        startSearchFontPixels=pixels;SendMessageW(startSearchEdit,WM_SETFONT,reinterpret_cast<WPARAM>(startSearchFont),TRUE);
    }
    RECT actual{};GetWindowRect(startSearchHost,&actual);
    if(actual.left!=at.x||actual.top!=at.y||actual.right-actual.left!=width||actual.bottom-actual.top!=height)
        SetWindowPos(startSearchHost,nullptr,at.x,at.y,width,height,SWP_NOZORDER|SWP_NOACTIVATE);
    if(searchPopup&&IsWindowVisible(searchPopup)&&searchLife)ShowCardResults();
    int line=std::min(height,NativeInputChrome::LineHeight(startSearchEdit)+2);
    RECT textBox{};GetWindowRect(startSearchEdit,&textBox);MapWindowPoints(nullptr,startSearchHost,reinterpret_cast<POINT*>(&textBox),2);
    if(textBox.left!=0||textBox.top!=(height-line)/2||textBox.right-textBox.left!=width||textBox.bottom-textBox.top!=line)
        SetWindowPos(startSearchEdit,nullptr,0,(height-line)/2,width,line,SWP_NOZORDER|SWP_NOACTIVATE);
}
inline void Window::BeginStartSearch(std::wstring key){
    auto tile=Find(key);if(!hwnd||!tile||!tile->card||Str(tile->card,L"type")!=NativeStartSearchCard::Type||
       !NativeStartSearchCard::Size(static_cast<int>(Num(tile->card,L"columns")),static_cast<int>(Num(tile->card,L"rows")))||GridEditing()||!folderId.empty())return;
    if(startSearchKey==key&&startSearchEdit){SetForegroundWindow(startSearchHost);SetFocus(startSearchEdit);return;}
    EndStartSearch();EndRename();if(app.menus)app.menus->Close();Select(key);
    auto board=app.model.Find(boardId);if(!board)return;
    startSearchKey=key;startSearchPage=board->pageId;startSearchBefore=StartSearchText(key);
    static bool registered=[](){WNDCLASSEXW c{sizeof(c)};c.lpfnWndProc=StartSearchHostProc;c.hInstance=GetModuleHandleW(nullptr);c.lpszClassName=L"MagicCompositionStartSearchInput";c.hCursor=LoadCursorW(nullptr,IDC_IBEAM);if(!RegisterClassExW(&c))throw_last_error();return true;}();(void)registered;
    startSearchHost=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,L"MagicCompositionStartSearchInput",NativeStartSearchCard::Hint,WS_POPUP|WS_CLIPCHILDREN,-30000,-30000,1,1,hwnd,nullptr,GetModuleHandleW(nullptr),this);
    if(!startSearchHost){auto error=GetLastError();EndStartSearch();check_hresult(HRESULT_FROM_WIN32(error));return;}
    startSearchDark=Preview70Theme::systemDark;NativeInputChrome::Layer(startSearchHost,startSearchDark);
    startSearchEdit=CreateWindowExW(0,L"EDIT",startSearchBefore.c_str(),WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL,0,0,1,1,startSearchHost,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!startSearchEdit){auto error=GetLastError();EndStartSearch();check_hresult(HRESULT_FROM_WIN32(error));return;}
    SendMessageW(startSearchEdit,EM_SETLIMITTEXT,NativeStartSearchCard::QueryLimit,0);
    SendMessageW(startSearchEdit,EM_SETCUEBANNER,TRUE,reinterpret_cast<LPARAM>(NativeStartSearchCard::Hint));
    SetWindowSubclass(startSearchEdit,StartSearchEditProc,1,reinterpret_cast<DWORD_PTR>(this));
    SyncStartSearch();if(!startSearchHost)return;
    ShowWindow(startSearchEdit,SW_SHOW);ShowWindow(startSearchHost,SW_SHOWNORMAL);SetForegroundWindow(startSearchHost);SetFocus(startSearchEdit);
    SendMessageW(startSearchEdit,EM_SETSEL,0,-1);
    QueueCardResults();desktopStamp.valid=false;Draw();
}
inline void Window::SubmitStartSearch(){
    if(!startSearchEdit||startSearchComposing||!searchLife)return;
    if(searchIndex<0||searchIndex>=int(searchRows.size()))return;
    RequestCardResults(searchIndex==0?L"web":L"open");
}
inline bool Window::StartSearchPointer(float x,float y){
    if(GetKeyState(VK_MENU)&0x8000||!folderId.empty())return false;
    auto tile=Find(Hit(x,y));
    if(tile&&tile->card&&Str(tile->card,L"type")==NativeStartSearchCard::Type&&!GridEditing()){
        auto box=CardBounds(tile->key);auto content=NativeCardGeometry::RenderContent(*tile,box);
        auto point=NativeCardGeometry::Point(*tile,box,x,y);NativeStartSearchCard::Layout layout(content.x,content.y);
        if(Inside(layout.field,point.x,point.y)){
            auto key=tile->key;
            ++app.inputEpoch;BeginStartSearch(key);
            if(startSearchEdit){
                POINT at{static_cast<LONG>(std::lround(x*dpi/96)),static_cast<LONG>(std::lround(y*dpi/96))};
                if(ClientToScreen(hwnd,&at))NativeInputChrome::ForwardMouse(startSearchEdit,WM_LBUTTONDOWN,MK_LBUTTON,at);
            }
            return true;
        }
    }
    if(startSearchHost){EndStartSearch();desktopStamp.valid=false;Draw();}
    return false;
}
inline LRESULT CALLBACK Window::StartSearchHostProc(HWND host,UINT message,WPARAM w,LPARAM l){
    auto self=reinterpret_cast<Window*>(GetWindowLongPtrW(host,GWLP_USERDATA));
    if(message==WM_NCCREATE){self=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(host,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
    if(self){
        if(message==WM_TIMER&&w==1){
            KillTimer(host,1);
            if(std::exchange(self->searchScheduled,false)&&self->searchBusy&&self->searchTicket.empty())self->RequestCardResults(L"suggest");
            return 0;
        }
        if(message==WM_COMMAND&&HIWORD(w)==EN_CHANGE&&reinterpret_cast<HWND>(l)==self->startSearchEdit){self->QueueCardResults();return 0;}
        if(message==WM_CTLCOLOREDIT)return reinterpret_cast<LRESULT>(NativeInputChrome::EditBrush(reinterpret_cast<HDC>(w),Preview70Theme::systemDark));
        if(message==WM_ERASEBKGND){NativeInputChrome::Erase(host,reinterpret_cast<HDC>(w),Preview70Theme::systemDark);return 1;}
        if(message==WM_SETFOCUS&&self->startSearchEdit){SetFocus(self->startSearchEdit);return 0;}
        if(message==WM_CLOSE){self->EndStartSearch(false,true);self->Draw();return 0;}
        if(message==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE)PostMessageW(self->hwnd,StartSearchBlurMessage,self->startSearchGeneration,0);
    }
    return DefWindowProcW(host,message,w,l);
}
inline LRESULT CALLBACK Window::StartSearchEditProc(HWND field,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    auto self=reinterpret_cast<Window*>(data);
    if(message==WM_KEYDOWN||message==WM_LBUTTONDOWN)++self->app.inputEpoch;
    if(message==WM_IME_STARTCOMPOSITION){self->startSearchComposing=true;self->QueueCardResults();}
    if(message==WM_IME_ENDCOMPOSITION){self->startSearchComposing=false;self->QueueCardResults();if(self->startSearchDeferredBlur)PostMessageW(self->hwnd,StartSearchBlurMessage,self->startSearchGeneration,0);}
    if(message==WM_MOUSEWHEEL&&self->searchPopup&&IsWindowVisible(self->searchPopup)){
        self->NavigateCardResults(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1);return 0;
    }
    if(message==WM_GETDLGCODE)return DLGC_WANTALLKEYS;
    if(NativeStartSearchCard::SubmitKey(message,w,self->startSearchComposing)){
        if(!(l&(1L<<30)))self->SubmitStartSearch(); // Ignore auto-repeat, including a held IME confirmation key.
        return 0;
    }
    if(message==WM_KEYDOWN&&!self->startSearchComposing){
        if(w==VK_DOWN||w==VK_UP){self->NavigateCardResults(w==VK_DOWN?1:-1);return 0;}
        if(w==VK_ESCAPE){self->EndStartSearch(true,true);self->Draw();return 0;}
        if(w==VK_TAB){self->EndStartSearch(false,true);self->Draw();return 0;}
    }
    if(message==WM_CHAR&&(w==VK_RETURN||w==VK_ESCAPE||w==VK_TAB))return 0;
    if(message==WM_KILLFOCUS)PostMessageW(self->hwnd,StartSearchBlurMessage,self->startSearchGeneration,0);
    if(message==WM_NCDESTROY)RemoveWindowSubclass(field,StartSearchEditProc,1);
    return DefSubclassProc(field,message,w,l);
}
