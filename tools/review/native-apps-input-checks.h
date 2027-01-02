#pragma once
inline LRESULT CALLBACK CountSearchChanges(HWND hwnd,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR context){
    if(message==WM_WINDOWPOSCHANGING||message==WM_SHOWWINDOW||message==WM_SETFONT)
        ++*reinterpret_cast<int*>(context);
    return DefSubclassProc(hwnd,message,w,l);
}
inline int CheckAppsInputs(App &app,std::function<void(char const*)> trace=[](auto){},bool wheelOnly=false){
    int count=0;auto expect=[&](bool ok,char const *why){if(!ok)throw std::runtime_error(why);++count;};
    auto foreground=GetForegroundWindow();
    NativeWheelMotion motion;
    motion.Add(2,0,10,1000);
    float shown=motion.At(1045);
    motion.Add(-1,shown,10,1045);
    expect(motion.At(1045)==shown&&motion.At(1105)<shown,"Reversing wheel input jumped or kept travelling in the old direction");
    motion.Add(1000,shown,10,1105);
    expect(motion.target<=shown+3,"A wheel burst queued an unbounded scroll");
    trace("pinned and recent placement");
    for(float width:{360.f,760.f})for(int pins:{0,3,11,80}){
        NativePopup panel(app);
        panel.kind=L"@magic/apps-menu";panel.width=width;panel.height=515;
        panel.packet=JsonObject::Parse(LR"({"data":{"appsView":"favorites","rows":[]}})");
        auto items=panel.Data().GetNamedArray(L"rows");
        for(int i=0;i<pins;++i){JsonObject item;Put(item,L"id",L"app:"+std::to_wstring(i));items.Append(item);}
        items.Append(JsonObject::Parse(LR"({"id":"apps-recent:owned","label":"Owned recent"})"));
        panel.BuildRows();
        float pinnedEnd=NativeAppsPanel::Top(panel.Data());
        const PopupRow *recent=nullptr;
        for(auto const &row:panel.rows)if(!row.offscreen){
            if(NativeAppsPanel::IsTile(row))pinnedEnd=std::max(pinnedEnd,row.rect.bottom);
            if(NativeAppsPanel::IsRecent(row))recent=&row;
        }
        expect(recent&&std::abs(recent->rect.top-NativeAppsPanel::RecentHeading-pinnedEnd-NativeAppsPanel::RowStep)<.01f,
            "Recent heading did not follow the visible pins with one blank row");
        expect(recent->rect.bottom<panel.height-NativeAppsPanel::Footer,"Recent list overlaps the Start footer");
        if(pins==80)expect(panel.appearanceOverflow>0,"A long pinned list lost its scrollbar");
    }
    WNDCLASSW type{};type.hInstance=GetModuleHandleW(nullptr);type.lpfnWndProc=NativePopup::Proc;type.lpszClassName=L"MagicOwnedPopupInputFixture";RegisterClassW(&type);
    trace("hidden input cycles");for(int cycle=0;cycle<20;cycle++){
        NativePopup panel(app);panel.kind=L"@magic/apps-menu";panel.token=L"input-fixture";panel.width=760;panel.height=510;panel.gridLayout=(cycle/2)%2;panel.dpi=cycle%2?192.f:96.f;
        panel.hwnd=CreateWindowExW(panel.HostStyle(),type.lpszClassName,L"Magic owned apps input fixture",WS_POPUP|WS_CLIPCHILDREN,-30000,-30000,1520,1020,nullptr,nullptr,type.hInstance,&panel);
        if(!panel.hwnd)throw_last_error();panel.visible=true;panel.opening=true;panel.popupRoot=app.graphics.compositor.CreateContainerVisual();
        panel.visual=app.graphics.compositor.CreateSpriteVisual();panel.popupRoot.Children().InsertAtTop(panel.visual);
        panel.life=std::make_shared<PopupLife>();panel.life->owner=&panel;
        panel.inputFont=CreateFontW(-static_cast<int>(13*panel.dpi/96),0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,NativeUiFont::Family().c_str());
        panel.packet=JsonObject::Parse(LR"({"payload":{"alignY":"Center"},"account":{"name":"Fixture"},"data":{"appsView":"all","rows":[{"id":"search","label":"搜索","control":"text"},{"id":"apps-view","label":"收藏"},{"id":"app:owned","label":"Owned app","hasPath":false,"pinned":true}]}})");
        panel.visible=false;panel.BuildRows();expect(panel.edits.empty()&&panel.inputHosts.empty(),"Hidden layout pass created input windows");panel.visible=true;
        panel.BuildRows();auto edit=panel.edits.at(L"search"),host=panel.inputHosts.at(L"search");panel.BuildRows();
        expect(panel.edits.size()==1&&panel.inputHosts.size()==1&&panel.edits.at(L"search")==edit,"Apps update duplicated its search HWND");
        expect(GetParent(edit)==host&&GetWindow(host,GW_OWNER)==panel.hwnd&&panel.InputFamily(edit)&&panel.InputFamily(host),"Input lifetime is not owned by its popup");
        expect((GetWindowLongPtrW(panel.hwnd,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP)&&!(GetWindowLongPtrW(host,GWL_EXSTYLE)&WS_EX_NOREDIRECTIONBITMAP),"Input still shares the Composition redirection plane");
        panel.SetMotionInputs(true);expect(IsWindowVisible(host)&&IsWindowVisible(edit),"Owned input cannot become visible without popup animation");
        auto menu=panel.AppMenuRows(2);expect(menu.Size()==4&&Str(menu.GetAt(1).GetObject(),L"label")==L"固定到底部 Dock"&&
            Str(menu.GetAt(0).GetObject(),L"id")==L"10","An app without a file path offers unsupported commands");
        panel.opening=false;panel.generic=true;auto items=panel.Data().GetNamedArray(L"rows");
        for(int i=0;i<60;++i){JsonObject item;Put(item,L"id",L"app:"+std::to_wstring(i));Put(item,L"label",std::wstring(L"Owned"));items.Append(item);}
        panel.BuildRows();SetWindowTextW(edit,L"search");int changes=0;
        SetWindowSubclass(host,CountSearchChanges,7,reinterpret_cast<DWORD_PTR>(&changes));
        SetWindowSubclass(edit,CountSearchChanges,7,reinterpret_cast<DWORD_PTR>(&changes));
        for(int i=0;i<8;++i){SendMessageW(panel.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(-WHEEL_DELTA)),0);SendMessageW(panel.hwnd,WM_MOUSEMOVE,0,MAKELPARAM(80+i,140));}
        if(NativeMotion(app.model)){
            auto started=panel.appsWheelMotion.started;
            expect(panel.appsWheelArmed&&started&&panel.scroll==0,"Start skipped the timed wheel motion");
            panel.TickAppsWheel(started+28);
            float first=panel.scroll+panel.appsScrollFraction[0];
            panel.TickAppsWheel(started+68);
            expect(first>0&&panel.scroll+panel.appsScrollFraction[0]>first,"Start stopped after the final wheel message");
            panel.TickAppsWheel(started+NativeWheelMotion::Duration);
            expect(!panel.appsWheelArmed,"Start retained its wheel timer at rest");
        }
        expect(panel.visible&&!panel.dismissing&&panel.scroll>0,"Apps popup closed or did not scroll");
        expect(GetWindowTextLengthW(edit)==6&&IsWindowVisible(host)&&IsWindowVisible(edit),"Apps search lost its text or visibility");
        expect(changes==0,"Apps search received redundant position, visibility or font changes during scrolling");
        auto mouse=[&](float x,float y){
            return MAKELPARAM(std::lround(x*panel.dpi/96.f),std::lround(y*panel.dpi/96.f));
        };
        auto dragScrollbarToEnd=[&](bool child){
            auto bar=panel.AppsScrollbar(child);
            expect(bar.maximum>0,"Scrollable Start view is missing its hit track");
            float x=(bar.thumb.left+bar.thumb.right)/2, y=(bar.thumb.top+bar.thumb.bottom)/2;
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,mouse(x,y));
            expect(panel.appsScrollGrab.has_value(),"Pointer press could not grab the visible scrollbar");
            SendMessageW(panel.hwnd,WM_MOUSEMOVE,MK_LBUTTON,mouse(x-80,bar.track.bottom+16));
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,mouse(x-80,bar.track.bottom+16));
            expect(!panel.appsScrollGrab&&(child?panel.appsChildScroll:panel.scroll)==bar.maximum,
                "Releasing outside the track did not reach the end or release the thumb");
        };
        SendMessageW(panel.hwnd,WM_MOUSEWHEEL,MAKEWPARAM(0,static_cast<WORD>(8*WHEEL_DELTA)),0);
        panel.StopAppsWheel();
        panel.ScrollApps(0);
        dragScrollbarToEnd(false);
        expect(changes==0&&GetWindowTextLengthW(edit)==6,"Dragging the scrollbar churned the search control");

        RemoveWindowSubclass(host,CountSearchChanges,7);RemoveWindowSubclass(edit,CountSearchChanges,7);
        if(wheelOnly){panel.FinishHide(false);continue;}
        auto update=JsonObject::Parse(LR"({"token":"input-fixture","data":{"appsView":"favorites","rows":[{"id":"search","control":"text"},{"id":"apps-view","label":"全部应用"}]}})");
        panel.Update(update);expect(IsWindowVisible(edit)&&IsWindowVisible(host),"Pinned view lost its permanent search");
        update=JsonObject::Parse(update.Stringify());update.GetNamedObject(L"data").Insert(L"appsView",Text(L"all"));panel.Update(update);
        expect(IsWindowVisible(edit)&&GetWindowTextLengthW(edit)==0,"All apps lost or failed to reset its search input");
        expect(!NativeStartSearchCard::SubmitKey(WM_KEYDOWN,VK_RETURN,true),"IME composition submitted a search");
        expect(NativeStartSearchCard::SubmitKey(WM_KEYDOWN,VK_RETURN,false),"Search Enter was ignored");
        expect(SendMessageW(edit,WM_KEYDOWN,VK_RETURN,1L<<30)==0,"Held Enter was not consumed");
        RECT rect{},field{};GetWindowRect(edit,&rect);GetWindowRect(host,&field);
        auto row=std::find_if(panel.rows.begin(),panel.rows.end(),[](auto const&r){return r.id==L"search";});
        // Fullscreen uses the card icon margin and field gap. Classic retains its original inset.
        float textInset=panel.gridLayout?28.f+.42f*(row->rect.bottom-row->rect.top):34.f;
        POINT origin{std::lround((row->rect.left+textInset)*panel.dpi/96),std::lround((row->rect.top+4)*panel.dpi/96)};ClientToScreen(panel.hwnd,&origin);
        expect(field.left==origin.x&&field.top==origin.y&&rect.left==field.left&&
            std::abs((rect.top+rect.bottom)-(field.top+field.bottom))<=2,"Search line is not centered in its visible row");
        COLORREF key{};DWORD attributes{};
        expect(GetLayeredWindowAttributes(host,&key,nullptr,&attributes)&&(attributes&LWA_COLORKEY)&&
            key==NativeInputChrome::Matte(panel.dark),"Search still paints an opaque native background");
        expect(panel.InputAt({field.right-3,field.top+1})==edit,"The transparent part of the search still needs to accept clicks");
        if(cycle<2){
            panel.SetDark(true);
            expect(GetLayeredWindowAttributes(host,&key,nullptr,&attributes)&&key==NativeInputChrome::Matte(true),
                "Switching to dark mode uncovered the native search backing");
            panel.SetDark(false);
            expect(GetLayeredWindowAttributes(host,&key,nullptr,&attributes)&&key==NativeInputChrome::Matte(false),
                "Returning to light mode uncovered the native search backing");
            auto pinned=JsonObject::Parse(LR"({"token":"input-fixture","data":{"appsView":"favorites","appsCanGroup":true,"appsRevision":8,"rows":[{"id":"search","control":"text","label":"System search"},{"id":"apps-search-submit","label":"Search"},{"id":"app:drag","label":"Source"},{"id":"app:drop","label":"Target"},{"id":"app:folder","label":"Group","folder":true},{"id":"apps-power","label":"Power"}]}})");
            panel.Update(pinned);panel.generic=true;
            auto index=[&](std::wstring_view id){
                auto row=std::find_if(panel.rows.begin(),panel.rows.end(),[&](auto const &candidate){return candidate.id==id;});
                expect(row!=panel.rows.end(),"Missing Start input fixture row");
                return static_cast<int>(row-panel.rows.begin());
            };
            auto point=[&](int ordinal,float fraction=.5f){
                auto const &box=panel.rows[ordinal].rect;
                return MAKELPARAM(std::lround((box.left+(box.right-box.left)*fraction)*panel.dpi/96.f),
                    std::lround((box.top+box.bottom)*panel.dpi/192.f));
            };
            int source=index(L"app:drag"),target=index(L"app:drop"),groupRow=index(L"app:folder");
            auto from=point(source),to=point(target),group=point(groupRow);
            auto gesture=[&](LPARAM origin,LPARAM destination){
                SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,origin);
                expect(panel.AppsTilePressed()&&!panel.appsGroupDragging,"Pointer press did not select the tile");
                SendMessageW(panel.hwnd,WM_MOUSEMOVE,MK_LBUTTON,destination);
            };
            auto acknowledge=[&](JsonObject const &reply){
                panel.appsDropReady=0;
                panel.Update(reply);
                expect(!panel.appsDropPending&&!panel.appsGroupDragging&&!panel.appsDragImage,
                    "Acknowledged drop retained its feedback");
            };
            auto commands=app.nextId;
            gesture(from,to);
            expect(panel.appsGroupDragging&&panel.appsDropHover==target,"Pointer drag did not highlight the target tile");
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,to);
            expect(app.nextId==commands+1&&panel.appsDropPending,"A drop did not send exactly one command and retain its feedback");
            acknowledge(pinned);
            commands=app.nextId;
            auto edge=point(target,.92f);
            gesture(from,edge);
            expect(panel.appsDrop.action==NativeAppsPanel::MoveAfter&&panel.appsRootShift.gap.right>0,
                "A side drop did not prepare an insertion slot");
            if(NativeMotion(app.model))expect(panel.appsRootShift.sprites.contains(target),"The target did not receive a retained offset animation");
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,edge);
            expect(app.nextId==commands+1&&panel.appsDropPending,"Side drop did not send its change");
            acknowledge(pinned);
            commands=app.nextId;
            gesture(from,group);
            expect(panel.appsDropHover==groupRow,"An existing folder did not highlight during a drag");
            SendMessageW(panel.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,group);
            expect(app.nextId==commands&&panel.appsDropHover<0&&!panel.appsDragImage,"Escape submitted a drop or retained a drag visual");
            gesture(from,MAKELPARAM(4,4));
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,MAKELPARAM(4,4));
            expect(app.nextId==commands&&panel.pressedTray<0&&!panel.appsGroupDragging,"Releasing outside launched an application or retained a drag visual");
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,from);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,from);
            expect(app.nextId==commands+1,"A normal click stopped activating the original tile");

            auto presentation=JsonObject::Parse(pinned.Stringify());
            auto data=presentation.GetNamedObject(L"data");auto rows=data.GetNamedArray(L"rows");
            Put(data,L"appsRevision",9);Put(data,L"appsFolderId",std::wstring(L"app:folder"));Put(data,L"appsFolderTitle",std::wstring(L"Group"));
            Put(data,L"appsFolderTotal",2);data.Insert(L"appsCanMoveMembers",JsonValue::CreateBooleanValue(true));
            data.Insert(L"appsCanGroup",JsonValue::CreateBooleanValue(false));
            for(auto id:{L"app:inside:one",L"app:inside:two",L"apps-folder-close",L"apps-folder-title"}){
                JsonObject row;Put(row,L"id",std::wstring(id));Put(row,L"label",std::wstring(L"Group"));
                if(id==std::wstring_view(L"apps-folder-title"))Put(row,L"control",std::wstring(L"text"));
                rows.Append(row);
            }
            panel.Update(presentation);
            expect(panel.AppsFolderOpen()&&IsWindowVisible(edit),"Opening a folder hid the pinned grid or search field");
            auto titlePoint=point(index(L"apps-folder-title"));
            auto input=panel.edits.at(L"apps-folder-title");
            expect(!IsWindowVisible(input),"Inline title showed its edit before activation");
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,titlePoint);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,titlePoint);
            if(!panel.appsRenaming||!IsWindowVisible(input)||HIWORD(SendMessageW(input,EM_GETSEL,0,0))!=5){
                std::ostringstream detail;detail<<"Rename state "<<panel.appsRenaming<<" visibility "<<IsWindowVisible(input)
                    <<" range "<<HIWORD(SendMessageW(input,EM_GETSEL,0,0))<<" input focus "<<(GetFocus()==input)
                    <<" hit "<<panel.Hit(GET_X_LPARAM(titlePoint)*96/panel.dpi,GET_Y_LPARAM(titlePoint)*96/panel.dpi)
                    <<" expected "<<index(L"apps-folder-title");
                trace(detail.str().c_str());
            }
            expect(panel.appsRenaming&&IsWindowVisible(input)&&HIWORD(SendMessageW(input,EM_GETSEL,0,0))==5,
                "Title click did not focus and select the original name");
            auto renameBounds=panel.rows[index(L"apps-folder-title")].rect;
            auto scale=panel.dpi/96;
            POINT popupOrigin{};ClientToScreen(panel.hwnd,&popupOrigin);
            RECT renameHost{};GetWindowRect(panel.inputHosts.at(L"apps-folder-title"),&renameHost);
            expect(renameHost.left-popupOrigin.x>=renameBounds.left*scale+2*scale&&
                renameHost.right-popupOrigin.x<=renameBounds.right*scale-2*scale&&
                renameHost.top-popupOrigin.y>=renameBounds.top*scale+2*scale&&
                renameHost.bottom-popupOrigin.y<=renameBounds.bottom*scale-2*scale,
                "Owned title input overlaps the painted rename outline");
            SendMessageW(panel.hwnd,WM_KEYDOWN,VK_ESCAPE,0);
            expect(panel.AppsFolderOpen()&&!panel.appsRenaming&&!IsWindowVisible(input),"Rename Escape closed the folder or retained the edit");
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,titlePoint);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,titlePoint);
            SetWindowTextW(input,L"Renamed");
            commands=app.nextId;
            SendMessageW(input,WM_KEYDOWN,VK_RETURN,0);
            expect(app.nextId==commands+1&&panel.AppsFolderOpen()&&!panel.appsRenaming,"Inline rename failed to send a single update");
            auto member=point(index(L"app:inside:one"));
            commands=app.nextId;
            gesture(member,from);
            expect(NativeAppsPanel::IsExtract(panel.appsDrop.action)&&panel.appsRootShift.gap.right>0,
                "Dragging a member into the pinned grid did not make room");
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,from);
            expect(app.nextId==commands+1&&panel.appsDropPending,"Extraction released more than one command or did not commit");
            acknowledge(pinned);
            expect(!panel.AppsFolderOpen()&&IsWindowVisible(edit),"Extraction did not close the folder while preserving search");
            if(panel.appsFolderVisual){
                expect(panel.appsFolderClosing,"Folder dismissal lost its retained closing frame");
                SendMessageW(panel.hwnd,WM_TIMER,NativeAppsPanel::FolderTimer,0);
                expect(!panel.appsFolderVisual,"Closed folder retained a renderer surface");
            }
            auto submit=point(index(L"apps-search-submit"));commands=app.nextId;
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,submit);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,submit);
            expect(app.nextId==commands+1,"Permanent search did not route its submit action");

            auto many=JsonObject::Parse(LR"({"token":"input-fixture","data":{"appsView":"all","appsRevision":11,"appsTotal":150,"appsLoaded":40,"rows":[{"id":"search","control":"text"},{"id":"apps-scroll"}]}})");
            auto catalogPage=[&](int first,int length){
                auto page=JsonObject::Parse(many.Stringify());
                auto data=page.GetNamedObject(L"data");Put(data,L"appsStart",first);Put(data,L"appsLoaded",length);
                auto rows=data.GetNamedArray(L"rows");
                for(int i=0;i<length;++i){JsonObject row;Put(row,L"id",L"app:"+std::to_wstring(first+i));rows.Append(row);}
                return page;
            };
            panel.Update(catalogPage(0,40));
            auto bar=panel.AppsScrollbar(false);float x=(bar.thumb.left+bar.thumb.right)/2;
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,mouse(x,(bar.thumb.top+bar.thumb.bottom)/2));
            SendMessageW(panel.hwnd,WM_MOUSEMOVE,MK_LBUTTON,mouse(x,(bar.track.top+bar.track.bottom)/2));
            int first=panel.appsPendingScroll;
            expect(first>0&&first<bar.maximum,"Scrollbar did not request a virtualized app page");
            auto afterFirst=app.nextId;
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,mouse(x,bar.track.bottom+10));
            expect(app.nextId==afterFirst&&panel.appsQueuedScroll&&panel.appsQueuedScroll->row==bar.maximum,
                "Fast pointer release flooded the pipe or lost the final row");
            panel.Update(catalogPage(first*panel.appsRootGrid.columns,40));
            expect(panel.appsPendingScroll==bar.maximum&&app.nextId==afterFirst+1,
                "Receiving a page did not submit the final scrollbar position");
            int finalStart=bar.maximum*panel.appsRootGrid.columns;
            panel.Update(catalogPage(finalStart,150-finalStart));
            expect(panel.scroll==bar.maximum&&!panel.appsQueuedScroll&&!panel.appsScrollGrab,
                "The last catalog row was unreachable after release");

            auto webSearch=JsonObject::Parse(LR"({"token":"input-fixture","data":{"appsView":"search","rows":[{"id":"search","control":"text","label":"Search"},{"id":"apps-search-submit","label":"Explorer"},{"id":"apps-search-web","label":"Browser search"},{"id":"apps-search-status","label":"No results","control":"label"}]}})");
            auto results=JsonObject::Parse(webSearch.Stringify());
            auto searchRows=results.GetNamedObject(L"data").GetNamedArray(L"rows");
            for(int i=0;i<30;++i){JsonObject row;Put(row,L"id",L"search-result:"+std::to_wstring(i));searchRows.Append(row);}
            panel.Update(results);panel.ScrollApps(0);
            dragScrollbarToEnd(false);

            panel.Update(webSearch);
            constexpr auto query=L"新的查询 & #";
            SetWindowTextW(edit,query);
            auto web=point(index(L"apps-search-web"));commands=app.nextId;
            SendMessageW(panel.hwnd,WM_LBUTTONDOWN,MK_LBUTTON,web);
            SendMessageW(panel.hwnd,WM_LBUTTONUP,0,web);
            expect(app.nextId==commands+1,"Browser search was not offered while local results were empty");
            auto packet=JsonObject::Parse(to_hstring(app.pipe.outgoing.back()));
            auto result=packet.GetNamedObject(L"result");
            expect(Str(packet,L"op")==L"popup-command"&&Str(result,L"id")==L"apps-search-web"&&
                Str(result.GetNamedObject(L"fields"),L"search")==query,
                "Browser search lost the latest text while the local results were stale");
        }
        panel.Hide(false);expect(!IsWindow(edit)&&!IsWindow(host)&&panel.edits.empty()&&panel.inputHosts.empty(),"Input remained alive during panel close");
        panel.BuildRows();panel.SetMotionInputs(true);expect(panel.edits.empty()&&panel.inputHosts.empty(),"Closing update resurrected an input HWND");
        panel.FinishHide();expect(panel.inputHosts.empty()&&panel.composingInputs.empty(),"Input state survived final hide");
    }
    {
        com_ptr<ID2D1DeviceContext> canvas;
        check_hresult(app.graphics.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,canvas.put()));
        NativePaint paint(canvas.get(),app.graphics,false);
        auto label=NativeAppsPanel::TileLabelBounds({0,0,92,NativeAppsPanel::TileHeight});
        for(auto title:{L"实验室安全管理平台\n请遵守所有使用条款和规定",L"Experimental Application With A Very Long Title"}){
            auto text=paint.CardTextLayout(title,label,NativePanelType::Caption,500,DWRITE_TEXT_ALIGNMENT_CENTER,0,true,2,true);
            UINT32 size=0;text->GetLineMetrics(nullptr,0,&size);
            std::vector<DWRITE_LINE_METRICS> lines(size);
            check_hresult(text->GetLineMetrics(lines.data(),size,&size));
            DWRITE_TRIMMING trim{};com_ptr<IDWriteInlineObject> ellipsis;
            check_hresult(text->GetTrimming(&trim,ellipsis.put()));
            expect(size>=2&&lines[0].height+lines[1].height<=text->GetMaxHeight()+.01f&&
                trim.granularity==DWRITE_TRIMMING_GRANULARITY_CHARACTER&&bool(ellipsis),
                "Start tile reserves two complete text lines and fits an ellipsis");
        }
    }
    NativePopup keyboard(app);keyboard.kind=L"@magic/keyboard-selector";keyboard.width=300;keyboard.height=266;
    keyboard.packet=JsonObject::Parse(LR"({"data":{"layouts":[{"id":"owned","handle":"1","language":"Owned","active":true}]}})");
    for(bool available:{false,true}){
        keyboard.Data().Insert(L"inputTargetAvailable",JsonValue::CreateBooleanValue(available));keyboard.BuildRows();
        expect(keyboard.rows.size()==2&&keyboard.rows.front().enabled==available&&keyboard.rows.back().enabled&&keyboard.rows.back().action==L"keyboard-settings","Keyboard panel must remain accessible without an input target");
    }
    auto methods=keyboard.Data().GetNamedArray(L"layouts");
    for(unsigned i=1;i<8;++i){JsonObject item;Put(item,L"id",std::to_wstring(i));methods.Append(item);}
    keyboard.height=NativePanelLayout::KeyboardHeight(3);
    keyboard.BuildRows();
    expect(keyboard.visibleRows==3&&!keyboard.rows[2].offscreen&&keyboard.rows[2].rect.bottom<keyboard.rows.back().rect.top-7&&keyboard.rows[3].offscreen,
        "Third input method must fit fully above Settings on a three-row viewport");
    keyboard.scroll=8;keyboard.BuildRows();
    expect(keyboard.scroll==5&&keyboard.rows[4].offscreen&&!keyboard.rows[7].offscreen&&keyboard.rows[7].enabled,
        "All input methods must be selectable by scrolling on a short screen");
    expect(GetForegroundWindow()==foreground,"Offscreen input cycles stole focus");UnregisterClassW(type.lpszClassName,type.hInstance);return count;
}
inline int CheckAppsInputFixture(std::wstring const &output,bool wheelOnly=false){
    std::filesystem::create_directories(output);std::ofstream progress{std::filesystem::path(output)/L"progress.txt"};
    auto trace=[&](char const *text){progress<<text<<std::endl;};
    try{App app;app.model.synthetic=true;app.model.preferences=JsonObject{};app.graphics.Start();
        int count=CheckAppsInputs(app,trace,wheelOnly);
        size_t idleCacheBytes=0,activeCacheBytes=0;
        if(wheelOnly){
            WNDCLASSW relayType{};
            relayType.hInstance=GetModuleHandleW(nullptr);
            relayType.lpfnWndProc=App::RelayProc;
            relayType.lpszClassName=L"MagicOwnedStartIconIdleFixture";
            RegisterClassW(&relayType);
            app.relay=CreateWindowExW(0,relayType.lpszClassName,L"",0,0,0,0,0,HWND_MESSAGE,nullptr,relayType.hInstance,&app);
            if(!app.relay)throw_last_error();
            com_ptr<ID2D1DeviceContext> dc;
            check_hresult(app.graphics.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,dc.put()));
            auto props=D2D1::BitmapProperties1(D2D1_BITMAP_OPTIONS_NONE,
                D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
            std::array<std::uint32_t,64*64> pixels{};
            for(int i=0;i<24;++i){
                com_ptr<ID2D1Bitmap1> raster;
                check_hresult(dc->CreateBitmap({64,64},pixels.data(),64*4,&props,raster.put()));
                Icon sample;sample.bitmap=raster;sample.bytes=pixels.size()*4;
                app.startIcons.Remember(std::to_wstring(i),{L"fixture",L"",L"",64,std::move(sample)});
            }
            activeCacheBytes=app.startIcons.bytes;
            app.popup=std::make_unique<NativePopup>(app);
            app.popup->kind=L"@magic/apps-menu";
            app.popup->visible=true;
            SendMessageW(app.relay,WM_TIMER,NativeStartIconCache::IdleTimer,0);
            if(!activeCacheBytes||app.startIcons.bytes!=activeCacheBytes)throw std::runtime_error("Idle trim cleared an open Start pane");
            app.popup->visible=false;
            SendMessageW(app.relay,WM_TIMER,NativeStartIconCache::IdleTimer,0);
            idleCacheBytes=app.startIcons.bytes;
            if(idleCacheBytes)throw std::runtime_error("Retained Start icons survived idle trim");
            DestroyWindow(app.relay);app.relay=nullptr;
            count+=2;
        }
        std::ofstream report{std::filesystem::path(output)/L"checks.json"};
        report<<"{\"allPass\":true,\"checks\":"<<count<<",\"activeCacheBytes\":"<<activeCacheBytes
              <<",\"idleCacheBytes\":"<<idleCacheBytes<<",\"desktopSwitched\":false}";return 0;
    }catch(winrt::hresult_error const &e){trace(to_string(e.message()).c_str());return 1;}
    catch(std::exception const &e){trace(e.what());return 1;}
}
