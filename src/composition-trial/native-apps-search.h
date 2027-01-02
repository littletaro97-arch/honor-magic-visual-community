#pragma once

namespace NativeAppsPanel {
inline constexpr float SearchTop=112.f;
inline constexpr float SearchDetailsOpen=SearchTop+178.f;
inline bool SearchHasDetails(float width,float height){return width>=540&&height>=SearchDetailsOpen+33+Footer+6;}
inline std::pair<D2D1_RECT_F,D2D1_RECT_F> SearchResultTextBounds(D2D1_RECT_F row){
    float top=row.top+4,titleBottom=top+2*NativePanelType::Body*1.43f;
    return {{row.left+48,top,row.right-6,titleBottom},{row.left+48,titleBottom+2,row.right-6,row.bottom-3}};
}
inline std::array<com_ptr<IDWriteTextLayout>,2> SearchTextLines(NativePaint &p,std::wstring text,
                                                                D2D1_RECT_F bounds,float size,int weight)
{
    std::array<com_ptr<IDWriteTextLayout>,2> lines;
    if(text.empty()||bounds.right<=bounds.left||bounds.bottom<=bounds.top)return lines;
    for(auto &ch:text)if(ch==L'\r'||ch==L'\n'||ch==L'\t')ch=L' ';
    auto format=p.graphics.Format(p.FontSize(size),false,weight);
    com_ptr<IDWriteTextLayout> wrapped;
    check_hresult(p.graphics.text->CreateTextLayout(text.c_str(),static_cast<UINT32>(text.size()),format,
        bounds.right-bounds.left,4096,wrapped.put()));
    check_hresult(wrapped->SetWordWrapping(DWRITE_WORD_WRAPPING_EMERGENCY_BREAK));
    UINT32 count=0;
    wrapped->GetLineMetrics(nullptr,0,&count);
    float half=(bounds.top+bounds.bottom)*.5f;
    D2D1_RECT_F lineBox{bounds.left,bounds.top,bounds.right,half};
    auto oneLine=[&](std::wstring const &part){
        return p.CardTextLayout(part,lineBox,size,weight,DWRITE_TEXT_ALIGNMENT_LEADING,0,false,1,true);
    };
    if(count<=1){lines[0]=oneLine(text);return lines;}
    std::vector<DWRITE_LINE_METRICS> wrappedLines(count);
    check_hresult(wrapped->GetLineMetrics(wrappedLines.data(),count,&count));
    auto const &first=wrappedLines.front();
    lines[0]=oneLine(text.substr(0,first.length-first.trailingWhitespaceLength));
    // DirectWrite trims an overlong unwrapped line horizontally. Passing
    // the remaining text here always draws an ellipsis inside the second line.
    lines[1]=oneLine(text.substr(first.length));
    return lines;
}
inline void SearchText(NativePaint &p,std::wstring const &text,D2D1_RECT_F bounds,float size,
                       D2D1_COLOR_F ink,int weight=400)
{
    auto lines=SearchTextLines(p,text,bounds,size,weight);
    float y=bounds.top,step=(bounds.bottom-bounds.top)*.5f;
    for(auto const &line:lines){
        if(line)p.c->DrawTextLayout({bounds.left,y},line.get(),p.Color(ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        y+=step;
    }
}
inline bool IsSearchResult(PopupRow const &row){return row.id.starts_with(L"search-result:");}
inline wchar_t const *SearchGlyph(std::wstring_view category)
{
    if(category==L"folders")return L"folder";
    if(category==L"photos")return L"image";
    if(category==L"apps")return L"apps";
    return L"file";
}
}

inline void NativePopup::LayoutAppsSearch()
{
    using namespace NativeAppsPanel;
    float right=width-Inset,bottom=height-Footer;
    bool details=SearchHasDetails(width,height);
    appsSearchSplit=details?std::min(width*.46f,440.f):right;
    appsFolderBounds={};appsChildGrid={};appsChildOverflow=0;
    int count=static_cast<int>(std::count_if(rows.begin(),rows.end(),IsSearchResult));
    bool hasStatus=std::any_of(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-search-status";});
    appearanceTop=SearchTop+(hasStatus?30.f:0.f);
    int bands=std::max(1,static_cast<int>(std::floor((bottom-appearanceTop-7)/SearchBand)));
    scroll=std::clamp(scroll,0,std::max(0,count-bands));
    if(scroll>=count-bands)appsScrollFraction[0]=0;
    float shift=appsScrollFraction[0]*SearchBand;
    appearanceView=bands*SearchBand;
    appearanceOverflow=std::max(0,count-bands)*SearchBand;appearanceOffset=scroll*SearchBand+shift;
    appsRootGrid.bands=bands;

    bool hasWebSearch=std::any_of(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-search-web";});
    float webWidth=width<300?34.f:width<540?68.f:141.f;
    float explorerRight=hasWebSearch?right-webWidth-5:right;
    float facetWidth=std::min(70.f,(right-Inset-51)/5);
    int filter=0,index=0;
    for(auto &row:rows){
        row.offscreen=false;
        if(row.id==L"search"&&DesktopGrid()&&width>=740){
            auto half=std::min(340.f,(width-320.f)*.5f);
            row.rect={width*.5f-half,10,width*.5f+half,50};
        }else if(row.id==L"apps-search-submit"&&DesktopGrid()&&width>=740){
            float x=width*.5f+std::min(340.f,(width-320.f)*.5f)+8;
            row.rect={x,10,x+101,50};
        }else if(row.id==L"apps-search-web"&&DesktopGrid()&&width>=740){
            float x=width*.5f-std::min(340.f,(width-320.f)*.5f)-8;
            row.rect={x-141,10,x,50};
        }else if(row.id==L"search")row.rect={Inset,18,explorerRight-106,50};
        else if(row.id==L"apps-search-submit")row.rect={explorerRight-101,18,explorerRight,50};
        else if(row.id==L"apps-search-web")row.rect={right-webWidth,18,right,50};
        else if(row.id==L"apps-search-back")row.rect={Inset,61,Inset+45,92};
        else if(row.id.starts_with(L"search-filter:")){
            float x=Inset+51+filter++*facetWidth;
            row.rect={x,61,x+facetWidth-3,92};
        }else if(row.id==L"apps-search-open"&&details){
            row.rect={appsSearchSplit+25,SearchDetailsOpen,appsSearchSplit+120,SearchDetailsOpen+33};
        }else if(row.id==L"apps-search-status"){
            row.rect={Inset,SearchTop,appsSearchSplit-10,appearanceTop};
        }else if(IsSearchResult(row)){
            int slot=index++-scroll;float y=appearanceTop+slot*SearchBand-shift;
            row.rect={Inset,y,appsSearchSplit-10,y+SearchBand-4};
            row.offscreen=slot<0||row.rect.top>=appearanceTop+appearanceView||row.rect.bottom<=appearanceTop;
        }else row.offscreen=true;
    }
    LayoutFooter(rows,width,height,!details);
}

inline void NativePopup::PaintAppsSearch(ID2D1DeviceContext *canvas)
{
    using namespace NativeAppsPanel;
    PaintPanelSurface(canvas);
    NativePaint p(canvas,app.graphics,dark);auto &t=p.theme;
    auto data=Data();auto values=data.GetNamedArray(L"rows",JsonArray{});
    float bottom=height-Footer,right=width-Inset;
    p.Line(Inset,99,right,99,t.Edge(),.6f);
    p.Line(Inset,bottom,right,bottom,t.Edge(),.6f);

    bool details=SearchHasDetails(width,height);
    if(details){
        float x=appsSearchSplit+25;
        p.Line(appsSearchSplit+2,SearchTop,appsSearchSplit+2,bottom-14,t.Edge(),.6f);
        auto name=Str(data,L"appsSearchName");
        if(!name.empty()){
            auto category=Str(data,L"appsSearchCategoryId"),id=Str(data,L"appsSearchRow");
            auto row=std::find_if(rows.begin(),rows.end(),[&](auto const &candidate){return candidate.id==id;});
            if(row!=rows.end()&&category==L"apps")PaintAppsIcon(p,*row,{x,SearchTop+12,x+42,SearchTop+54},false,t.Ink());
            else p.Icon(SearchGlyph(category),{x,SearchTop+12,x+42,SearchTop+54},t.Accent());
            SearchText(p,name,{x,SearchTop+62,right-6,SearchTop+108},NativePanelType::Title,t.Ink(),600);
            p.Text(Str(data,L"appsSearchCategoryName"),{x,SearchTop+111,right-6,SearchTop+133},NativePanelType::Body,t.MaterialMuted());
            SearchText(p,Str(data,L"appsSearchPath"),{x,SearchTop+134,right-6,SearchDetailsOpen-6},
                NativePanelType::Caption,t.MaterialMuted());
        }
    }

    for(int i=0;i<static_cast<int>(rows.size());++i){
        auto const &row=rows[i];
        if(row.offscreen)continue;
        auto b=row.rect;auto ink=t.Ink();
        if(row.control==L"label"){
            p.Text(row.label,b,NativePanelType::Caption,t.MaterialMuted(),400,DWRITE_TEXT_ALIGNMENT_LEADING,0,true);
            continue;
        }
        if(IsSearchResult(row)){
            canvas->PushAxisAlignedClip({Inset,appearanceTop,appsSearchSplit-10,appearanceTop+appearanceView},D2D1_ANTIALIAS_MODE_ALIASED);
            auto meta=i<static_cast<int>(values.Size())?values.GetAt(i).GetObject():JsonObject{};
            auto category=Str(meta,L"searchCategory");
            NativeFileSelection::Paint(canvas,b,NativeFileSelection::Radius,searchChoice.empty()?row.active:searchChoice==row.id,materialPreview&&i==hover,i==focus||searchChoice==row.id);
            float center=(b.top+b.bottom)*.5f;
            if(category==L"apps")PaintAppsIcon(p,row,{b.left+9,center-14,b.left+37,center+14},false,ink);
            else p.Icon(SearchGlyph(category),{b.left+12,center-11,b.left+34,center+11},t.Accent());
            auto [titleBounds,pathBounds]=SearchResultTextBounds(b);
            SearchText(p,row.label,titleBounds,NativePanelType::Body,ink,500);
            SearchText(p,row.detail,pathBounds,NativePanelType::Caption,t.MaterialMuted());
            canvas->PopAxisAlignedClip();
            continue;
        }

        bool search=row.id==L"search",webSearch=row.id==L"apps-search-web";
        if(webSearch&&searchChoice.empty())p.Fill(b,t.Accent(.14f),NativeMetrics::ControlRadius);
        else if(webSearch)p.Fill(b,t.SectionFilm(),NativeMetrics::ControlRadius);
        if(row.id==L"apps-search-open"){
            p.Fill(b,t.Accent(),NativeMetrics::ControlRadius);
            ink=t.OnAccent();
        }
        if(row.id.starts_with(L"search-filter:")&&row.active){
            p.Fill({b.left+5,b.bottom-3,b.right-5,b.bottom-1},t.Accent(),1);
            ink=t.Accent();
        }
        if(!search)p.Interaction(InteractionRegion(i),false,materialPreview&&i==hover,i==focus);
        if(PaintFooterIcon(p,row,ink))continue;
        if(search){
            PaintCardSearch(p,row);
        }else if(webSearch){
            float span=b.right-b.left;
            float iconLeft=span<50?(b.left+b.right-16)/2:b.left+8;
            p.Icon(L"external-link",{iconLeft,b.top+8,iconLeft+16,b.top+24},ink);
            if(span>=50)p.Text(span<100?Ui(L"网页",L"Web"):row.label,{iconLeft+22,b.top,b.right-4,b.bottom},
                NativePanelType::Body,ink,500,DWRITE_TEXT_ALIGNMENT_CENTER);
        }else if(row.id==L"apps-search-back"){
            p.Icon(L"chevron-left",{b.left+11,b.top+7,b.left+27,b.bottom-7},ink);
        }else p.Text(row.label,b,NativePanelType::Body,ink,500,DWRITE_TEXT_ALIGNMENT_CENTER);
    }
    PaintAppsScrollbar(p,false);
}
