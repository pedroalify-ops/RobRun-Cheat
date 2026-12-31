#pragma once


#include "math.hpp"
#include "rotation_aim.hpp"
#include <Windows.h>
#include <vector>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <optional>
#include <cstring>

namespace world_features {
inline bool pointer(uint64_t p){return p>=0x10000&&p<0x0000800000000000ULL;}
struct Entry {int key=-1;uint64_t keyObject=0,value=0;};
template<class Read> struct Memory {
 Read read;
 template<class T> std::optional<T> value(uint64_t address)const{
  T out{};if(!pointer(address)||!read(address,&out,sizeof(out)))return {};return out;
 }
 uint64_t ptr(uint64_t address)const{return value<uint64_t>(address).value_or(0);}
 int integer(uint64_t address,int fallback=-1)const{return value<int>(address).value_or(fallback);}
 template<class T>std::optional<T> primitive(uint64_t data)const{
  return pointer(data)?value<T>(data+0x18):std::optional<T>{};
 }
 std::string text(uint64_t object,int limit=128)const{
  if(!pointer(object))return {};
  const int count=integer(object+0x10);
  if(count<1||count>limit)return {};
  std::vector<wchar_t> characters(size_t(count),wchar_t(0));
  if(!read(object+0x14,characters.data(),characters.size()*2))return {};
  const int bytes=WideCharToMultiByte(CP_UTF8,0,characters.data(),count,nullptr,0,nullptr,nullptr);
  if(bytes<1)return {};
  std::string result(size_t(bytes),'\0');
  WideCharToMultiByte(CP_UTF8,0,characters.data(),count,result.data(),bytes,nullptr,nullptr);
  return result;
 }
 std::string enumName(uint64_t object)const{return pointer(object)?text(ptr(object+0x10),64):std::string{};}
 std::vector<uint64_t> list(uint64_t object,int limit=256)const{
  std::vector<uint64_t> result;if(!pointer(object))return result;
  const auto array=ptr(object+0x10);const int count=integer(object+0x18);
  const auto capacity=pointer(array)?ptr(array+0x18):0;
  if(count<0||count>limit||capacity>uint64_t(limit)||uint64_t(count)>capacity)return result;
  result.resize(size_t(count));
  if(count&&!read(array+0x20,result.data(),result.size()*8))result.clear();
  return result;
 }
 std::vector<Entry> dictionary(uint64_t object,int limit=4096)const{
  std::vector<Entry> result;if(!pointer(object))return result;
  const auto array=ptr(object+0x18);const int count=integer(object+0x20);
  const auto capacity=pointer(array)?ptr(array+0x18):0;
  if(count<0||count>limit||capacity>uint64_t(limit)||uint64_t(count)>capacity)return result;
  std::vector<unsigned char> data(size_t(count)*24);
  if(count&&!read(array+0x20,data.data(),data.size()))return result;
  for(int i=0;i<count;i++){
   int hash=-1;Entry entry;const auto row=data.data()+size_t(i)*24;
   std::memcpy(&hash,row,4);if(hash<0)continue;
   std::memcpy(&entry.key,row+8,4);std::memcpy(&entry.keyObject,row+8,8);std::memcpy(&entry.value,row+16,8);
   result.push_back(entry);
  }
  return result;
 }
};
inline Vec3 rotate(rotation_aim::Quaternion q,Vec3 p){
 const Vec3 u{q.x,q.y,q.z};const auto t=u.cross(p)*2.f;
 return p+t*q.w+u.cross(t);
}
inline bool sane(Vec3 p){return p.finite()&&std::fabs(p.x)<1000000&&std::fabs(p.y)<1000000&&std::fabs(p.z)<1000000;}
inline bool alliedPolice(int local,int target){return local==2&&target==2;}
inline bool sameParty(uint64_t local,uint64_t target){return pointer(local)&&local==target;}
template<class Read>std::unordered_map<int,uint64_t> parties(uint64_t battle,uint64_t world,Read read){
 Memory<Read> m{read};std::unordered_map<int,uint64_t> result;
 const auto access=m.ptr(battle+0x1b0);
 if(!pointer(access)||m.ptr(access+0x10)!=world)return result;
 const auto collection=m.ptr(access+0x18);
 if(!pointer(collection))return result;
 for(auto row:m.dictionary(m.ptr(collection+0x18),1024))
  if(row.key>=0&&pointer(row.value))result[row.key]=row.value;
 return result;
}
struct FovReader {
 uint64_t brain=0;
 bool automatic=false;
 Camera finalCamera{};bool finalCameraKnown=false;
 unsigned candidates=0;std::string rejection;
 float lastFov=0;std::string status="manual";
 void clear(){brain=0;automatic=false;lastFov=0;status="manual";finalCameraKnown=false;candidates=0;rejection.clear();}
 template<class Read>float sample(uint64_t assembly,const Camera& camera,float fallback,bool enabled,Read read){
  
  
  
  
  (void)enabled;
  Memory<Read> m{read};automatic=false;finalCameraKnown=false;candidates=0;rejection="brain-list-unavailable";
  auto valid=[&](uint64_t candidate)->std::optional<float>{
   if(!pointer(candidate))return {};
   candidates++;
   const auto output=m.ptr(candidate+0x60);
   if(!pointer(output)||!pointer(m.ptr(output+0x10))){rejection="output-camera-unavailable";return {};}
   auto fov=m.template value<float>(candidate+0x90);
   auto raw=m.template value<Vec3>(candidate+0x100),correction=m.template value<Vec3>(candidate+0x130);
   if(!fov||!raw||!correction||!std::isfinite(*fov)||*fov<2||*fov>170||!sane(*raw)||!sane(*correction)){rejection="invalid-camera-state";return {};}
   auto orientation=m.template value<rotation_aim::Quaternion>(candidate+0x10c);
   auto rotationCorrection=m.template value<rotation_aim::Quaternion>(candidate+0x13c);
   const auto dutch=m.template value<float>(candidate+0xa0);
   Camera rendered;rendered.pos=*raw+*correction;rendered.fov=*fov;
   auto multiply=[](rotation_aim::Quaternion a,rotation_aim::Quaternion b){
    return rotation_aim::Quaternion{a.w*b.x+a.x*b.w+a.y*b.z-a.z*b.y,
     a.w*b.y-a.x*b.z+a.y*b.w+a.z*b.x,a.w*b.z+a.x*b.y-a.y*b.x+a.z*b.w,
     a.w*b.w-a.x*b.x-a.y*b.y-a.z*b.z};
   };
   bool complete=false;
   if(orientation&&rotationCorrection&&dutch&&std::isfinite(*dutch)&&std::fabs(*dutch)<=360){
    const float half=*dutch*rotation_aim::radians*.5f;
    auto q=multiply(multiply(*orientation,*rotationCorrection),{0,0,std::sin(half),std::cos(half)});
    complete=rotation_aim::basis(q,rendered);
   }
   const float separation=(rendered.pos-camera.pos).length();
   
   
   if(separation>(complete?75.f:2.f)){rejection="camera-position-mismatch";return {};}
   if(complete&&rendered.fwd.dot(camera.fwd)<-.2f){rejection="camera-orientation-mismatch";return {};}
   finalCamera=rendered;finalCameraKnown=complete;finalCamera.valid=complete;rejection.clear();
   return fov;
  };
  if(auto fov=valid(brain)){automatic=true;lastFov=*fov;status="automatic";return *fov;}
  brain=0;
  
  
  const auto type=m.ptr(assembly+0x8f2d478);
  const auto statics=pointer(type)?m.ptr(type+0xb8):0;
  for(auto candidate:m.list(pointer(statics)?m.ptr(statics):0,64)){
   if(auto fov=valid(candidate)){brain=candidate;automatic=true;lastFov=*fov;status="automatic";return *fov;}
  }
  lastFov=fallback;status="manual-fallback";return fallback;
 }
};
struct Seat {
 int entity=-1,index=-1;std::string key,name;bool occupied=false,driver=false,driverKnown=false;
 Vec3 world{};bool worldKnown=false;
};
struct Vehicle {
 uint64_t object=0;int id=-1;std::string type;
 Vec3 position{},center{},size{},velocity{};rotation_aim::Quaternion orientation{};
 float speedKmh=NAN,distance=0;bool boundsKnown=false,speedKnown=false;
 std::vector<Seat> seats;
};
template<class Read>std::vector<Vehicle> vehicles(uint64_t world,const Camera& camera,Read read,
 const std::unordered_map<int,std::string>& names,bool includeAll,float maxDistance,
 const std::unordered_set<int>& required){
 Memory<Read> m{read};std::vector<Vehicle> result;
 if(!includeAll&&required.empty())return result;
 for(auto row:m.dictionary(m.ptr(world+0x58),2048)){
  if(row.key<0||!pointer(row.value)||(!includeAll&&!required.contains(row.key)))continue;
  Vehicle vehicle;vehicle.id=row.key;vehicle.object=row.value;
  const auto transform=m.ptr(row.value+0x28);
  if(!pointer(transform))continue;
  auto position=m.template primitive<Vec3>(m.ptr(transform+0x10));
  auto orientation=m.template primitive<rotation_aim::Quaternion>(m.ptr(transform+0x18));
  if(!position||!orientation||!sane(*position))continue;
  Camera check;check.pos=*position;check.fov=60;
  if(!rotation_aim::basis(*orientation,check))continue;
  const float norm=std::sqrt(orientation->x*orientation->x+orientation->y*orientation->y+
    orientation->z*orientation->z+orientation->w*orientation->w);
  orientation->x/=norm;orientation->y/=norm;orientation->z/=norm;orientation->w/=norm;
  vehicle.position=*position;vehicle.orientation=*orientation;
  vehicle.distance=(vehicle.position-camera.pos).length();
  if(vehicle.distance>maxDistance&&!required.contains(vehicle.id))continue;
  vehicle.type=m.enumName(m.ptr(row.value+0x118));
  const auto velocityModel=m.ptr(row.value+0x60);
  auto velocity=pointer(velocityModel)?m.template primitive<Vec3>(m.ptr(velocityModel+0x10)):std::optional<Vec3>{};
  if(velocity&&velocity->finite()&&velocity->length()<1000.f){
   vehicle.velocity=*velocity;vehicle.speedKmh=velocity->length()*3.6f;vehicle.speedKnown=true;
  }
  auto offset=m.template value<Vec3>(transform+0x2c),box=m.template value<Vec3>(row.value+0xa8),size=m.template value<Vec3>(row.value+0xb4);
  if(offset&&box&&size&&sane(*offset)&&sane(*box)&&size->finite()&&
    size->x>.2f&&size->x<100&&size->y>.2f&&size->y<100&&size->z>.2f&&size->z<100){
   vehicle.center=vehicle.position+rotate(vehicle.orientation,*offset+*box);
   vehicle.size=*size;vehicle.boundsKnown=true;
  }else vehicle.center=vehicle.position;
  const auto seats=m.ptr(row.value+0x30);
  if(pointer(seats)){
   struct Description {std::string key;int index=-1;Vec3 local{};bool driver=false,positionKnown=false;};
   std::vector<Description> descriptions;
   for(auto entry:m.dictionary(m.ptr(seats+0x18),64)){
    if(!pointer(entry.keyObject)||!pointer(entry.value))continue;
    Description desc;desc.key=m.enumName(entry.keyObject);desc.index=m.integer(entry.keyObject+0x18);
    auto local=m.template value<Vec3>(entry.value+0x14);auto driver=m.template value<uint8_t>(entry.value+0x2c);
    if(!driver||*driver>1)continue;
    desc.driver=*driver!=0;
    if(local&&sane(*local)&&local->length()<50){desc.local=*local;desc.positionKnown=true;}
    descriptions.push_back(desc);
   }
   const auto data=m.ptr(seats+0x10);
   auto values=pointer(data)?m.list(m.ptr(data+0x18),64):std::vector<uint64_t>{};
   auto keys=pointer(data)?m.list(m.ptr(data+0x10),64):std::vector<uint64_t>{};
   for(size_t i=0;i<values.size();i++){
    if(!pointer(values[i]))continue;
    auto occupied=m.template primitive<uint8_t>(m.ptr(values[i]+0x20));
    auto entity=m.template primitive<int>(m.ptr(values[i]+0x28));
    if(!occupied||*occupied>1||!entity)continue;
    Seat seat;seat.index=int(i);seat.entity=*entity;seat.occupied=*occupied!=0&&*entity>=0;
    if(i<keys.size())seat.key=m.text(keys[i],64);
    for(const auto& desc:descriptions)
     if((!seat.key.empty()&&seat.key==desc.key)||(seat.key.empty()&&seat.index==desc.index)){
      seat.driverKnown=true;seat.driver=desc.driver;
      if(desc.positionKnown){seat.world=vehicle.position+rotate(vehicle.orientation,desc.local);seat.worldKnown=true;}
      break;
     }
    if(seat.occupied){
     auto found=names.find(seat.entity);
     seat.name=found!=names.end()?found->second:"ID "+std::to_string(seat.entity);
    }
    vehicle.seats.push_back(std::move(seat));
   }
  }
  result.push_back(std::move(vehicle));
 }
 return result;
}
}
