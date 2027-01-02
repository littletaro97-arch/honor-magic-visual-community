#pragma once

namespace NativeAppsPanel {
inline constexpr float Inset=20.f, Gap=6.f, TileHeight=82.f, RowStep=TileHeight+Gap, Footer=54.f, IconSize=34.f;
inline constexpr float DragSize=IconSize+8.f, SearchBand=82.f;
inline constexpr float TilePadding=4.f, TileIconGap=4.f;
inline D2D1_RECT_F TileLabelBounds(D2D1_RECT_F tile,float iconSize=IconSize){
    return {tile.left+TilePadding,tile.top+TilePadding+iconSize+TileIconGap,tile.right-TilePadding,tile.bottom-TilePadding};
}
inline float TileContentTop(D2D1_RECT_F tile,float iconSize,float captionHeight){
    return (tile.top+tile.bottom-iconSize-(captionHeight>0?TileIconGap+captionHeight:0))/2;
}
inline constexpr float Width=989.f, Height=612.f*1.2f;
inline constexpr float RecentHeading=27.f, RecentRow=34.f;
inline constexpr size_t SurfaceBudget=12*1024*1024, MotionBudget=6*1024*1024;
inline constexpr UINT_PTR SettleTimer=106, FolderTimer=107, ScrollTimer=112, WheelTimer=113;
inline constexpr ULONGLONG ScrollPageBudget=500;
inline constexpr int GroupDrop=16, MoveBefore=17, MoveAfter=18, ExtractBefore=19, ExtractAfter=20, SearchSubmit=21;
inline constexpr int FolderOpenMs=220, FolderCloseMs=170;
enum class ContextAction { Open=10, PinDock, RunAs, OpenLocation, AppSettings, EditIcon, PinStart=22, UnpinStart, CopyPath };
inline bool IsTile(PopupRow const &row){ return row.id.starts_with(L"app:"); }
inline bool IsChild(PopupRow const &row){ return row.id.starts_with(L"app:inside:"); }
inline bool IsRecent(PopupRow const &row){ return row.id.starts_with(L"apps-recent:"); }
inline bool FolderControl(PopupRow const &row){ return row.id==L"apps-folder-close"||row.id==L"apps-folder-edit"||row.id==L"apps-folder-title"; }
inline bool IsExtract(int action){ return action==ExtractBefore||action==ExtractAfter; }

inline D2D1_SIZE_F Size(float availableWidth,float availableHeight,float scale,bool fullscreen)
{
    float w=std::max(1.f,availableWidth-24),h=std::max(1.f,availableHeight-24);
    if(!fullscreen){ w=std::min(Width,w); h=std::min(Height,h); }
    float fit=std::sqrt(static_cast<float>(SurfaceBudget-64*1024)/(w*h*scale*scale*4));
    if(fit<1){w*=fit;h*=fit;}
    return {w,h};
}

inline float Top(JsonObject const &data){ return Str(data,L"appsView")==L"edit"?159.f:92.f; }
inline int Columns(float width){ return std::clamp(static_cast<int>(std::floor((width-2*Inset+Gap)/88)),2,10); }
inline int Rows(float height,float top){ return std::clamp(static_cast<int>(std::floor((height-Footer-top+Gap)/RowStep)),1,8); }

inline constexpr std::wstring_view ShortcutPrefix=L"apps-shortcut:";
inline constexpr float FooterButtonSize=34.f, FooterItemGap=4.f;
inline bool IsShortcut(PopupRow const &row){return row.id.starts_with(ShortcutPrefix);}

inline void LayoutFooter(std::vector<PopupRow> &rows,float width,float height,bool compactSearch=false)
{
    float right=width-Inset,powerLeft=right-FooterButtonSize,actionRight=powerLeft-8;
    float openLeft=actionRight-61;
    bool inlineOpen=compactSearch&&std::any_of(rows.begin(),rows.end(),[](auto const &row){return row.id==L"apps-search-open";});
    float shortcutLimit=inlineOpen?openLeft-8:actionRight;
    float count=static_cast<float>(std::count_if(rows.begin(),rows.end(),IsShortcut));
    float pitch=count>0?std::clamp((shortcutLimit-Inset)/count,0.f,FooterButtonSize+FooterItemGap):0.f;
    float buttonWidth=pitch-std::min(FooterItemGap,pitch/4);
    auto setBounds=[height](PopupRow &row,float left,float right){
        row.rect={left,height-50,right,height-16};
        row.offscreen=right<=left;
    };
    float left=Inset;
    for(auto &row:rows){
        if(IsShortcut(row)){
            setBounds(row,left,left+buttonWidth);
            left+=pitch;
        }else if(row.id==L"apps-power")setBounds(row,powerLeft,right);
        else if(row.id==L"apps-folder-save")setBounds(row,actionRight-68,actionRight);
        else if(row.id==L"apps-folder-remove")setBounds(row,Inset,Inset+112);
        else if(row.id==L"apps-notice")setBounds(row,Inset+count*pitch+8,shortcutLimit);
        else if(inlineOpen&&row.id==L"apps-search-open")setBounds(row,openLeft,actionRight);
    }
}

inline bool PaintFooterIcon(NativePaint &p,PopupRow const &row,D2D1_COLOR_F ink)
{
    if(row.id!=L"apps-power"&&!IsShortcut(row))return false;
    auto b=row.rect;
    float size=std::min(std::clamp((b.bottom-b.top)*.56f,20.f,24.f),b.right-b.left);
    float left=(b.left+b.right-size)/2,top=(b.top+b.bottom-size)/2;
    p.Icon(row.id==L"apps-power"?L"power":row.id.substr(ShortcutPrefix.size()),
        {left,top,left+size,top+size},ink);
    return true;
}

struct Scrollbar {
    D2D1_RECT_F track{},thumb{};
    int maximum=0;
};
struct Grid {
    D2D1_RECT_F viewport{};
    int columns=1, bands=1;
    float pitch=RowStep;
    float CellWidth()const {return std::max(1.f,(viewport.right-viewport.left-(columns-1)*Gap)/columns);}
    D2D1_RECT_F Slot(int index)const {
        float step=CellWidth()+Gap;
        float x=viewport.left+(index%columns)*step,y=viewport.top+(index/columns)*pitch;
        return {x,y,x+CellWidth(),y+pitch-Gap};
    }
};
inline constexpr float CategoryIconSize=52.f, ListStep=42.f, LetterStep=26.f;

struct CatalogFlow {
    struct Line {
        int first=0,count=0;
        std::wstring letter;
    };
    std::vector<Line> lines;
    int columns=1;
    float step=RowStep;

    void Build(JsonObject const &data,int total,int visibleColumns){
        lines.clear();
        auto mode=Str(data,L"appsMode");
        if(Str(data,L"appsView")!=L"all"||(mode!=L"grid"&&mode!=L"list"))return;
        columns=mode==L"list"?1:std::min(6,visibleColumns);
        step=mode==L"list"?ListStep:RowStep;
        int first=0;
        auto append=[&](int count,std::wstring letter){
            if(!letter.empty())lines.push_back({first,0,std::move(letter)});
            for(int left=count;left>0;){
                int row=std::min(left,columns);
                lines.push_back({first,row,{}});
                first+=row;left-=row;
            }
        };
        for(auto const &value:data.GetNamedArray(L"appsAlphabet",JsonArray{})){
            auto group=value.GetObject();int count=static_cast<int>(Num(group,L"count"));
            if(count<=0||count>total-first)break;
            append(count,Str(group,L"label"));
        }
        if(total>first)append(total-first,{});
    }
    float Height(int line)const{return lines[line].count?step:LetterStep;}
    int Maximum(float viewport)const {
        int first=static_cast<int>(lines.size());float used=0;
        while(first>0&&used+Height(first-1)<=viewport)used+=Height(--first);
        return std::min(first,std::max(0,static_cast<int>(lines.size())-1));
    }
    int End(int start,float viewport,bool partial=false)const {
        int end=start;float used=0;
        for(;end<static_cast<int>(lines.size());++end){
            float height=Height(end);
            // Keep a group heading with its first row.
            if(partial?used>=viewport:used+height+(lines[end].count?0.f:step)>viewport)break;
            used+=height;
        }
        return end;
    }
    std::pair<int,int> Range(int start,int end)const {
        if(start>=end)return {0,0};
        return {lines[start].first,lines[end-1].first+lines[end-1].count};
    }
};
struct DropSpot {
    int row=-1, action=0;
    bool operator==(DropSpot const&) const = default;
    bool After() const {return action==MoveAfter||action==ExtractAfter;}
};
struct ShiftSprite {
    SpriteVisual visual{nullptr};
    D2D1_RECT_F destination{};
    bool positioned=false;
};
struct DragGrid {
    std::map<int,D2D1_RECT_F> destinations;
    std::map<int,ShiftSprite> sprites;
    ContainerVisual layer{nullptr};
    D2D1_RECT_F gap{};
};
}
