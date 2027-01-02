#pragma once
// Implementations use the existing PopupRow command identities and native EDITs.
// The same rectangles feed drawing, hit-testing and UI Automation.
inline bool NativeConnectionRow(PopupRow const &r){return r.id.rfind(L"radio:",0)==0||r.id==L"wifi"||r.id==L"bluetooth";}
inline bool NativePopup::PowerView() const
{
    if(!generic||!packet||kind==L"@magic/apps-menu")return false;auto data=Data();auto value=data.TryLookup(L"rows");if(!value||value.ValueType()!=JsonValueType::Array)return false;
    for(auto const &v:value.GetArray())if(Str(v.GetObject(),L"id")==L"power-status")return true;return false;
}
#include "native-functional-panels.h"
inline Icon NativeStockIcon(Graphics &g,int id)
{
    SHSTOCKICONINFO stock{sizeof(stock)};Icon icon;
    if(FAILED(SHGetStockIconInfo(static_cast<SHSTOCKICONID>(id),SHGSI_ICON|SHGSI_LARGEICON,&stock)))return icon;
    com_ptr<IWICBitmap> bitmap;HRESULT hr=g.wic->CreateBitmapFromHICON(stock.hIcon,bitmap.put());DestroyIcon(stock.hIcon);if(FAILED(hr))return icon;
    com_ptr<IWICFormatConverter> converter;
    if(FAILED(g.wic->CreateFormatConverter(converter.put()))||
       FAILED(converter->Initialize(bitmap.get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom)))return icon;
    com_ptr<ID2D1DeviceContext> c;
    if(FAILED(g.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,c.put()))||
       FAILED(c->CreateBitmapFromWicBitmap(converter.get(),nullptr,icon.bitmap.put())))return icon;
    auto size=icon.bitmap->GetPixelSize();icon.bytes=size.width*size.height*4;return icon;
}

#include "native-apps-panel.h"
#include "native-ai-web-panel.h"
inline void NativePopup::LayoutPreview70()
{
    if(Flyout()){BuildFlyout();return;}
    if(LocalDockPreview()||LocalPicker()||LocalContext())return;
    appearanceOverflow=appearanceTop=appearanceView=appearanceOffset=0;
    // The keyboard selector positions options, hit targets and the fixed Settings row together in BuildRows.
    if(kind==L"@magic/keyboard-selector")return;
    float left=18,right=width-18,y=58;
    auto set=[&](PopupRow &r,D2D1_RECT_F b){r.rect=b;r.offscreen=false;};
    if(kind==L"@magic/apps-menu"){LayoutAppsPanel();RestoreStartIcons();ScheduleLauncherIcons();}
    else if(AiWeb()){LayoutAiWeb();}
    else if(FunctionalPanel()){LayoutFunctionalPanel();}
    else if(kind==L"@magic/calendar-popup"){PlaceCalendarInputs();
    }else if(kind==L"@magic/system-tray"){LayoutTrayPanel();}
    else if(kind==L"@magic/user-menu"){
        functionalFrames.clear();left=22;right=width-22;y=100;float top=y;
        auto group=[&](){if(y>top){functionalFrames.push_back({{left,top,right,y-2},L""});y+=9;top=y;}};
        bool timers=Data().HasKey(L"powerTimers");
        for(auto &r:rows){
            if(r.key==L"sleep"||r.key==L"update"||r.key==L"exit")group();
            set(r,{left,y,right,y+32});y+=34;
            if(timers&&!powerTimerSelection.empty()&&r.action==powerTimerSelection)y+=PowerDrawerSpace;
        }
        group();functionalExtent=y-11;
        appearanceTop=100;appearanceView=std::max(1.f,height-120);appearanceOverflow=std::max(0.f,functionalExtent-height+20);
        scroll=std::clamp(scroll,0,static_cast<int>(std::ceil(appearanceOverflow/34)));float offset=std::min(scroll*34.f,appearanceOverflow);
        for(auto &r:rows){r.rect.top-=offset;r.rect.bottom-=offset;r.offscreen=r.rect.bottom<=100||r.rect.top>=height-20;}
        for(auto &f:functionalFrames){f.rect.top-=offset;f.rect.bottom-=offset;}
        if(timers)LayoutPowerTimers();
    }else if(kind==L"@magic/power-menu"){
        LayoutPowerMenu();return;
    }else if(!generic){
        y=58;int count=static_cast<int>(rows.size())-1;float view=std::max(1.f,height-108);appearanceTop=58;appearanceView=view;appearanceOverflow=std::max(0.f,count*54.f-4.5f-view);
        scroll=std::clamp(scroll,0,static_cast<int>(std::ceil(appearanceOverflow/54)));float offset=std::min(scroll*54.f,appearanceOverflow);
        float inset=22.f;
        for(auto &r:rows){if(r.key==L"settings")set(r,{inset,height-48,width-inset,height-18});
            else {set(r,{inset,y-offset,width-inset,y-offset+49.5f});y+=54;r.offscreen=r.rect.bottom<=58||r.rect.bottom>height-50;}}
    }else{
        bool tray=kind==L"@magic/system-tray",quick=kind==L"@magic/quick-settings"&&!PowerView();
        bool tasks=kind==L"@magic/task-switcher";
        bool secondary=kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/media-popup";
        if(quick){y=18;std::stable_partition(rows.begin(),rows.end(),[](auto const &r){return r.control==L"toggle";});}
        int radioIndex=0,modeIndex=0;
        if(quick){int radios=0,modes=0;for(auto const &r:rows)if(r.control==L"toggle"){if(NativeConnectionRow(r))++radios;else ++modes;}y=22+std::max(radios,modes)*48.f+8;}
        int column=0;float tileTop=y;float previousTileHeight=80;D2D1_RECT_F notification{};
        D2D1_RECT_F volume{};
        for(auto &r:rows){
            if(r.control==L"password-reveal")continue;
            if(quick&&r.control==L"toggle"){
                bool radio=NativeConnectionRow(r);int index=radio?radioIndex++:modeIndex++;float half=(right-left-8)/2,x=radio?left:left+half+8;
                set(r,{x+4,22+index*48.f,x+half-4,66+index*48.f});continue;
            }
            if(secondary&&r.id.find(L"settings")!=r.id.npos){set(r,{left,height-52,right,height-18});continue;}
            if(secondary&&r.control==L"toggle"&&NativeConnectionRow(r)){
                // Keep every offered radio operation; only a sole toggle fits in the header.
                int radios=0;for(auto const &row:rows)radios+=row.control==L"toggle"&&NativeConnectionRow(row)?1:0;
                if(radios==1){set(r,{right-42,22,right,44});continue;}
            }
            if(kind==L"@magic/quick-settings"&&(r.id==L"power"||r.id==L"quick-back")){set(r,{width-164,height-54,width-62,height-22});continue;}
            if(kind==L"@magic/quick-settings"&&r.id==L"system-power"){set(r,{width-54,height-54,width-22,height-22});continue;}
            if(quick&&r.id.rfind(L"mute:",0)==0&&volume.right>0){set(r,{volume.left,volume.top+32,volume.left+32,volume.bottom});continue;}
            if(kind==L"@magic/notifications"&&r.id.rfind(L"dismiss:",0)==0&&notification.right>0){set(r,{notification.right-34,notification.top+4,notification.right-4,notification.top+34});continue;}
            bool transport=r.id.rfind(L"player:",0)==0;
            if(transport){float w=(right-left-16)/3;if(column==0)tileTop=y;set(r,{left+column*(w+8),tileTop,left+column*(w+8)+w,tileTop+36});
                column++;if(column==3){column=0;y=tileTop+44;}previousTileHeight=36;continue;}
            bool tile=tray||(quick&&r.control==L"toggle")||tasks;
            if(tile){int cols=tray?5:tasks?3:2;float gap=8,w=(right-left-(cols-1)*gap)/cols;
                float h=tray?48.f:tasks?174.f:80.f;
                if(column==0)tileTop=y;
                set(r,{left+column*(w+gap),tileTop,left+column*(w+gap)+w,tileTop+h});
                previousTileHeight=h;column++;if(column==cols){column=0;y=tileTop+h+8;}
            }else{
                if(column){y=tileTop+previousTileHeight+8;column=0;}
                float h=r.control==L"range"?(quick?76.f:64.f):r.control==L"text"||r.control==L"password"?64:r.detail.empty()?36:56;
                if(kind==L"@magic/notifications"&&r.id.rfind(L"notification:",0)==0)h=96;
                if(secondary&&r.control!=L"range"&&r.control!=L"text"&&r.control!=L"password")h=48;
                if(PowerView()){
                    if(r.id==L"power-refresh"){set(r,{width-76,22,width-18,50});continue;}
                    if(r.id==L"power-status")h=96;
                    else if(r.id==L"power-mode"){y+=24;h=32;}
                    else if(r.id==L"saver"||r.id==L"honor-mode")h=32;
                    else if(r.id.rfind(L"battery:",0)==0){y+=16;h=76;}
                    else if(r.id==L"quick-back"||r.id==L"power-settings")h=38;
                }
                set(r,{left,y,right,y+h});if(kind==L"@magic/notifications"&&r.id.rfind(L"notification:",0)==0)notification=r.rect;if(quick&&r.id.rfind(L"volume:",0)==0)volume=r.rect;y+=h+(PowerView()&&(r.id==L"power-mode"||r.id==L"saver")?0:8);
            }
        }
        // Scroll by complete row bands; search and refresh remain anchored.
        int first=std::clamp(scroll,0,std::max(0,static_cast<int>(rows.size())-1));
        float origin=quick?18:58,offset=scroll&&first<static_cast<int>(rows.size())?std::max(0.f,rows[first].rect.top-origin):0;
        appearanceTop=origin;appearanceView=std::max(1.f,height-18-origin);appearanceOffset=offset;
        for(auto &r:rows){bool pinned=(secondary&&r.id.find(L"settings")!=r.id.npos)||(secondary&&r.control==L"toggle"&&r.rect.top==22)||kind==L"@magic/quick-settings"&&(r.id==L"power"||r.id==L"quick-back"||r.id==L"system-power")||(PowerView()&&r.id==L"power-refresh");
            if(!pinned){appearanceOverflow=std::max(appearanceOverflow,r.rect.bottom-(appearanceTop+appearanceView));r.rect.top-=offset;r.rect.bottom-=offset;r.offscreen=r.rect.bottom<=origin||r.rect.top>=height-18||secondary&&r.rect.bottom>height-62;}
        }
    }
    for(auto const &row:rows){
        // Numeric drawer fields have their own geometry and viewport.
        if(row.action==L"power-timer-field"||row.action==L"clock-field")continue;
        auto it=edits.find(row.id);if(it==edits.end())continue;
        auto slot=EditSlot(row);
        bool search=kind==L"@magic/apps-menu"&&row.id==L"search";
        bool title=kind==L"@magic/apps-menu"&&row.id==L"apps-folder-title";
        float left=slot.left+(title?5:search?(DesktopGrid()?NativeStartSearchCard::Layout(slot.right-slot.left,slot.bottom-slot.top).field.left:34.f):8);
        float right=slot.right-(title?5:search?16:row.control==L"password"?36:8);
        bool show=!opening&&!dismissing&&!resizeInputsBlocked&&EditInView(row);
        auto px=[&](float dip){return static_cast<int>(std::lround(dip*dpi/96));};
        int x=px(contentX+left),y=px(contentY+slot.top+4);
        PlaceInput(row.id,x,y,std::max(1,px(contentX+right)-x),
            std::max(1,px(contentY+slot.bottom-4)-y),show);
    }
}
inline void NativePopup::PaintPanelSurface(ID2D1DeviceContext *c){
    if(DesktopGrid())return;
    if(resizePainting)return;NativePaint p(c,app.graphics,dark);auto bounds=MaterialBounds();float radius=MaterialRadius();
    if(!NativeLowPower(app.model))p.PanelShadow(bounds,radius);
    p.Material(bounds,MaterialTier(),Glass(),radius);
}
inline void NativePopup::PaintPreview70(ID2D1DeviceContext *c)
{
    if(Flyout()){PaintFlyout(c);return;}
    if(AiWeb()){PaintAiWeb(c);return;}
    if(kind==L"@magic/power-menu"){PaintPowerMenu(c);return;}
    if(FunctionalPanel()){PaintFunctionalPanel(c);return;}
    if(LocalDockPreview()){PaintDockPreview(c,false);return;}
    if(LocalTooltip()){
        NativePaint p(c,app.graphics,dark);p.Material({0,0,width,height},NativeMaterial::Menu,Glass(),10);
        appearanceIcons.Draw(c,L"attachment",{8,8,width-8,144});
        if(tooltipLayout.text)c->DrawTextLayout({8,tooltipLayout.top},tooltipLayout.text.get(),p.Color(p.theme.Ink()),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        return;
    }
    if(LocalContext()){PaintContext(c);return;}
    if(LocalPicker()){PaintPicker(c);return;}
    if(kind==L"@magic/apps-menu"){PaintAppsPanel(c);return;}
    if(LocalConfirmation()){
        PaintPanelSurface(c);
        NativePaint p(c,app.graphics,dark);
        auto &theme=p.theme;
        p.PanelHeading(caption,{20,20,width-20,48});
        p.Text(Str(Data(),L"text"),{20,49,width-20,height-60},NativePanelType::Body,theme.MaterialMuted());
        for(size_t i=0;i<rows.size();++i){
            auto const &row=rows[i];
            bool confirm=row.id==L"confirm",hot=hover==static_cast<int>(i);
            p.Fill(row.rect,confirm?theme.Danger():theme.Film(hot),NativeMetrics::ControlRadius);
            if(focus==static_cast<int>(i)){
                NativeContour::RoundedLayer edge(app.graphics,c,row.rect,NativeMetrics::ControlRadius);
                NativeContour::InsetBand(c,row.rect,NativeMetrics::ControlRadius,1.5f,p.Color(theme.Accent()));
            }
            p.Text(row.label,row.rect,NativePanelType::Body,
                confirm?D2D1::ColorF(dark?0x151515:0xffffff):theme.Ink(),600,DWRITE_TEXT_ALIGNMENT_CENTER);
        }
        return;
    }
    if(kind==L"@magic/calendar-popup"){PaintCalendar(c);return;}
    NativePaint p(c,app.graphics,dark);auto &t=p.theme;
    PaintPanelSurface(c);
    bool calendar=kind==L"@magic/calendar-popup",user=kind==L"@magic/user-menu";
    bool userTimers=user&&Data().HasKey(L"powerTimers");
    auto timerNow=userTimers?NativePowerMenu::AwakeMilliseconds():0;
    bool flat=DividerPanel();
    if(kind==L"@magic/system-tray")PaintTrayHeader(c);
    if(kind==L"@magic/keyboard-selector"){
        c->PushAxisAlignedClip({24,NativePanelLayout::KeyboardTop,width-24,height-NativePanelLayout::KeyboardFooter},D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);bool first=true;
        for(auto const &r:rows)if(r.action==L"keyboard-select"&&!r.offscreen){if(!first)p.Line(24,r.rect.top-2.25f,width-24,r.rect.top-2.25f,t.Edge(),.5f);first=false;}c->PopAxisAlignedClip();
        for(auto const &r:rows)if(r.key==L"settings")p.Line(24,r.rect.top-7,width-24,r.rect.top-7,t.Edge(),.5f);
    }
    if(user){
        c->PushAxisAlignedClip({18,100,width-18,height-18},D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);for(size_t i=1;i<functionalFrames.size();++i){auto const &f=functionalFrames[i];p.Line(f.rect.left,f.rect.top-5,f.rect.right,f.rect.top-5,t.Edge(),.5f);}c->PopAxisAlignedClip();
        p.PanelHeading(Ui(L"用户",L"USER"),{26,20,width-26,48});
        c->FillEllipse({{48,68},22,22},p.Color(t.Accent()));auto name=Str(Account(),L"name");
        if(!PaintNativeUserAvatar(app,p,{26,46,70,90}))p.Text(name.empty()?L"?":name.substr(0,1),{26,46,70,90},NativePanelType::Metric,t.OnAccent(),600,DWRITE_TEXT_ALIGNMENT_CENTER);
        bool signedIn=Bool(Account(),L"honorSignedIn");
        p.Text(name,{82,signedIn?48.f:56.f,width-26,signedIn?68.f:82.f},NativePanelType::Title,t.Ink(),600);
        if(signedIn)p.Text(Ui(L"荣耀账号已登录",L"HONOR account signed in"),{82,70,width-26,88},NativePanelType::Body,t.MaterialMuted());
    }else if(kind!=L"@magic/system-tray"&&!calendar&&(kind!=L"@magic/quick-settings"||PowerView()))p.PanelHeading(PowerView()?Ui(L"电量与性能",L"Battery & performance"):caption,{kind==L"@magic/keyboard-selector"?24.f:22.f,20,width-76,48});
    if(calendar&&!yearMode){float cell=(width-36)/7;wchar_t const *zh=L"日一二三四五六";wchar_t const *en[]={L"Su",L"Mo",L"Tu",L"We",L"Th",L"Fr",L"Sa"};
        for(int i=0;i<7;i++)p.Text(english?en[(i+firstWeekday)%7]:std::wstring(1,zh[(i+firstWeekday)%7]),
            {18+i*cell,56,18+(i+1)*cell,84},NativePanelType::Body,t.Gray(700),600,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if(PowerView()){
        D2D1_RECT_F modes{};
        for(auto const &r:rows){
            if(r.id==L"power-refresh")p.Text(r.label,r.rect,NativePanelType::Body,t.Ink(),400,DWRITE_TEXT_ALIGNMENT_CENTER);
            if(r.id==L"power-mode"){modes=r.rect;modes.top-=24;}
            if(r.id==L"saver"||r.id==L"honor-mode")modes.bottom=r.rect.bottom+8;
        }
        if(modes.right>modes.left){p.Fill(modes,t.SectionFilm(),NativeMetrics::PanelRadius);p.Text(Ui(L"电源模式",L"Power modes"),{modes.left+8,modes.top+2,modes.right-8,modes.top+24},NativePanelType::Body,t.Gray(700),600);}
    }
    if(kind==L"@magic/quick-settings"&&!PowerView())for(bool radio:{true,false}){
        D2D1_RECT_F group{};for(auto const &r:rows)if(r.control==L"toggle"&&NativeConnectionRow(r)==radio){if(!group.right)group=r.rect;else group.bottom=std::max(group.bottom,r.rect.bottom);}
        if(group.right){group.left-=4;group.right+=4;group.top-=4;group.bottom+=4;p.Fill(group,t.SectionFilm(),16);}
    }
    bool secondary=kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/media-popup";
    if(secondary)for(auto const &r:rows)if(r.control==L"toggle"&&r.rect.top==22)PaintToggle(p,r,r.rect,true);
    float clipTop=user?100:calendar?10:ContentTop();
    c->PushAxisAlignedClip({14,clipTop,width-14,height-16},D2D1_ANTIALIAS_MODE_PER_PRIMITIVE);
    if(userTimers)PaintPowerTimerDrawer(p,timerNow);
    for(int i=0;i<static_cast<int>(rows.size());i++){
        auto const &r=rows[i];if(r.offscreen||PowerView()&&r.id==L"power-refresh"||secondary&&r.control==L"toggle"&&r.rect.top==22)continue;auto rect=r.rect;
        if(userTimers&&r.action.starts_with(L"power-timer-")){
            PaintPowerTimerControl(p,i,timerNow);
            continue;
        }
        if(kind==L"@magic/system-tray"){if(r.control!=L"tray")continue;if(!TrayOwnsPixels())PaintTrayItem(c,r,TrayItemRect(i),i==hover,!resizePainting&&textMarquees.contains(r.id));continue;}
        bool active=r.active||r.control==L"toggle"&&r.value>.5;
        bool grid=calendar,quick=kind==L"@magic/quick-settings"&&!PowerView()&&r.control==L"toggle";
        bool input=r.control==L"text"||r.control==L"password";
        bool mode=PowerView()&&(r.id==L"power-mode"||r.id==L"saver"||r.id==L"honor-mode");
        bool card=PowerView()&&!mode||kind==L"@magic/notifications"&&r.id.rfind(L"notification:",0)==0||r.id.rfind(L"track:",0)==0;
        bool rangeCard=kind==L"@magic/quick-settings"&&!PowerView()&&r.control==L"range";
        if(card||rangeCard)p.Fill(rect,t.SectionFilm(),16);
        // Tray promotion controls ordering, not a selected tile frame.
        if(flat)PaintDividerFeedback(p,i);
        else if(!input&&kind!=L"@magic/system-tray")p.Interaction(InteractionRegion(i),r.active&&!grid&&!quick,materialPreview&&i==hover,i==focus&&!grid);
        // Calendar date and toggle state colors remain functional accents.
        if(r.active&&grid)p.Fill(rect,t.Accent(),NativeMetrics::ControlRadius);
        auto ink=user&&r.key==L"exit"?t.Danger():!r.enabled&&r.control!=L"label"&&!card?t.Gray(400):active&&grid?t.OnAccent():t.Ink();
        std::wstring label=r.label;
        int confirmation=armed==r.action?ConfirmationSeconds():0;
        if(confirmation)ink=t.Danger();
        if(r.control==L"toggle"&&label.size()>2&&(label[0]==L'●'||label[0]==L'○'))label=label.substr(3);
        if(quick&&r.id==L"dark")label=r.value>.5?L"深色模式":L"浅色模式";
        if(quick&&r.id==L"night")label=L"护眼模式";
        if(PowerView()&&r.id==L"power-status"){
            auto percent=label.find(L' ');auto number=percent==label.npos?label:label.substr(percent+1);
            p.Text(number,{rect.left+12,rect.top+6,rect.left+145,rect.top+60},NativePanelType::Hero,t.Ink(),500);
            p.Fill({rect.right-96,rect.top+16,rect.right-12,rect.top+44},t.SectionFilm(),4);
            p.Text(r.detail,{rect.right-92,rect.top+16,rect.right-16,rect.top+44},NativePanelType::Body,t.Gray(700),500,DWRITE_TEXT_ALIGNMENT_TRAILING);
            auto track=D2D1::RectF(rect.left+12,rect.bottom-20,rect.right-12,rect.bottom-16);p.Fill(track,t.Gray(900,.10f),2);
            track.right=track.left+(track.right-track.left)*Clamp(static_cast<float>(_wtof(number.c_str())/100),0,1);p.Fill(track,t.Accent(),2);
        }else if(kind==L"@magic/notifications"&&r.id.rfind(L"dismiss:",0)==0){
            p.Icon(L"close",{rect.left+7,rect.top+7,rect.left+23,rect.top+23},t.MaterialMuted());
        }else if(mode){
            p.Text(label,{rect.left+8,rect.top,rect.right-100,rect.bottom},NativePanelType::Body,t.Gray(700));
            p.Text(r.detail,{rect.right-100,rect.top,rect.right-8,rect.bottom},NativePanelType::Body,r.id==L"honor-mode"?t.Gray(400):t.Ink(),500,DWRITE_TEXT_ALIGNMENT_TRAILING);
        }else if(r.id.rfind(L"player:",0)==0){
            p.Fill(rect,t.SectionFilm(),6);auto suffix=r.id.substr(r.id.find_last_of(L':')+1);
            float cx=(rect.left+rect.right)/2;p.Icon(suffix==L"prev"?L"previous":suffix==L"next"?L"next":L"play",{cx-10,rect.top+8,cx+10,rect.top+28},ink);
        }else if(grid){
            if(r.key==L"previous"||r.key==L"next")p.Icon(r.key==L"previous"?L"chevron-left":L"chevron-right",
                {rect.left+7,rect.top+7,rect.left+25,rect.top+25},ink);
            else if(r.key==L"heading")p.Text(label,rect,NativePanelType::Title,ink,600);
            else p.Text(label,rect,NativePanelType::Body,ink,400,DWRITE_TEXT_ALIGNMENT_CENTER);
        }else if(quick){
            auto key=r.id;bool radio=NativeConnectionRow(r);
            if(radio){bool bluetooth=label.find(L"Bluetooth")!=label.npos||label.find(L"蓝牙")!=label.npos||r.id==L"bluetooth";key=bluetooth?L"bluetooth":L"wifi";label=bluetooth?L"蓝牙":L"Wi-Fi";}
            else if(r.id==L"dark")key=r.value>.5?L"dark":L"brightness";else if(r.id==L"night")key=L"eye";
            auto icon=active?t.Accent():t.MaterialMuted();p.Icon(key,{rect.left+8,rect.top+12,rect.left+28,rect.top+32},icon);
            p.Text(label,{rect.left+36,rect.top+3,rect.right-4,rect.top+24},NativePanelType::Body,ink,500);
            p.Text(r.detail.empty()?(active?Ui(L"已开启",L"On"):Ui(L"已关闭",L"Off")):r.detail,{rect.left+36,rect.top+24,rect.right-4,rect.bottom-2},NativePanelType::Body,t.MaterialMuted());
        }else if((kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/media-popup")&&r.control==L"toggle"&&rect.top==22){
            PaintToggle(p,r,rect,true);
        }else if(r.id==L"system-power"){
            p.Icon(L"power",{rect.left+7,rect.top+7,rect.left+25,rect.top+25},ink);
        }else if(kind==L"@magic/quick-settings"&&r.id.rfind(L"mute:",0)==0){
            p.Icon(r.value>.5?L"SpeakerMute":L"Speaker",{rect.left+6,rect.top+6,rect.left+26,rect.top+26},ink);
        }else if(kind==L"@magic/task-switcher"){
            p.Fill({rect.left+6,rect.top+8,rect.right-6,rect.bottom-40},t.Sunken(),NativeMetrics::PanelRadius);
            p.Icon(L"apps",{(rect.left+rect.right)/2-20,rect.top+46,(rect.left+rect.right)/2+20,rect.top+86},t.Gray(300));
            appearanceIcons.Draw(c,r.id,{rect.left+10,rect.bottom-28,rect.left+28,rect.bottom-10});
            p.Text(r.detail.empty()?label:r.detail,{rect.left+36,rect.bottom-34,rect.right-10,rect.bottom-4},NativePanelType::Body,ink,600);
        }else if(r.control==L"range"){
            auto key=r.id.rfind(L"brightness:",0)==0?L"brightness":L"volume";
            bool compact=kind==L"@magic/quick-settings"&&!PowerView();
            if(!compact||r.id.rfind(L"brightness:",0)==0)p.Icon(key,{rect.left+6,compact?rect.bottom-26:rect.top+8,rect.left+26,compact?rect.bottom-6:rect.top+28},t.Gray(700));
            auto title=label;auto separator=title.rfind(L" · ");if(compact&&separator!=title.npos)title.resize(separator);
            p.Text(title,{rect.left+(compact?10:34),rect.top+3,rect.right-8,rect.top+29},NativePanelType::Body,ink);
            PaintRange(p,r);
            if(compact)p.Text(std::to_wstring(static_cast<int>(std::round(r.value*100)))+L"%",{rect.right-36,rect.bottom-28,rect.right-2,rect.bottom-2},NativePanelType::Body,ink,400,DWRITE_TEXT_ALIGNMENT_TRAILING);
        }else if(input){
            p.Text(label,{rect.left+8,rect.top+2,rect.right-8,rect.top+24},NativePanelType::Body,t.Gray(700));
            PaintEdit(p,r);
        }else if(r.control==L"toggle"){
            PaintLabelToggle(p,r,rect);
        }else if((kind==L"@magic/network-popup"||kind==L"@magic/bluetooth-popup"||kind==L"@magic/media-popup")&&r.id.find(L"settings")==r.id.npos){
            bool selected=r.active||r.value>.5;float cy=(rect.top+rect.bottom)/2;
            c->FillEllipse({{rect.left+20,cy},16,16},p.Color(selected?t.Accent():t.SectionFilm()));
            p.Icon(kind==L"@magic/bluetooth-popup"?L"bluetooth":kind==L"@magic/network-popup"?L"wifi":L"volume",{rect.left+10,cy-10,rect.left+30,cy+10},selected?t.OnAccent():t.MaterialMuted());
            p.Text(label,{rect.left+48,rect.top+2,rect.right-8,r.detail.empty()?rect.bottom:rect.top+25},NativePanelType::Body,ink,500);
            if(!r.detail.empty())p.Text(r.detail,{rect.left+48,rect.top+25,rect.right-8,rect.bottom-2},NativePanelType::Body,t.MaterialMuted());
            if(r.control==L"toggle")PaintToggle(p,r,{rect.right-46,cy-10,rect.right-6,cy+10});
        }else{
            float inset=user||kind==L"@magic/keyboard-selector"||kind==L"@magic/task-switcher"?36:10;
            if(kind==L"@magic/task-switcher")appearanceIcons.Draw(c,r.id,{rect.left+6,rect.top+14,rect.left+30,rect.top+38});
            if(user){float cy=(rect.top+rect.bottom)/2;p.Icon(r.key,{rect.left+6,cy-8,rect.left+22,cy+8},ink);}
            bool keyboard=kind==L"@magic/keyboard-selector";float keyboardCenter=r.detail.empty()?(rect.top+rect.bottom)/2:rect.top+15;
            if(keyboard){p.Icon(L"keyboard",{rect.left+8,keyboardCenter-8,rect.left+24,keyboardCenter+8},t.MaterialMuted());if(r.active)p.Icon(L"check",{rect.right-22,rect.top+17,rect.right-8,rect.top+31},t.Accent());}
            bool confirm=armed==r.action||r.id==L"confirm-yes";
            if(confirm||user&&r.key==L"exit")ink=t.Danger();
            float headerBottom=r.detail.empty()?rect.bottom:rect.top+27;
            auto hint=ConfirmationBounds(r);
            float labelRight=confirmation?hint.left-8:rect.right-(r.id.rfind(L"notification:",0)==0?36:10);
            if(userTimers&&NativePowerMenu::Timed(r.action)){
                hint.right=std::min(hint.right,rect.right-36);
                labelRight=std::min(labelRight,rect.right-36);
                auto state=PowerTimerState(r.action);
                auto badge=NativePowerMenu::Countdown(static_cast<ULONGLONG>(Num(state,L"deadline")),timerNow);
                if(!confirmation&&!badge.empty()){
                    D2D1_RECT_F chip{rect.right-106,rect.top+6,rect.right-36,rect.bottom-6};
                    auto film=t.Accent();film.a=dark?.24f:.11f;
                    p.Fill(chip,film,5);
                    p.Text(badge,chip,11,t.Accent(),600,DWRITE_TEXT_ALIGNMENT_CENTER);
                    labelRight=std::min(labelRight,chip.left-5);
                }
            }
            p.Text(label,{rect.left+inset,keyboard||user?rect.top:rect.top+3,labelRight,headerBottom},NativePanelType::Body,ink,card||r.active?600:400);
            if(confirmation)p.Text(Ui(L"再次点击确认 · ",L"Click again · ")+std::to_wstring(confirmation),hint,NativePanelType::Body,t.Danger(),400,DWRITE_TEXT_ALIGNMENT_TRAILING);
            if(!r.detail.empty())p.Text(r.detail,{rect.left+inset,rect.top+27,rect.right-(keyboard?28.f:10.f),rect.bottom-5},NativePanelType::Caption,t.Gray(700),400,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
            if(r.control==L"toggle")PaintToggle(p,r,{rect.right-48,rect.top+8,rect.right-8,rect.top+28});
        }
    }
    if(rows.empty()||kind==L"@magic/system-tray"&&TrayCount()==0)p.Text(Ui(L"暂无内容",L"Nothing here yet"),{18,58,width-18,height-18},NativePanelType::Body,t.MaterialMuted(),400,DWRITE_TEXT_ALIGNMENT_CENTER);
    if(generic&&hover>=0&&appearanceOverflow>.5f){
        float thumb=std::max(24.f,appearanceView*appearanceView/(appearanceView+appearanceOverflow));
        float y=appearanceTop+(appearanceView-thumb)*std::clamp(appearanceOffset/appearanceOverflow,0.f,1.f);
        auto ink=t.Ink();ink.a=.25f;p.Fill({width-16,y,width-13,y+thumb},ink,1.5f);
    }
    c->PopAxisAlignedClip();
    if(!status.empty()&&(!userTimers||powerTimerSelection.empty()))p.Text(status,{22,height-48,width-22,height-18},NativePanelType::Body,t.MaterialMuted(),400,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
}

inline bool NativePopup::UpdateAppearanceIconSource(JsonObject const &row,std::wstring const &key)
{
    auto image=Str(row,L"image"),umid=Str(row,L"iconUmid");
    bool registered=!image.empty()||!umid.empty();
    auto source=std::move(image)+L"\n"+umid+L"\n"+Str(row,L"imageVersion");
    if(auto item=imageSources.find(key);item!=imageSources.end()&&(!registered||item->second!=source)){
        appearanceIcons.Erase(key);iconRequests.erase(key);pendingAppearanceIcons.erase(key);appearanceIconRetries.Erase(key);resolvedExecutables.erase(key);
        imageSources.erase(item);
    }
    if(registered)imageSources[key]=std::move(source);
    return registered;
}

inline void NativePopup::LoadAppearanceIcon(JsonObject const &row,std::wstring const &key,std::wstring const &png)
{
    if(png.empty())return;
    bool retain=kind==L"@magic/apps-menu"&&scroll==0&&startIconRows.contains(key);
    bool compactIcon=key.starts_with(L"apps-folder-icon:")||key.starts_with(L"apps-recent:");
    float size=compactIcon?22.f:NativeAppsPanel::IconSize;
    UINT edge=retain||compactIcon?static_cast<UINT>(std::clamp(std::ceil(size*dpi/96.f)+2,32.f,256.f)):256;
    if(kind==L"@magic/apps-menu"&&!compactIcon&&!retain)
        edge=static_cast<UINT>(std::clamp(std::ceil(76.f*dpi/96.f)+2,48.f,128.f));
    bool glyph=Bool(row,L"glyph");
    appearanceIcons.Load(app.graphics,key,png,glyph,edge,kind==L"@magic/system-tray");
    if(retain&&!glyph)if(auto item=appearanceIcons.values.find(key);item!=appearanceIcons.values.end())
        app.startIcons.Remember(key,{imageSources.at(key),Str(row,L"image"),resolvedExecutables[key],edge,item->second});
}

inline void NativePopup::RestoreStartIcons()
{
    auto data=Data();
    if(Str(data,L"appsMode")==L"launcher"){
        int first=static_cast<int>(Num(data,L"appsStart"));
        if(first!=launcherIconStart){
            launcherIconStart=first;
            ++appearanceIconGeneration;iconRequests.clear();pendingAppearanceIcons.clear();appearanceIconRetries.Clear();
        }
    }else launcherIconStart=-1;
    startIconRows.clear();
    if(Str(data,L"appsView")==L"favorites"&&Num(data,L"appsStart")==0&&scroll==0&&Str(data,L"appsFolderId").empty()){
        for(auto const &r:rows)
            if(!r.offscreen&&NativeAppsPanel::IsTile(r)&&!NativeAppsPanel::IsChild(r))startIconRows.insert(r.id);
    }
    UINT edge=static_cast<UINT>(std::clamp(std::ceil(NativeAppsPanel::IconSize*dpi/96.f)+2,32.f,256.f));
    for(auto const &value:data.GetNamedArray(L"rows",JsonArray{})){
        auto row=value.GetObject();auto key=Str(row,L"id");
        if(!UpdateAppearanceIconSource(row,key))continue;
        auto executable=Str(row,L"iconExecutable");
        if(!executable.empty())resolvedExecutables[key]=executable;
        if(!appearanceIcons.values.contains(key)&&startIconRows.contains(key)&&!Bool(row,L"glyph")){
            if(auto retained=app.startIcons.Find(key,imageSources.at(key),edge)){
                appearanceIcons.Store(key,retained->icon);
                if(executable.empty()&&!retained->executable.empty())resolvedExecutables[key]=retained->executable;
            }
        }
        auto png=Str(row,L"iconPng");
        if(!png.empty()){
            if(!appearanceIcons.values.contains(key))LoadAppearanceIcon(row,key,png);
            row.Remove(L"iconPng");
        }
    }
}

inline void NativePopup::AppearanceIconsReady()
{
    ++appearanceIconEpoch;
    if(kind==L"@magic/apps-menu"){
        for(auto const &key:pendingAppearanceIcons)iconRequests.erase(key);
        // A terminal miss can precede a worker completion event. Retry a visible
        // primary once per unchanged source, never an immediate busy loop.
        for(auto const &row:rows)if(!row.offscreen&&NativeAppsPanel::IsTile(row)&&
            iconRequests.contains(row.id)&&!appearanceIcons.values.contains(row.id)&&
            !pendingAppearanceIcons.contains(row.id)&&appearanceIconRetries.Allow(row.id))iconRequests.erase(row.id);
        // Recent files use the file icon worker, which does not signal a pending request.
        std::erase_if(iconRequests,[&](auto const &key){
            return key.starts_with(L"apps-recent:")&&!appearanceIcons.values.contains(key);
        });
    }else iconRequests.clear(); // Other panels also use the legacy file icon response.
    pendingAppearanceIcons.clear();
    RequestAppearanceIcons();
}

inline void NativePopup::RequestAppearanceIcons()
{
    if(!visible||!life||!hwnd||!generic||LocalPicker()||LocalContext()||!iconReady)return;
    JsonArray keys;auto data=Data().GetNamedArray(L"rows");
    std::set<std::wstring> offered;
    std::map<std::wstring,JsonArray> folderIcons;
    for(auto const &v:data){
        auto item=v.GetObject();auto key=Str(item,L"id");
        if(UpdateAppearanceIconSource(item,key))offered.insert(key);
        if(auto icons=item.TryLookup(L"folderIcons");icons&&icons.ValueType()==JsonValueType::Array)
            folderIcons.emplace(key,icons.GetArray());
    }
    std::map<std::wstring,std::wstring> requested;
    auto queue=[&](std::wstring const &key){
        if(keys.Size()>=8||appearanceIcons.values.contains(key)||iconRequests.contains(key))return;
        keys.Append(::Text(key));iconRequests.insert(key);requested.emplace(key,imageSources.at(key));
    };
    VisitVisibleStartIcons(rows,[&](auto const &r){
        if(offered.contains(r.id))queue(r.id);
        return keys.Size()<8;
    },[&](auto const &r){
        if(auto folder=folderIcons.find(r.id);folder!=folderIcons.end()){
            for(auto const &v:folder->second){
                auto icon=v.GetObject();auto key=Str(icon,L"id");
                if(UpdateAppearanceIconSource(icon,key))queue(key);
                if(keys.Size()>=8)return false;
            }
        }
        return keys.Size()<8;
    });
    // Fill spare batch slots with just the next row, after all visible icons.
    if(kind==L"@magic/apps-menu"&&Str(Data(),L"appsMode")==L"launcher"&&keys.Size()<8){
        int last=-1;
        for(int i=0;i<int(rows.size());++i)
            if(!rows[i].offscreen&&NativeAppsPanel::IsTile(rows[i]))last=i;
        int ahead=0;
        for(int i=last+1;last>=0&&i<int(rows.size())&&ahead<appsRootGrid.columns&&keys.Size()<8;++i){
            auto const &r=rows[i];
            if(!NativeAppsPanel::IsTile(r)||!offered.contains(r.id))continue;
            ++ahead;queue(r.id);
        }
    }
    if(!keys.Size())return;JsonObject request;Put(request,L"op",std::wstring(L"popup-icons"));Put(request,L"token",token);request.Insert(L"keys",keys);
    auto owner=life;
    app.Request(request,[owner,epoch=appearanceIconEpoch,generation=appearanceIconGeneration,requested=std::move(requested)](JsonObject const &reply){
        auto popup=owner->owner;
        if(!popup||!popup->visible||popup->appearanceIconGeneration!=generation)return;
        auto matches=[&](std::wstring const &key,std::wstring const &source){
            auto current=popup->imageSources.find(key);
            return current!=popup->imageSources.end()&&current->second==source;
        };
        if(!Bool(reply,L"ok")){
            bool again=false;
            for(auto const &[key,source]:requested)if(matches(key,source)){
                popup->iconRequests.erase(key);popup->pendingAppearanceIcons.erase(key);
                if(popup->kind==L"@magic/apps-menu"&&popup->appearanceIconRetries.Allow(key))again=true;
            }
            if(again)popup->RequestAppearanceIcons();
            return;
        }
        auto rows=popup->Data().GetNamedArray(L"rows");
        bool changed=false;
        for(auto const &v:reply.GetNamedObject(L"result").GetNamedArray(L"icons")){
            auto item=v.GetObject();auto key=Str(item,L"key");
            auto prior=requested.find(key);
            if(prior==requested.end()||!matches(key,prior->second))continue;
            JsonObject row{nullptr};
            for(auto const &value:rows){
                auto entry=value.GetObject();
                if(Str(entry,L"id")==key){row=entry;break;}
                if(auto icons=entry.TryLookup(L"folderIcons");icons&&icons.ValueType()==JsonValueType::Array){
                    for(auto const &icon:icons.GetArray()){
                        auto metadata=icon.GetObject();
                        if(Str(metadata,L"id")==key){row=metadata;break;}
                    }
                    if(row)break;
                }
            }
            if(!row){popup->iconRequests.erase(key);popup->pendingAppearanceIcons.erase(key);continue;}
            auto executable=Str(item,L"iconExecutable"),png=Str(item,L"png");
            if(!executable.empty()&&executable.size()<=32768&&popup->resolvedExecutables[key]!=executable){
                popup->resolvedExecutables[key]=executable;changed=true;
            }
            if(Bool(item,L"pending")){
                // A completion may precede the response that reports the pending request.
                if(epoch!=popup->appearanceIconEpoch)popup->iconRequests.erase(key);
                else popup->pendingAppearanceIcons.insert(key);
                continue;
            }
            popup->pendingAppearanceIcons.erase(key);
            if(!png.empty()&&!popup->appearanceIcons.values.contains(key)){
                popup->LoadAppearanceIcon(row,key,png);changed=true;
                // Success is no longer in flight. LRU eviction must permit re-request.
                if(popup->appearanceIcons.values.contains(key))popup->iconRequests.erase(key);
            }
        }
        if(changed)popup->Draw();
        popup->RequestAppearanceIcons();
    });
}

inline void NativePopup::ClearTaskPreviews()
{
    for(auto thumbnail:taskThumbnails)DwmUnregisterThumbnail(thumbnail);
    taskThumbnails.clear();
    previewThumbnails.Clear();
    previewCards.Clear();
    taskPreviewBytes=0;
}

inline void NativePopup::UpdateTaskPreviews()
{
    if(LocalDockPreview())return; // Draw stages Dock cards and their previews together.
    ClearTaskPreviews();
    if(opening)return;
    if(kind!=L"@magic/task-switcher"||!visible||!hwnd)return;
    float scale=dpi/96;
    for(auto const &row:rows){if(row.offscreen||row.id.rfind(L"window:",0)!=0)continue;
        HWND source=reinterpret_cast<HWND>(static_cast<INT_PTR>(_wcstoi64(row.id.substr(7).c_str(),nullptr,10)));if(!IsWindow(source)||source==hwnd)continue;
        auto r=row.rect;RECT dest{static_cast<LONG>((contentX+r.left+6)*scale),static_cast<LONG>((contentY+r.top+8)*scale),static_cast<LONG>((contentX+r.right-6)*scale),static_cast<LONG>((contentY+r.bottom-40)*scale)};
        size_t bytes=static_cast<size_t>(dest.right-dest.left)*(dest.bottom-dest.top)*4;if(taskPreviewBytes+bytes>8*1024*1024||taskThumbnails.size()>=6)break;
        HTHUMBNAIL thumbnail=nullptr;if(FAILED(DwmRegisterThumbnail(hwnd,source,&thumbnail)))continue;
        SIZE size{};if(SUCCEEDED(DwmQueryThumbnailSourceSize(thumbnail,&size))&&size.cx>0&&size.cy>0){
            float fit=std::min((dest.right-dest.left)/static_cast<float>(size.cx),(dest.bottom-dest.top)/static_cast<float>(size.cy));
            LONG w=static_cast<LONG>(size.cx*fit),h=static_cast<LONG>(size.cy*fit),cx=(dest.left+dest.right)/2,cy=(dest.top+dest.bottom)/2;
            dest={cx-w/2,cy-h/2,cx+(w+1)/2,cy+(h+1)/2};}
        DWM_THUMBNAIL_PROPERTIES props{};props.dwFlags=DWM_TNP_RECTDESTINATION|DWM_TNP_VISIBLE|DWM_TNP_OPACITY|DWM_TNP_SOURCECLIENTAREAONLY;
        props.rcDestination=dest;props.fVisible=TRUE;props.opacity=255;props.fSourceClientAreaOnly=FALSE;
        if(FAILED(DwmUpdateThumbnailProperties(thumbnail,&props))){DwmUnregisterThumbnail(thumbnail);continue;}
        taskThumbnails.push_back(thumbnail);taskPreviewBytes+=bytes;
    }
}
