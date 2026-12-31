#pragma once
#include "imgui.h"
#include <array>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <functional>
#include <optional>

namespace xyz {
struct EspSegment { ImVec2 a{},b{};bool hand=false; };
struct EspActor {
    uint64_t id=0;int roleKind=0;
    ImVec2 min{},max{},head{},look{},root{};
    std::array<ImVec2,20> joints{};
    std::array<bool,20> valid{};
    std::vector<EspSegment> detailSegments;
    std::vector<std::pair<int,int>> edges;
    std::array<ImVec2,8> corners{};
    bool box3d=false,local=false,npc=false,visible=true,visibilityKnown=false;
    float hp=100,maxHp=100,armor=NAN,maxArmor=100,distance=20,headRadius=14;
    std::string name="Preview",tool="Ferramenta",category="Unarmed";
    std::vector<ImVec2> hoop,hat,trail;
    ImVec2 hatTip{};
};
inline const std::array<const char*,20> effectNames={
    "Esqueleto","Linha do Olhar","Círculo na Cabeça","Bambolê Animado 3D","Chapéu Chinês 3D",
    "Rastro Tron","Barra de Vida","Barra de Armadura","Nome / ID","Distância","Caixa 2D",
    "Caixa 3D","Caixa Preenchida","Caixa de Canto","Equipado","Armas","Granadas","Corpo a Corpo","Desarmado","Pontos Skeleton"
};
inline ImU32 roleSkeletonColor(int role,ImU32 fallback){
    switch(role){
        case 1:return IM_COL32(245,65,65,255);  
        case 2:return IM_COL32(65,145,255,255); 
        case 3:return IM_COL32(45,225,90,255);  
        default:return fallback;
    }
}
inline ImU32 opacityColor(ImU32 c,float factor){
    return (c&0xffffff)|(ImU32(std::clamp(float(c>>24)*factor,0.f,255.f))<<24);
}
struct EspMetrics {std::array<int,20> parts{};int actors=0;};
template<class State>
inline ImU32 effectColor(const State& s,int id,float time,float phase=0) {
    ImU32 base=s.colors[id];
    if(!s.rgb[id])return base;
    float hue=std::fmod(time*std::clamp(s.ranges[17],1.f,200.f)/100.f+phase,1.f);
    if(hue<0)hue+=1;
    ImVec4 c=ImColor::HSV(hue,.88f,1.f);
    c.w=float(base>>24)/255.f;
    return ImGui::ColorConvertFloat4ToU32(c);
}
template<class State>
EspMetrics renderActor(ImDrawList* d,ImFont* font,const EspActor& a,const State& state,float time,float scale=1) {
    EspMetrics m;
    if(a.npc||!state.checks[0].enabled||(!state.checks[1].enabled&&a.local)||
       (!state.checks[3].enabled&&a.hp<=0)||a.distance>state.ranges[4])return m;
    
    if(state.checks[5].enabled&&(!a.visibilityKnown||!a.visible))return m;
    m.actors=1;
    float thick=std::clamp(state.ranges[5],.5f,6.f)*scale;
    float fade=std::clamp(state.ranges[6]/100,.05f,1.f);
    auto color=[&](int id){auto c=effectColor(state,id,time);
        
        
        if((id==2||id==3)&&a.roleKind>0){
            const auto role=roleSkeletonColor(a.roleKind,c);
            return opacityColor((role&0x00ffffff)|(c&0xff000000),fade);
        }
        if(a.hp<=0)c=state.colors[1];
        else if(state.checks[4].enabled&&a.visibilityKnown&&!a.visible)c=state.colors[0];
        return opacityColor(c,fade);};
    auto on=[&](int k){return state.checks[7+k].enabled;};
    auto line=[&](ImVec2 x,ImVec2 y,ImU32 col,float w=0.f){
        if(!std::isfinite(x.x+x.y+y.x+y.y))return;
        if(state.checks[27].enabled)d->AddLine(x,y,IM_COL32(0,0,0,190),thick+2*scale);
        d->AddLine(x,y,col,w>0?w:thick);
    };
    auto circle=[&](ImVec2 center,float r,ImU32 col){
        if(state.checks[27].enabled)d->AddCircle(center,r,IM_COL32(0,0,0,180),48,thick+2*scale);
        d->AddCircle(center,r,col,48,thick);
    };
    auto path=[&](const std::vector<ImVec2>& p,ImU32 c,bool close){
        for(size_t n=1;n<p.size();n++)line(p[n-1],p[n],c);
        if(close&&p.size()>2)line(p.back(),p.front(),c);
    };
    auto label=[&](std::string text,ImVec2 p,ImU32 col,float size=0.f){
        size=(size>0?size:state.ranges[8])*scale;
        if(size<8)return;
        auto sz=font->CalcTextSizeA(size,1e7,0,text.c_str());
        p.x-=sz.x*.5f;
        if(state.checks[28].enabled)d->AddText(font,size,{p.x+scale,p.y+scale},IM_COL32(0,0,0,245),text.c_str());
        d->AddText(font,size,p,col,text.c_str());
    };
    if(on(12)){d->AddRectFilled(a.min,a.max,opacityColor(color(13),.18f),2*scale);m.parts[12]++;}
    if(on(10)){d->AddRect(a.min,a.max,color(11),2*scale,0,thick);m.parts[10]++;}
    if(on(13)){
        float w=(a.max.x-a.min.x)*.24f,h=(a.max.y-a.min.y)*.16f;
        for(int k=0;k<4;k++){
            ImVec2 p{k%2?a.max.x:a.min.x,k/2?a.max.y:a.min.y};
            line(p,{p.x+(k%2?-w:w),p.y},color(14));
            line(p,{p.x,p.y+(k/2?-h:h)},color(14));
        }m.parts[13]++;
    }
    if(on(11)&&a.box3d){
        constexpr int edges[][2]={{0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7}};
        for(auto e:edges)line(a.corners[e[0]],a.corners[e[1]],color(12));m.parts[11]++;
    }
    if(on(0)){
        const bool detailed=state.choices[7]==1&&!a.detailSegments.empty();
        if(detailed){
            for(const auto& segment:a.detailSegments)
                line(segment.a,segment.b,color(2),segment.hand?std::min(thick,1.1f*scale):thick);
        }else for(auto e:a.edges)if(a.valid[e.first]&&a.valid[e.second])line(a.joints[e.first],a.joints[e.second],color(2));
        m.parts[0]++;
        if(state.checks[29].enabled){
            float radius=std::clamp((a.max.y-a.min.y)*.012f,.65f*scale,std::max(.65f,state.ranges[7])*scale);
            if(detailed){
                std::vector<ImVec2> points;
                for(const auto& segment:a.detailSegments)for(const auto point:{segment.a,segment.b}){
                    bool duplicate=false;
                    for(auto previous:points)if(std::hypot(previous.x-point.x,previous.y-point.y)<.5f*scale){duplicate=true;break;}
                    if(!duplicate){points.push_back(point);d->AddCircleFilled(point,segment.hand?std::min(radius,1.3f*scale):radius,color(3),12);}
                }
            }else for(int k=0;k<20;k++)if(a.valid[k])d->AddCircleFilled(a.joints[k],radius,color(3),12);
            m.parts[19]++;
        }
    }
    if(on(1)){line(a.head,a.look,color(4));m.parts[1]++;}
    if(on(2)){circle(a.head,a.headRadius,color(5));m.parts[2]++;}
    if(on(3)&&a.hoop.size()>2){path(a.hoop,color(6),true);m.parts[3]++;}
    if(on(4)&&a.hat.size()>2){
        for(size_t k=0;k<a.hat.size();k++)
            line(a.hat[k],a.hat[(k+1)%a.hat.size()],
                opacityColor(effectColor(state,15,time,float(k)/a.hat.size()),fade));
        size_t left=0,right=0;
        for(size_t k=0;k<a.hat.size();k++){
            auto& p=a.hat[k];auto& q=a.hat[(k+1)%a.hat.size()];
            auto c=effectColor(state,15,time,float(k)/a.hat.size());
            d->AddTriangleFilled(p,q,a.hatTip,opacityColor(c,fade*std::clamp(state.ranges[20],0.f,80.f)/100.f));
            if(p.x<a.hat[left].x)left=k;if(p.x>a.hat[right].x)right=k;
        }
        line(a.hat[left],a.hatTip,opacityColor(effectColor(state,15,time,0),fade));
        line(a.hat[right],a.hatTip,opacityColor(effectColor(state,15,time,.5f),fade));
        m.parts[4]++;
    }
    if(on(5)&&a.trail.size()>1){
        float weight=thick*std::clamp(state.ranges[19],25.f,300.f)/100.f;
        for(size_t n=1;n<a.trail.size();n++)
            line(a.trail[n-1],a.trail[n],
                opacityColor(effectColor(state,16,time,float(n)/a.trail.size()*.55f),fade*float(n)/a.trail.size()),weight);
        m.parts[5]++;
    }
    float height=a.max.y-a.min.y;
    auto bar=[&](float x,float hp,float maxHp,ImU32 col,int index){
        if(!std::isfinite(hp)||!(maxHp>0))return;
        float fraction=std::clamp(hp/maxHp,0.f,1.f);
        if(state.checks[27].enabled)
            d->AddRectFilled({x-2*scale,a.min.y-2*scale},{x+5*scale,a.max.y+2*scale},IM_COL32(0,0,0,160));
        d->AddRectFilled({x-1*scale,a.min.y-1*scale},{x+4*scale,a.max.y+1*scale},opacityColor(col,.13f));
        d->AddRectFilled({x,a.max.y-height*fraction},{x+3*scale,a.max.y},col);
        m.parts[index]++;
    };
    if(on(6))bar(a.min.x-8*scale,a.hp,a.maxHp,color(17),6);
    if(on(7))bar(a.max.x+5*scale,a.armor,a.maxArmor,color(18),7);
    bool hide=state.checks[6].enabled&&a.visibilityKnown&&a.visible;
    if(!hide){
        if(on(8)){label(a.name,{(a.min.x+a.max.x)*.5f,a.min.y-(state.ranges[8]+5)*scale},color(20));m.parts[8]++;}
        if(on(9)){label(std::to_string(int(a.distance))+" m",{(a.min.x+a.max.x)*.5f,a.max.y+3*scale},color(21));m.parts[9]++;}
        bool equipped=on(14);
        int slot=a.category=="Armas"?15:a.category=="Granadas"?16:a.category=="Corpo a Corpo"?17:18;
        if(equipped&&on(slot)&&!a.tool.empty()){
            int c=slot==15?7:slot==16?8:slot==17?9:10;
            label(a.tool,{(a.min.x+a.max.x)*.5f,a.max.y+(on(9)?24:3)*scale},color(c));
            m.parts[14]++;m.parts[slot]++;
        }
    }
    return m;
}

inline EspActor previewActor(ImVec2 origin,ImVec2 size,float time,bool rigR6=false){
    EspActor a;a.name="Preview / R15";a.tool="Unarmed";a.hp=76;a.armor=58;a.visible=true;a.visibilityKnown=true;
    a.min={origin.x+size.x*.15f,origin.y+.02f*size.y};
    a.max={origin.x+.88f*size.x,origin.y+.98f*size.y};
    auto at=[&](float x,float y){return ImVec2{origin.x+x*size.x,origin.y+y*size.y};};
    const ImVec2 uv[]={{.50f,.083f},{.50f,.35f},{.50f,.235f},{.50f,.467f},{.24f,.32f},{.76f,.32f},
        {.40f,.73f},{.62f,.73f},{.30f,.21f},{.20f,.34f},{.06f,.51f},
        {.70f,.21f},{.81f,.34f},{.94f,.51f},{.39f,.55f},{.38f,.73f},{.36f,.92f},
        {.63f,.55f},{.65f,.73f},{.66f,.92f}};
    for(int k=0;k<20;k++){a.joints[k]=at(uv[k].x,uv[k].y);a.valid[k]=true;}
    const std::pair<int,int> edges[]={{0,2},{2,3},{2,8},{8,9},{9,10},{2,11},{11,12},{12,13},{3,14},{14,15},{15,16},{3,17},{17,18},{18,19}};
    a.edges.assign(std::begin(edges),std::end(edges));
    
    
    if(rigR6)a.name="Preview / Simples";
    for(auto edge:a.edges)a.detailSegments.push_back({a.joints[edge.first],a.joints[edge.second],false});
    auto neck=at(.5f,.18f),spine=at(.5f,.35f);
    a.detailSegments[0]={a.joints[0],neck,false};
    a.detailSegments.push_back({neck,a.joints[2],false});
    a.detailSegments[1]={a.joints[2],spine,false};
    a.detailSegments.push_back({spine,a.joints[3],false});
    for(int side=0;side<2;side++){
        const auto wrist=a.joints[side?13:10];float direction=side?1.f:-1.f;
        for(int finger=0;finger<5;finger++){
            ImVec2 previous=wrist;
            for(int joint=1;joint<=3;joint++){
                float length=finger==0?.65f:finger==4?.8f:1.f;
                ImVec2 point{wrist.x+direction*size.x*.018f*joint*length,
                    wrist.y+size.y*(float(finger)-2.f)*.009f*joint};
                a.detailSegments.push_back({previous,point,true});previous=point;
            }
        }
    }
    a.head=a.joints[0];a.root=a.joints[3];a.look=at(.97f,.12f);a.headRadius=size.x*.10f;
    a.box3d=true;
    for(int k=0;k<8;k++)a.corners[k]=at((k&1?.86f:.14f)+(k&4?.045f:-.045f),(k&2?.97f:.02f)+(k&4?-.01f:.01f));
    for(int n=0;n<40;n++){
        float r=6.283185f*n/40.f;
        a.hoop.push_back(at(.5f+std::cos(r+time)*.47f,.44f+std::sin(r+time)*.068f));
        a.hat.push_back(at(.5f+std::cos(r)*.21f,.055f+std::sin(r)*.035f));
    }
    a.hatTip=at(.50f,-.035f);
    for(int n=0;n<25;n++)a.trail.push_back(at(.15f+n*.014f,.96f+std::sin(n*.24f+time)*.025f));
    return a;
}
} 
