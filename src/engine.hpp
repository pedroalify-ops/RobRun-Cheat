#pragma once

#include <Windows.h>
#include <TlHelp32.h>
#include <array>
#include <filesystem>
#include <fstream>
#include <optional>
#include <memory>
#include <unordered_map>
#include <string>
#include <vector>
#include <algorithm>
#include <cctype>
#include "third_party/json.hpp"
#include "rr/game.hpp"
#include "rr/sdk_offsets.hpp"
using Address=std::uint64_t;
struct Vec2 {float x=0,y=0;};
inline bool validAddress(Address p){return pl(p);}
inline std::filesystem::path rootPath(){wchar_t path[32768]{};GetModuleFileNameW(nullptr,path,32768);return std::filesystem::path(path).parent_path();}
inline std::optional<Vec2> project(Vec3 p,const std::array<float,16>& m,int w,int h){
 if(!p.finite()||w<=0||h<=0)return {};
 float depth=p.x*m[12]+p.y*m[13]+p.z*m[14]+m[15];
 if(!std::isfinite(depth)||depth<.05f)return {};
 Vec2 q{(1+(p.x*m[0]+p.y*m[1]+p.z*m[2]+m[3])/depth)*w*.5f,
        (1-(p.x*m[4]+p.y*m[5]+p.z*m[6]+m[7])/depth)*h*.5f};
 return std::isfinite(q.x+q.y)?std::optional<Vec2>(q):std::nullopt;
}
inline constexpr std::pair<int,int> r15Edges[]={{0,2},{2,3},{2,8},{8,9},{9,10},{2,11},{11,12},{12,13},{3,14},{14,15},{15,16},{3,17},{17,18},{18,19}};
inline constexpr std::pair<int,int> r6Edges[]={{0,1},{1,4},{1,5},{1,6},{1,7}};
struct Visual {
 Address id=0;Vec2 aim{},top{},bottom{};float width=0,hp=NAN,maxHp=100;
 std::string name,tool;int roleKind=0;float distance=NAN;bool local=false,npc=false,teammate=false,samePolice=false,sameParty=false;
 Vec3 headPos{},rootPos{},velocity{};std::array<Vec3,20> world{};
 std::array<bool,20> hasWorld{};std::array<float,9> rotation{};float armor=NAN;
 bool inVehicle=false,poseValid=false,hasLookDirection=false;Vec3 lookDirection{};std::vector<BoneSeg> detailSegments;
};
inline std::optional<Visual> selectTarget(const std::vector<Visual>& list,Vec2 c,float radius,Address locked){
 std::optional<Visual> best;float score=radius*radius;
 for(const auto& v:list){float dx=v.aim.x-c.x,dy=v.aim.y-c.y,d=dx*dx+dy*dy;
  if(d>radius*radius)continue;if(v.id==locked)return v;if(d<=score){score=d;best=v;}}
 return best;
}
inline Vec2 aimStep(Vec2 d,float smooth,float gain,float dt){float a=smooth<=1?1:1-std::exp(-180.f*std::clamp(dt,0.f,.05f)/smooth);return {d.x*a*gain,d.y*a*gain};}
inline std::string utf8(const std::wstring& value){
 if(value.empty())return {};int n=WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),nullptr,0,nullptr,nullptr);
 if(n<=0)return {};std::string out(n,'\0');WideCharToMultiByte(CP_UTF8,0,value.data(),int(value.size()),out.data(),n,nullptr,nullptr);return out;
}
inline std::wstring utf16(const std::string& value){
 if(value.empty())return {};int n=MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),nullptr,0);
 if(n<=0)return {};std::wstring out(n,L'\0');MultiByteToWideChar(CP_UTF8,0,value.data(),int(value.size()),out.data(),n);return out;
}
bool reader_attach(uint32_t pid);
void reader_close();
class Engine {
 Game game;
 DWORD pid=0;
 ULONGLONG nextAttach=0,nextResolve=0;
 std::array<float,16> matrix{};
 std::unordered_map<Address,std::pair<Vec3,float>> previous;
public:
 HWND window=nullptr;
 std::string status="ROB RUN fechado";
 ~Engine(){reader_close();}
 void publishTelemetry(DWORD id,HWND host,const std::string& message){pid=id;window=host;status=message;}
 DWORD processId()const{return pid;}
 const std::array<float,16>& viewMatrix()const{return matrix;}
 Vec3 cameraPosition()const{return game.cam.pos;}
 Camera currentCamera()const{return game.cam;}
 Address rotationInputAddress()const{return game.ready()?rd_u64(game.battle+robrun::sdk::resolvido::BattleModel::_PlayerRotationInput_k__BackingField):0;}
 int rosterPlayers()const{return game.dbgRosterPlayers;}
 int unconfirmedActors()const{return game.dbgUnknownActors;}
 int excludedNpcs()const{return game.dbgNpcExcluded;}
 const std::vector<Game::IdentitySample>& identitySamples()const{return game.identitySamples;}
 const std::vector<world_features::Vehicle>& vehicleData()const{return game.vehicles;}
 const std::vector<Game::PoseSample>& poseData()const{return game.poseDiagnostics;}
 std::string fovSource()const{return game.fovReader.status;}
 std::string cameraSource()const{return game.fovReader.finalCameraKnown?"cinemachine-final-state":"hxq-fallback";}
 std::string cameraRejection()const{return game.fovReader.rejection;}
 unsigned cameraCandidates()const{return game.fovReader.candidates;}
 nlohmann::json inspectCamera()const{
  nlohmann::json result={{"status",status},{"camera_object",game.camObj},{"battle",game.battle},{"assembly",g_gameAssemblyBase}};
  result["vectors"]=nlohmann::json::array();
  result["camera_fwd"]={game.cam.fwd.x,game.cam.fwd.y,game.cam.fwd.z};
  result["camera_pos"]={game.cam.pos.x,game.cam.pos.y,game.cam.pos.z};
  for(uint64_t offset:{0x10,0x20,0x30,0x40,0x4c,0x5c,0x68}){
   Vec3 vector;bool ok=mem_read(game.camObj+offset,&vector,sizeof(vector));
   result["vectors"].push_back({{"offset",offset},{"ok",ok},{"xyz",{vector.x,vector.y,vector.z}},{"length",vector.length()}});
  }
  const auto rotation=game.ready()?rd_u64(game.battle+robrun::sdk::resolvido::BattleModel::_PlayerRotationInput_k__BackingField):0;
  result["rotation_input"]=rotation;
  if(pl(rotation)){
   float raw[12]{};const bool ok=mem_read(rotation+0x10,raw,sizeof(raw));
   result["rotation_raw"]={{"ok",ok},{"roll_10",raw[0]},{"quat_14",{raw[1],raw[2],raw[3],raw[4]}},{"yaw_24",raw[5]},{"pitch_28",raw[6]},{"look_2c",{raw[7],raw[8]}},{"tail",{raw[9],raw[10],raw[11]}}};
  }
  const auto type=rd_u64(g_gameAssemblyBase+0x8f2d478),statics=rd_u64(type+0xb8),list=rd_u64(statics);
  result["brain_type"]=type;result["brain_statics"]=statics;result["brain_list"]=list;
  auto read=[](uint64_t address,void* data,size_t count){return mem_read(address,data,count);};
  world_features::Memory<decltype(read)> memory{read};
  result["fov_reader"]={{"status",game.fovReader.status},{"rejection",game.fovReader.rejection},
   {"final_known",game.fovReader.finalCameraKnown},{"automatic",game.fovReader.automatic},
   {"final_pos",{game.fovReader.finalCamera.pos.x,game.fovReader.finalCamera.pos.y,game.fovReader.finalCamera.pos.z}},
   {"final_fwd",{game.fovReader.finalCamera.fwd.x,game.fovReader.finalCamera.fwd.y,game.fovReader.finalCamera.fwd.z}},
   {"final_fov",game.fovReader.finalCamera.fov}};
  result["brains"]=nlohmann::json::array();
  for(auto brain:memory.list(list,64)){
   nlohmann::json record={{"object",brain}};record["scalars"]=nlohmann::json::array();
   for(uint64_t offset:{0x90,0xa0,0x100,0x10c,0x130,0x13c}){
    float values[4]{};bool ok=mem_read(brain+offset,values,sizeof(values));
    record["scalars"].push_back({{"offset",offset},{"ok",ok},{"xyzw",{values[0],values[1],values[2],values[3]}}});
   }
   result["brains"].push_back(record);
  }
  return result;
 }
 unsigned partyCount()const{return game.partyMembers;}
 bool attach(){
  if(GetTickCount64()<nextAttach)return pid!=0;
  nextAttach=GetTickCount64()+1000;
  DWORD current=find_process(L"ROB RUN.exe");
  if(current!=pid){reader_close();pid=current;g_pid=current;game.clear_instance();previous.clear();matrix={};window=nullptr;}
  if(!pid){status="ROB RUN fechado";return false;}
  struct Find {DWORD pid;HWND result=nullptr;} f{pid};
  EnumWindows([](HWND h,LPARAM p)->BOOL{auto* f=reinterpret_cast<Find*>(p);DWORD owner=0;GetWindowThreadProcessId(h,&owner);
   RECT r{};if(owner==f->pid&&IsWindowVisible(h)&&GetClientRect(h,&r)&&r.right>320&&r.bottom>240){f->result=h;return FALSE;}return TRUE;},reinterpret_cast<LPARAM>(&f));
  window=f.result;
  if(!reader_attach(pid)){status="Acesso de leitura indisponível";return false;}
  g_gameAssemblyBase=find_module_peb(L"GameAssembly.dll");
  g_gameBase=find_module_peb(L"ROB RUN.exe");
  if(!g_gameAssemblyBase){status="GameAssembly não está acessível";return false;}
  return true;
 }
 std::vector<Visual> read(int w,int h,float projectionFov,float time,bool detailed=false,bool automatic=true,bool vehicleEsp=false,bool poseDiagnostics=true,float vehicleRange=300){
  game.detailedSkeleton=detailed;game.automaticFov=automatic;game.vehicleEspEnabled=vehicleEsp;game.poseDiagnosticsEnabled=poseDiagnostics;game.vehicleMaxDistance=vehicleRange;
  std::vector<Visual> out;
  if(!pid||GetTickCount64()>=nextAttach)if(!attach())return out;
  if(!g_gameAssemblyBase)return out;
  if(!game.ready()){
   if(GetTickCount64()<nextResolve)return out;
   nextResolve=GetTickCount64()+800;std::string why;
   if(!game.resolve(why)){status=why;return out;}
  }
  if(!game.refresh()||!game.update_camera(projectionFov)){status="Aguardando câmera válida";return out;}
  std::vector<PlayerInfo> players;game.collect_players(players);
  
  
  if(!game.update_camera(projectionFov))return out;
  const auto& c=game.cam;
  float fy=1/std::tan(c.fov*3.14159265358979323846f/360),fx=fy*float(h)/std::max(1,w);
  matrix={c.right.x*fx,c.right.y*fx,c.right.z*fx,-c.pos.dot(c.right)*fx,
          c.up.x*fy,c.up.y*fy,c.up.z*fy,-c.pos.dot(c.up)*fy,
          0,0,1,0,c.fwd.x,c.fwd.y,c.fwd.z,-c.pos.dot(c.fwd)};
  constexpr int map[]={SK_HEAD,SK_NECK,SK_CHEST,SK_HIPS,SK_HAND_A,SK_HAND_B,SK_FOOT_A,SK_FOOT_B,
    SK_UPPERARM_A,SK_FOREARM_A,SK_HAND_A,SK_UPPERARM_B,SK_FOREARM_B,SK_HAND_B,SK_THIGH_A,SK_SHIN_A,SK_FOOT_A,SK_THIGH_B,SK_SHIN_B,SK_FOOT_B};
  for(const auto& p:players){
   if(p.npc)continue;
   Visual v;v.roleKind=p.roleKind;v.npc=p.npc;v.id=p.obj;v.name=utf8(p.name);v.tool=utf8(p.weapon);v.local=p.local;v.teammate=p.teammate;v.samePolice=p.samePolice;v.sameParty=p.sameParty;
   v.inVehicle=p.inVehicle;v.hasLookDirection=p.hasLookDirection;v.lookDirection=p.lookDirection;
   
   
   
   
   if(!p.feet.finite())continue;
   Vec3 feet=p.feet;
   v.headPos=p.feet+Vec3{0,1.65f,0};v.rootPos=p.feet+Vec3{0,.9f,0};v.distance=p.distance;
   if(p.skelValid){
    const auto& head=p.skel[SK_HEAD];const auto& hips=p.skel[SK_HIPS];
    const auto& left=p.skel[SK_FOOT_A];const auto& right=p.skel[SK_FOOT_B];
    if(head.finite()&&hips.finite()&&left.finite()&&right.finite()&&
       head.y-std::min(left.y,right.y)>.25f&&head.y-std::min(left.y,right.y)<2.8f){
     v.headPos=head;v.rootPos=hips;feet=(left+right)*.5f;v.poseValid=true;
    }
   }
   v.hp=p.dead?0:p.hasHealth?float(p.health):NAN;v.maxHp=float(p.maxHealth);v.armor=p.armor>=0?float(p.armor):NAN;
   if(v.poseValid){
    auto top=project(v.headPos+Vec3{0,.15f,0},matrix,w,h),bottom=project(feet,matrix,w,h);
    if(!top||!bottom)continue;
    v.aim=project(v.headPos,matrix,w,h).value_or(*top);v.top=*top;v.bottom=*bottom;v.width=std::abs(bottom->y-top->y)*.38f;
   }else{
    auto top=project(p.feet+Vec3{0,1.85f,0},matrix,w,h),bottom=project(p.feet,matrix,w,h);
    if(!top||!bottom)continue;
    v.top=*top;v.bottom=*bottom;v.aim=project(v.headPos,matrix,w,h).value_or(*top);
    v.width=std::max(2.f,std::abs(bottom->y-top->y)*.38f);
   }
   float cy=std::cos(p.yaw),sy=std::sin(p.yaw);v.rotation={cy,0,sy,0,1,0,-sy,0,cy};
   if(v.poseValid)for(int k=0;k<20;k++){v.world[k]=p.skel[map[k]];v.hasWorld[k]=v.world[k].finite();}
   if(v.poseValid)v.detailSegments=p.boneSegs;
   if(v.poseValid){
    float left=INFINITY,right=-INFINITY,high=INFINITY,low=-INFINITY;int projected=0;
    for(int k=0;k<20;k++)if(v.hasWorld[k])if(auto q=project(v.world[k],matrix,w,h)){
     left=std::min(left,q->x);right=std::max(right,q->x);high=std::min(high,q->y);low=std::max(low,q->y);projected++;
    }
    for(int joint:{SK_HEADTOP,SK_TOEEND_A,SK_TOEEND_B})if(auto q=project(p.skel[joint],matrix,w,h)){
     left=std::min(left,q->x);right=std::max(right,q->x);high=std::min(high,q->y);low=std::max(low,q->y);
    }
    if(projected>=12&&low-high>3&&right-left>2){
     float pad=std::max(2.f,(low-high)*.025f),cx=(left+right)*.5f;
     v.top={cx,high-pad};v.bottom={cx,low+pad};v.width=right-left+2*pad;
    }
   }
   if(v.bottom.y-v.top.y<2||v.width<2)continue;
   
   
   if(auto it=previous.find(v.id);it!=previous.end()){
    float dt=time-it->second.second;if(dt>.001f&&dt<.5f)v.velocity=(p.feet-it->second.first)*(1/dt);
   }
   previous[v.id]={p.feet,time};out.push_back(std::move(v));
  }
  for(auto it=previous.begin();it!=previous.end();)if(time-it->second.second>4)it=previous.erase(it);else ++it;
  status="Conectado | "+std::to_string(out.size())+" jogadores projetados";
  return out;
 }
};
