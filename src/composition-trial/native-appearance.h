#pragma once
#include "trial.h"
#include "native-material.h"
#include "native-panel-type.h"
#include "native-card-type.h"
#include "native-card-layout.h"
#include "native-window-layers.h"
#include "native-motion.h"
#include "native-interaction.h"
#include "native-lucide.h"
#include "native-contour.h"
#include "native-panel-shadow.h"
#pragma comment(lib,"advapi32.lib")
#include <winrt/Windows.UI.ViewManagement.h>
// Native equivalents of preview70's colors.css, shared/index.scss, radius.css
// and spacings.css. No browser, screen sampling or per-frame theme query.
struct Preview70Theme
{
    static inline unsigned long long revision=0;
    static inline bool systemDark = false;
    static inline D2D1_COLOR_F accentLight = D2D1::ColorF(0x0067c0), accentDark = D2D1::ColorF(0x60cdff);
    static inline D2D1_COLOR_F systemAccent=D2D1::ColorF(0x0078d4);
    bool dark = false,card=false;
    unsigned cardInk=0;
    bool whiteInk=false;
    NativeTranslucency translucency=NativeTranslucency::Medium;
    bool liquid=false,liquidCard=false;
    static void Refresh()
    {
        ++revision;
        DWORD light = 1, bytes = sizeof(light);
        RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                     L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &light, &bytes);
        systemDark = light == 0;
        try {
            Windows::UI::ViewManagement::UISettings ui;
            auto convert = [](Windows::UI::Color v) { return D2D1::ColorF(v.R/255.f,v.G/255.f,v.B/255.f); };
            systemAccent = convert(ui.GetColorValue(Windows::UI::ViewManagement::UIColorType::Accent));
            accentLight = convert(ui.GetColorValue(Windows::UI::ViewManagement::UIColorType::AccentDark1));
            accentDark = convert(ui.GetColorValue(Windows::UI::ViewManagement::UIColorType::AccentLight1));
        } catch (...) {} // Retain last valid Windows accent during session teardown.
    }
    D2D1_COLOR_F Gray(int level, float alpha=1) const
    {
        float l;
        switch(level) {
        case 25:l=dark?.18f:.99f;break;case 50:l=dark?.21f:.96f;break;case 75:l=dark?.24f:.93f;break;
        case 100:l=dark?.27f:.90f;break;case 200:l=dark?.36f:.81f;break;case 300:l=dark?.45f:.72f;break;
        case 400:l=dark?.54f:.63f;break;case 500:l=dark?.63f:.54f;break;case 600:l=dark?.72f:.45f;break;case 700:l=dark?.79f:.36f;break;case 800:l=dark?.86f:.27f;break;
        default:l=dark?.92f:.18f;break;
        }
        float linear=l*l*l,v=linear<=.0031308f?12.92f*linear:1.055f*std::pow(linear,1/2.4f)-.055f;
        return D2D1::ColorF(v,v,v,alpha);
    }
    D2D1_COLOR_F Surface()const{return Gray(50);}
    D2D1_COLOR_F Raised()const{return Gray(dark?75:25,liquidCard?(dark?.44f:.48f):1.f);}
    D2D1_COLOR_F Sunken()const{return Gray(dark?25:75);}
    D2D1_COLOR_F Ink()const{
        if(whiteInk)return D2D1::ColorF(0xffffff);
        return card?D2D1::ColorF(cardInk?cardInk:dark?0xffffff:0x1c1d21):Gray(900);
    }
    D2D1_COLOR_F Muted()const{return Gray(500);}
    D2D1_COLOR_F Accent(float alpha=1)const{auto c=dark?accentDark:accentLight;c.a=alpha;return c;}
    D2D1_COLOR_F OnAccent()const{return Gray(100);}
    D2D1_COLOR_F Material(NativeMaterial tier,bool glass)const
    {
        auto recipe=NativeGlassMaterial::For(tier,dark,glass?translucency:NativeTranslucency::Low);
        if(glass&&liquid&&translucency!=NativeTranslucency::Low){
            const bool medium=translucency==NativeTranslucency::Medium;
            // Separate the foreground plate from the lens. Keep a stronger
            // veil under text than under Dock glyphs even at zero blur.
            if(tier==NativeMaterial::Dock)recipe.opacity=medium?(dark?.32f:.10f):(dark?.20f:.055f);
            else recipe.opacity=medium?(dark?.47f:.50f):(dark?.28f:.30f);
        }
        return D2D1::ColorF(recipe.tint,recipe.opacity);
    }
    D2D1_COLOR_F MaterialMuted()const{if(card){auto value=Ink();value.a=.66f;return value;}return Gray(dark?600:700);}
    D2D1_COLOR_F Film(bool window=false)const{return D2D1::ColorF(0xffffff,window?(dark?.08f:.70f):(dark?.07f:.26f));}
    D2D1_COLOR_F SectionFilm()const{return D2D1::ColorF(dark?0xffffff:0x111118,dark?.065f:.035f);}
    D2D1_COLOR_F Edge()const{return D2D1::ColorF(dark?0xffffff:0x111118,dark?.20f:.085f);}
    D2D1_COLOR_F Highlight()const{return D2D1::ColorF(0xffffff,dark?.13f:.44f);}
    std::array<D2D1_GRADIENT_STOP,5> Contour()const{auto edge=NativeContour::Colors(NativeContour::Kind::Surface,dark).edge;return {{{0,edge},{.24f,edge},{.52f,edge},{.78f,edge},{1,edge}}};}
    D2D1_COLOR_F Danger()const{return D2D1::ColorF(dark?0xff8a90:0xc52a35);}
    D2D1_COLOR_F Folder()const{return D2D1::ColorF(dark?0x141414:0xffffff,dark?.78f:.84f);}
};
// The same finite D2D primitives are shared by live windows and the offscreen
// appearance gallery. Brushes die with the drawing context; no extra surfaces.
// Host backdrop transparency is controlled by Windows power policy. A legacy
// preference cannot keep it translucent after Windows has disabled sampling.
inline bool NativeLowPower(Model const &model){SYSTEM_POWER_STATUS power{};return model.saverKnown?model.saverActive:GetSystemPowerStatus(&power)&&power.SystemStatusFlag==1;}
inline NativeTranslucency NativeTranslucencyFor(Model const &model)
{
    if(NativeLowPower(model))return NativeTranslucency::Low;
    auto selected=Num(model.preferences,L"translucency",static_cast<int>(NativeTranslucency::Medium));
    if(selected==static_cast<int>(NativeTranslucency::Low))return NativeTranslucency::Low;
    if(selected==static_cast<int>(NativeTranslucency::High))return NativeTranslucency::High;
    return NativeTranslucency::Medium;
}
// Explicit user-requested feedback may retain a light compositor-only transition
// under Energy Saver. The system and application animation switches still win.
inline bool NativeFeedbackMotion(Model const &model){BOOL enabled=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);return enabled&&Bool(model.preferences,L"windowAnimations",true);}
inline bool NativeMotion(Model const &model,bool folder=false){BOOL enabled=TRUE;SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION,0,&enabled,0);return enabled&&!NativeLowPower(model)&&Bool(model.preferences,folder?L"folderAnimations":L"windowAnimations",true);}
struct NativePaint
{
    ID2D1DeviceContext *c;
    Graphics &graphics;
    Preview70Theme theme;
    com_ptr<ID2D1SolidColorBrush> brush;
    // Optional minimum in desktop DIPs, after every card-local transform. The
    // device context still rasterizes at its actual monitor DPI without a PNG
    // upscaling pass. Panels and menus leave this zero and use semantic sizes.
    float textFloor=0,cardRadius=-1;bool cardTypography=true,resourceText=false;
    float FontSize(float size,bool numeric=false)const{
        bool prose=theme.card&&cardTypography&&!numeric;
        if(textFloor<=0)return prose?NativeCardType::Prose(size):size;
        D2D1_MATRIX_3X2_F m;c->GetTransform(&m);
        float scale=std::min(std::hypot(m._11,m._12),std::hypot(m._21,m._22));
        return NativeCardType::Font(size,textFloor,scale,prose);
    }
    NativePaint(ID2D1DeviceContext *context,Graphics &g,bool dark):c(context),graphics(g),theme{dark}
    {theme.translucency=g.translucency;theme.liquid=NativeLiquidGlass::Active(g);check_hresult(c->CreateSolidColorBrush(theme.Ink(),brush.put()));}
    ID2D1SolidColorBrush *Color(D2D1_COLOR_F v){brush->SetColor(v);return brush.get();}
    void Fill(D2D1_RECT_F r,D2D1_COLOR_F color,float radius=NativeMetrics::ControlRadius)
    {if(NativeCornerPolicy::Asset())c->FillRoundedRectangle(D2D1::RoundedRect(r,radius,radius),Color(color));else NativeContour::Fill(c,r,radius,Color(color));}
    void EmptyFrame(D2D1_RECT_F r,D2D1_COLOR_F edge){
        com_ptr<ID2D1Factory> factory;c->GetFactory(factory.put());com_ptr<ID2D1StrokeStyle> stroke;auto props=D2D1::StrokeStyleProperties();props.dashStyle=D2D1_DASH_STYLE_DASH;check_hresult(factory->CreateStrokeStyle(props,nullptr,0,stroke.put()));
        edge.a=.4f;NativeCornerGeometry::StrokeRounded(c,D2D1::RoundedRect(r,10,10),Color(edge),1.5f,stroke.get());
    }
    void Line(float x1,float y1,float x2,float y2,D2D1_COLOR_F color,float width=1)
    {c->DrawLine({x1,y1},{x2,y2},Color(color),width);}
    com_ptr<IDWriteTextLayout> CardTextLayout(std::wstring const &s,D2D1_RECT_F r,float size,int weight=400,
              DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING,int face=0,bool wrap=false,int maxLines=0,bool alignTop=false,bool fitWidth=false)
    {
        com_ptr<IDWriteTextLayout> layout;float width=r.right-r.left,height=r.bottom-r.top;
        if(s.empty()||width<=0||height<=0)return layout;size=FontSize(size,fitWidth);
        auto format=graphics.Format(size,false,weight,face);
        check_hresult(graphics.text->CreateTextLayout(s.c_str(),static_cast<UINT32>(s.size()),format,width,height,layout.put()));
        layout->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
        UINT32 count=0;layout->GetLineMetrics(nullptr,0,&count);std::vector<DWRITE_LINE_METRICS> metrics(count);
        check_hresult(layout->GetLineMetrics(metrics.data(),count,&count));float baseline=0,descent=0;
        for(auto const &line:metrics){baseline=std::max(baseline,line.baseline);descent=std::max(descent,line.height-line.baseline);}
        float lineHeight=std::max(1.f,baseline+descent),fit=std::min(1.f,height/lineHeight);
        if(fitWidth){DWRITE_TEXT_METRICS measured{};check_hresult(layout->GetMetrics(&measured));if(measured.widthIncludingTrailingWhitespace>0)fit=std::min(fit,std::max(.01f,width-.25f)/measured.widthIncludingTrailingWhitespace);}
        // The readability floor must never enlarge a label's allocated box:
        // that painted over neighbours and clipped wrapped placeholder text.
        // Fit one complete measured line first, then admit only whole lines.
        if(fit<1){size*=fit;baseline*=fit;lineHeight*=fit;check_hresult(layout->SetFontSize(size,{0,static_cast<UINT32>(s.size())}));format=graphics.Format(size,false,weight,face);}
        int lines=wrap?std::max(1,static_cast<int>(std::floor((height+.001f)/lineHeight))):1;
        if(maxLines>0)lines=std::min(lines,maxLines);
        check_hresult(layout->SetMaxHeight(std::min(height,lines*lineHeight)));
        layout->SetTextAlignment(align);layout->SetParagraphAlignment(alignTop?DWRITE_PARAGRAPH_ALIGNMENT_NEAR:DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        layout->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
        check_hresult(layout->SetLineSpacing(DWRITE_LINE_SPACING_METHOD_UNIFORM,lineHeight,baseline));
        DWRITE_TRIMMING trim{DWRITE_TRIMMING_GRANULARITY_CHARACTER,0,0};com_ptr<IDWriteInlineObject> dots;
        check_hresult(graphics.text->CreateEllipsisTrimmingSign(format,dots.put()));check_hresult(layout->SetTrimming(&trim,dots.get()));return layout;
    }
    static D2D1_POINT_2F CardTextOrigin(IDWriteTextLayout *layout,D2D1_RECT_F bounds,bool alignTop=false){return {bounds.left,bounds.top+(alignTop?0.f:std::max(0.f,(bounds.bottom-bounds.top-layout->GetMaxHeight())/2))};}
    // Only draw calls with immutable one-line layouts share this tiny LRU.
    // The public layout builder remains uncached because callers may change it.
    com_ptr<IDWriteTextLayout> PaintedLine(std::wstring const &s,D2D1_RECT_F r,float size,int weight,
        DWRITE_TEXT_ALIGNMENT align,int face,bool numeric)
    {
        auto make=[&]{return CardTextLayout(s,r,size,weight,align,face,false,0,false,numeric);};
        if(!resourceText||s.empty()||s.size()>32)return make();
        float width=r.right-r.left,height=r.bottom-r.top,font=FontSize(size,numeric);
        if(graphics.resourceLabels){
            for(auto &entry:*graphics.resourceLabels)
                if(entry.layout&&entry.width==width&&entry.height==height&&entry.size==font&&
                    entry.weight==weight&&entry.align==align&&entry.face==face&&
                    entry.numeric==numeric&&entry.value==s){
                    entry.age=++graphics.labelAge;
                    return entry.layout;
                }
        }
        // Format() can invalidate the cache while measuring a new font.
        auto layout=make();
        if(!layout)return layout;
        if(!graphics.resourceLabels)
            graphics.resourceLabels=std::make_unique<std::array<Graphics::ResourceLabel,16>>();
        auto &slots=*graphics.resourceLabels;
        auto oldest=std::min_element(slots.begin(),slots.end(),[](auto const &a,auto const &b){return a.age<b.age;});
        *oldest={s,width,height,font,weight,face,align,numeric,++graphics.labelAge,layout};
        return layout;
    }
    // Numeric values retain every digit; prose uses the shared ellipsis path.
    void CardValue(std::wstring const &s,D2D1_RECT_F r,float size,D2D1_COLOR_F color,int weight=400,DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_CENTER,int face=1){
        auto layout=PaintedLine(s,r,size,weight,align,face,true);if(layout)c->DrawTextLayout(CardTextOrigin(layout.get(),r),layout.get(),Color(color),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    // Same semantic font, baseline, one-line ellipsis and clipped bounds for
    // peer panel headings. Content/card titles deliberately keep their roles.
    com_ptr<IDWriteTextLayout> PanelHeadingLayout(std::wstring const &text,D2D1_RECT_F bounds){
        return CardTextLayout(text,bounds,NativePanelType::Title,NativePanelType::TitleWeight,DWRITE_TEXT_ALIGNMENT_LEADING,0,false,1);
    }
    void PanelHeading(std::wstring const &text,D2D1_RECT_F bounds){
        auto layout=PanelHeadingLayout(text,bounds);
        if(layout)c->DrawTextLayout(CardTextOrigin(layout.get(),bounds),layout.get(),Color(theme.Ink()),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void Text(std::wstring const &s,D2D1_RECT_F r,float size,D2D1_COLOR_F color,int weight=400,
              DWRITE_TEXT_ALIGNMENT align=DWRITE_TEXT_ALIGNMENT_LEADING,int face=0,bool wrap=false)
    {
        if(theme.card){auto layout=wrap?CardTextLayout(s,r,size,weight,align,face,true):PaintedLine(s,r,size,weight,align,face,false);if(layout)c->DrawTextLayout(CardTextOrigin(layout.get(),r),layout.get(),Color(color),D2D1_DRAW_TEXT_OPTIONS_CLIP);return;}
        size=FontSize(size);
        auto f=graphics.Format(size,align==DWRITE_TEXT_ALIGNMENT_CENTER,weight,face);
        auto old=f->GetTextAlignment();auto oldWrap=f->GetWordWrapping();auto oldVertical=f->GetParagraphAlignment();
        f->SetTextAlignment(align);f->SetWordWrapping(wrap?DWRITE_WORD_WRAPPING_WRAP:DWRITE_WORD_WRAPPING_NO_WRAP);
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        c->DrawTextW(s.c_str(),static_cast<UINT32>(s.size()),f,r,Color(color),D2D1_DRAW_TEXT_OPTIONS_CLIP);
        f->SetTextAlignment(old);f->SetWordWrapping(oldWrap);f->SetParagraphAlignment(oldVertical);
    }
    // Ordinary panel labels share whole-line metrics, real ellipsis and bounds.
    void Label(std::wstring const &text,D2D1_RECT_F bounds,float size,D2D1_COLOR_F ink,int weight=400,bool wrap=false){
        auto layout=CardTextLayout(text,bounds,size,weight,DWRITE_TEXT_ALIGNMENT_LEADING,0,wrap,0,wrap);
        if(layout)c->DrawTextLayout(CardTextOrigin(layout.get(),bounds,wrap),layout.get(),Color(ink),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void FileLabel(std::wstring const &text,D2D1_RECT_F bounds,float font=12){
        float line=font*1.4f;
        int rows=static_cast<int>(std::floor((bounds.bottom-bounds.top+.001f)/line));
        auto layout=NativeFileLabel::Layout(graphics.fileLabels,graphics.text.get(),graphics.Format(font,true),text,
                                            bounds.right-bounds.left,line,font*1.08f,rows);
        if(layout)c->DrawTextLayout({bounds.left,bounds.top},layout.get(),Color(theme.Ink()),D2D1_DRAW_TEXT_OPTIONS_CLIP);
    }
    void Material(D2D1_RECT_F r,NativeMaterial tier,bool glass,float radius=NativeMetrics::FloatingRadius,bool outline=true)
    {
        NativeContour::RoundedLayer material(graphics,c,r,radius);
        Fill(r,theme.Material(tier,glass),radius);
        if(glass){
            auto rounded=D2D1::RoundedRect(r,radius,radius);
            if(!theme.liquid&&theme.translucency==NativeTranslucency::High){
                float sheenStrength=tier==NativeMaterial::Dock?.12f:1.f;
                const D2D1_GRADIENT_STOP stops[]{
                    {0,D2D1::ColorF(0xffffff,(theme.dark?.08f:.34f)*sheenStrength)},
                    {.44f,D2D1::ColorF(0xffffff,(theme.dark?.01f:.06f)*sheenStrength)},
                    {1,D2D1::ColorF(0xffffff,0)}
                };
                com_ptr<ID2D1GradientStopCollection> colors;
                com_ptr<ID2D1LinearGradientBrush> sheen;
                if(SUCCEEDED(c->CreateGradientStopCollection(stops,3,colors.put()))&&
                   SUCCEEDED(c->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties(
                       {r.left,r.top},{r.left,r.bottom}),colors.get(),sheen.put())))
                    c->FillRectangle(NativeContour::Padded(r),sheen.get());
            }
            NativeGlassMaterial::PaintGrain(graphics,c,rounded,NativeGlassMaterial::For(tier,theme.dark,theme.translucency).grain,true);
        }
        if(!outline)return;
        NativeContour::Draw(c,r,radius,NativeContour::Kind::Surface,.5f,theme.dark);
    }
    void Shadow(D2D1_RECT_F r,float radius=NativeMetrics::FloatingRadius)
    {
        // Existing icon-plate/thumbnail callers keep their current appearance.
        (void)r;(void)radius;
    }
    void PanelShadow(D2D1_RECT_F r,float radius=NativeMetrics::FloatingRadius)
    {
        NativePanelShadow::Paint(graphics,c,r,radius,theme.dark);
    }
    void RegionFill(NativeInteractionRegion const &region,D2D1_COLOR_F color){
        if(!region.Valid())return;
        NativeInteractionClip clip(graphics,c,region);Fill(region.bounds,color,region.radius);
    }
    void Interaction(NativeInteractionRegion const &region,bool selected,bool hovered=false,bool focused=false)
    {
        if(!region.Valid()||(!selected&&!hovered&&!focused))return;auto r=region.bounds;
        NativeInteractionClip clip(graphics,c,region);
        D2D1_GRADIENT_STOP stops[]={{0,D2D1::ColorF(0xffffff,selected?(theme.dark?.20f:.18f):.12f)},{.45f,D2D1::ColorF(0xffffff,selected?.065f:.045f)},{1,D2D1::ColorF(0xffeedc,selected?.10f:.08f)}};
        com_ptr<ID2D1GradientStopCollection> colors;check_hresult(c->CreateGradientStopCollection(stops,3,colors.put()));com_ptr<ID2D1LinearGradientBrush> gradient;
        check_hresult(c->CreateLinearGradientBrush(D2D1::LinearGradientBrushProperties({r.left,r.top},{r.left,r.bottom}),colors.get(),gradient.put()));
        NativeContour::Fill(c,r,region.radius,gradient.get());
        NativeContour::Draw(c,r,region.radius,NativeContour::Kind::Selection);
        // Selection shares the same rounded mask as all other states.
    }
    void Slider(D2D1_RECT_F centers,double value,bool enabled=true,float radius=NativeSlider::Radius)
    {
        if(centers.right<=centers.left)return;
        auto track=NativeSlider::Body(centers,radius);
        float x=NativeSlider::Position(centers,static_cast<float>(value)),y=(track.top+track.bottom)/2;
        float opacity=enabled?1.f:.48f;
        auto empty=theme.SectionFilm();empty.a*=opacity;
        Fill(track,empty,radius);
        Fill({track.left,track.top,x+radius,track.bottom},theme.Accent(opacity),radius);
        float knob=NativeSlider::ThumbRadius/NativeSlider::Radius*radius;
        c->FillEllipse({{x,y+radius*.08f},knob+radius*.03f,knob+radius*.03f},Color(D2D1::ColorF(0,0,0,.18f*opacity)));
        c->FillEllipse({{x,y},knob,knob},Color(D2D1::ColorF(0xffffff,opacity)));
    }
    void Toggle(D2D1_RECT_F r,bool on,bool enabled=true)
    {
        // Match the settings switch: 40x23 DIP, white 19 DIP thumb, 2 DIP inset.
        Fill(r,on?theme.Accent(enabled?1.f:.5f):theme.Muted(),12);
        float y=(r.top+r.bottom)/2,rad=std::min(9.5f,(r.bottom-r.top-4)/2);
        c->FillEllipse({{on?r.right-2-rad:r.left+2+rad,y},rad,rad},Color(D2D1::ColorF(0xffffff,enabled?1.f:.65f)));
    }
    void Ring(float x,float y,float radius,float value,D2D1_COLOR_F ink,float thickness=2)
    {
        value=Clamp(value,0,1);auto track=ink;track.a*=.18f;
        c->DrawEllipse({{x,y},radius,radius},Color(track),thickness);
        int n=std::max(1,static_cast<int>(std::ceil(value*64)));
        for(int i=0;i<n&&value>0;i++){float a=-1.5707963f+6.2831853f*value*i/n,b=-1.5707963f+6.2831853f*value*(i+1)/n;
            Line(x+radius*std::cos(a),y+radius*std::sin(a),x+radius*std::cos(b),y+radius*std::sin(b),ink,thickness);}
    }
    void Icon(std::wstring key,D2D1_RECT_F r,D2D1_COLOR_F ink)
    {
        if(NativeLucide::Draw(graphics,c,key,r,ink))return;
        NativeCornerPolicy::AssetScope originalIcon;
        D2D1_MATRIX_3X2_F old;c->GetTransform(&old);float s=std::min(r.right-r.left,r.bottom-r.top)/24;
        c->SetTransform(D2D1::Matrix3x2F::Scale(s,s)*D2D1::Matrix3x2F::Translation(r.left,r.top)*old);
        auto line=[&](float a,float b,float x,float y){Line(a,b,x,y,ink,1.7f);};
        auto circle=[&](float x,float y,float rad){c->DrawEllipse({{x,y},rad,rad},Color(ink),1.7f);};
        if(key==L"left"||key==L"right"){bool left=key==L"left";line(left?15:9,5,left?8:16,12);line(left?8:16,12,left?15:9,19);}
        else if(key==L"cut"){circle(6,6,3);circle(6,18,3);line(8,8,20,20);line(8,16,20,4);}
        else if(key==L"copy"||key==L"copyaspath"){c->DrawRoundedRectangle(D2D1::RoundedRect({8,8,21,21},2,2),Color(ink),1.7f);line(4,16,4,3);line(4,3,17,3);}
        else if(key==L"paste"){c->DrawRoundedRectangle(D2D1::RoundedRect({5,5,20,22},2,2),Color(ink),1.7f);Fill({9,2,16,7},theme.Raised(),1);c->DrawRectangle({9,2,16,7},Color(ink),1.5f);}
        else if(key==L"delete"){line(4,6,20,6);line(9,3,15,3);line(6,8,8,21);line(8,21,17,21);line(17,21,19,8);line(10,10,11,18);line(15,10,14,18);}
        else if(key==L"rename"){c->DrawRectangle({3,6,21,19},Color(ink),1.5f);line(12,3,12,22);line(9,3,15,3);line(9,22,15,22);}
        else if(key==L"sharing"||key==L"modernsharing"||key==L"share"){line(4,13,4,21);line(4,21,20,21);line(20,21,20,13);line(12,16,12,3);line(12,3,6,9);line(12,3,18,9);}
        else if(key==L"open"||key==L"folder"){line(3,19,3,5);line(3,5,10,5);line(10,5,13,8);line(13,8,21,8);line(21,8,21,19);line(21,19,3,19);}
        else if(key==L"more"){for(int i=0;i<3;i++)c->FillEllipse({{5+i*7.f,12},1.5f,1.5f},Color(ink));}
        else if(key==L"add"){line(12,4,12,20);line(4,12,20,12);}
        else if(key==L"resize"){line(3,10,3,3);line(3,3,10,3);line(3,3,10,10);line(21,14,21,21);line(21,21,14,21);line(21,21,14,14);}
        else if(key.find(L"bluetooth")!=key.npos){line(12,3,18,8);line(18,8,7,17);line(7,7,18,16);line(18,16,12,21);line(12,21,12,3);}
        else if(key.find(L"network")!=key.npos||key.find(L"wifi")!=key.npos){for(float radius:{15.6f,10.8f,6.f})for(int i=0;i<10;i++){
            float a=(-130+i*8.f)*3.14159265f/180,b=(-122+i*8.f)*3.14159265f/180;line(12+radius*std::cos(a),20+radius*std::sin(a),12+radius*std::cos(b),20+radius*std::sin(b));}c->FillEllipse({{12,20},1.4f,1.4f},Color(ink));}
        else if(key.find(L"battery")!=key.npos||key.find(L"@default/power")!=key.npos){c->DrawRoundedRectangle(D2D1::RoundedRect({2,7,20,17},2,2),Color(ink),1.5f);Fill({4,9,15,15},ink,1);line(22,10,22,14);}
        else if(key==L"power"||key==L"shutdown"||key==L"exit"){circle(12,13,8);Fill({9,2,15,9},theme.Surface(),0);line(12,2,12,12);}
        else if(key.find(L"notification")!=key.npos){line(6,17,6,9);line(6,9,9,5);line(9,5,15,5);line(15,5,18,9);line(18,9,18,17);line(4,18,20,18);line(10,21,14,21);line(12,2,12,5);}
        else if(key.find(L"quick")!=key.npos||key==L"settings"){line(3,6,21,6);line(3,12,21,12);line(3,18,21,18);circle(8,6,2.5f);circle(16,12,2.5f);circle(10,18,2.5f);}
        else if(key.find(L"tray")!=key.npos){circle(12,12,9);line(8,10,12,14);line(12,14,16,10);}
        else if(key.find(L"user")!=key.npos||key==L"account"){circle(12,7,4);c->DrawRoundedRectangle(D2D1::RoundedRect({4,14,20,22},6,6),Color(ink),1.7f);}
        else if(key.find(L"calendar")!=key.npos){c->DrawRoundedRectangle(D2D1::RoundedRect({3,5,21,22},3,3),Color(ink),1.7f);line(3,10,21,10);line(8,2,8,7);line(16,2,16,7);}
        else if(key.find(L"keyboard")!=key.npos){c->DrawRoundedRectangle(D2D1::RoundedRect({2,5,22,20},2,2),Color(ink),1.5f);for(int i=0;i<4;i++){line(5+i*4.f,9,6+i*4.f,9);line(5+i*4.f,13,6+i*4.f,13);}line(7,17,17,17);}
        else if(key==L"lock"){c->DrawRoundedRectangle(D2D1::RoundedRect({5,10,19,22},2,2),Color(ink),1.7f);circle(12,8,5);line(12,15,12,18);}
        else if(key==L"sleep"||key==L"night"||key==L"dark"){
            // A hollow crescent, without an opaque erase disk over glass.
            com_ptr<ID2D1Factory> factory;c->GetFactory(factory.put());com_ptr<ID2D1PathGeometry> moon;check_hresult(factory->CreatePathGeometry(moon.put()));com_ptr<ID2D1GeometrySink> path;check_hresult(moon->Open(path.put()));
            path->BeginFigure({13,3},D2D1_FIGURE_BEGIN_HOLLOW);path->AddBezier(D2D1::BezierSegment({1,2},{0,21},{12,21}));path->AddBezier(D2D1::BezierSegment({18,21},{21,17},{21,12}));
            path->AddBezier(D2D1::BezierSegment({11,18},{6,9},{13,3}));path->EndFigure(D2D1_FIGURE_END_CLOSED);check_hresult(path->Close());c->DrawGeometry(moon.get(),Color(ink),1.7f);
        }
        else if(key==L"eye"){line(2,12,7,6);line(7,6,17,6);line(17,6,22,12);line(22,12,17,18);line(17,18,7,18);line(7,18,2,12);circle(12,12,4);}
        else if(key==L"brightness"){circle(12,12,4);for(int i=0;i<8;i++){float a=i*3.14159265f/4;line(12+7*std::cos(a),12+7*std::sin(a),12+10*std::cos(a),12+10*std::sin(a));}}
        else if(key==L"pin"||key==L"unpin"){line(7,4,17,4);line(8,4,9,11);line(16,4,15,11);line(9,11,6,15);line(6,15,18,15);line(18,15,15,11);line(12,15,12,22);if(key==L"unpin")line(3,3,21,21);}
        else if(key==L"pause"){Fill({6,4,10,20},ink,1);Fill({14,4,18,20},ink,1);}
        else if(key==L"edit"){line(4,20,5,15);line(5,15,16,4);line(16,4,20,8);line(20,8,9,19);line(9,19,4,20);line(13,7,17,11);}
        else if(key==L"image"){c->DrawRoundedRectangle(D2D1::RoundedRect({3,4,21,20},3,3),Color(ink),1.7f);circle(8,9,1.5f);line(4,18,10,12);line(10,12,14,16);line(14,16,17,12);line(17,12,21,16);}
        else if(key==L"location"){circle(12,9,5);circle(12,9,1.5f);line(8,13,12,21);line(12,21,16,13);}
        else if(key==L"close"){line(6,6,18,18);line(18,6,6,18);}
        else if(key==L"track-previous"||key==L"track-next"){
            bool back=key==L"track-previous";float edge=back?6.f:18.f,tip=back?8.f:16.f,base=back?18.f:6.f;
            line(edge,4,edge,20);line(tip,12,base,5);line(base,5,base,19);line(base,19,tip,12);
        }
        else if(key==L"previous"||key==L"back"){line(15,5,8,12);line(8,12,15,19);}
        else if(key==L"next"){line(9,5,16,12);line(16,12,9,19);}
        else if(key==L"check"){line(4,12,10,18);line(10,18,21,5);}
        else if(key==L"restart"||key==L"update"||key==L"refresh"){circle(12,12,8);line(20,3,20,10);line(20,10,13,10);}
        else if(key==L"apps"||key.find(L"start")!=key.npos){for(int i=0;i<4;i++)Fill({3+(i%2)*11.f,3+(i/2)*11.f,10+(i%2)*11.f,10+(i/2)*11.f},ink,1);}
        else if(key==L"search"){circle(10,10,6);line(15,15,22,22);}
        else if(key.find(L"volume")!=key.npos||key.find(L"media")!=key.npos){line(3,9,7,9);line(7,9,12,4);line(12,4,12,20);line(12,20,7,15);line(7,15,3,15);line(3,15,3,9);line(16,7,19,10);line(19,10,19,14);line(19,14,16,17);}
        else if(key==L"play"){line(8,4,20,12);line(20,12,8,20);line(8,20,8,4);}
        else if(key==L"feedback"){c->DrawRoundedRectangle(D2D1::RoundedRect({3,3,21,18},3,3),Color(ink),1.7f);line(6,18,6,23);line(6,23,12,18);line(8,8,16,8);line(8,12,15,12);}
        else if(key==L"about"){circle(12,12,9);line(12,10,12,17);circle(12,6,0.7f);}
        else if(key==L"gauge"){circle(12,12,9);line(12,12,15.5f,8.5f);}
        else if(key==L"temperature"){line(10,13,10,5);line(14,5,14,13);circle(12,5,2);circle(12,16.5f,4);}
        else if(key==L"storage"){c->DrawRoundedRectangle(D2D1::RoundedRect({3,4,21,20},3,3),Color(ink),1.7f);line(3,14,21,14);line(16,17,18,17);}
        else {c->DrawRoundedRectangle(D2D1::RoundedRect({4,4,20,20},3,3),Color(ink),1.7f);line(8,9,16,9);line(8,15,16,15);}
        c->SetTransform(old);
    }
};
struct Preview70Icons
{
    std::map<std::wstring,Icon> values;
    size_t bytes=0;long long age=0;std::set<std::wstring> glyphs;
    void Clear(){values.clear();glyphs.clear();bytes=0;}
    void Erase(std::wstring const &key){
        if(auto old=values.find(key);old!=values.end()){bytes-=old->second.bytes;values.erase(old);glyphs.erase(key);}
    }
    void Store(std::wstring const &key,Icon icon,bool glyph=false){
        Erase(key);
        while(!values.empty()&&(values.size()>=128||bytes+icon.bytes>8*1024*1024)){
            auto old=std::min_element(values.begin(),values.end(),[](auto const &a,auto const &b){return a.second.age<b.second.age;});
            auto expired=old->first;Erase(expired);
        }
        icon.age=++age;
        bytes+=icon.bytes;values.emplace(key,std::move(icon));if(glyph)glyphs.insert(key);
    }
    void Load(Graphics &g,std::wstring const &key,std::wstring_view png,bool glyph=false,UINT maxEdge=256,bool tray=false)
    {
        DWORD n=0;
        if(png.empty()||png.size()>MAXDWORD||!CryptStringToBinaryW(png.data(),static_cast<DWORD>(png.size()),CRYPT_STRING_BASE64,nullptr,&n,nullptr,nullptr)||!n||n>65536)return;
        std::vector<BYTE> data(n);if(!CryptStringToBinaryW(png.data(),static_cast<DWORD>(png.size()),CRYPT_STRING_BASE64,data.data(),&n,nullptr,nullptr))return;
        // This synchronous upload finishes before the stream's borrowed buffer leaves scope.
        com_ptr<IWICStream> stream;
        if(FAILED(g.wic->CreateStream(stream.put()))||FAILED(stream->InitializeFromMemory(data.data(),n)))return;
        com_ptr<IWICBitmapDecoder> decoder;
        if(FAILED(g.wic->CreateDecoderFromStream(stream.get(),nullptr,WICDecodeMetadataCacheOnLoad,decoder.put())))return;
        com_ptr<IWICBitmapFrameDecode> frame;if(FAILED(decoder->GetFrame(0,frame.put())))return;UINT w=0,h=0;
        frame->GetSize(&w,&h);if(!w||!h||w>256||h>256)return;
        com_ptr<IWICBitmapSource> content;if(glyph)content.copy_from(frame.get());else content=NativeIconContent(g.wic.get(),frame.get(),w,h);
        if(auto edge=std::max(w,h);maxEdge&&edge>maxEdge){
            w=std::max(1u,(w*maxEdge+edge/2)/edge);h=std::max(1u,(h*maxEdge+edge/2)/edge);
            com_ptr<IWICBitmapScaler> scaler;check_hresult(g.wic->CreateBitmapScaler(scaler.put()));
            check_hresult(scaler->Initialize(content.get(),w,h,WICBitmapInterpolationModeHighQualityCubic));
            content=std::move(scaler);
        }
        size_t size=static_cast<size_t>(w)*h*4;
        com_ptr<IWICFormatConverter> converter;check_hresult(g.wic->CreateFormatConverter(converter.put()));
        check_hresult(converter->Initialize(content.get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        com_ptr<ID2D1DeviceContext> c;check_hresult(g.d2d->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,c.put()));
        Icon icon;check_hresult(c->CreateBitmapFromWicBitmap(converter.get(),nullptr,icon.bitmap.put()));icon.bytes=size;
        Store(key,std::move(icon),glyph||(tray&&NeutralTrayGlyph(converter.get(),w,h)));
    }
    bool Draw(ID2D1DeviceContext *c,std::wstring const &key,D2D1_RECT_F r,ID2D1Brush *tint=nullptr,bool contain=false)
    {auto found=values.find(key);if(found==values.end())return false;found->second.age=++age;
        if(tint&&glyphs.contains(key)){auto mode=c->GetAntialiasMode();c->SetAntialiasMode(D2D1_ANTIALIAS_MODE_ALIASED);c->FillOpacityMask(found->second.bitmap.get(),tint,&r,nullptr);c->SetAntialiasMode(mode);}
        else if(contain)NativeContainedRasterIcon(c,found->second.bitmap.get(),r);
        else NativeRasterIcon(c,found->second.bitmap.get(),r);return true;}
};
