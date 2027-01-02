#pragma once
#include <algorithm>
#include <string>
#include <string_view>

// Geometry and query bounds only: no index, timers, network or stored history.
namespace NativeStartSearchCard {
inline constexpr std::wstring_view Type=L"system.start-search";
inline constexpr wchar_t Hint[]=L"搜索本机，按 Enter 搜网页";
inline constexpr int QueryLimit=1024;
inline bool Size(int columns,int rows){return columns>=3&&columns<=6&&rows==1;}
struct Layout {
    D2D1_RECT_F icon,field;
    Layout(float width,float height){
        float side=std::clamp(height*.42f,12.f,24.f),cy=height/2;
        icon={16,cy-side/2,16+side,cy+side/2};
        float top=std::max(6.f,cy-24),bottom=std::min(height-6,cy+24);
        field={icon.right+12,top,std::max(icon.right+13,width-16),std::max(top+1,bottom)};
    }
};
inline bool ValidQuery(std::wstring_view text){
    return !text.empty()&&text.size()<=QueryLimit&&std::none_of(text.begin(),text.end(),[](wchar_t c){return c<32||(c>=127&&c<=159);});
}
inline bool SubmitKey(UINT message,WPARAM key,bool composing){
    return message==WM_KEYDOWN&&key==VK_RETURN&&!composing;
}
}
