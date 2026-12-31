#pragma once
#include "engine.hpp"
#include "rr/rotation_aim.hpp"
#include "interface.hpp"
#include <deque>
#include <chrono>
#include <unordered_set>
#include <atomic>
#include <mutex>
#include <thread>
struct Runtime {
 Engine engine;
 std::unordered_map<Address,std::deque<std::pair<Vec3,float>>> trails;
 std::vector<Visual> actors;
 std::array<float,16> matrix{};
 Vec3 camera{};
 Address locked=0;
 int lockedBone=-1;
 Address aimHumanTarget=0;
 uint64_t aimHumanUntil=0;
 uint32_t aimHumanSeed=0;
 float aimHumanClock=0.f;
 std::unordered_map<Address,Vec3> velocitySmooth;
 Vec2 remainder{};
 uint64_t frames=0;
 int renderedActors=0,renderedHandSegments=0;
 struct AimState {
  uint64_t target=0;int candidates=0,projected=0;float nearest=INFINITY;
  bool enabled=false,held=false;DWORD inputError=0;unsigned inputCalls=0;std::string backend="idle",reason="idle";bool nativeVerified=false;
 } aimState;
 struct Snapshot {std::vector<Visual> actors;std::array<float,16> matrix{};Vec3 camera{};DWORD pid=0;HWND window=nullptr;std::string status;ULONGLONG stamp=0;float readMs=0;int width=0,height=0,rosterPlayers=0,unconfirmedActors=0,npcExcluded=0;Address rotationInput=0;Camera viewCamera{};std::vector<Game::IdentitySample> identitySamples;
 std::vector<world_features::Vehicle> vehicles;std::vector<Game::PoseSample> poses;std::string fovSource,cameraSource,cameraRejection;unsigned cameraCandidates=0,partyMembers=0;};
 std::mutex snapshotMutex;Snapshot latest;
 std::atomic<bool> stopReader{false};std::atomic<int> requestedWidth{1920},requestedHeight{1080};std::atomic<float> requestedFov{60};
 std::atomic<bool> requestedDetail{false},requestedAutomaticFov{true},requestedVehicles{true},requestedPoses{true};
 std::atomic<float> requestedVehicleRange{300};
 Address rotationInput=0;Camera viewCamera{};
 int rosterPlayers=0,unconfirmedActors=0,npcExcluded=0;
 std::vector<Game::IdentitySample> identitySamples;
 std::vector<world_features::Vehicle> vehicles;std::vector<Game::PoseSample> poseDiagnostics;
 std::string fovSource,cameraSource,cameraRejection;unsigned cameraCandidates=0,partyMembers=0;int renderedVehicles=0;
 std::thread readerThread;float snapshotAgeMs=INFINITY,readerMs=0;
 Runtime()=default;
 ~Runtime(){stopReader=true;if(readerThread.joinable())readerThread.join();}
 Runtime(const Runtime&)=delete;Runtime& operator=(const Runtime&)=delete;
 void startReader(){
  if(readerThread.joinable())return;
  readerThread=std::thread([this]{
   Engine source;auto epoch=std::chrono::steady_clock::now();
   while(!stopReader){
    Snapshot next;const auto readStarted=GetTickCount64();
    float time=std::chrono::duration<float>(std::chrono::steady_clock::now()-epoch).count();
    next.width=requestedWidth.load();next.height=requestedHeight.load();
    try{next.actors=source.read(next.width,next.height,requestedFov.load(),time,requestedDetail.load(),requestedAutomaticFov.load(),requestedVehicles.load(),requestedPoses.load(),requestedVehicleRange.load());
     next.matrix=source.viewMatrix();next.camera=source.cameraPosition();next.pid=source.processId();next.window=source.window;next.status=source.status;next.rosterPlayers=source.rosterPlayers();next.unconfirmedActors=source.unconfirmedActors();next.rotationInput=source.rotationInputAddress();next.viewCamera=source.currentCamera();next.npcExcluded=source.excludedNpcs();next.identitySamples=source.identitySamples();next.vehicles=source.vehicleData();next.poses=source.poseData();next.fovSource=source.fovSource();next.cameraSource=source.cameraSource();next.cameraRejection=source.cameraRejection();next.cameraCandidates=source.cameraCandidates();next.partyMembers=source.partyCount();}
    catch(const std::exception& e){next.status=e.what();}
    
    
    next.stamp=GetTickCount64();next.readMs=float(next.stamp-readStarted);
    {std::lock_guard<std::mutex> lock(snapshotMutex);latest=std::move(next);}
    std::this_thread::sleep_for(std::chrono::milliseconds(4));
   }
  });
 }
 bool snapshotFresh()const{return snapshotAgeMs<=250.f;}
 bool sampleKey(const std::string& key) const {
  int vk=key=="Mouse Dir."||key=="MouseRight"?VK_RBUTTON:key=="Mouse Esq."||key=="MouseLeft"?VK_LBUTTON:
   key=="Mouse Meio"||key=="MouseMiddle"?VK_MBUTTON:key=="Mouse 4"?VK_XBUTTON1:key=="Mouse 5"?VK_XBUTTON2:0;
  if(!vk&&key=="Insert")vk=VK_INSERT;
  if(!vk&&key=="Home")vk=VK_HOME;
  if(!vk&&key=="Delete")vk=VK_DELETE;
  if(!vk&&key=="PageUp")vk=VK_PRIOR;
  if(!vk&&key=="PageDown")vk=VK_NEXT;
  if(!vk&&key.size()==1)vk=VkKeyScanA(key[0])&255;
  if(!vk){for(int k=ImGuiKey_NamedKey_BEGIN;k<ImGuiKey_GamepadStart;k++){
   if(key==ImGui::GetKeyName(ImGuiKey(k))){
    if(k>=ImGuiKey_A&&k<=ImGuiKey_Z)vk='A'+k-ImGuiKey_A;
    else if(k>=ImGuiKey_F1&&k<=ImGuiKey_F12)vk=VK_F1+k-ImGuiKey_F1;
    else if(k==ImGuiKey_LeftShift)vk=VK_LSHIFT;
    else if(k==ImGuiKey_LeftCtrl)vk=VK_LCONTROL;
    else if(k==ImGuiKey_LeftAlt)vk=VK_LMENU;
    else if(k==ImGuiKey_Space)vk=VK_SPACE;
    break;
   }
  }}
  return vk>0&&(GetAsyncKeyState(vk)&0x8000);
 }
 void consumeSnapshot(int w,int h){
  {std::lock_guard<std::mutex> lock(snapshotMutex);
   snapshotAgeMs=latest.stamp?float(GetTickCount64()-latest.stamp):INFINITY;readerMs=latest.readMs;
   engine.publishTelemetry(latest.pid,latest.window,latest.status);rosterPlayers=latest.rosterPlayers;unconfirmedActors=latest.unconfirmedActors;rotationInput=latest.rotationInput;viewCamera=latest.viewCamera;npcExcluded=latest.npcExcluded;identitySamples=latest.identitySamples;vehicles=latest.vehicles;poseDiagnostics=latest.poses;fovSource=latest.fovSource;cameraSource=latest.cameraSource;cameraRejection=latest.cameraRejection;cameraCandidates=latest.cameraCandidates;partyMembers=latest.partyMembers;
   if(snapshotFresh()&&latest.width==w&&latest.height==h){actors=latest.actors;matrix=latest.matrix;camera=latest.camera;}
   else{actors.clear();vehicles.clear();poseDiagnostics.clear();}
  }
 }
 void update(const xyz::DisplayState& s,int w,int h,float time){
  requestedWidth=w;requestedHeight=h;requestedFov=s.ranges[21];requestedDetail=s.checks[0].enabled&&s.checks[7].enabled&&s.choices[7]==1;
  requestedAutomaticFov=s.checks[34].enabled;requestedVehicles=s.checks[0].enabled&&s.checks[96].enabled;
  requestedPoses=s.checks[102].enabled;requestedVehicleRange=s.ranges[22];startReader();frames++;
  consumeSnapshot(w,h);
  std::unordered_set<Address> alive;
  for(auto& v:actors){
   alive.insert(v.id);
   
   
   const bool velOk=std::isfinite(v.velocity.x+v.velocity.y+v.velocity.z)&&
    std::fabs(v.velocity.x)+std::fabs(v.velocity.y)+std::fabs(v.velocity.z)<3000.f;
   if(velOk){
    auto it=velocitySmooth.find(v.id);
    if(it==velocitySmooth.end())velocitySmooth[v.id]=v.velocity;
    else it->second=it->second*.85f+v.velocity*.15f;
    v.velocity=velocitySmooth[v.id];
   }
   auto& trail=trails[v.id];
   float life=std::clamp(s.ranges[18],100.f,8000.f)/1000.f;
   bool moved=trail.empty();
   if(!moved){
    auto p=trail.back().first;
    moved=(p.x-v.rootPos.x)*(p.x-v.rootPos.x)+(p.y-v.rootPos.y)*(p.y-v.rootPos.y)+(p.z-v.rootPos.z)*(p.z-v.rootPos.z)>.012f;
   }
   if(moved&&(trail.empty()||time-trail.back().second>.045f))trail.push_back({v.rootPos,time});
   while(!trail.empty()&&(time-trail.front().second>life||trail.size()>180))trail.pop_front();
  }
  for(auto it=trails.begin();it!=trails.end();)if(!alive.count(it->first))it=trails.erase(it);else ++it;
  for(auto it=velocitySmooth.begin();it!=velocitySmooth.end();)if(!alive.count(it->first))it=velocitySmooth.erase(it);else ++it;
  if(!alive.count(locked)){locked=0;lockedBone=-1;}
 }
 xyz::EspActor convert(const Visual& v,int w,int h,float time)const {
  xyz::EspActor a;a.id=v.id;a.name=v.name;a.tool=v.tool;
  a.hp=v.hp;a.maxHp=v.maxHp;a.armor=v.armor;a.distance=v.distance;
  if(std::isfinite(a.armor)&&a.armor<=1)a.maxArmor=1;
  a.npc=v.npc;a.local=v.local;a.roleKind=v.roleKind;
  a.min={v.top.x-v.width*.5f,v.top.y};a.max={v.top.x+v.width*.5f,v.bottom.y};
  a.head={v.aim.x,v.aim.y};a.root={v.bottom.x,(v.top.y+v.bottom.y)*.5f};
  auto point=[&](Vec3 q)->std::optional<ImVec2>{auto z=project(q,matrix,w,h);if(!z)return {};return ImVec2{z->x,z->y};};
  if(auto q=point(v.headPos))a.head=*q;
  for(int k=0;k<20;k++)if(v.hasWorld[k])if(auto q=point(v.world[k])){a.joints[k]=*q;a.valid[k]=true;}
  for(const auto& segment:v.detailSegments){
   auto from=point(segment.a),to=point(segment.b);
   if(from&&to)a.detailSegments.push_back({*from,*to,segment.hand});
  }
  if(v.hasWorld[2])a.edges.assign(std::begin(r15Edges),std::end(r15Edges));
  else a.edges.assign(std::begin(r6Edges),std::end(r6Edges));
  auto R=v.rotation;
  a.look=v.hasLookDirection?point(v.headPos+v.lookDirection*1.4f).value_or(a.head):a.head;
  Vec3 cameraRight{matrix[0],matrix[1],matrix[2]};cameraRight=cameraRight.normalized();
  float bodyHeight=1.7f;
  if(v.hasWorld[0]&&v.hasWorld[6]&&v.hasWorld[7]){
   const float measured=v.world[0].y-std::min(v.world[6].y,v.world[7].y);
   if(measured>.4f&&measured<2.8f)bodyHeight=measured;
  }
  const float scale=std::clamp(bodyHeight/1.7f,.7f,1.2f);
  const float screenHeight=std::max(1.f,a.max.y-a.min.y);
  auto rad=point(v.headPos+cameraRight*(.085f*scale));
  a.headRadius=rad?std::clamp(std::hypot(rad->x-a.head.x,rad->y-a.head.y),.25f,std::max(.25f,screenHeight*.055f)):
    std::max(.25f,screenHeight*.045f);
  
  
  Vec3 lower{-.35f,-.9f,-.2f},upper{.35f,.95f,.2f};
  if(v.poseValid){
   lower={INFINITY,INFINITY,INFINITY};upper={-INFINITY,-INFINITY,-INFINITY};
   for(int j=0;j<20;j++)if(v.hasWorld[j]){
    Vec3 delta=v.world[j]-v.rootPos;
    Vec3 q{R[0]*delta.x+R[3]*delta.y+R[6]*delta.z,
           R[1]*delta.x+R[4]*delta.y+R[7]*delta.z,
           R[2]*delta.x+R[5]*delta.y+R[8]*delta.z};
    lower={std::min(lower.x,q.x),std::min(lower.y,q.y),std::min(lower.z,q.z)};
    upper={std::max(upper.x,q.x),std::max(upper.y,q.y),std::max(upper.z,q.z)};
   }
   lower=lower-Vec3{.08f,.08f,.08f};upper=upper+Vec3{.08f,.18f,.08f};
  }
  a.box3d=!v.inVehicle||v.poseValid;
  for(int k=0;k<8&&a.box3d;k++){
   Vec3 local{k&1?upper.x:lower.x,k&2?upper.y:lower.y,k&4?upper.z:lower.z};
   Vec3 q{v.rootPos.x+R[0]*local.x+R[1]*local.y+R[2]*local.z,
    v.rootPos.y+R[3]*local.x+R[4]*local.y+R[5]*local.z,
    v.rootPos.z+R[6]*local.x+R[7]*local.y+R[8]*local.z};
   auto p=point(q);if(!p){a.box3d=false;break;}a.corners[k]=*p;
  }
  for(int k=0;k<40;k++){
   float t=6.2831853f*k/40+time*.8f;
   auto q=point({v.rootPos.x+std::cos(t)*(.30f*scale),v.rootPos.y+std::sin(time)*(.025f*scale),v.rootPos.z+std::sin(t)*(.30f*scale)});
   if(q)a.hoop.push_back(*q);
   q=point({v.headPos.x+std::cos(t)*(.25f*scale),v.headPos.y+.11f*scale,v.headPos.z+std::sin(t)*(.25f*scale)});
   if(q)a.hat.push_back(*q);
  }
  a.hatTip=point({v.headPos.x,v.headPos.y+.31f*scale,v.headPos.z}).value_or(a.head);
  auto it=trails.find(v.id);
  if(it!=trails.end())for(auto& n:it->second)if(auto q=point({n.first.x,n.first.y-.88f,n.first.z}))a.trail.push_back(*q);
  std::string tool=v.tool;std::transform(tool.begin(),tool.end(),tool.begin(),[](unsigned char c){return char(std::tolower(c));});
  a.category=tool.empty()?"Unarmed":tool.find("gren")!=std::string::npos||tool.find("granad")!=std::string::npos?"Granadas":
   tool.find("knife")!=std::string::npos||tool.find("faca")!=std::string::npos||tool.find("sword")!=std::string::npos?"Corpo a Corpo":"Armas";
  a.visibilityKnown=false;
  return a;
 }
 void drawVehicles(const xyz::DisplayState& s,ImFont* font,int width,int height){
  if(!s.checks[0].enabled||!s.checks[96].enabled||!snapshotFresh())return;
  auto draw=ImGui::GetBackgroundDrawList();const auto color=xyz::opacityColor(s.colors[28],std::clamp(s.ranges[6]/100.f,.05f,1.f));
  const float size=std::clamp(s.ranges[8],10.f,22.f);
  for(const auto& vehicle:vehicles){
   if(vehicle.distance>s.ranges[22])continue;
   auto anchor=project(vehicle.center,matrix,width,height);if(!anchor)continue;
   if(anchor->x<-300||anchor->x>width+300||anchor->y<-300||anchor->y>height+300)continue;
   float top=anchor->y;bool box=true;std::array<Vec2,8> corners{};
   if(vehicle.boundsKnown){
    for(int k=0;k<8;k++){
     Vec3 local{(k&1?.5f:-.5f)*vehicle.size.x,(k&2?.5f:-.5f)*vehicle.size.y,(k&4?.5f:-.5f)*vehicle.size.z};
     auto point=project(vehicle.center+world_features::rotate(vehicle.orientation,local),matrix,width,height);
     if(!point){box=false;break;}corners[k]=*point;top=std::min(top,point->y);
    }
    if(box&&s.checks[101].enabled){
     constexpr int edges[][2]={{0,1},{1,3},{3,2},{2,0},{4,5},{5,7},{7,6},{6,4},{0,4},{1,5},{2,6},{3,7}};
     for(auto edge:edges)draw->AddLine({corners[edge[0]].x,corners[edge[0]].y},{corners[edge[1]].x,corners[edge[1]].y},color,1.2f);
    }
   }
   std::vector<std::string> labels;
   labels.push_back((vehicle.type.find("helic")!=std::string::npos?"Helicóptero #":"Veículo #")+std::to_string(vehicle.id));
   if(s.checks[97].enabled)labels.push_back(std::to_string(int(vehicle.distance))+" m");
   if(s.checks[98].enabled)labels.push_back(vehicle.speedKnown?std::to_string(int(std::lround(vehicle.speedKmh)))+" km/h":"Velocidade indisponível");
   if(s.checks[99].enabled){
    bool driverKnown=false;std::string driver;
    for(const auto& seat:vehicle.seats)if(seat.driverKnown&&seat.driver){driverKnown=true;if(seat.occupied)driver=seat.name;}
    labels.push_back("Motorista: "+(driverKnown?(driver.empty()?std::string("vazio"):driver):std::string("indisponível")));
   }
   if(s.checks[100].enabled){
    std::string occupants;std::unordered_set<int> listed;
    for(const auto& seat:vehicle.seats)if(seat.occupied&&listed.insert(seat.entity).second){if(!occupants.empty())occupants+=", ";occupants+=seat.name;}
    labels.push_back("Ocupantes ("+std::to_string(listed.size())+"): "+(occupants.empty()?"nenhum":occupants));
   }
   float y=top-size*float(labels.size())-5;
   for(const auto& text:labels){
    const auto measure=font->CalcTextSizeA(size,100000,290,text.c_str());
    draw->AddText(font,size,{anchor->x-std::min(measure.x,290.f)*.5f,y},color,text.c_str(),nullptr,290);
    y+=measure.y+2;
   }
   renderedVehicles++;
  }
 }
 
 
 struct RawRotationIn {float roll=0;rotation_aim::Quaternion rotation{};float yaw=0,pitch=0;};
 static_assert(sizeof(RawRotationIn)==28);
 
 
 
 
 bool nativeAim(Vec3 target,Vec3 localOrigin,bool haveLocal,float smooth,float dt){
  if(!pl(rotationInput)||engine.processId()!=g_pid||!g_pid||!g_driver.deviceOpen()){
   aimState.reason="native-unavailable";return false;
  }
  RawRotationIn current;
  if(!mem_read(rotationInput+0x10,&current,sizeof(current))){aimState.reason="native-read-failed";return false;}
  const Vec3 origin=haveLocal?localOrigin:camera;
  const auto next=rotation_aim::aimStep(current.roll,current.yaw,current.pitch,
   target.x,target.y,target.z,origin.x,origin.y,origin.z,camera.x,camera.y,camera.z,smooth,dt);
  if(!next){aimState.reason="native-invalid-state";return false;}
  
  
  
  const float stepDt=std::clamp(dt,0.001f,0.05f);
  const float cap=96.f*rotation_aim::radians*stepDt;
  const float fullTurn=6.2831853071795864769f;
  float deltaYaw=std::remainder(next->yaw-current.yaw,fullTurn);
  float deltaPitch=next->pitch-current.pitch;
  const float mag=std::hypot(deltaYaw,deltaPitch);
  if(mag>cap&&mag>1e-7f){const float k=cap/mag;deltaYaw*=k;deltaPitch*=k;}
  const float phase=float(aimHumanSeed&0xFFFFu)*0.0001f;
  const float t=aimHumanClock+phase;
  const float jitter=0.00055f;
  const float jy=(std::sin(t*1.73f)+.55f*std::sin(t*3.41f+1.3f))*jitter;
  const float jp=(std::sin(t*1.97f+.7f)+.55f*std::sin(t*2.83f+2.1f))*jitter;
  const float maxPitch=89.f*rotation_aim::radians;
  const float finalYaw=current.yaw+deltaYaw+jy;
  const float finalPitch=std::clamp(current.pitch+deltaPitch+jp,-maxPitch,maxPitch);
  const rotation_aim::Angles applied{finalYaw,finalPitch,true,false};
  aimState.backend="rotation-input";aimState.inputCalls++;
  const rotation_aim::RotationBlock block{rotation_aim::compose(applied,current.roll),finalYaw,finalPitch};
  const bool written=g_driver.write(g_pid,rotationInput+0x14,&block,sizeof(block));
  aimState.inputError=written?0:ERROR_WRITE_FAULT;
  aimState.nativeVerified=false;
  if(!written){aimState.reason="native-write-failed";return false;}
  RawRotationIn observed;
  if(mem_read(rotationInput+0x10,&observed,sizeof(observed))){
   const float error=std::fabs(std::remainder(observed.yaw-finalYaw,fullTurn))+std::fabs(observed.pitch-finalPitch);
   aimState.nativeVerified=error<.002f;
  }
  aimState.reason=aimState.nativeVerified?"native-write-readback-confirmed":"native-write-sent";
  return true;
 }
 void draw(const xyz::DisplayState& s,ImFont* font,int w,int h,float time,float dt,bool active){
  auto d=ImGui::GetBackgroundDrawList();Vec2 center{w*.5f,h*.5f};
  renderedActors=0;renderedHandSegments=0;renderedVehicles=0;
  drawVehicles(s,font,w,h);
  aimState.target=0;aimState.candidates=0;aimState.projected=0;aimState.nearest=INFINITY;
  aimState.backend="idle";aimState.reason="idle";aimState.nativeVerified=false;
  aimState.enabled=s.checks[35].enabled;aimState.held=sampleKey(s.keys[0]);
  const Visual* target=nullptr;float best=INFINITY;Vec2 targetPoint{};Vec3 targetWorld{};int targetBone=-1;
  Vec3 localOrigin{};bool haveLocalOrigin=false;
  
  
  float leadSec=0;
  if(s.checks[55].enabled){
   leadSec=std::clamp(s.ranges[10],0.f,250.f)/1000.f+.04f;
   if(s.ranges[9]>1.f)leadSec+=std::clamp(s.ranges[9]/180.f,0.f,.2f);
   leadSec=std::clamp(leadSec,0.f,.3f);
  }
  const float fovR=s.ranges[0],stickyR2=fovR*fovR*3.f;
  for(auto& v:actors) {
   auto a=convert(v,w,h,time);
   const auto shown=xyz::renderActor(d,font,a,s,time);
   renderedActors+=shown.actors;
   if(shown.actors&&s.checks[7].enabled&&s.choices[7]==1)
    for(const auto& segment:a.detailSegments)if(segment.hand)renderedHandSegments++;
   if(v.local&&v.headPos.finite()&&v.headPos.length()>0.01f){localOrigin=v.headPos;haveLocalOrigin=true;}
   if(v.local||v.hp<=0||v.npc||((v.samePolice&&s.checks[54].enabled)||(v.sameParty&&s.checks[58].enabled))||a.distance>s.ranges[1])continue;
   Vec3 lead{};
   if(s.checks[55].enabled&&std::isfinite(v.velocity.x+v.velocity.y+v.velocity.z)&&
      std::abs(v.velocity.x)+std::abs(v.velocity.y)+std::abs(v.velocity.z)<3000){
    lead={v.velocity.x*leadSec,v.velocity.y*leadSec,v.velocity.z*leadSec};
    const float leadLen=lead.length();
    if(leadLen>4.f)lead=lead*(4.f/leadLen);
   }
   Vec3 aim=(s.choices[0]==1?v.rootPos:v.headPos)+lead;
   if(s.checks[32].enabled&&(!a.visibilityKnown||!a.visible))continue;
   auto q=project(aim,matrix,w,h);if(!q)continue;
   int chosenBone=-1;
   
   
   if(s.choices[0]==2){
    if(aimHumanSeed==0)aimHumanSeed=uint32_t(GetTickCount64())^uint32_t(GetCurrentProcessId()*2654435761u)|1u;
    const uint32_t h=uint32_t(v.id)^uint32_t(v.id>>32)^aimHumanSeed;
    auto boneBias=[&](int k){return float((h>>(k*5))&31u)*0.85f;};
    float bestScore=INFINITY,bestBone=INFINITY;int bestK=-1;Vec2 bestQ{};Vec3 bestW{};
    for(int k=0;k<=3;k++)if(v.hasWorld[k]){
     const Vec3 bw{v.world[k].x+lead.x,v.world[k].y+lead.y,v.world[k].z+lead.z};
     auto j=project(bw,matrix,w,h);if(!j)continue;
     const float bd=std::hypot(j->x-center.x,j->y-center.y);
     const float sc=bd+boneBias(k);
     if(sc<bestScore){bestScore=sc;bestBone=bd;bestK=k;bestQ=*j;bestW=bw;}
    }
    if(bestK>=0){
     bool keep=false;Vec2 keepQ{};Vec3 keepW{};
     
     
     if(v.id==locked&&lockedBone>=0&&lockedBone<=3&&v.hasWorld[lockedBone]){
      const Vec3 bw{v.world[lockedBone].x+lead.x,v.world[lockedBone].y+lead.y,v.world[lockedBone].z+lead.z};
      if(auto j=project(bw,matrix,w,h)){
       const float dl=std::hypot(j->x-center.x,j->y-center.y);
       if(dl+boneBias(lockedBone)<=bestScore*1.20f+4.f){keep=true;keepQ=*j;keepW=bw;chosenBone=lockedBone;}
      }
     }
     if(keep){q=keepQ;aim=keepW;}
     else{q=bestQ;aim=bestW;chosenBone=bestK;}
    }
   }
   float dist=(q->x-center.x)*(q->x-center.x)+(q->y-center.y)*(q->y-center.y);
   aimState.projected++;aimState.nearest=std::min(aimState.nearest,std::sqrt(dist));
   bool in=dist<=fovR*fovR;
   if(in)aimState.candidates++;
   bool sticky=s.checks[31].enabled&&v.id==locked;
   bool eligible=in||(sticky&&dist<=stickyR2);
   float score=s.checks[30].enabled?dist:a.distance*a.distance;
   if(eligible&&(sticky||(!target||score<best))){
    if(target&&target->id==locked&&s.checks[31].enabled)continue;
    target=&v;best=score;targetPoint=*q;targetWorld=aim;targetBone=chosenBone;
   }
  }
  auto col=s.colors[26];
  if(s.checks[37].enabled)col=ImColor::HSV(std::fmod(time*.15f,1.f),.8f,1.f);
  if(s.checks[36].enabled)d->AddCircle({center.x,center.y},s.ranges[0],col,96,1.2f);
  if(target)aimState.target=target->id;
  if(!active||!snapshotFresh()||!aimState.enabled||!aimState.held||!target){
   aimState.reason=!active?"game-not-active-or-menu-open":!snapshotFresh()?"stale-snapshot":!aimState.enabled?"disabled":!aimState.held?"bind-not-held":"no-eligible-target-in-fov";
   locked=0;lockedBone=-1;remainder={};aimHumanTarget=0;aimHumanUntil=0;aimHumanClock=0.f;return;
  }
  if(locked!=target->id)lockedBone=targetBone;
  locked=target->id;if(targetBone>=0)lockedBone=targetBone;
  if(s.checks[56].enabled)d->AddLine({center.x,center.y},{targetPoint.x,targetPoint.y},col,1.3f);
  if(s.checks[57].enabled)d->AddCircle({targetPoint.x,targetPoint.y},5,col,24,1.5f);
  
  
  const uint64_t nowMs=GetTickCount64();
  if(aimHumanSeed==0)aimHumanSeed=uint32_t(nowMs)^uint32_t(GetCurrentProcessId()*2654435761u)|1u;
  if(aimHumanTarget!=target->id||aimHumanUntil==0){
   const uint32_t hh=uint32_t(target->id)^uint32_t(target->id>>32)^aimHumanSeed;
   const uint64_t delay=90u+uint64_t(hh%140u);
   aimHumanTarget=target->id;aimHumanUntil=nowMs+delay;
  }
  if(nowMs<aimHumanUntil){
   aimState.backend="human-delay";aimState.reason="reaction-delay";return;
  }
  aimHumanClock+=std::clamp(dt,0.001f,0.05f);
  
  
  if(nativeAim(targetWorld,localOrigin,haveLocalOrigin,s.ranges[9],dt)){remainder={};return;}
  
  
  aimState.backend="none";remainder={};
 }
};
