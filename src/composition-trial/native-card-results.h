#pragma once
namespace NativeStartSearchCard {
inline RECT Place(RECT card,RECT work,int row,int count,int gap){
    LONG width=std::min(work.right-work.left,std::max(card.right-card.left,LONG(row*7)));
    LONG left=std::clamp(card.left,work.left,work.right-width);
    LONG below=std::max(0L,work.bottom-card.bottom-gap),above=std::max(0L,card.top-work.top-gap);
    LONG desired=row*std::clamp(count,1,7);
    bool down=below>=desired||below>=above;
    LONG height=std::min(desired,((down?below:above)/row)*row);
    LONG top=down?card.bottom+gap:card.top-gap-height;
    return {left,top,left+width,top+height};
}
}

// One surface per editor, with the same pose, easing and durations as the
// notification panel. No CPU animation ticks. The closing visual owns no input.
struct CardResultSurface {
    Windows::UI::Composition::Desktop::DesktopWindowTarget target{nullptr};
    SpriteVisual visual{nullptr};
    CompositionDrawingSurface surface{nullptr};
    Preview70Icons icons;
    int width=0,height=0;
    bool above=false,animate=false;
    float unit=1;
    void Motion(bool close){
        auto c=visual.Compositor();
        auto pose=NativeInteractionMotion::Panel(width/unit,height/unit,false,above,1,false);
        visual.CenterPoint({pose.origin.x*unit,pose.origin.y*unit,0});
        float3 scale{pose.scale,pose.scale,1},offset{0,pose.offset.y*unit,0};
        int duration=close?NativeInteractionMotion::CloseMs:NativeInteractionMotion::OpenMs;
        if(!close){visual.Scale(scale);visual.Offset(offset);visual.Opacity(0);}
        NativeInteractionMotion::Vector(c,visual,L"Scale",close?scale:float3{1,1,1},duration);
        NativeInteractionMotion::Vector(c,visual,L"Offset",close?offset:float3{},duration);
        NativeInteractionMotion::Opacity(c,visual,close?0.f:1.f,duration);
    }
    static LRESULT CALLBACK Fade(HWND h,UINT m,WPARAM w,LPARAM l,UINT_PTR id,DWORD_PTR data){
        if(m==WM_NCHITTEST)return HTTRANSPARENT;
        if(m==WM_TIMER&&w==83){KillTimer(h,83);DestroyWindow(h);return 0;}
        if(m==WM_NCDESTROY){
            RemoveWindowSubclass(h,Fade,id);
            delete reinterpret_cast<std::shared_ptr<CardResultSurface>*>(data);
        }
        return DefSubclassProc(h,m,w,l);
    }
    static void Close(Window &s){
        auto h=std::exchange(s.searchPopup,nullptr);
        auto panel=std::move(s.resultSurface);
        if(!h)return;
        if(panel&&panel->visual&&panel->animate&&IsWindowVisible(h)&&s.hwnd&&IsWindow(s.hwnd)){
            try{
                panel->Motion(true);
                auto hold=std::make_unique<std::shared_ptr<CardResultSurface>>(panel);
                if(SetWindowSubclass(h,Fade,83,reinterpret_cast<DWORD_PTR>(hold.get()))){
                    hold.release();
                    SetWindowLongPtrW(h,GWLP_USERDATA,0);
                    SetWindowLongPtrW(h,GWLP_HWNDPARENT,reinterpret_cast<LONG_PTR>(s.hwnd));
                    if(SetTimer(h,83,NativeInteractionMotion::CloseMs+16,nullptr))return;
                }
            }catch(...){}
        }
        DestroyWindow(h);
    }
    void Paint(Window &s,HWND h,RECT r){
        auto &g=s.app.graphics;auto &c=g.compositor;
        bool first=!target;
        if(first){
            check_hresult(c.as<abiComposition::Desktop::ICompositorDesktopInterop>()->CreateDesktopWindowTarget(
                h,TRUE,reinterpret_cast<abiComposition::Desktop::IDesktopWindowTarget**>(put_abi(target))));
            visual=c.CreateSpriteVisual();
            target.Root(visual);
        }
        unit=s.dpi/96.f;
        if(width!=r.right||height!=r.bottom){
            width=r.right;height=r.bottom;
            surface=g.composition.CreateDrawingSurface({float(width),float(height)},Windows::Graphics::DirectX::DirectXPixelFormat::B8G8R8A8UIntNormalized,Windows::Graphics::DirectX::DirectXAlphaMode::Premultiplied);
            visual.Size({float(width),float(height)});
            visual.Brush(c.CreateSurfaceBrush(surface));
        }
        auto draw=surface.as<abiComposition::ICompositionDrawingSurfaceInterop>();
        com_ptr<ID2D1DeviceContext> dc;POINT offset{};
        check_hresult(draw->BeginDraw(nullptr,__uuidof(ID2D1DeviceContext),dc.put_void(),&offset));
        try{
            dc->SetDpi(96,96);
            dc->SetTransform(D2D1::Matrix3x2F::Scale(unit,unit)*D2D1::Matrix3x2F::Translation(float(offset.x),float(offset.y)));
            dc->Clear(D2D1::ColorF(0,0.f));
            NativePaint p(dc.get(),g,s.startSearchDark);
            float w=width/unit,line=s.searchLine/unit,pad=line/3;
            D2D1_RECT_F bounds{0,0,w,height/unit};
            NativeContour::RoundedLayer clip(g,dc.get(),bounds,16);
            p.Fill(bounds,D2D1::ColorF(s.startSearchDark?0x222429:0xf8fafe),0);
            auto muted=D2D1::ColorF(s.startSearchDark?0xaacaf3:0x265891);
            auto ink=D2D1::ColorF(s.startSearchDark?0xf5f7fa:0x18202a);
            if(s.searchRows.empty())p.Label(s.searchStatus,{pad,0,w-pad,line},14,muted);
            for(int i=0;i<s.searchVisible;i++){
                int n=s.searchOffset+i;if(n>=int(s.searchRows.size()))break;
                float y=i*line;
                auto const &row=s.searchRows[n];
                if(n==s.searchIndex)p.Fill({0,y,w,y+line},D2D1::ColorF(s.startSearchDark?0x2e4560:0xddecff),0);
                p.Label(row.first,{pad,y,pad+48,y+line},13,muted);
                float top=y+(line-20)/2;
                D2D1_RECT_F image{pad+49,top,pad+69,top+20};
                bool painted=false;
                if(n<int(s.resultIcons.size())&&!s.resultIcons[n].empty()){
                    auto key=std::to_wstring(n);
                    if(!icons.values.contains(key))icons.Load(g,key,s.resultIcons[n],false,64);
                    painted=icons.Draw(dc.get(),key,image,nullptr,true);
                }
                if(!painted)p.Icon(n==0?L"search":row.first==L"设置"?L"settings":row.first==L"应用"?L"app-window":L"file",image,muted);
                p.Label(row.second,{pad+77,y,w-pad,y+line},14,ink);
            }
            if(int(s.searchRows.size())>s.searchVisible){
                float step=bounds.bottom/s.searchRows.size();
                p.Fill({w-4,s.searchOffset*step,w-2,(s.searchOffset+s.searchVisible)*step},muted,1);
            }
        }catch(...){draw->EndDraw();throw;}
        check_hresult(draw->EndDraw());
        if(first){animate=NativeMotion(s.app.model);if(animate)Motion(false);}
    }
};

inline void Window::ShowCardResults(){
    if(!startSearchEdit)return;
    if(!searchRows.empty()){
        searchRows.front().second=searchRows.size()==1&&!searchStatus.empty()
            ? L"Enter 搜网页 · "+searchStatus : L"按 Enter 用默认浏览器搜索";
    }
    auto box=CardBounds(startSearchKey);
    POINT origin{};if(!ClientToScreen(hwnd,&origin))return;
    auto px=[&](float v){return LONG(std::lround(v*dpi/96));};
    RECT card{origin.x+px(box.left),origin.y+px(box.top),origin.x+px(box.right),origin.y+px(box.bottom)};
    MONITORINFO monitor{sizeof(monitor)};
    if(!GetMonitorInfoW(MonitorFromRect(&card,MONITOR_DEFAULTTONEAREST),&monitor))return;
    searchLine=std::max(int(px(42)),startSearchFontPixels+10);
    auto r=NativeStartSearchCard::Place(card,monitor.rcWork,searchLine,int(searchRows.size()),px(4));
    searchVisible=(r.bottom-r.top)/searchLine;
    if(!searchVisible){if(searchPopup)ShowWindow(searchPopup,SW_HIDE);return;}
    if(!searchPopup){
        static const bool registered=[](){
            WNDCLASSEXW c{sizeof(c)};c.lpfnWndProc=CardResultsProc;c.hInstance=GetModuleHandleW(nullptr);
            c.lpszClassName=L"MagicCardSuggestions";c.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            return RegisterClassExW(&c)!=0;
        }();
        if(!registered)return;
        searchPopup=CreateWindowExW(WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_NOREDIRECTIONBITMAP,L"MagicCardSuggestions",L"搜索结果",
            WS_POPUP,r.left,r.top,r.right-r.left,r.bottom-r.top,startSearchHost,nullptr,GetModuleHandleW(nullptr),this);
        if(!searchPopup)return;
        resultSurface=std::make_shared<CardResultSurface>();
        DWORD round=1;DwmSetWindowAttribute(searchPopup,DWMWA_WINDOW_CORNER_PREFERENCE,&round,sizeof(round));
    }
    if(resultSurface)resultSurface->above=r.bottom<=card.top;
    RECT previous{};GetWindowRect(searchPopup,&previous);
    if(!IsWindowVisible(searchPopup)||!EqualRect(&previous,&r))
        SetWindowPos(searchPopup,HWND_TOP,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOACTIVATE|SWP_SHOWWINDOW);
    NavigateCardResults(0);
}
inline void Window::NavigateCardResults(int delta){
    searchIndex=std::clamp(searchIndex+delta,0,std::max(0,int(searchRows.size())-1));
    searchOffset=std::clamp(searchOffset,std::max(0,searchIndex-searchVisible+1),searchIndex);
    if(searchPopup)InvalidateRect(searchPopup,nullptr,FALSE);
}
inline LRESULT CALLBACK Window::CardResultsProc(HWND h,UINT m,WPARAM w,LPARAM l){
    auto s=reinterpret_cast<Window*>(GetWindowLongPtrW(h,GWLP_USERDATA));
    if(m==WM_NCCREATE){
        s=static_cast<Window*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);
        SetWindowLongPtrW(h,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));
    }
    if(!s)return DefWindowProcW(h,m,w,l);
    if(m==WM_MOUSEACTIVATE)return MA_NOACTIVATE;
    if(m==WM_MOUSEWHEEL){s->NavigateCardResults(GET_WHEEL_DELTA_WPARAM(w)>0?-1:1);return 0;}
    if(m==WM_LBUTTONDOWN||m==WM_LBUTTONUP){
        RECT r{};GetClientRect(h,&r);POINT at{GET_X_LPARAM(l),GET_Y_LPARAM(l)};
        int index=s->searchOffset+at.y/s->searchLine;
        if(!PtInRect(&r,at)||index>=int(s->searchRows.size()))index=-1;
        if(m==WM_LBUTTONDOWN){
            if(index>=0){s->searchPressed=index;s->searchIndex=index;SetCapture(h);s->NavigateCardResults(0);}
        }else{
            bool open=index>=0&&s->searchPressed==index&&GetCapture()==h;
            if(GetCapture()==h)ReleaseCapture();
            if(open){s->searchIndex=index;s->SubmitStartSearch();}
        }
        return 0;
    }
    if(m==WM_CAPTURECHANGED)s->searchPressed=-1;
    if(m==WM_PAINT){
        PAINTSTRUCT ps{};auto dc=BeginPaint(h,&ps);
        RECT client{};GetClientRect(h,&client);
        if(s->resultSurface&&client.right>0&&client.bottom>0){
            try{
                s->resultSurface->Paint(*s,h,client);
                EndPaint(h,&ps);return 0;
            }catch(...){
                s->resultSurface.reset();
                SetWindowLongPtrW(h,GWL_EXSTYLE,GetWindowLongPtrW(h,GWL_EXSTYLE)&~WS_EX_NOREDIRECTIONBITMAP);
                SetWindowPos(h,nullptr,0,0,0,0,SWP_NOZORDER|SWP_NOSIZE|SWP_NOMOVE|SWP_NOACTIVATE|SWP_FRAMECHANGED);
                InvalidateRect(h,nullptr,FALSE);
            }
        }
        bool dark=s->startSearchDark;
        auto fill=[&](RECT r,COLORREF color){SetDCBrushColor(dc,color);FillRect(dc,&r,static_cast<HBRUSH>(GetStockObject(DC_BRUSH)));};
        fill(client,dark?RGB(34,36,41):RGB(248,250,254));
        auto old=SelectObject(dc,s->startSearchFont);SetBkMode(dc,TRANSPARENT);
        int pad=s->searchLine/3;
        auto label=[&](std::wstring const&text,RECT r,bool muted){
            SetTextColor(dc,muted?(dark?RGB(170,202,243):RGB(38,88,145)):(dark?RGB(245,247,250):RGB(24,32,42)));
            DrawTextW(dc,text.c_str(),-1,&r,DT_END_ELLIPSIS|DT_SINGLELINE|DT_VCENTER|DT_NOPREFIX);
        };
        if(s->searchRows.empty()){client.left+=pad;label(s->searchStatus,client,true);}
        for(int i=0;i<s->searchVisible;i++){
            int index=i+s->searchOffset;if(index>=int(s->searchRows.size()))break;
            RECT r{0,i*s->searchLine,client.right,(i+1)*s->searchLine};
            if(index==s->searchIndex)fill(r,dark?RGB(46,69,96):RGB(221,237,255));
            auto const&row=s->searchRows[index];
            r.left=pad;r.right=pad+s->searchLine*2;label(row.first,r,true);
            r.left=r.right;r.right=client.right-pad;label(row.second,r,false);
        }
        if(int(s->searchRows.size())>s->searchVisible){
            int unit=client.bottom/int(s->searchRows.size());
            fill({client.right-4,s->searchOffset*unit,client.right-1,(s->searchOffset+s->searchVisible)*unit},RGB(125,143,163));
        }
        SelectObject(dc,old);EndPaint(h,&ps);return 0;
    }
    return DefWindowProcW(h,m,w,l);
}
inline void Window::QueueCardResults(){
    KillTimer(startSearchHost,1);
    searchLife.reset();searchRows.clear();searchTicket.clear();searchPressed=-1;
    searchIndex=searchOffset=0;searchBusy=searchScheduled=false;
    resultIcons.clear();
    if(startSearchComposing){CardResultSurface::Close(*this);return;}
    RememberStartSearch();
    auto text=StartSearchText(startSearchKey);
    auto begin=text.find_first_not_of(L" \t\r\n");
    if(begin==std::wstring::npos){CardResultSurface::Close(*this);return;}
    searchQuery=text.substr(begin,text.find_last_not_of(L" \t\r\n")-begin+1);
    if(!NativeStartSearchCard::ValidQuery(searchQuery)){CardResultSurface::Close(*this);return;}
    // Row zero is a UI action, never part of the host's ticketed local results.
    // Make it available before the local search debounce, even for a fast Enter.
    searchRows.emplace_back(L"网页",L"按 Enter 用默认浏览器搜索");
    searchStatus=L"正在搜索本机…";
    if(searchPopup)InvalidateRect(searchPopup,nullptr,FALSE);
    searchLife=std::make_shared<int>(0);searchBusy=true;
    searchScheduled=SetTimer(startSearchHost,1,55,nullptr)!=0;
    if(!searchScheduled)RequestCardResults(L"suggest");
}
inline void Window::RequestCardResults(std::wstring phase){
    if(!startSearchEdit||!searchLife||startSearchComposing)return;
    KillTimer(startSearchHost,1);
    auto tile=Find(startSearchKey);if(!tile||!tile->card){EndStartSearch();return;}
    auto box=CardBounds(tile->key);
    POINT point{LONG(std::lround((box.left+box.right)*dpi/192)),LONG(std::lround((box.top+box.bottom)*dpi/192))};
    if(!ClientToScreen(hwnd,&point))return;
    JsonObject request;Put(request,L"op",std::wstring(L"card-action"));Put(request,L"kind",std::wstring(L"start-search"));
    Put(request,L"board",boardId);Put(request,L"cardId",Str(tile->card,L"id"));Put(request,L"query",searchQuery);
    Put(request,L"x",point.x);Put(request,L"y",point.y);Put(request,L"phase",phase);
    if(phase==L"files"||phase==L"open")Put(request,L"ticket",searchTicket);
    if(phase==L"open"||phase==L"web"){
        if(phase==L"open")Put(request,L"choice",searchIndex-1);
        AllowSetForegroundWindow(app.parent);
        if(app.Request(request)){EndStartSearch();Draw();}
        else{searchBusy=false;MessageBeep(MB_ICONWARNING);}
        return;
    }
    if(phase==L"suggest")ShowCardResults();
    if(!app.Request(request,[this,weak=std::weak_ptr<int>(searchLife),phase](JsonObject const& reply){
        if(weak.expired())return;
        if(GetFocus()!=startSearchEdit&&GetForegroundWindow()!=startSearchHost){EndStartSearch();Draw();return;}
        auto result=reply.GetNamedObject(L"result",JsonObject{});
        searchBusy=false;searchStatus=Str(result,L"message");
        if(!Bool(reply,L"ok")||Bool(result,L"stale")||!searchStatus.empty()){
            if(searchStatus.empty())searchStatus=L"搜索暂不可用";
            searchRows.resize(1);
            ShowCardResults();return;
        }
        searchTicket=Str(result,L"ticket");
        searchRows.resize(1);
        resultIcons.assign(1,std::wstring{});
        if(resultSurface)resultSurface->icons.Clear();
        for(auto const&value:result.GetNamedArray(L"rows",JsonArray{})){
            auto row=value.GetObject();resultIcons.push_back(Str(row,L"icon"));searchRows.emplace_back(Str(row,L"group"),Str(row,L"name"));
        }
        searchStatus=Bool(result,L"unavailable")?L"部分搜索源不可用":L"无本机结果";
        if(phase==L"suggest"){
            searchBusy=true;searchStatus=L"正在搜索文件…";
            RequestCardResults(L"files");
        }
        ShowCardResults();
    })){
        searchBusy=false;searchStatus=L"本机搜索繁忙";ShowCardResults();
    }
}
