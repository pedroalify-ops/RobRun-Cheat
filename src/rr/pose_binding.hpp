#pragma once
#include "math.hpp"
#include <vector>

namespace pose_binding {
struct Actor { uint64_t object=0; int id=0; Vec3 position{}; bool inVehicle=false,seatKnown=false; };
inline float radius_sq(const Actor& actor,bool established){
    if(actor.inVehicle&&actor.seatKnown)return established?4.f:2.25f;
    return actor.inVehicle?(established?36.f:16.f):2.25f;
}
struct Rig { uint64_t owner=0; int ownerId=0; Vec3 position{}; bool valid=false; };
inline float horizontal_distance_sq(const Vec3& a,const Vec3& b) {
    
    
    if (!a.finite() || !b.finite()) return std::numeric_limits<float>::infinity();
    const float dx=a.x-b.x,dz=a.z-b.z;
    return dx*dx+dz*dz;
}
inline bool within_range(const Actor& actor,const Vec3& root,bool established) {
    if (!root.finite() || !actor.position.finite()) return false;
    
    
    if (std::fabs(root.y-actor.position.y)>(actor.inVehicle ? 4.f : 2.8f)) return false;
    const float radiusSquared=radius_sq(actor,established);
    return horizontal_distance_sq(root,actor.position)<radiusSquared;
}


inline std::vector<int> bind(const std::vector<Actor>& actors,std::vector<Rig>& rigs) {
    std::vector<int> result(actors.size(),-1);
    std::vector<bool> used(rigs.size(),false);
    for (size_t i=0;i<actors.size();++i) {
        float best=36.f;
        for (size_t j=0;j<rigs.size();++j) {
            const auto& r=rigs[j];
            if (!r.valid || used[j] || r.owner!=actors[i].object || r.ownerId!=actors[i].id) continue;
            if (!within_range(actors[i],r.position,true)) continue;
            const float d=horizontal_distance_sq(r.position,actors[i].position);
            if (std::isfinite(d) && d<best) { best=d; result[i]=int(j); }
        }
        if (result[i]>=0) used[size_t(result[i])]=true;
    }
    for (size_t j=0;j<rigs.size();++j)
        if (!used[j]) { rigs[j].owner=0; rigs[j].ownerId=0; }
    
    
    for (;;) {
        float best=16.f; int actor=-1,rig=-1;
        for (size_t i=0;i<actors.size();++i) {
            if (result[i]>=0 || !actors[i].object) continue;
            for (size_t j=0;j<rigs.size();++j) {
                if (used[j] || !rigs[j].valid) continue;
                if (!within_range(actors[i],rigs[j].position,false)) continue;
                const float d=horizontal_distance_sq(rigs[j].position,actors[i].position);
                const float radiusSquared=radius_sq(actors[i],false);
                if (std::isfinite(d) && d<radiusSquared && d<best) {best=d;actor=int(i);rig=int(j);}
            }
        }
        if (actor<0) break;
        result[size_t(actor)]=rig; used[size_t(rig)]=true;
        rigs[size_t(rig)].owner=actors[size_t(actor)].object;
        rigs[size_t(rig)].ownerId=actors[size_t(actor)].id;
    }
    return result;
}
}
