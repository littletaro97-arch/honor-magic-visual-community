#pragma once

inline void NativePopup::LayoutAppsPanel()
{
    using namespace NativeAppsPanel;
    auto data=Data();
    if(Str(data,L"appsView")==L"search"){LayoutAppsSearch();return;}
    float top=Top(data), right=width-Inset, bottom=height-Footer;
    auto layout=[](PopupRow &row,D2D1_RECT_F rect){row.rect=rect;row.offscreen=false;};
    auto setGrid=[](Grid &grid,float left,float top,float right,int columns,int bands){
        grid={D2D1::RectF(left,top,right,top+bands*RowStep-Gap),columns,bands};
    };
    int first=static_cast<int>(Num(data,L"appsStart"));
    int total=static_cast<int>(Num(data,L"appsTotal",static_cast<double>(std::count_if(rows.begin(),rows.end(),
        [](auto const &row){return IsTile(row)&&!IsChild(row);}))));
    int loaded=static_cast<int>(Num(data,L"appsLoaded",total));
    int columns=Columns(width);
    auto mode=Str(data,L"appsMode");
    bool stacked=mode==L"launcher"&&VerticalRecent();
    float rail=mode==L"launcher"&&!stacked?std::clamp(width*.24f,154.f,480.f):0;
    if(rail)columns=std::min(Columns(width-rail),7);
    if(mode==L"category")columns=std::min(columns,6);
    appsCatalog.Build(data,total,columns);
    appsLetterHeadings.clear();
    bool alphabet=!appsCatalog.lines.empty();
    bool showRecent=Str(data,L"appsView")==L"favorites"&&Str(data,L"appsFolderId").empty();
    int recentCount=showRecent?static_cast<int>(std::count_if(rows.begin(),rows.end(),IsRecent)):0;
    int recentColumns=width>=440.f?2:1;
    float minimumGrid=total>0?TileHeight:0.f;
    // Keep the blank row on roomy screens. On compact screens it is
    // the first thing to shrink so pins and recent items can both fit.
    float recentRoom=std::max(0.f,bottom-top-minimumGrid-RecentHeading);
    int recentRows=std::min((recentCount+recentColumns-1)/recentColumns,
        static_cast<int>(recentRoom/RecentRow));
    float recentGap=recentRows?std::min(RowStep,recentRoom-recentRows*RecentRow):0;
    float gridBottom=recentRows?bottom-recentRows*RecentRow-recentGap-RecentHeading:bottom;
    int bands=Rows(gridBottom+Footer,top);
    float pitch=RowStep;
    if(mode==L"launcher"){
        top+=12;
        if(stacked)gridBottom-=122;
        gridBottom-=std::min(45.f,height*.04f);
        bands=std::clamp(static_cast<int>((gridBottom-top+Gap)/118.f),1,4);
        pitch=std::max(RowStep,(gridBottom-top+Gap)/bands);
    }
    int pinnedBands=std::min(bands,(total+columns-1)/columns);
    float pinnedEnd=pinnedBands?top+pinnedBands*RowStep-Gap:top;
    float recentY=pinnedEnd+recentGap+RecentHeading;
    auto scrollForWindow=[](int &current,int &pending,float &fraction,int offset,int loaded,int total,int cols,int bands){
        int maximum=std::max(0,(total+cols-1)/cols-bands);
        if(pending>=0){
            int next=std::clamp(pending,0,maximum);
            if(offset<=next*cols&&offset+loaded>=std::min(total,(next+bands)*cols)){current=next;fraction=0;pending=-1;}
        }
        current=std::clamp(current,0,maximum);
        if(current==maximum)fraction=0;
        return maximum;
    };
    int maximum=0, alphabetFirst=0;
    std::vector<D2D1_RECT_F> alphabetSlots;
    if(alphabet){
        float room=std::max(0.f,gridBottom-top);
        maximum=appsCatalog.Maximum(room);
        if(appsPendingScroll>=0){
            int next=std::clamp(appsPendingScroll,0,maximum);
            auto [neededFirst,neededLast]=appsCatalog.Range(next,appsCatalog.End(next,room));
            if(first<=neededFirst&&first+loaded>=neededLast){scroll=next;appsScrollFraction[0]=0;appsPendingScroll=-1;}
        }
        scroll=std::clamp(scroll,0,maximum);
        if(scroll==maximum)appsScrollFraction[0]=0;
        float shift=appsScrollFraction[0]*appsCatalog.Height(scroll);
        int end=appsCatalog.End(scroll,room+shift,shift>0);
        appsRootGrid={{Inset,top,right-10,gridBottom},appsCatalog.columns,std::max(1,end-scroll)};
        alphabetFirst=appsCatalog.Range(scroll,end).first;
        float y=top-shift,w=appsRootGrid.CellWidth();
        for(int line=scroll;line<end;++line){
            auto const &band=appsCatalog.lines[line];
            if(band.count){
                float rowHeight=appsCatalog.step-(mode==L"list"?2.f:Gap);
                for(int col=0;col<band.count;++col){
                    float x=Inset+col*(w+Gap);
                    alphabetSlots.push_back({x,y,x+w,y+rowHeight});
                }
            }else appsLetterHeadings.push_back({band.letter,{Inset+5,y,right-10,y+LetterStep}});
            y+=appsCatalog.Height(line);
        }
    }else{
        maximum=scrollForWindow(scroll,appsPendingScroll,appsScrollFraction[0],first,loaded,total,columns,bands);
        float inset=mode==L"launcher"?std::max(Inset,width*.02f):Inset;
        setGrid(appsRootGrid,inset,top,width-inset-10-rail,columns,bands);
        if(mode==L"launcher"){
            int low=(first+columns-1)/columns;
            int high=std::min(maximum,(first+loaded)/columns-bands);
            if(first+loaded>=total)high=maximum;
            scroll=std::clamp(scroll,low,std::max(low,high));
            if(scroll>=high)appsScrollFraction[0]=0;
        }
        appsRootGrid.pitch=pitch;
        appsRootGrid.viewport.bottom=std::min(top+bands*pitch-Gap,gridBottom);
    }
    appearanceTop=top;appearanceView=std::max(1.f,appsRootGrid.viewport.bottom-top);
    appearanceOverflow=maximum*RowStep;appearanceOffset=(scroll+appsScrollFraction[0])*RowStep;

    appsFolderBounds={};
    int childFirst=static_cast<int>(Num(data,L"appsFolderStart")),childTotal=static_cast<int>(Num(data,L"appsFolderTotal"));
    int childLoaded=static_cast<int>(std::count_if(rows.begin(),rows.end(),NativeAppsPanel::IsChild));
    if(!Str(data,L"appsFolderId").empty()){
        float folderWidth=std::min(520.f,width*.71f),folderLeft=(width-folderWidth)/2;
        int cols=std::clamp(static_cast<int>((folderWidth-29+Gap)/85),2,6);
        int available=std::clamp(static_cast<int>((bottom-top-92)/RowStep),1,4);
        int count=std::clamp((childTotal+cols-1)/cols,1,available);
        float folderHeight=std::min(std::max(147.f,66+count*RowStep),std::max(110.f,bottom-top-20));
        float y=(bottom+top-folderHeight)/2;
        appsFolderBounds={folderLeft,y,folderLeft+folderWidth,y+folderHeight};
        setGrid(appsChildGrid,folderLeft+15,y+56,folderLeft+folderWidth-20,cols,count);
        appsChildGrid.viewport.bottom=std::min(appsChildGrid.viewport.bottom,appsFolderBounds.bottom-10);
        appsChildOverflow=scrollForWindow(appsChildScroll,appsChildPending,appsScrollFraction[1],childFirst,childLoaded,childTotal,cols,count);
    }else{
        appsChildScroll=0;appsChildPending=-1;appsChildOverflow=0;appsChildGrid={};appsScrollFraction[1]=0;
    }

    int index=first,childIndex=childFirst,recentIndex=0,railIndex=0;
    auto titleY=54.f;
    for(auto &row:rows){
        if(mode==L"launcher"&&row.id.starts_with(L"app:recent-grid:")){
            if(stacked){
                float w=(width-2*Inset)/5,x=Inset+railIndex++*w;
                layout(row,{x,gridBottom+37,x+w-6,gridBottom+120});continue;
            }
            float left=appsRootGrid.viewport.right+30;
            float gap=std::min(57.f,(gridBottom-top-28)/5);
            float y=top+28+gap*railIndex++;
            layout(row,{left,y,width-Inset,y+gap-2});
            continue;
        }
        if(IsTile(row)){
            bool child=IsChild(row);
            auto const &grid=child?appsChildGrid:appsRootGrid;
            if(alphabet&&!child){
                int slot=index++-alphabetFirst;
                row.offscreen=slot<0||slot>=static_cast<int>(alphabetSlots.size());
                if(!row.offscreen)row.rect=alphabetSlots[slot];
            }else{
                int slot=(child?childIndex++:index++)-(child?appsChildScroll:scroll)*grid.columns;
                float shift=appsScrollFraction[child]*grid.pitch;
                row.offscreen=slot<0||slot>=grid.columns*(grid.bands+(shift>0?1:0));
                if(!row.offscreen){
                    row.rect=grid.Slot(slot);
                    row.rect.top-=shift;row.rect.bottom-=shift;
                    row.offscreen=shift>0?row.rect.bottom<=grid.viewport.top||row.rect.top>=grid.viewport.bottom:
                        row.rect.bottom>grid.viewport.bottom+.01f;
                }
            }
        }else if(IsRecent(row)){
            int slot=recentIndex++;
            row.offscreen=slot>=recentRows*recentColumns;
            if(!row.offscreen){
                float span=(right-Inset+Gap)/recentColumns;
                float x=Inset+(slot%recentColumns)*span,y=recentY+(slot/recentColumns)*RecentRow;
                layout(row,{x,y,x+span-Gap,y+RecentRow-2});
            }
        }else if(row.id==L"search"&&DesktopGrid()&&width>=740){
            auto half=std::min(340.f,(width-320.f)*.5f);
            layout(row,{width*.5f-half,10,width*.5f+half,50});
        }else if(row.id==L"search")layout(row,{Inset,18,right-106,50});
        else if(row.id==L"apps-search-submit"&&DesktopGrid()&&width>=740){
            float x=width*.5f+std::min(340.f,(width-320.f)*.5f)+8;
            layout(row,{x,10,x+101,50});
        }else if(row.id==L"apps-search-submit")layout(row,{right-101,18,right,50});
        else if(row.id==L"apps-view")layout(row,{right-84,titleY,right,titleY+30});
        else if(row.id==L"apps-display")layout(row,{right-188,titleY,right-88,titleY+30});
        else if(row.id==L"apps-index"&&width>=388)layout(row,{right-267,titleY,right-192,titleY+30});
        else if(row.id==L"apps-back")layout(row,{Inset,titleY,Inset+62,titleY+30});
        else if(row.id==L"apps-folder-add")layout(row,{right-207,titleY,right-92,titleY+30});
        else if(row.id==L"apps-folder-title")layout(row,{appsFolderBounds.left+15,appsFolderBounds.top+10,appsFolderBounds.right-105,appsFolderBounds.top+42});
        else if(row.id==L"apps-folder-close")layout(row,{appsFolderBounds.right-43,appsFolderBounds.top+10,appsFolderBounds.right-13,appsFolderBounds.top+40});
        else if(row.id==L"apps-folder-edit")layout(row,{appsFolderBounds.right-99,appsFolderBounds.top+10,appsFolderBounds.right-47,appsFolderBounds.top+40});
        else if(row.id==L"folder-name"&&Str(data,L"appsView")==L"edit")layout(row,{Inset,86,right,138});
        else if(row.id==L"apps-folder-hint")layout(row,{Inset,140,right,156});
        else if(row.id==L"apps-status")layout(row,{Inset,top+12,right,std::min(top+66,bottom)});
        else row.offscreen=true;
    }
    LayoutFooter(rows,width,height);
}

inline void NativePopup::ScrollApps(int requestedRow,bool child,float fraction)
{
    using namespace NativeAppsPanel;
    auto data=Data();
    if(Str(data,L"appsView")==L"search"){
        if(scroll==requestedRow&&appsScrollFraction[0]==fraction)return;
        bool pageChanged=scroll!=requestedRow||(!appsScrollFraction[0]&&fraction>0);
        scroll=requestedRow;appsScrollFraction[0]=fraction;
        if(hover>=0){hover=-1;SyncInteraction(-1);}
        LayoutAppsSearch();if(pageChanged)RequestAppearanceIcons();Draw();return;
    }
    auto &current=child?appsChildScroll:scroll;
    auto &pending=child?appsChildPending:appsPendingScroll;
    auto const &grid=child?appsChildGrid:appsRootGrid;
    int maximum=child?appsChildOverflow:static_cast<int>(appearanceOverflow/RowStep);
    int next=std::clamp(requestedRow,0,maximum);
    if(next==maximum)fraction=0;
    auto &shownFraction=appsScrollFraction[child];
    if((next==current&&fraction==shownFraction)||appsDropPending)return;
    auto now=GetTickCount64();
    if(pending>=0&&now-appsRequestedAt<ScrollPageBudget)return;
    auto request=std::find_if(rows.begin(),rows.end(),[&](auto const &row){
        return row.id==(child?L"apps-folder-scroll":L"apps-scroll");
    });
    bool needsPage=next!=current||(!shownFraction&&fraction>0);
    if(request!=rows.end()&&needsPage&&(pending<0||now-appsRequestedAt>=ScrollPageBudget)){
        int first=static_cast<int>(Num(data,child?L"appsFolderStart":L"appsStart"));
        int total=static_cast<int>(Num(data,child?L"appsFolderTotal":L"appsTotal"));
        int loaded=child?static_cast<int>(std::count_if(rows.begin(),rows.end(),NativeAppsPanel::IsChild)):
            static_cast<int>(Num(data,L"appsLoaded",total));
        int neededFirst=next*grid.columns,neededLast=std::min(total,(next+grid.bands+(fraction>0?1:0))*grid.columns);
        if(!child&&!appsCatalog.lines.empty())
            std::tie(neededFirst,neededLast)=appsCatalog.Range(next,appsCatalog.End(next,
                appearanceView+fraction*appsCatalog.Height(next),fraction>0));
        if(neededFirst<first||neededLast>first+loaded){
            pending=next;appsRequestedAt=now;
            Command(*request,neededFirst,0,std::to_wstring(static_cast<int>(Num(data,L"appsRevision"))));
            return;
        }
    }
    if(next!=current)pending=-1;
    current=next;shownFraction=fraction;
    if(hover>=0){hover=-1;SyncInteraction(-1);}
    LayoutAppsPanel();
    if(focus>=0&&rows[focus].offscreen)focus=-1;
    if(appsGroupDragging){
        ReleaseAppsShifts();
        BuildAppsPreview(AppsDropAt(appsDragPoint.x,appsDragPoint.y));
    }
    if(needsPage||!fraction)RequestAppearanceIcons();
    ScheduleLauncherIcons();
    Draw();
}

inline void NativePopup::StopAppsWheel(bool reset)
{
    if(appsWheelArmed&&hwnd)KillTimer(hwnd,NativeAppsPanel::WheelTimer);
    appsWheelArmed=false;
    if(reset)appsScrollFraction={};
    appsWheelMotion.Reset((appsWheelChild?appsChildScroll:scroll)+appsScrollFraction[appsWheelChild]);
}

inline void NativePopup::WheelApps(int delta,bool child)
{
    using namespace NativeAppsPanel;
    int current=child?appsChildScroll:scroll;
    if(appsGroupDragging||!NativeMotion(app.model)){
        StopAppsWheel();
        appsWheel+=delta;
        int steps=appsWheel/WHEEL_DELTA;appsWheel%=WHEEL_DELTA;
        if(steps)ScrollApps(current-steps,child);
        return;
    }
    int maximum=AppsScrollbar(child).maximum;
    if(!delta||!maximum||appsDropPending)return;
    float shown=current+appsScrollFraction[child];
    if(!appsWheelArmed||child!=appsWheelChild)appsWheelMotion.Reset(shown);
    appsWheelChild=child;
    auto now=NativeInteractionMotion::DockHoverNow();
    appsWheelMotion.Add(-delta/static_cast<float>(WHEEL_DELTA),shown,static_cast<float>(maximum),now);
    if(!appsWheelArmed&&appsWheelMotion.Moving(now)&&hwnd)
        appsWheelArmed=SetTimer(hwnd,WheelTimer,15,nullptr)!=0;
    if(!appsWheelArmed){
        int row=static_cast<int>(appsWheelMotion.target);
        ScrollApps(row,child,appsWheelMotion.target-row);
    }
}

inline void NativePopup::TickAppsWheel(ULONGLONG now)
{
    using namespace NativeAppsPanel;
    bool child=appsWheelChild;
    int pending=child?appsChildPending:appsPendingScroll;
    bool moving=appsWheelMotion.Moving(now);
    if(!visible||dismissing||(child&&!AppsFolderOpen())||
        (!moving&&pending>=0&&GetTickCount64()-appsRequestedAt>=ScrollPageBudget)){
        StopAppsWheel();return;
    }
    float position=appsWheelMotion.At(now);
    int row=static_cast<int>(position);
    ScrollApps(row,child,position-row);
    if(!moving&&(child?appsChildPending:appsPendingScroll)<0)StopAppsWheel();
}

inline NativeAppsPanel::Scrollbar NativePopup::AppsScrollbar(bool child)const
{
    using namespace NativeAppsPanel;
    const bool search=Str(Data(),L"appsView")==L"search";
    auto const &grid=child?appsChildGrid:appsRootGrid;
    float top=search?appearanceTop:grid.viewport.top;
    float length=search?appearanceView:grid.viewport.bottom-grid.viewport.top;
    float center=search?appsSearchSplit-6:grid.viewport.right+5;
    float step=search?SearchBand:RowStep;
    int maximum=child?appsChildOverflow:static_cast<int>(appearanceOverflow/step);
    if(maximum<=0||length<=22)return {};
    float thumb=std::clamp(length*length/(length+maximum*step),22.f,length);
    float row=(child?appsChildScroll:scroll)+appsScrollFraction[child];
    float y=top+(length-thumb)*std::clamp(row/maximum,0.f,1.f);
    return {{center-6,top,center+6,top+length},{center-1,y,center+1,y+thumb},maximum};
}

inline void NativePopup::PaintAppsScrollbar(NativePaint &paint,bool child)
{
    auto bar=AppsScrollbar(child);
    if(!bar.maximum)return;
    bool grabbed=appsScrollGrab.has_value()&&appsScrollChild==child;
    if(grabbed){bar.thumb.left-=1;bar.thumb.right+=1;}
    paint.Fill(bar.thumb,paint.theme.Gray(600,grabbed?.76f:.46f),grabbed?2.f:1.f);
}

inline void NativePopup::CancelAppsScrollbar()
{
    StopAppsWheel(true);
    appsQueuedScroll.reset();
    if(hwnd)KillTimer(hwnd,NativeAppsPanel::ScrollTimer);
    bool grabbed=appsScrollGrab.has_value();
    appsScrollGrab.reset();
    if(grabbed&&hwnd&&GetCapture()==hwnd)ReleaseCapture();
}

inline void NativePopup::FlushAppsScrollbar()
{
    using namespace NativeAppsPanel;
    if(hwnd)KillTimer(hwnd,ScrollTimer);
    if(!appsQueuedScroll||!visible||dismissing)return;
    auto target=*appsQueuedScroll;
    int pending=target.child?appsChildPending:appsPendingScroll;
    auto elapsed=GetTickCount64()-appsRequestedAt;
    if(pending>=0&&elapsed<ScrollPageBudget&&hwnd&&
       SetTimer(hwnd,ScrollTimer,static_cast<UINT>(ScrollPageBudget-elapsed),nullptr))return;
    appsQueuedScroll.reset();
    ScrollApps(target.row,target.child);
}

inline bool NativePopup::AppsScrollbarPointer(UINT message,WPARAM keys,LPARAM position)
{
    if(kind!=L"@magic/apps-menu"||!visible||dismissing)return false;
    if(appsScrollGrab&&(message==WM_CAPTURECHANGED||message==WM_CANCELMODE||(message==WM_KEYDOWN&&keys==VK_ESCAPE))){
        CancelAppsScrollbar();Draw();return true;
    }
    if(message!=WM_LBUTTONDOWN&&message!=WM_MOUSEMOVE&&message!=WM_LBUTTONUP)return false;
    if(!appsScrollGrab&&message!=WM_LBUTTONDOWN)return false;
    float x=GET_X_LPARAM(position)*96/dpi-contentX,y=GET_Y_LPARAM(position)*96/dpi-contentY;
    if(message==WM_LBUTTONDOWN){
        if(appsDropPending||appsGroupDragging)return false;
        bool child=AppsFolderOpen();
        auto bar=AppsScrollbar(child);
        if(!bar.maximum||!Inside(bar.track,x,y))return false;
        ++app.inputEpoch;
        if(appsRenaming)FinishAppsRename(true,false);
        pressedTray=-1;hover=-1;SyncInteraction(-1);
        appsScrollChild=child;
        float thumbLength=bar.thumb.bottom-bar.thumb.top;
        appsScrollGrab=y>=bar.thumb.top&&y<bar.thumb.bottom?y-bar.thumb.top:thumbLength/2;
        if(hwnd)SetCapture(hwnd);
    }
    if(appsScrollGrab){
        auto bar=AppsScrollbar(appsScrollChild);
        float travel=(bar.track.bottom-bar.track.top)-(bar.thumb.bottom-bar.thumb.top);
        if(travel>0){
            float progress=std::clamp((y-bar.track.top-*appsScrollGrab)/travel,0.f,1.f);
            appsQueuedScroll=AppsScrollTarget{static_cast<int>(std::lround(progress*bar.maximum)),appsScrollChild};
            FlushAppsScrollbar();
        }
    }
    if(message==WM_LBUTTONUP){
        appsScrollGrab.reset();
        if(hwnd&&GetCapture()==hwnd)ReleaseCapture();
    }
    if(message!=WM_MOUSEMOVE)Draw();
    return true;
}

inline bool NativePopup::AppsFolderOpen() const
{
    return appsFolderBounds.right>appsFolderBounds.left&&appsFolderBounds.bottom>appsFolderBounds.top;
}

inline bool NativePopup::CloseAppsFolder()
{
    auto close=std::find_if(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-folder-close";});
    if(!AppsFolderOpen()||close==rows.end())return false;
    Command(*close);
    return true;
}

inline void NativePopup::BeginAppsRename(PopupRow const &row)
{
    auto value=edits.find(row.id);
    if(value==edits.end()||!AppsFolderOpen()||closing||dismissing)return;
    appsRenaming=true;
    bool wasClosing=std::exchange(closing,true);
    SetWindowTextW(value->second,row.label.c_str());
    KillTimer(hwnd,83);
    interactionVisual.Release(popupRoot);
    closing=wasClosing;
    ShowInput(row.id,true);
    auto foreground=GetForegroundWindow();
    if(foreground==hwnd||InputFamily(foreground))SetFocus(value->second);
    SendMessageW(value->second,EM_SETSEL,0,-1);
    Draw();
}

inline void NativePopup::FinishAppsRename(bool save,bool restoreFocus)
{
    if(!std::exchange(appsRenaming,false))return;
    auto title=std::find_if(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-folder-title";});
    if(save&&title!=rows.end()&&AppsFolderOpen()&&!dismissing)Command(*title);
    auto foreground=GetForegroundWindow();
    ShowInput(L"apps-folder-title",false);
    if(restoreFocus&&(foreground==hwnd||InputFamily(foreground)))SetFocus(hwnd);
    Draw();
}

inline bool NativePopup::AppsTilePressed() const
{
    return kind==L"@magic/apps-menu"&&!appsGroupDragging&&pressedTray>=0&&pressedTray<static_cast<int>(rows.size())&&
        rows[pressedTray].enabled&&!rows[pressedTray].offscreen&&NativeAppsPanel::IsTile(rows[pressedTray]);
}

inline bool NativePopup::AppsDragSource(int index) const
{
    using namespace NativeAppsPanel;
    if(kind!=L"@magic/apps-menu"||index<0||index>=static_cast<int>(rows.size())||!rows[index].enabled||
        !IsTile(rows[index]))return false;
    if(IsChild(rows[index]))return Bool(Data(),L"appsCanMoveMembers");
    return Bool(Data(),L"appsCanGroup")&&!AppsFolderOpen();
}

inline NativeAppsPanel::DropSpot NativePopup::AppsDropAt(float x,float y) const
{
    using namespace NativeAppsPanel;
    if(!AppsDragSource(pressedTray))return {};
    bool child=IsChild(rows[pressedTray]);
    bool insideFolder=AppsFolderOpen()&&Inside(appsFolderBounds,x,y);
    auto const &grid=insideFolder?appsChildGrid:appsRootGrid;
    if(!Inside(grid.viewport,x,y))return {};
    auto values=Data().GetNamedArray(L"rows",JsonArray{});
    auto identity=[&](int i){return values.GetAt(i).GetObject().GetNamedString(L"appIdentity",rows[i].id);};
    auto source=identity(pressedTray);
    for(int i=0;i<static_cast<int>(rows.size());++i){
        auto const &row=rows[i];
        if(!IsTile(row)||row.offscreen||!row.enabled||IsChild(row)!=insideFolder)continue;
        auto r=row.rect;
        if(!Inside({r.left-Gap*.5f,r.top-Gap*.5f,r.right+Gap*.5f,r.bottom+Gap*.5f},x,y))continue;
        if(source==identity(i))return {};
        float at=(x-r.left)/std::max(1.f,r.right-r.left);
        if(child&&!insideFolder)return {i,at>.5f?ExtractAfter:ExtractBefore};
        if(!child&&at>=.25f&&at<=.75f&&!Bool(values.GetAt(pressedTray).GetObject(),L"folder"))return {i,GroupDrop};
        return {i,at>.5f?MoveAfter:MoveBefore};
    }
    return child&&!insideFolder?DropSpot{-1,ExtractAfter}:DropSpot{};
}

inline void NativePopup::BuildAppsPreview(NativeAppsPanel::DropSpot spot)
{
    using namespace NativeAppsPanel;
    appsDrop=spot;
    appsDropHover=spot.action==GroupDrop?spot.row:-1;
    bool moving=spot.action!=0&&spot.action!=GroupDrop;
    bool extract=IsExtract(spot.action);
    bool sourceChild=pressedTray>=0&&IsChild(rows[pressedTray]);
    auto layout=[&](bool children,DragGrid &motion,Grid const &grid){
        motion.destinations.clear();motion.gap={};
        bool insert=moving&&(children==(sourceChild&&!extract));
        bool compact=extract&&children;
        if(!insert&&!compact)return;
        std::vector<int> order;
        int firstSlot=-1;
        for(int i=0;i<static_cast<int>(rows.size());++i){
            auto const &row=rows[i];
            if(IsTile(row)&&!row.offscreen&&IsChild(row)==children){
                if(firstSlot<0)firstSlot=static_cast<int>(std::lround((row.rect.top-grid.viewport.top)/RowStep))*grid.columns+
                    static_cast<int>(std::lround((row.rect.left-grid.viewport.left)/(grid.CellWidth()+Gap)));
                if(i!=pressedTray)order.push_back(i);
            }
        }
        if(firstSlot<0)return;
        if(insert){
            auto at=std::find(order.begin(),order.end(),spot.row);
            if(spot.row<0){
                auto id=Str(Data(),L"appsFolderId");
                at=std::find_if(order.begin(),order.end(),[&](int i){return rows[i].id==id;});
            }
            if(at!=order.end()&&spot.After())++at;
            order.insert(at,-1);
        }
        for(int slot=0;slot<static_cast<int>(order.size());++slot){
            auto bounds=grid.Slot(firstSlot+slot);
            if(order[slot]<0)motion.gap=bounds;
            else motion.destinations.emplace(order[slot],bounds);
        }
    };
    layout(false,appsRootShift,appsRootGrid);
    layout(true,appsChildShift,appsChildGrid);
}

inline void NativePopup::PaintAppsIcon(NativePaint &p,PopupRow const &row,D2D1_RECT_F bounds,bool folder,D2D1_COLOR_F ink,JsonObject const &metadata)
{
    if(folder){
        auto style=metadata?Str(metadata,L"folderKind"):L"";
        bool category=style==L"category";
        if(category||style==L"group"){
            p.Fill(bounds,p.theme.SectionFilm(),NativeMetrics::ControlRadius);
            NativeContour::Draw(p.c,bounds,NativeMetrics::ControlRadius,NativeContour::Kind::Surface,.5f,dark);
            float spacing=category?4.f:3.f;
            float member=(bounds.right-bounds.left-3*spacing)/2;
            auto icons=metadata.GetNamedArray(L"folderIcons",JsonArray{});
            bool cluster=category&&icons.Size()>4;
            int index=0;
            for(auto const &value:icons){
                if(index>=(category?7:4))break;
                auto key=Str(value.GetObject(),L"id");int slot=std::min(index,3);
                float x=bounds.left+spacing+(slot%2)*(member+spacing),y=bounds.top+spacing+(slot/2)*(member+spacing);
                float size=member;
                if(cluster&&index>=3){
                    size=(member-2)/2;
                    x+=((index-3)%2)*(size+2);y+=((index-3)/2)*(size+2);
                }
                D2D1_RECT_F cell{x,y,x+size,y+size};
                if(!appearanceIcons.Draw(p.c,key,cell,p.Color(ink)))p.Icon(L"apps",cell,p.theme.MaterialMuted());
                ++index;
            }
            if(!index)p.Icon(L"apps",{bounds.left+8,bounds.top+8,bounds.right-8,bounds.bottom-8},p.theme.MaterialMuted());
        }else{
            static const std::wstring key=L"@apps-windows-folder";
            if(!appearanceIcons.values.contains(key))appearanceIcons.Store(key,NativeStockIcon(app.graphics,SIID_FOLDER));
            if(appearanceIcons.values.at(key).bitmap)appearanceIcons.Draw(p.c,key,bounds);
            else p.Icon(L"folder",bounds,p.theme.Accent());
        }
        return;
    }
    // Transparent margins inherit the live tint, including during a fade.
    auto glyph=HonorIconGlyph(HonorIconFrame(bounds));
    if(!appearanceIcons.Draw(p.c,row.id,glyph,p.Color(ink),true)){
        auto identity=resolvedExecutables.find(row.id);
        if(identity!=resolvedExecutables.end()){
            auto scheme=HonorScheme(app.model.preferences);
            auto asset=HonorSelectedAppFile(HonorApplicationPath(identity->second),scheme);
            if(app.honor.Draw(app.graphics,p.c,asset,glyph,ink.r>.5f,false))return;
        }
        if(!row.label.empty())p.Text(row.label.substr(0,1),glyph,NativePanelType::Title,ink,600,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

inline void NativePopup::PaintAppsTile(NativePaint &p,int index,D2D1_RECT_F b,bool decoration)
{
    using namespace NativeAppsPanel;
    auto const &row=rows[index];
    auto const values=Data().GetNamedArray(L"rows",JsonArray{});
    auto value=index<static_cast<int>(values.Size())?values.GetAt(index).GetObject():JsonObject{};
    auto &t=p.theme;
    bool selected=appsGroupDragging?index==appsDropHover:row.active||(index==pressedTray&&AppsTilePressed());
    if(decoration)NativeFileSelection::Paint(p.c,b,NativeFileSelection::Radius,selected,materialPreview&&index==hover,
                                             !appsGroupDragging&&index==focus);
    auto ink=row.enabled?t.Ink():t.MaterialMuted();
    bool list=(row.id.starts_with(L"app:recent-grid:")&&!VerticalRecent())||(Str(Data(),L"appsMode")==L"list"&&!IsChild(row));
    if(list){
        float y=(b.top+b.bottom-24)/2;
        PaintAppsIcon(p,row,{b.left+10,y,b.left+34,y+24},Bool(value,L"folder"),ink,value);
        p.Text(row.label,{b.left+45,b.top,b.right-8,b.bottom},NativePanelType::Body,ink,500,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
        return;
    }
    float size=Str(value,L"folderKind")==L"category"?CategoryIconSize:Str(Data(),L"appsMode")==L"launcher"?
        std::clamp(std::min((b.right-b.left)*.55f,b.bottom-b.top-44.f),IconSize,76.f):IconSize;
    auto label=TileLabelBounds(b,size);
    auto text=p.CardTextLayout(row.label,label,NativePanelType::Caption,500,DWRITE_TEXT_ALIGNMENT_CENTER,0,true,2,true);
    float inkTop=0,inkHeight=0;
    if(text){
        // Keep the existing complete-line/ellipsis budget, but center the
        // visible caption, not its unused second line, with the icon plate.
        DWRITE_OVERHANG_METRICS ink{};check_hresult(text->GetOverhangMetrics(&ink));
        inkTop=std::clamp(-ink.top,0.f,text->GetMaxHeight());
        inkHeight=std::clamp(text->GetMaxHeight()+ink.bottom,inkTop,text->GetMaxHeight())-inkTop;
    }
    float x=(b.left+b.right-size)/2,iconTop=TileContentTop(b,size,inkHeight);
    PaintAppsIcon(p,row,{x,iconTop,x+size,iconTop+size},Bool(value,L"folder"),ink,value);
    if(Bool(value,L"gridRecent")&&!row.id.starts_with(L"app:recent-grid:")){
        float cx=(b.left+b.right)*.5f;
        p.Fill({x+size-9,iconTop-2,x+size+3,iconTop+10},t.Accent(),6);
        if(iconTop-b.top>=19)p.Text(Ui(L"最近使用",L"Recent"),{cx-43,iconTop-20,cx+43,iconTop-3},NativePanelType::Caption,t.MaterialMuted(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if(row.active&&Str(Data(),L"appsView")==L"edit")p.Icon(L"check",{b.right-17,b.top+3,b.right-5,b.top+15},t.Accent());
    if(text)p.c->DrawTextLayout({label.left,iconTop+size+TileIconGap-inkTop},text.get(),p.Color(ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

inline void NativePopup::PaintAppsGrid(NativePaint &p,bool child)
{
    using namespace NativeAppsPanel;
    auto const &grid=child?appsChildGrid:appsRootGrid;
    auto const &motion=child?appsChildShift:appsRootShift;
    if(grid.viewport.bottom<=grid.viewport.top)return;
    p.c->PushAxisAlignedClip(grid.viewport,D2D1_ANTIALIAS_MODE_ALIASED);
    if(!child)for(auto const &[letter,bounds]:appsLetterHeadings)
        p.Text(letter,bounds,NativePanelType::Caption,p.theme.MaterialMuted(),600);
    if(appsGroupDragging&&motion.gap.right>motion.gap.left){
        auto r=motion.gap;auto hint=p.theme.Accent();hint.a=.62f;
        p.Fill({r.left+3,r.top+10,r.left+5,r.bottom-10},hint,1.f);
    }
    int count=0;
    for(int i=0;i<static_cast<int>(rows.size());++i){
        auto const &row=rows[i];
        if(!IsTile(row)||row.offscreen||IsChild(row)!=child||row.id.starts_with(L"app:recent-grid:"))continue;
        ++count;
        if(appsGroupDragging&&i==pressedTray)continue;
        auto moved=motion.destinations.find(i);
        auto bounds=moved==motion.destinations.end()?row.rect:moved->second;
        if(motion.sprites.contains(i)){
            if(i==appsDropHover)NativeFileSelection::Paint(p.c,bounds,NativeFileSelection::Radius,true,false,false);
        }else PaintAppsTile(p,i,bounds,true);
    }
    if(child&&!count)
        p.Text(Ui(L"文件夹为空",L"Empty folder"),grid.viewport,NativePanelType::Body,p.theme.MaterialMuted(),400,DWRITE_TEXT_ALIGNMENT_CENTER);
    p.c->PopAxisAlignedClip();
    PaintAppsScrollbar(p,child);
    if(!child&&Str(Data(),L"appsMode")==L"launcher"){
        auto r=grid.viewport;
        float x=r.right+20;
        if(VerticalRecent()){
            x=Inset;r.top=r.bottom+8;
            p.Line(x,r.top,width-Inset,r.top,p.theme.Edge(),1);
        }else p.Line(x,r.top,x,r.bottom,p.theme.Edge(),1);
        p.Text(Ui(L"最近使用",L"Recent"),{x+8,r.top,width-Inset,r.top+25},NativePanelType::Body,p.theme.Ink(),600,DWRITE_TEXT_ALIGNMENT_LEADING);
        int shown=0;
        for(int i=0;i<static_cast<int>(rows.size());i++){
            auto const &row=rows[i];
            if(row.offscreen||!row.id.starts_with(L"app:recent-grid:"))continue;
            PaintAppsTile(p,i,row.rect,true);++shown;
        }
        if(!shown)p.Text(Ui(L"暂无记录",L"No recent apps"),{x+8,r.top+35,width-Inset,r.top+70},NativePanelType::Caption,p.theme.MaterialMuted(),400,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
}

inline void NativePopup::PaintAppsFolder(ID2D1DeviceContext *canvas)
{
    using namespace NativeAppsPanel;
    NativePaint p(canvas,app.graphics,dark);
    auto &t=p.theme;auto b=appsFolderBounds;
    float radius=NativeMetrics::FloatingRadius;
    if(!NativeLowPower(app.model))p.PanelShadow(b,radius);
    auto fill=D2D1::ColorF(dark?0x2b3945:0xf2f8fc,NativeLowPower(app.model)?1.f:.96f);
    p.Fill(b,fill,radius);
    NativeContour::Draw(canvas,b,radius,NativeContour::Kind::Surface,.5f,dark);
    auto title=Str(Data(),L"appsFolderTitle");
    if(!appsRenaming)p.Text(title,{b.left+15,b.top+10,b.right-105,b.top+42},NativePanelType::Title,t.Ink(),600);
    p.Line(b.left+15,b.top+46,b.right-15,b.top+46,t.Edge(),.6f);
    for(int i=0;i<static_cast<int>(rows.size());++i){
        auto const &row=rows[i];
        if(!FolderControl(row)||row.offscreen)continue;
        auto r=row.rect;
        if(appsRenaming&&row.id==L"apps-folder-title"){
            PaintEdit(p,row);
            continue;
        }
        p.Interaction(InteractionRegion(i),false,materialPreview&&i==hover,i==focus);
        if(row.id==L"apps-folder-title")continue;
        if(row.id==L"apps-folder-close")p.Icon(L"x",{r.left+7,r.top+7,r.right-7,r.bottom-7},t.Ink());
        else p.Text(row.label,r,NativePanelType::Body,t.Ink(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    PaintAppsGrid(p,true);
}

inline void NativePopup::PaintAppsPanel(ID2D1DeviceContext *canvas)
{
    using namespace NativeAppsPanel;
    auto data=Data();auto view=Str(data,L"appsView");
    if(view==L"search"){PaintAppsSearch(canvas);return;}
    PaintPanelSurface(canvas);
    NativePaint p(canvas,app.graphics,dark);auto &t=p.theme;
    if(width>=1000)p.Icon(L"x",{width-39,19,width-22,36},t.Ink());
    if(width>=840&&view==L"favorites")p.Text(L"布局调整",{width-345,54,width-235,84},NativePanelType::Body,t.Ink(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
    auto title=Str(data,L"appsTitle");
    if(title.empty())title=view==L"all"?Ui(L"全部应用",L"All apps"):Ui(L"已固定",L"Pinned");
    float titleLeft=view==L"edit"?Inset+69:Inset+3;
    bool slider=GridSliderVisible();
    p.Text(title,{titleLeft,54,slider?119.f:width-214,84},NativePanelType::Title,t.Ink(),600);
    if(slider){
        float a=GridTrackLeft(),b=GridTrackRight(),x=a+(b-a)*gridTransparency*.01f;
        p.Text(Ui(L"背景透明度",L"Transparency"),{120,54,a-8,84},NativePanelType::Caption,t.Ink(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
        p.Fill({a,67,b,71},t.MaterialMuted(),2);
        if(x>a)p.Fill({a,67,x,71},t.Accent(),2);
        p.Fill({x-7,62,x+7,76},t.Ink(),7);
        p.Fill({x-4,65,x+4,73},t.Accent(),4);
        p.Text(std::to_wstring(gridTransparency)+L"%",{b+9,54,b+48,84},NativePanelType::Caption,t.Ink(),500,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    if(!dockFooter)p.Line(Inset,height-Footer,width-Inset,height-Footer,t.Edge(),.6f);
    auto recent=std::find_if(rows.begin(),rows.end(),[](auto const &row){return IsRecent(row)&&!row.offscreen;});
    if(recent!=rows.end())
        p.Text(Ui(L"最近使用",L"Recent"),{Inset+3,recent->rect.top-RecentHeading,width-Inset,recent->rect.top},NativePanelType::Title,t.Ink(),600);

    for(int i=0;i<static_cast<int>(rows.size());++i){
        auto const &row=rows[i];
        if(row.offscreen||IsTile(row)||FolderControl(row))continue;
        auto b=row.rect;auto ink=row.enabled?t.Ink():t.MaterialMuted();
        if(row.control==L"label"){
            p.Text(row.label,{b.left+2,b.top,b.right-2,b.bottom},NativePanelType::Caption,t.MaterialMuted());
            continue;
        }
        auto region=InteractionRegion(i);
        bool search=row.id==L"search",field=row.id==L"folder-name";
        if(field)PaintEdit(p,row);
        if(row.id==L"apps-folder-save"){p.Fill(b,t.Accent(),NativeMetrics::ControlRadius);ink=t.OnAccent();}
        if(!search&&!field)p.Interaction(region,false,materialPreview&&i==hover,i==focus);
        if(PaintFooterIcon(p,row,ink))continue;
        if(row.id==L"apps-display"){
            p.Text(L"布局调整",{b.left+6,b.top,b.right-23,b.bottom},NativePanelType::Body,ink,500,DWRITE_TEXT_ALIGNMENT_CENTER);
            float y=(b.top+b.bottom-14)/2;
            p.Icon(L"chevron-down",{b.right-19,y,b.right-5,y+14},t.MaterialMuted());
            continue;
        }
        if(IsRecent(row)){
            float y=(b.top+b.bottom-22)/2;
            D2D1_RECT_F icon{b.left+7,y,b.left+29,y+22};
            if(!appearanceIcons.Draw(p.c,row.id,icon,p.Color(ink)))p.Icon(L"file",icon,t.MaterialMuted());
            p.Text(row.label,{b.left+37,b.top,b.right-6,b.bottom},NativePanelType::Body,ink,500,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
            continue;
        }
        if(search){
            PaintCardSearch(p,row);
        }else if(field){
            p.Text(row.label,{b.left+8,b.top+1,b.right-8,b.top+23},NativePanelType::Caption,t.MaterialMuted());
            if(!hwnd)p.Text(Str(data,L"favoriteFolderName"),{b.left+8,b.top+25,b.right-8,b.bottom-3},NativePanelType::Body,t.Ink());
        }else{
            auto glyph=row.id==L"apps-back"?L"chevron-left":row.id==L"apps-folder-add"?L"plus":L"";
            float left=b.left+8;
            if(*glyph){float y=(b.top+b.bottom-16)/2;p.Icon(glyph,{left,y,left+16,y+16},ink);left+=23;}
            if(row.id==L"apps-folder-remove")ink=t.Danger();
            p.Text(row.label,{left,b.top,b.right-6,b.bottom},NativePanelType::Body,ink,500,
                *glyph?DWRITE_TEXT_ALIGNMENT_LEADING:DWRITE_TEXT_ALIGNMENT_CENTER);
        }
    }
    PaintAppsGrid(p,false);
    if(AppsFolderOpen()&&!appsFolderVisual)PaintAppsFolder(canvas);
}
