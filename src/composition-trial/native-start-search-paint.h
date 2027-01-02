#pragma once
#include "native-start-search-layout.h"
inline std::wstring Window::StartSearchText(std::wstring const&key)const{
    auto found=startSearchDrafts.find(key);return found==startSearchDrafts.end()?L"":found->second;
}
inline void PaintNativeStartSearch(Window&window,NativePaint&p,Tile const&tile,float w,float h,NativeCardRenderPurpose purpose){
    NativeStartSearchCard::Layout layout(w,h);
    p.Icon(L"search",layout.icon,p.theme.MaterialMuted());
    bool editing=purpose==NativeCardRenderPurpose::Desktop&&window.startSearchKey==tile.key&&window.startSearchEdit&&IsWindowVisible(window.startSearchEdit);
    if(!editing){
        auto text=purpose==NativeCardRenderPurpose::Desktop?window.StartSearchText(tile.key):L"";
        p.Text(text.empty()?NativeStartSearchCard::Hint:text,layout.field,NativeCardType::Body,text.empty()?p.theme.MaterialMuted():p.theme.Ink(),NativeCardType::BodyWeight,DWRITE_TEXT_ALIGNMENT_LEADING,1);
    }
}
