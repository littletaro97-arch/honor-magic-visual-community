#pragma once
// Keep native editing, IME and selection in the owned text plane. Its
// keyed background reveals the recessed Composition field beneath it.
inline bool NativePopup::InputFamily(HWND window)const{
    if(!window)return false;for(auto const &[_,host]:inputHosts)if(window==host||IsChild(host,window))return true;return false;
}
inline void NativePopup::SetDark(bool value)
{
    if(dark==value)return;
    dark=value;
    for(auto const &[_,host]:inputHosts){
        NativeInputChrome::Layer(host,dark);
        RedrawWindow(host,nullptr,nullptr,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    }
}

inline HWND NativePopup::EnsureInput(PopupRow const &row){
    if(auto found=edits.find(row.id);found!=edits.end())return found->second;
    bool number=row.action==L"power-timer-field";
    WNDCLASSW type{};type.lpfnWndProc=InputHostProc;type.hInstance=GetModuleHandleW(nullptr);type.lpszClassName=L"MagicCompositionInputHost";type.hCursor=LoadCursorW(nullptr,IDC_IBEAM);RegisterClassW(&type);
    HWND parent=CreateWindowExW(WS_EX_TOOLWINDOW|WS_EX_LAYERED,type.lpszClassName,L"",WS_POPUP|WS_CLIPCHILDREN,-30000,-30000,1,1,hwnd,nullptr,type.hInstance,this);
    if(!parent)throw_last_error();
    NativeInputChrome::Layer(parent,dark);
    BOOL disable=TRUE;
    DwmSetWindowAttribute(parent,DWMWA_TRANSITIONS_FORCEDISABLED,&disable,sizeof(disable));
    auto value=row.id==L"folder-name"?Str(Data(),L"favoriteFolderName"):row.id==L"music-custom-text"?Str(Data(),L"musicCustomText"):AiWeb()&&row.id==L"ai-custom-address"?Str(Data(),L"aiWebAddress"):L"";
    HWND edit=CreateWindowExW(0,L"EDIT",value.c_str(),WS_CHILD|WS_TABSTOP|ES_AUTOHSCROLL|(row.control==L"password"?ES_PASSWORD:0)|(number?ES_NUMBER|ES_CENTER:0),0,0,1,1,parent,nullptr,GetModuleHandleW(nullptr),nullptr);
    if(!edit){
        auto error=GetLastError();
        DestroyWindow(parent);
        throw_hresult(HRESULT_FROM_WIN32(error));
    }
    inputHosts[row.id]=parent;
    edits[row.id]=edit;
    SendMessageW(edit, EM_SETLIMITTEXT, number?2:row.id==L"music-custom-text"?1024:row.id==L"apps-folder-title"?48:AiWeb()?2048:1024, 0);
    if(row.control==L"password")SendMessageW(edit,EM_SETPASSWORDCHAR,0x25cf,0);
    SetWindowSubclass(edit,InputEditProc,1,reinterpret_cast<DWORD_PTR>(this));
    return edit;
}
inline void NativePopup::ShowInput(std::wstring const &id,bool show){
    auto edit=edits.find(id);if(edit==edits.end())return;show=show&&visible&&!closing&&!dismissing;
    auto setVisible=[show](HWND window){
        if(((GetWindowLongPtrW(window,GWL_STYLE)&WS_VISIBLE)!=0)!=show)
            ShowWindow(window,show?SW_SHOWNOACTIVATE:SW_HIDE);
    };
    if(auto host=inputHosts.find(id);host!=inputHosts.end()){
        if(!show&&PowerTimerPanel()&&!closing&&GetForegroundWindow()==host->second)FocusPowerMenu();
        setVisible(host->second);
    }
    setVisible(edit->second);
}
inline void NativePopup::PlaceInput(std::wstring const &id,int x,int y,int w,int h,bool show,HFONT customFont){
    auto edit=edits.find(id);
    auto host=inputHosts.find(id);
    if(edit==edits.end()||host==inputHosts.end())return;
    auto place=[](HWND window,HWND parent,int left,int top,int w,int h){
        RECT actual{};GetWindowRect(window,&actual);
        if(parent)MapWindowPoints(nullptr,parent,reinterpret_cast<POINT*>(&actual),2);
        if(actual.left!=left||actual.top!=top||actual.right-actual.left!=w||actual.bottom-actual.top!=h)
            SetWindowPos(window,nullptr,left,top,w,h,SWP_NOZORDER|SWP_NOACTIVATE);
    };
    auto field=edit->second;
    auto font=customFont?customFont:inputFont;
    if(reinterpret_cast<HFONT>(SendMessageW(field,WM_GETFONT,0,0))!=font)
        SendMessageW(field,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    if(inputLineHeight<=0&&!customFont)inputLineHeight=NativeInputChrome::LineHeight(field);
    int measured=customFont?NativeInputChrome::LineHeight(field):inputLineHeight;
    int line=std::min(h,measured>0?measured+2:h);
    POINT p{x,y};ClientToScreen(hwnd,&p);
    place(host->second,nullptr,p.x,p.y,w,h);
    place(field,host->second,0,(h-line)/2,w,line);
    ShowInput(id,show);
}

inline HWND NativePopup::InputAt(POINT screen)const
{
    if(!visible||opening||closing||dismissing||resizeInputsBlocked)return nullptr;
    for(auto const &[id,host]:inputHosts){
        RECT rect{};
        if(!IsWindowVisible(host)||!GetWindowRect(host,&rect)||!PtInRect(&rect,screen))continue;
        auto found=edits.find(id);
        if(found!=edits.end()&&IsWindowVisible(found->second)&&IsWindowEnabled(found->second))
            return found->second;
    }
    return nullptr;
}

inline bool NativePopup::InputMouse(UINT message,WPARAM keys,LPARAM position)
{
    if(inputHosts.empty())return false;
    if(message!=WM_LBUTTONDOWN&&message!=WM_LBUTTONDBLCLK&&message!=WM_RBUTTONUP&&message!=WM_SETCURSOR)return false;
    POINT point{GET_X_LPARAM(position),GET_Y_LPARAM(position)};
    if(message==WM_SETCURSOR){
        if(LOWORD(position)!=HTCLIENT||!GetCursorPos(&point))return false;
    }else ClientToScreen(hwnd,&point);
    auto edit=InputAt(point);
    if(!edit)return false;
    if(message==WM_SETCURSOR)SetCursor(LoadCursorW(nullptr,IDC_IBEAM));
    else {
        if(message==WM_LBUTTONDOWN)++app.inputEpoch;
        NativeInputChrome::ForwardMouse(edit,message,keys,point);
    }
    return true;
}

inline D2D1_RECT_F NativePopup::EditSlot(PopupRow const &row)const
{
    auto r=row.rect;
    if(NotificationDrawer()&&NativeNotificationLayout::TimeField(row.id))return r;
    if(LocalPicker()||row.action==L"power-timer-field"||row.action==L"clock-field"||
        (kind==L"@magic/apps-menu"&&(row.id==L"search"||row.id==L"apps-folder-title")))return r;
    r.top+=AiWeb()?22.f:24.f;
    r.bottom=std::min(r.top+32,r.bottom);
    return r;
}

inline bool NativePopup::EditInView(PopupRow const &row)const
{
    if(row.offscreen)return false;
    auto slot=EditSlot(row);
    if(NotificationDrawer()&&NativeNotificationLayout::TimeField(row.id))return row.enabled&&row.id==quietEditing&&slot.top>=quietDrawer.top&&slot.bottom<=quietDrawer.bottom;
    if(row.action==L"power-timer-field")
        return row.enabled&&row.control==L"text"&&(kind!=L"@magic/user-menu"||(slot.top>=100&&slot.bottom<=height-20));
    if(row.id==L"apps-folder-title")return appsRenaming;
    if(row.id==L"search"||LocalPicker())return true;
    float top=FunctionalPanel()||AiWeb()?functionalTop:58.f;
    float bottom=FunctionalPanel()||AiWeb()?functionalBottom:height-16;
    return slot.top>=top&&slot.bottom<=bottom&&slot.bottom>slot.top;
}

inline void NativePopup::PaintEdit(NativePaint &p,PopupRow const &row,float radius)const
{
    auto input=edits.find(row.id);
    bool active=!resizePainting&&input!=edits.end()&&IsWindowVisible(input->second)&&GetFocus()==input->second;
    NativeInputChrome::Paint(p,EditSlot(row),radius,active);
}
inline LRESULT CALLBACK NativePopup::InputHostProc(HWND window,UINT message,WPARAM w,LPARAM l){
    auto self=reinterpret_cast<NativePopup*>(GetWindowLongPtrW(window,GWLP_USERDATA));
    if(message==WM_NCCREATE){self=static_cast<NativePopup*>(reinterpret_cast<CREATESTRUCTW*>(l)->lpCreateParams);SetWindowLongPtrW(window,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(self));}
    if(self){
        if(message==WM_COMMAND||message==WM_CTLCOLOREDIT||message==WM_CTLCOLORSTATIC)
            return SendMessageW(self->hwnd,message,w,l);
        if(message==WM_ERASEBKGND){NativeInputChrome::Erase(window,reinterpret_cast<HDC>(w),self->dark);return 1;}
        if(message==WM_SETFOCUS){auto edit=GetWindow(window,GW_CHILD);if(edit)SetFocus(edit);return 0;}
        if(message==WM_ACTIVATE&&LOWORD(w)==WA_INACTIVE)return SendMessageW(self->hwnd,message,w,l);
        if(message==WM_CLOSE)return SendMessageW(self->hwnd,message,w,l);
    }
    return DefWindowProcW(window,message,w,l);
}
inline LRESULT CALLBACK NativePopup::InputEditProc(HWND edit,UINT message,WPARAM w,LPARAM l,UINT_PTR,DWORD_PTR data){
    auto self=reinterpret_cast<NativePopup*>(data);
    if(self->kind==L"@magic/apps-menu"&&self->edits.contains(L"search")&&self->edits.at(L"search")==edit){
        if(message==WM_CHAR&&(w==VK_RETURN||w==VK_ESCAPE||w==VK_TAB))return 0;
        if(message==WM_KEYDOWN&&!self->composingInputs.contains(edit)){
            if(NativeStartSearchCard::SubmitKey(message,w,false)&&(l&(1L<<30)))return 0;
            if((w==VK_DOWN||w==VK_UP||w==VK_RETURN)&&Str(self->Data(),L"appsView")==L"search"){
                std::vector<int> choices;
                int selected=0;
                for(int i=0;i<int(self->rows.size());++i){
                    auto const &r=self->rows[i];
                    if(!r.enabled||!r.id.starts_with(L"search-result:"))continue;
                    choices.push_back(i);
                    if(r.id==self->searchChoice)selected=int(choices.size());
                }
                if(w==VK_RETURN&&selected){
                    self->Command(self->rows[choices[selected-1]],-1,int(NativeAppsPanel::ContextAction::Open));
                    return 0;
                }
                if(w!=VK_RETURN){
                    selected=std::clamp(selected+(w==VK_DOWN?1:-1),0,int(choices.size()));
                    self->searchChoice=selected?self->rows[choices[selected-1]].id:L"";
                    int bands=std::max(1,int(self->appearanceView/NativeAppsPanel::SearchBand));
                    int first=std::max(0,selected-bands),last=std::max(0,selected-1);
                    self->ScrollApps(std::clamp(self->scroll,first,last),false,0);
                    self->Draw();
                    if(selected)self->Command(self->rows[choices[selected-1]]);
                    return 0;
                }
            }
        }
    }
    if(self->CalendarEditMessage(edit,message,w,l))return 0;
    if(self->QuietEditMessage(edit,message,w))return 0;
    if(message==WM_IME_STARTCOMPOSITION){
        self->composingInputs.insert(edit);
        if(self->kind==L"@magic/apps-menu"&&self->visible)self->Draw();
    }
    if(message==WM_IME_ENDCOMPOSITION){
        self->composingInputs.erase(edit);
        if(self->MusicView())self->ScheduleMusicSave();
        auto search=self->edits.find(self->LocalPicker()?L"picker-search":L"search");
        if((self->kind==L"@magic/apps-menu"||self->LocalPicker())&&search!=self->edits.end()&&search->second==edit){
            if(self->kind==L"@magic/apps-menu"&&self->visible)self->Draw();
            self->changedEdit=edit;
            SetTimer(self->hwnd,83,120,nullptr);
        }
    }
    bool powerInput=(GetWindowLongPtrW(edit,GWL_STYLE)&ES_NUMBER)!=0&&self->PowerTimerPanel();
    if(message==WM_CHAR&&powerInput&&(w==VK_RETURN||w==VK_ESCAPE||w==VK_TAB))return 0;
    if(message==WM_KEYDOWN&&!self->composingInputs.contains(edit)){
        if(self->MusicView()&&w==VK_RETURN){
            self->ScheduleMusicSave(true);
            return 0;
        }
        if(w==VK_ESCAPE||w==VK_RETURN){
            if(w==VK_RETURN&&self->AiWeb()){
                auto save=std::find_if(self->rows.begin(),self->rows.end(),[](auto const &row){return row.id==L"ai-save";});
                if(save!=self->rows.end())self->Activate(static_cast<int>(save-self->rows.begin()));
                return 0;
            }
            if(w==VK_RETURN&&powerInput){
                auto submit=std::find_if(self->rows.begin(),self->rows.end(),[](auto const &row){return row.id==L"power-timer-submit";});
                if(submit!=self->rows.end())self->Activate(static_cast<int>(submit-self->rows.begin()));
                return 0;
            }
            auto title=self->edits.find(L"apps-folder-title");
            if(self->appsRenaming&&title!=self->edits.end()&&title->second==edit){
                self->FinishAppsRename(w==VK_RETURN);return 0;
            }
            return SendMessageW(self->hwnd,message,w,l);
        }
        if(w==VK_TAB&&(self->kind==L"@magic/apps-menu"||powerInput||self->LocalPicker()||self->AiWeb()||self->MusicView())){
            auto current=std::find_if(self->rows.begin(),self->rows.end(),[&](auto const &row){
                auto found=self->edits.find(row.id);return found!=self->edits.end()&&found->second==edit;
            });
            if(current!=self->rows.end())self->focus=static_cast<int>(current-self->rows.begin());
            if(self->appsRenaming)self->FinishAppsRename(true,false);
            SetFocus(self->hwnd);return SendMessageW(self->hwnd,message,w,l);
        }
    }
    if(message==WM_SETFOCUS&&self->appsRenaming&&!self->closing){
        auto title=self->edits.find(L"apps-folder-title");
        if(title!=self->edits.end()&&title->second!=edit)self->FinishAppsRename(true,false);
    }
    if(message==WM_KILLFOCUS&&self->MusicView())self->ScheduleMusicSave(true);
    if((message==WM_SETFOCUS||message==WM_KILLFOCUS)&&self->visible&&!self->closing&&!self->dismissing)
        InvalidateRect(self->hwnd,nullptr,FALSE);
    if(message==WM_NCDESTROY){self->composingInputs.erase(edit);RemoveWindowSubclass(edit,InputEditProc,1);}
    return DefSubclassProc(edit,message,w,l);
}
