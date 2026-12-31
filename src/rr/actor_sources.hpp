#pragma once
#include "world_features.hpp"
#include <unordered_map>
namespace actor_sources {
struct Actor {int id=-1;uint64_t model=0,server=0,client=0;std::string source;};
inline bool validPosition(Vec3 p){return p.finite()&&std::fabs(p.x)<100000&&std::fabs(p.y)<100000&&std::fabs(p.z)<100000;}
template<class Read>std::optional<std::pair<Vec3,float>> transform(uint64_t object,Read read){
 world_features::Memory<Read> memory{read};
 if(!world_features::pointer(object))return {};
 const auto x=memory.ptr(object+0x10),y=memory.ptr(object+0x18),z=memory.ptr(object+0x20);
 
 
 if(world_features::pointer(x)&&world_features::pointer(y)&&world_features::pointer(z)){
  const auto px=memory.template primitive<float>(x),py=memory.template primitive<float>(y),pz=memory.template primitive<float>(z);
  if(!px||!py||!pz)return {};
  Vec3 position{*px,*py,*pz};if(!validPosition(position))return {};
  auto yaw=memory.template primitive<float>(memory.ptr(object+0x30));
  return std::pair<Vec3,float>{position,yaw&&std::isfinite(*yaw)?*yaw:0};
 }
 auto position=memory.template value<Vec3>(object+0x10);auto yaw=memory.template value<float>(object+0x20);
 if(!position||!yaw||!validPosition(*position)||!std::isfinite(*yaw))return {};
 return std::pair<Vec3,float>{*position,*yaw};
}
template<class Read>std::vector<Actor> collect(uint64_t entities,uint64_t world,uint64_t characterClass,uint64_t entityClass,Read read){
 world_features::Memory<Read> memory{read};std::unordered_map<int,Actor> unique;
 auto character=[&](uint64_t object){return world_features::pointer(object)&&memory.ptr(object)==characterClass;};
 for(auto entry:memory.dictionary(memory.ptr(world+0x18))){
  if(entry.key>=0&&character(entry.value))unique[entry.key]={entry.key,entry.value,entry.value,0,"world-server"};
 }
 const auto local=memory.ptr(entities+0x88),localClass=memory.ptr(local);
 for(auto entry:memory.dictionary(memory.ptr(entities+0x50))){
  if(!world_features::pointer(entry.value))continue;
  const auto type=memory.ptr(entry.value);
  Actor actor;actor.id=entry.key;actor.client=memory.ptr(entry.value+0x30);
  if(type==localClass&&character(memory.ptr(entry.value+0x20))){
   actor.model=actor.server=memory.ptr(entry.value+0x20);actor.source="local-entity";
  }else if(world_features::pointer(entityClass)&&type==entityClass){
   actor.model=memory.ptr(entry.value+0x20);actor.server=memory.ptr(entry.value+0x28);actor.source="client-simulated";
   if(!character(actor.model))actor.model=actor.server;
  }else continue;
  if(actor.id<0||!character(actor.model))continue;
  if(!character(actor.server))actor.server=actor.model;
  unique[actor.id]=actor;
 }
 std::vector<Actor> result;result.reserve(unique.size());
 for(auto& entry:unique)result.push_back(std::move(entry.second));
 std::sort(result.begin(),result.end(),[](const Actor&a,const Actor&b){return a.id<b.id;});return result;
}
}
