#pragma once
#include <span>
// Finite interaction motion. Composition owns interpolation; callers only react
// to input/state events and use one-shot cleanup, never a CPU frame loop.
namespace NativeInteractionMotion {
inline constexpr int OpenMs=180, CloseMs=140, DockMs=150, PageMs=300,DockBodyMs=820;
inline constexpr float DockSpringPeak=1.1192f;
inline float DockSpring(float t){
    constexpr float keys[][2]={{0,0},{.025f,.0344f},{.05f,.1228f},{.08f,.2721f},{.11f,.4414f},{.145f,.6357f},{.185f,.8269f},{.23f,.9838f},{.28f,1.0834f},{.335f,DockSpringPeak},{.395f,1.1036f},{.46f,1.0617f},{.53f,1.0195f},{.605f,.9932f},{.685f,.9857f},{.77f,.9900f},{.855f,.9966f},{.93f,1.0003f},{1,1}};
    t=std::clamp(t,0.f,1.f);for(size_t i=1;i<std::size(keys);i++)if(t<=keys[i][0]){auto a=keys[i-1],b=keys[i];return a[1]+(b[1]-a[1])*(t-a[0])/(b[0]-a[0]);}return 1;
}
inline auto DockSpringVector(Compositor const &c,float3 from,float3 to){auto a=c.CreateVector3KeyFrameAnimation();for(int i=0;i<=40;i++){float p=i/40.f,k=DockSpring(p);a.InsertKeyFrame(p,from+(to-from)*k,c.CreateLinearEasingFunction());}a.Duration(std::chrono::milliseconds(DockBodyMs));return a;}
inline ULONGLONG DockHoverNow(){
    auto elapsed=std::chrono::steady_clock::now().time_since_epoch();
    return static_cast<ULONGLONG>(std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count());
}
inline constexpr int DockPressMs=65,DockReleaseMs=95;
inline constexpr float DockPressTravel=2;
inline constexpr float DockGain=.34f, PageTravel=96;
inline constexpr int MinDockHoverPercent=100, LegacyDockHoverPercent=134, MaxDockHoverPercent=200;
inline constexpr int DefaultDockLiftPixels=10,MaxDockLiftPixels=24;
inline float MaxDockGain(int percent){return percent==0?DockGain:(std::clamp(percent,MinDockHoverPercent,MaxDockHoverPercent)-MinDockHoverPercent)/100.f;}
inline auto Ease(Compositor const &c){return c.CreateCubicBezierEasingFunction({.22f,.61f},{.36f,1});}
inline auto DockEase(Compositor const &c){return c.CreateCubicBezierEasingFunction({.2f,.7f},{.3f,1});}
inline void Vector(Compositor const &c,Visual const &v,wchar_t const *property,float3 to,int ms,bool dock=false){
    auto a=c.CreateVector3KeyFrameAnimation();a.InsertExpressionKeyFrame(0,L"this.StartingValue");
    a.InsertKeyFrame(1,to,dock?DockEase(c):Ease(c));a.Duration(std::chrono::milliseconds(ms));v.StartAnimation(property,a);
}
inline void Opacity(Compositor const &c,Visual const &v,float to,int ms){
    auto a=c.CreateScalarKeyFrameAnimation();a.InsertExpressionKeyFrame(0,L"this.StartingValue");
    a.InsertKeyFrame(1,to,Ease(c));a.Duration(std::chrono::milliseconds(ms));v.StartAnimation(L"Opacity",a);
}
// Outer transition from prototypes/panel-motion/windows-fluid-spring-reference.html.
// App grid only. Keep the Dock and the card picker on their existing timelines.
namespace AppGrid {
constexpr float Spread=1.085f;
constexpr int OpenMs=330,CloseMs=200;
inline RECT Host(RECT panel,RECT work){
    const LONG x=static_cast<LONG>(std::ceil((panel.right-panel.left)*(Spread-1)*.5f))+2;
    const LONG y=static_cast<LONG>(std::ceil((panel.bottom-panel.top)*(Spread-1)*.5f))+2;
    return {std::max(work.left,panel.left-x),std::max(work.top,panel.top-y),
            std::min(work.right,panel.right+x),std::min(work.bottom,panel.bottom+y)};
}
inline void Play(Compositor const &c,Visual const &v,float3 center,bool closing){
    v.CenterPoint(center);
    if(!closing){v.Offset({0,0,0});v.Scale({Spread,Spread,1});v.Opacity(0);}
    // Retarget from the presentation value when Escape interrupts an opening.
    auto zoom=c.CreateVector3KeyFrameAnimation();
    zoom.InsertExpressionKeyFrame(0,L"this.StartingValue");
    auto curve=closing?c.CreateCubicBezierEasingFunction({.32f,0},{.66f,.6f}):
        c.CreateCubicBezierEasingFunction({.18f,.72f},{.28f,1});
    zoom.InsertKeyFrame(1,closing?float3{Spread,Spread,1}:float3{1,1,1},curve);
    zoom.Duration(std::chrono::milliseconds(closing?CloseMs:OpenMs));
    auto fade=c.CreateScalarKeyFrameAnimation();
    fade.InsertExpressionKeyFrame(0,L"this.StartingValue");
    fade.InsertKeyFrame(1,closing?0.f:1.f,c.CreateCubicBezierEasingFunction({.3f,0},{.55f,1}));
    fade.Duration(std::chrono::milliseconds(closing?185:215));
    v.StartAnimation(L"Scale",zoom);
    v.StartAnimation(L"Opacity",fade);
}
}
namespace FluidPanel {
constexpr int OpenMs=320,OpenFadeMs=240,CloseMs=185,CloseFadeMs=175;
constexpr float OpenScale=.94f,CloseScale=.96f,OpenShift=26,CloseShift=14;

inline auto TransformEase(Compositor const &c,bool closing){
    return closing?c.CreateCubicBezierEasingFunction({.4f,0},{.85f,.6f}):
        c.CreateCubicBezierEasingFunction({.22f,1.12f},{.36f,1});
}
inline void Vector(Compositor const &c,Visual const &v,wchar_t const *property,float3 to,bool closing){
    auto motion=c.CreateVector3KeyFrameAnimation();
    motion.InsertExpressionKeyFrame(0,L"this.StartingValue");
    motion.InsertKeyFrame(1,to,TransformEase(c,closing));
    motion.Duration(std::chrono::milliseconds(closing?CloseMs:OpenMs));
    v.StartAnimation(property,motion);
}
inline void Play(Compositor const &c,Visual const &v,float3 rest,float3 anchor,float unit,bool closing){
    v.CenterPoint(anchor);
    if(!closing){
        v.Offset(rest+float3{0,OpenShift*unit,0});
        v.Scale({OpenScale,OpenScale,1});
        v.Opacity(0);
    }
    Vector(c,v,L"Offset",rest+float3{0,closing?CloseShift*unit:0,0},closing);
    Vector(c,v,L"Scale",closing?float3{CloseScale,CloseScale,1}:float3{1,1,1},closing);
    auto fade=c.CreateScalarKeyFrameAnimation();
    fade.InsertExpressionKeyFrame(0,L"this.StartingValue");
    fade.InsertKeyFrame(1,closing?0.f:1.f,closing?TransformEase(c,true):
        c.CreateCubicBezierEasingFunction({.16f,1},{.3f,1}));
    fade.Duration(std::chrono::milliseconds(closing?CloseFadeMs:OpenFadeMs));
    v.StartAnimation(L"Opacity",fade);
}
inline RECT Host(RECT panel,RECT work,float unit){
    const LONG side=static_cast<LONG>(std::ceil(6*unit));
    const LONG below=static_cast<LONG>(std::ceil((OpenShift+4)*unit));
    return {std::max(work.left,panel.left-side),std::max(work.top,panel.top-side),
        std::min(work.right,panel.right+side),std::min(work.bottom,panel.bottom+below)};
}
}
struct DockPose {float scale=1;float3 offset{},origin{};float opacity=1;};
inline DockPose Panel(float w,float h,bool picker,bool above,float amount,bool modal=false){
    DockPose p;p.scale=1-(picker?.08f:.12f)*amount;p.offset={0,(picker?16.f:8.f)*(above||picker?1.f:-1.f)*amount,0};
    p.origin={w/2,picker||modal?h/2:above?h:0,0};p.opacity=1-amount;return p;
}
inline DockPose Page(int direction,bool stationary,float progress){
    DockPose p;p.offset={stationary?0.f:direction*PageTravel*(1-progress),0,0};p.opacity=.55f+.45f*progress;return p;
}
inline float3 DockOrigin(float w,float h,std::wstring_view side){
    if(side==L"Top")return {w/2,0,0};
    if(side==L"Left")return {0,h/2,0};
    if(side==L"Right")return {w,h/2,0};
    return {w/2,h,0};
}
inline DockPose Dock(float w,float h,float axis,float center,float icon,std::wstring_view side,bool active,
    int hoverPercent=0,float edgeRoom=FLT_MAX,float maximumLift=DefaultDockLiftPixels){
    bool vertical=side==L"Left"||side==L"Right";
    float reach=std::max(1.f,2.87f*icon);
    float distance=active?std::min(1.f,std::abs(axis-center)/reach):1.f;
    // Bound wide widgets to an icon-sized halo. Keep enlarged rows in the
    // axial viewport near an edge, while the nearest row stays on top.
    float gain=MaxDockGain(hoverPercent)*std::min(1.f,icon/std::max({1.f,w,h}));
    float wave=distance>=1?0:distance<=0?1:.5f*(1+std::cos(3.14159265f*distance));
    float growth=gain*wave;
    if(hoverPercent)growth=std::min(growth,std::max(0.f,edgeRoom/std::max(.5f,(vertical?h:w)/2)-1));
    DockPose p;p.scale=1+growth;p.origin=DockOrigin(w,h,side);
    float lift=maximumLift*wave;
    if(vertical)p.offset.x=side==L"Left"?lift:-lift;
    else p.offset.y=side==L"Top"?lift:-lift;
    return p;
}

// One exact damped-spring step for every icon, at the display's elapsed time.
// These are the "经典 macOS" coefficients in the saved Dock prototype.
struct DockWaveStep {
    float decay, cosine, sine;
    explicit DockWaveStep(float seconds){
        constexpr float frequency=11.302655f; // sqrt(260 - 11.5^2)
        decay=std::exp(-11.5f*seconds);
        cosine=std::cos(frequency*seconds);
        sine=std::sin(frequency*seconds)/frequency;
    }
    bool Advance(float target,float &value,float &velocity)const{
        if(decay==1)return value!=target||velocity!=0;
        float difference=value-target;
        float slope=velocity+11.5f*difference;
        value=target+decay*(difference*cosine+slope*sine);
        velocity=decay*(velocity*cosine-(260.f*difference+11.5f*velocity)*sine);
        if(std::abs(value-target)>.0007f||std::abs(velocity)>.009f)return true;
        value=target;
        velocity=0;
        return false;
    }
};
inline D2D1_RECT_F Bounds(D2D1_RECT_F r,DockPose const &p){
    float x=r.left+p.origin.x,y=r.top+p.origin.y;
    return {x+(r.left-x)*p.scale+p.offset.x,y+(r.top-y)*p.scale+p.offset.y,
            x+(r.right-x)*p.scale+p.offset.x,y+(r.bottom-y)*p.scale+p.offset.y};
}
struct DockYieldSlot {
    float first,last;
    DockPose pose;
    size_t row=0;
};
inline float DockOutsetRoom(float icon,int percent,float available){
    return std::clamp(available,0.f,2*std::max(0.f,icon)*MaxDockGain(percent));
}
// A compact Dock can spend the space on either side. Move whole slots
// around its original center and keep their original gaps. A constrained
// viewport instead uses its internal gaps and keeps its body fixed.
inline std::optional<float> YieldDockSlots(std::span<DockYieldSlot> slots,float extent,bool vertical,float room=0){
    if(slots.empty())return 0.f;
    float occupied=0,wanted=0;
    for(size_t i=0;i<slots.size();++i){
        auto const &slot=slots[i];
        float width=slot.last-slot.first;
        if(width<=0||slot.first<0||slot.last>extent||(i&&slot.first<slots[i-1].last-.01f))return std::nullopt;
        if(i)occupied+=std::clamp(slot.first-slots[i-1].last,0.f,2.f);
        occupied+=width;
        wanted+=width*(slot.pose.scale-1);
    }
    if(wanted<=0)return 0.f;
    if(room>0){
        float outset=std::min(room,wanted/2),fit=2*outset/wanted,carry=-outset;
        for(auto &slot:slots){
            slot.pose.scale=1+(slot.pose.scale-1)*fit;
            float extra=(slot.last-slot.first)*(slot.pose.scale-1);
            (vertical?slot.pose.offset.y:slot.pose.offset.x)+=carry+extra/2;
            carry+=extra;
        }
        return outset;
    }
    float fit=std::clamp((extent-occupied)/wanted,0.f,1.f);
    float remaining=occupied+wanted*fit,limit=0;
    for(size_t i=0;i<slots.size();++i){
        auto &slot=slots[i];
        float gap=i?std::clamp(slot.first-slots[i-1].last,0.f,2.f):0;
        remaining-=gap;limit+=gap;
        slot.pose.scale=1+(slot.pose.scale-1)*fit;
        float size=(slot.last-slot.first)*slot.pose.scale,center=(slot.first+slot.last)/2;
        float start=std::clamp(center-size/2,limit,std::max(limit,extent-remaining));
        (vertical?slot.pose.offset.y:slot.pose.offset.x)+=start+size/2-center;
        limit=start+size;remaining-=size;
    }
    return 0.f;
}
// Share the same ease-out with hit-testing. Input samples only retarget;
// the compositor owns every frame between the old and new poses.
template<class T> struct DockHoverTrack {
    T from{}, target{};
    ULONGLONG started=0;
    int duration=DockMs;
    bool Moving(ULONGLONG now)const{return started&&now<started+duration;}
    ULONGLONG RetireAt()const{return started?started+duration+16:0;}
    T At(ULONGLONG now)const{
        if(!Moving(now))return target;
        float rest=1-std::clamp((now>=started?now-started:0)/static_cast<float>(duration),0.f,1.f);
        return target+(from-target)*(rest*rest*rest);
    }
    bool Set(T next,ULONGLONG now,bool animate,int animationMs=DockMs){
        if(next==target&&(animate||!started))return false;
        from=animate?At(now):next;
        started=animate?now:0;
        duration=animationMs;
        target=next;
        return true;
    }
};
inline ImplicitAnimationCollection DockHoverAnimations(Compositor const &c,bool geometry=false,int duration=DockMs){
    auto result=c.CreateImplicitAnimationCollection();
    auto ease=c.CreateCubicBezierEasingFunction({1.f/3,1},{2.f/3,1});
    auto insert=[&](wchar_t const *property,auto const &animation){
        animation.Target(property);
        animation.InsertExpressionKeyFrame(0,L"this.StartingValue");
        animation.InsertExpressionKeyFrame(1,L"this.FinalValue",ease);
        animation.Duration(std::chrono::milliseconds(duration));
        result.Insert(property,animation);
    };
    if(geometry){
        for(auto property:{L"Offset",L"Size",L"CornerRadius"})insert(property,c.CreateVector2KeyFrameAnimation());
    }else{
        for(auto property:{L"Offset",L"Scale"})insert(property,c.CreateVector3KeyFrameAnimation());
    }
    return result;
}
inline bool AttachDockHover(CompositionObject const &object,ImplicitAnimationCollection const &animations){
    if(object.ImplicitAnimations()==animations)return false;
    object.ImplicitAnimations(animations);
    return true;
}
inline float BezierProgress(float time,float2 c1,float2 c2){
    if(time<=0||time>=1)return std::clamp(time,0.f,1.f);
    float lo=0,hi=1;
    auto value=[](float t,float a,float b){float u=1-t;return 3*u*u*t*a+3*u*t*t*b+t*t*t;};
    for(int i=0;i<20;i++){float m=(lo+hi)/2;if(value(m,c1.x,c2.x)<time)lo=m;else hi=m;}
    return value((lo+hi)/2,c1.y,c2.y);
}
// Same Bezier as the compositor, for developer frame exports.
inline float Progress(float time,bool dock=false){
    return dock?BezierProgress(time,{.2f,.7f},{.3f,1}):BezierProgress(time,{.22f,.61f},{.36f,1});
}
}
