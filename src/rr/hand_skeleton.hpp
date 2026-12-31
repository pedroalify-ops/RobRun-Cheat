#pragma once


#include "math.hpp"
#include <vector>
#include <string>
#include <unordered_set>
#include <algorithm>
#include <cctype>

namespace hand_skeleton {
struct Bone { uint64_t transform=0; int parent=-1; };
struct Segment { Vec3 a{},b{}; };

inline std::string lower(std::string name) {
    for(auto& c:name)c=char(std::tolower(static_cast<unsigned char>(c)));
    return name;
}
inline bool excluded(const std::string& name) {
    const auto n=lower(name);
    for(auto word:{"weapon","pistol","rifle","prop_","magazine"})
        if(n.find(word)!=std::string::npos)return true;
    return false;
}
inline bool joint(const std::string& name) {
    const auto n=lower(name);
    if(n.ends_with("_jnt"))return true;
    for(auto word:{"thumb","index","middle","ring","pinky","little","finger"})
        if(n.find(word)!=std::string::npos)return true;
    return false;
}
template<class Children,class Name>
std::vector<Bone> discover(uint64_t wrist,Children children,Name name) {
    if(!wrist)return {};
    struct Pending { uint64_t transform; int parent,depth; };
    std::vector<Bone> bones{{wrist,-1}};
    std::vector<Pending> pending;
    for(auto child:children(wrist))pending.push_back({child,0,1});
    std::unordered_set<uint64_t> seen{wrist};
    unsigned visits=0;
    while(!pending.empty()&&visits++<128&&bones.size()<49){
        auto current=pending.back();pending.pop_back();
        if(!current.transform||current.depth>9||!seen.insert(current.transform).second)continue;
        const auto label=name(current.transform);
        if(excluded(label))continue;
        int parent=current.parent;
        if(joint(label)){parent=int(bones.size());bones.push_back({current.transform,current.parent});}
        for(auto child:children(current.transform))pending.push_back({child,parent,current.depth+1});
    }
    return bones;
}
template<class Position>
std::vector<Segment> pose(const std::vector<Bone>& bones,Position position) {
    std::vector<Segment> result;
    if(bones.empty())return result;
    std::vector<Vec3> points(bones.size());std::vector<bool> valid(bones.size(),false);
    for(size_t i=0;i<bones.size();++i)
        valid[i]=position(bones[i].transform,points[i])&&points[i].finite();
    if(!valid[0])return result;
    for(size_t i=1;i<bones.size();++i){
        const int parent=bones[i].parent;
        if(parent<0||size_t(parent)>=i||!valid[i]||!valid[size_t(parent)])continue;
        const float length=(points[i]-points[size_t(parent)]).length();
        
        
        if(length<.0005f||length>.18f||(points[i]-points[0]).length()>.35f)continue;
        result.push_back({points[size_t(parent)],points[i]});
    }
    return result;
}
}
