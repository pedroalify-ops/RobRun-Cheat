#pragma once
#include "rr/pose_binding.hpp"
#include "rr/actor_sources.hpp"
#include "reader_fixture.hpp"
namespace review {
static int liveCheck(desktop::Renderer& gpu,xyz::Panel& panel){
 Runtime runtime;
 int w=1920,h=1080;
 runtime.update(panel.values(),w,h,1);
 if(runtime.engine.window){RECT r{};if(GetClientRect(runtime.engine.window,&r)&&r.right>0&&r.bottom>0){w=r.right;h=r.bottom;}}
 if(!gpu.connect(nullptr,unsigned(w),unsigned(h)))return 86;
 auto& io=ImGui::GetIO();io.DisplaySize={float(w),float(h)};io.DeltaTime=1.f/60;
 for(int k=0;k<8;k++){runtime.update(panel.values(),w,h,1+k*.08f);Sleep(80);}
 auto draw=[&](){
  ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
  runtime.draw(panel.values(),io.Fonts->Fonts[1],w,h,2,1.f/60,false);
  ImGui::Render();gpu.render(true);
 };
 draw();
 nlohmann::json report={{"status",runtime.engine.status},{"players",runtime.actors.size()},
  {"rendered_actors",runtime.renderedActors},{"normal_fov",panel.values().ranges[0]},
  {"normal_candidates",runtime.aimState.candidates},{"normal_target_selected",runtime.aimState.target!=0}};
 panel.values().ranges[0]=600;draw();
 report["wide_fov_candidates"]=runtime.aimState.candidates;
 report["wide_fov_target_selected"]=runtime.aimState.target!=0;
 report["mouse_input_calls"]=runtime.aimState.inputCalls;
 report["dimensions"]={w,h};
 gpu.snapshot(L"live-esp-overlay.png",0,0,w,h);
 std::ofstream out("live-verification.json");out<<report.dump(2);
 return runtime.renderedActors>0&&runtime.aimState.target&&runtime.aimState.inputCalls==0?0:87;
}
struct Stage{
 desktop::Renderer& gpu;xyz::Panel& panel;
 float time=1,scale=1;
 bool init(float z=1){
  scale=z;
  auto& io=ImGui::GetIO();
  io.ConfigInputTrickleEventQueue=false;
  if(!gpu.connect(nullptr,unsigned(xyz::CanvasW*z),unsigned(xyz::CanvasH*z)))return false;
  io.DisplaySize={float(gpu.width),float(gpu.height)};return true;
 }
 void advance(bool render=false){
  auto& io=ImGui::GetIO();io.DeltaTime=1.f/60;
  ImGui_ImplDX11_NewFrame();ImGui::NewFrame();time+=io.DeltaTime;
  panel.frame(scale,time,io.DeltaTime);ImGui::Render();if(render)gpu.render(true);
 }
 void settle(){for(int k=0;k<24;k++)advance();}
 void move(float x,float y){ImGui::GetIO().AddMousePosEvent((x+xyz::Left)*scale,(y+xyz::Top)*scale);}
 void click(float x,float y){move(x,y);auto& io=ImGui::GetIO();io.AddMouseButtonEvent(0,true);advance();io.AddMouseButtonEvent(0,false);advance();}
 void key(ImGuiKey k){auto& io=ImGui::GetIO();io.AddKeyEvent(k,true);advance();io.AddKeyEvent(k,false);advance();}
};
static int snapshots(desktop::Renderer& gpu,xyz::Panel& panel){
 Stage s{gpu,panel};if(!s.init())return 81;
 const wchar_t* names[xyz::PageCount]={L"01-ESP.png",L"02-Aimbot.png",L"07-Misc.png",L"04-Configs.png"};
 for(int k=0;k<xyz::PageCount;k++){
  panel.select(k,true);s.advance(true);
  unsigned width=k==xyz::Misc?unsigned(xyz::Width+xyz::Left*2):gpu.width;
  if(!gpu.snapshot(names[k],0,44,width,584))return 82;
 }
 panel.select(xyz::Settings,true);s.click(780,96);s.settle();s.advance(true);
 if(!gpu.snapshot(L"05-Perfis.png",0,44,unsigned(xyz::Width+xyz::Left*2),584))return 83;
 panel.select(0,true);
 for(int k=0;k<20;k++){
  auto& st=panel.values();
  for(int j=7;j<26;j++)st.checks[j].set(true);
  st.checks[29].set(true);st.checks[21].set(true);st.checks[22].set(true);
  st.rgb[15]=true;st.rgb[16]=true;
  st.choices[6]=1;s.advance(true);
 }
 if(!gpu.snapshot(L"03-ESP-completo.png",0,44,gpu.width,584))return 83;
 s.move(650,300);ImGui::GetIO().AddMouseWheelEvent(0,-4);s.settle();s.advance(true);
 if(!gpu.snapshot(L"06-Customize-RGB.png",0,44,gpu.width,584))return 83;
 return 0;
}
static int test(desktop::Renderer& gpu,xyz::Panel& panel){
 std::ofstream out("verification.txt");int fail=0;
 auto check=[&](bool v,std::string name){out<<(v?"PASS ":"FAIL ")<<name<<"\n";if(!v)fail++;};
 for(auto viewport:{ImVec2{1920,1080},ImVec2{1366,768},ImVec2{3840,2160},ImVec2{800,600}}){
  float k=desktop::compactScale(unsigned(viewport.x),unsigned(viewport.y));
  float width=(xyz::Width+xyz::Gap+xyz::Side)*k,height=xyz::Height*k;
  check(width<=1090.01f&&height<=494.01f&&width<=viewport.x-31&&height<=viewport.y-31,
   "original compact dimensions "+std::to_string(int(viewport.x)));
 }
 check(readerFixture(),"RR native reader integration with self-memory fixture");
 check(xyz::PageCount==4,"exactly four requested tabs");
 check(robrun::sdk::resolvido::BattleModel::_BattleEntitiesModel_k__BackingField==0x4A0&&
       robrun::sdk::resolvido::BattleModel::_BattleCameraModel_k__BackingField==0x360&&
       robrun::sdk::resolvido::BattleEntitiesModel::_worldEntitiesModel==0x60,
       "supplied battle and world fields");
 check(robrun::sdk::resolvido::BattleCameraModel::_Position_k__BackingField==0x5C&&
       robrun::sdk::resolvido::BattleCameraModel::_Forward_k__BackingField==0x40&&
       robrun::sdk::resolvido::BattleCameraModel::_Right_k__BackingField==0x68&&
       robrun::sdk::resolvido::BattleCameraModel::_Up_k__BackingField==0x30,
       "camera semantic fields confirmed by live Cinemachine position and orthonormal axes");
 {
  std::ofstream legacy("legacy-test.ini");legacy<<"show_skeleton=1\naim_enabled=0\ncamera_fov=69.5\naim_key=5\nmodel_enabled=1\nshow_loot=1\n";legacy.close();
  check(importLegacy(panel,"legacy-test.ini",1080)&&panel.values().ranges[21]==69.5f&&panel.values().keys[0]=="Mouse 4"&&!panel.values().checks[35].enabled,
        "RR legacy ESP and aim config migration");
  std::filesystem::remove("legacy-test.ini");
 }
 Stage t{gpu,panel};if(!t.init())return 84;
 t.advance();check(panel.lastPreview.actors==1,"ESP starts with visible preview");
 check(panel.lastPreview.parts[0]>0,"default skeleton is drawn");
 t.click(488,277);check(!panel.values().checks[7].enabled,"skeleton toggle changes state");
 t.click(489,277);check(panel.values().checks[7].enabled,"skeleton toggle restores state");
 t.click(830,140);check(panel.verified(3),"color picker opens");
 t.click(730,210);check(panel.verified(4),"color picker changes actual ESP color");
 t.key(ImGuiKey_Escape);
 t.click(780,140);check(panel.values().rgb[2],"RGB toggle beside skeleton color");
 t.move(282,300);ImGui::GetIO().AddMouseWheelEvent(0,-4);t.settle();
 check(panel.verified(5),"ESP list scrolls");
 t.key(ImGuiKey_2);t.settle();check(panel.selected()==xyz::Aim,"Aimbot navigation");
 t.click(494,285);check(panel.values().checks[35].enabled,"aim activation");
 t.click(452,480);check(panel.values().ranges[0]>200,"FOV slider updates");
 t.click(888,269);t.settle();check(!panel.hasPreview(),"collapse preview");
 t.click(888,269);t.settle();check(panel.hasPreview(),"open preview");
 auto& values=panel.values();
 values.rgb[15]=true;values.rgb[16]=true;
 panel.save("roundtrip.json");
 float saved=values.ranges[0];values.ranges[0]=12;
 check(panel.load("roundtrip.json")&&values.ranges[0]==saved,"configuration roundtrip");
 check(values.rgb[15]&&values.rgb[16],"independent RGB settings persist");
 check(xyz::effectColor(values,15,0)!=xyz::effectColor(values,15,1),"RGB hat animates over time");
 check(xyz::effectColor(values,15,0,0)!=xyz::effectColor(values,15,0,.5f),"RGB hat rim has a rainbow gradient");
 check(xyz::effectColor(values,16,0,.1f)!=xyz::effectColor(values,16,0,.7f),"RGB movement trail has a rainbow gradient");
 auto fixed=values;fixed.rgb[15]=false;
 check(xyz::effectColor(fixed,15,0)==xyz::effectColor(fixed,15,1),"static hat color stays static");
 {std::ofstream bad("roundtrip.json");bad<<R"({"version":2,"checks":[]})";}
 check(!panel.load("roundtrip.json")&&values.ranges[0]==saved,"invalid config preserves state");
 std::filesystem::remove("roundtrip.json");
 panel.directory(std::filesystem::current_path()/"test-profiles");
 check(panel.savePreset("Teste"),"save named profile to disk");
 auto names=panel.presetNames();check(std::find(names.begin(),names.end(),"Teste")!=names.end(),"list saved profiles");
 check(panel.loadPreset("Teste"),"load named profile from disk");
 check(!panel.savePreset("../escape"),"reject profile path traversal");
 check(!panel.savePreset("CON"),"reject reserved device name");
 check(panel.deletePreset("Teste"),"delete named profile");
 t.key(ImGuiKey_4);t.settle();check(panel.selected()==xyz::Settings,"Configs navigation");
 t.click(780,96);t.settle();check(panel.hasProfiles(),"Save Configs opens inside Configs");
 t.click(350,491);t.settle();check(!panel.hasProfiles(),"Saved profiles returns to Configs");
 t.click(100,207);t.settle();check(panel.selected()==xyz::Misc,"Misc sidebar navigation");
 check(!panel.hasPreview(),"Misc uses its embedded effects preview");
 const int miscIds[]={70,71,72,73,74,75,76,87};
 for(int k=0;k<8;k++){
  bool before=values.checks[miscIds[k]].enabled;
  t.click(480,77+37.f*k);
  check(values.checks[miscIds[k]].enabled!=before,"Misc effect switch "+std::to_string(miscIds[k]));
  if(k==0)check(values.stats==values.checks[70].enabled,"Misc information switch updates measured statistics");
  t.click(480,77+37.f*k);
 }
 values.ranges[15]=50;float start=panel.effectTime();t.advance();float half=panel.effectTime()-start;
 values.ranges[15]=200;start=panel.effectTime();t.advance();float fast=panel.effectTime()-start;
 check(std::abs(fast-half*4)<.0001f,"Misc speed controls the effects clock");
 t.click(695,504);float frozen=panel.effectTime();t.settle();
 check(panel.isPaused()&&panel.effectTime()==frozen,"Misc pause freezes effects without clock drift");
 t.click(695,504);t.advance();check(!panel.isPaused()&&panel.effectTime()>frozen,"Misc resume continues effects");
 bool esp=values.checks[7].enabled;auto espColor=values.colors[2];
 values.ranges[15]=10;values.ranges[16]=0;
 for(int id:miscIds)if(id!=70)values.checks[id].set(false);
 t.click(350,504);t.settle();
 bool restored=values.ranges[15]==100&&values.ranges[16]==100;
 for(int id:miscIds)if(id!=70)restored=restored&&values.checks[id].enabled;
 check(restored,"Misc restore resets decorative effects");
 check(values.checks[7].enabled==esp&&values.colors[2]==espColor,"Misc restore preserves ESP settings");
 for(int k=0;k<3;k++){
  auto before=values.colors[40+k];float y=77+38.f*k;
  t.click(830,y);t.click(700,y+80);t.key(ImGuiKey_Escape);
  check(values.colors[40+k]!=before,"Misc theme color picker "+std::to_string(k));
 }
 values.checks[70].set(true);values.stats=true;values.ranges[15]=63;values.ranges[16]=37;
 auto primary=values.colors[40];panel.save("misc-roundtrip.json");
 values.checks[70].set(false);values.stats=false;values.ranges[15]=100;values.ranges[16]=100;values.colors[40]=0;
 check(panel.load("misc-roundtrip.json")&&values.stats&&values.ranges[15]==63&&values.ranges[16]==37&&values.colors[40]==primary,
       "Misc effects and information persist in saved profiles");
 std::filesystem::remove("misc-roundtrip.json");
 values.stats=false;values.checks[70].set(false);
 panel.select(0,true);
 for(int rig=0;rig<2;rig++){
  auto actor=xyz::previewActor({20,60},{280,406},1,rig);
  actor.armor=60;
  for(int index=0;index<20;index++){
   xyz::DisplayState state=values;
   for(int k=7;k<26;k++)state.checks[k].set(false);
   state.checks[0].set(true);state.checks[5].set(false);
   state.checks[7+std::min(index,18)].set(true);
   if(index==19){state.checks[7].set(true);state.checks[29].set(true);}
   if(index>=14&&index<=18){
    state.checks[21].set(true);
    actor.category=index==16?"Granadas":index==17?"Corpo a Corpo":index==18?"Unarmed":"Armas";
    state.checks[index==14?22:7+index].set(true);
   }
   ImGui::GetIO().DeltaTime=1.f/60;
   ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
   auto draw=ImGui::GetBackgroundDrawList();int before=draw->VtxBuffer.Size;
   auto metrics=xyz::renderActor(draw,ImGui::GetIO().Fonts->Fonts[1],actor,state,1);
   check(metrics.parts[index]>0&&draw->VtxBuffer.Size>before,
    std::string(rig?"R6 ":"R15 ")+xyz::effectNames[index]);
   ImGui::Render();
  }
 }
 {
  const std::unordered_map<uint64_t,std::vector<uint64_t>> tree={
   {1,{2,5,20}},{2,{3}},{3,{4}},{4,{1}},{5,{6}},{20,{21}}};
  auto children=[&](uint64_t id){auto it=tree.find(id);return it==tree.end()?std::vector<uint64_t>{}:it->second;};
  auto name=[](uint64_t id){return id==20?std::string("weapon_pistol"):std::string("R_finger_")+std::to_string(id)+"_jnt";};
  auto graph=hand_skeleton::discover(1,children,name);
  check(graph.size()==6,"finger discovery preserves joints and rejects weapon subtree and cycles");
  auto position=[](uint64_t id,Vec3& p){p={float(id)*.01f,1,10};return true;};
  auto pose=hand_skeleton::pose(graph,position);
  check(pose.size()==5,"finger graph uses actual parent-child transforms");
  auto detached=hand_skeleton::pose(graph,[&](uint64_t id,Vec3& p){position(id,p);if(id==6)p.x=100;return true;});
  check(detached.size()==4,"detached finger transform cannot produce screen-spanning segment");
  auto missing=hand_skeleton::pose(graph,[&](uint64_t id,Vec3& p){position(id,p);return id!=3;});
  check(missing.size()==3,"unreadable finger joints do not create guessed fingertips");
  check(hand_skeleton::discover(0,children,name).empty(),"missing wrist produces no fake hand");
  auto simple=xyz::previewActor({20,60},{280,406},1,true);
  check(simple.edges.size()==std::size(r15Edges),"new simple mode retains previous complete body connectivity");
  unsigned fingers=0;for(auto segment:simple.detailSegments)if(segment.hand)fingers++;
  check(fingers==30,"complete preview demonstrates five articulated fingers on both hands");
  auto skeletonConfig=values;skeletonConfig.checks[0].set(true);skeletonConfig.checks[5].set(false);skeletonConfig.checks[7].set(true);
  skeletonConfig.checks[29].set(false);
  auto vertices=[&](int mode){
   skeletonConfig.choices[7]=mode;
   ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
   auto draw=ImGui::GetBackgroundDrawList();const int before=draw->VtxBuffer.Size;
   xyz::renderActor(draw,ImGui::GetIO().Fonts->Fonts[1],simple,skeletonConfig,1);
   const int added=draw->VtxBuffer.Size-before;ImGui::Render();return added;
  };
  const int simpleVertices=vertices(0),completeVertices=vertices(1);
  check(completeVertices>simpleVertices,"mode selection changes shared preview and live renderer geometry");
  const int prior=values.choices[7];values.choices[7]=1;panel.save("detail-roundtrip.json");values.choices[7]=0;
  check(panel.load("detail-roundtrip.json")&&values.choices[7]==1,"complete skeleton mode persists in profiles");
  values.choices[7]=prior;std::filesystem::remove("detail-roundtrip.json");
 }
 {
  Camera camera;camera.pos={0,1,0};camera.fov=60;
  const float half=3.14159265358979323846f*.25f;
  camera.valid=rotation_aim::basis({0,std::sin(half),0,std::cos(half)},camera);
  check(camera.valid&&camera.fwd.x>.999f&&std::fabs(camera.fwd.z)<.001f,"confirmed camera quaternion defines axes without guessed vector order");
  auto deg=rotation_aim::calculate(90,0,camera,100,20,1080,1,1.f/60);
  auto rad=rotation_aim::calculate(3.14159265358979323846f*.5f,0,camera,100,20,1080,1,1.f/60);
  auto slow=rotation_aim::calculate(90,0,camera,100,20,1080,40,1.f/60);
  auto instant=rotation_aim::calculate(90,0,camera,100,20,1080,0,1.f/60);
  check(deg&&!deg->radian&&deg->yaw>90&&deg->pitch>0,"native controller responds immediately to degree-valued input");
  check(rad&&rad->radian&&rad->yaw>3.14159265358979323846f*.5f,"native controller accepts validated radian input");
  check(slow&&deg&&slow->yaw>90&&slow->yaw<deg->yaw,"native smooth 40 still moves on first frame");
  check(instant&&deg&&instant->yaw>deg->yaw,"native smooth zero removes interpolation");
  check(!rotation_aim::calculate(NAN,0,camera,1,1,1080,1,1.f/60),"native controller rejects corrupt scalar fields");
  check(!rotation_aim::calculate(10,0,camera,1,1,1080,1,1.f/60),"native controller rejects unconfirmed rotation layout");
  Camera invalid=camera;check(!rotation_aim::basis({0,0,0,0},invalid),"invalid camera quaternion is rejected");
  auto original=values;values.ranges[9]=40;panel.save("smooth-roundtrip.json");values.ranges[9]=0;
  check(panel.load("smooth-roundtrip.json")&&values.ranges[9]==40,"XYZ smooth 40 persists with the original control");
  values.ranges[9]=0;panel.save("smooth-roundtrip.json");values.ranges[9]=1;
  check(panel.load("smooth-roundtrip.json")&&values.ranges[9]==0,"XYZ smooth zero persists with the original control");
  values=original;std::filesystem::remove("smooth-roundtrip.json");
 }
 {
  player_identity::Roster roster;roster.entities.insert(100);
  auto unknown=player_identity::classify(101,false,roster);
  check(unknown==player_identity::Kind::Unknown&&player_identity::eligible(unknown),"incomplete roster cannot suppress a remote actor");
  roster.npcs.insert(102);
  check(!player_identity::eligible(player_identity::classify(102,false,roster)),"positive NPC evidence excludes NPC");
  roster.entities.insert(102);
  check(player_identity::classify(102,false,roster)==player_identity::Kind::Player,"confirmed player identity overrides stale NPC membership");
  check(player_identity::classify(103,true,roster)==player_identity::Kind::Player,"player model remains sufficient identity proof");
  check(player_identity::eligible(player_identity::classify(104,false,roster)),"civilian or unknown role alone cannot classify NPC");
 }
 {
  check(xyz::roleSkeletonColor(3,0)==IM_COL32(45,225,90,255),"civilian skeleton maps to green");
  check(xyz::roleSkeletonColor(1,0)==IM_COL32(245,65,65,255),"criminal skeleton maps to red");
  check(xyz::roleSkeletonColor(2,0)==IM_COL32(65,145,255,255),"police skeleton maps to blue");
  const auto fallback=IM_COL32(123,45,67,255);
  check(xyz::roleSkeletonColor(0,fallback)==fallback,"unknown role keeps configured skeleton color");
  auto config=values;config.checks[0].set(true);config.checks[5].set(false);
  for(int k=7;k<26;k++)config.checks[k].set(false);
  config.checks[7].set(true);config.checks[27].set(false);config.checks[29].set(false);
  config.rgb[2]=true;config.ranges[6]=100;
  auto actor=xyz::previewActor({20,60},{280,406},1);
  for(int role:{1,2,3}){
   actor.roleKind=role;
   ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
   auto draw=ImGui::GetBackgroundDrawList();const int start=draw->VtxBuffer.Size;
   xyz::renderActor(draw,ImGui::GetIO().Fonts->Fonts[1],actor,config,1);
   bool correct=draw->VtxBuffer.Size>start;const auto expected=xyz::roleSkeletonColor(role,0)&0xffffff;
   for(int j=start;j<draw->VtxBuffer.Size;j++)if((draw->VtxBuffer[j].col&0xffffff)!=expected)correct=false;
   check(correct,"role skeleton color overrides RGB for role "+std::to_string(role));
   ImGui::Render();
  }
  Camera camera;camera.pos={0,1,0};camera.fov=60;
  rotation_aim::InputState state;state.yaw=90;
  const float half=3.14159265358979323846f*.25f;state.rotation={0,std::sin(half),0,std::cos(half)};
  camera.valid=rotation_aim::basis(state.rotation,camera);
  auto next=rotation_aim::prepare(state,camera,100,20,1080,1,1.f/60);
  Camera result=camera;bool valid=next&&rotation_aim::basis(next->rotation,result);
  check(valid&&next->yaw>90&&result.fwd.z<camera.fwd.z&&result.fwd.y<0,"native yaw pitch and quaternion remain synchronized");
  check(next&&next->roll==state.roll&&sizeof(rotation_aim::InputState)==28,"native write block preserves roll and stops before Look");
  state.rotation={0,0,0,0};
  check(!rotation_aim::prepare(state,camera,1,1,1080,1,1.f/60),"invalid native quaternion prevents write preparation");
  check(robrun::sdk::resolvido::BattleCameraModel::_Position_k__BackingField==0x5C&&
    robrun::sdk::resolvido::BattleCameraModel::_Up_k__BackingField==0x30,"camera position is separate from unit Up vector");
 }
 {
  check(world_features::alliedPolice(2,2)&&!world_features::alliedPolice(1,1)&&!world_features::alliedPolice(3,2),"teamcheck ignores allied police without ignoring all criminals");
  check(world_features::sameParty(0x123000,0x123000)&&!world_features::sameParty(0,0)&&!world_features::sameParty(0x123000,0x124000),"group check requires the same real nonempty party");
  pose_binding::Actor seated{1,1,{0,0,0},true,true};
  check(pose_binding::within_range(seated,{.5f,0,0},false)&&!pose_binding::within_range(seated,{3,0,0},false),"known vehicle seat rejects distant rig instead of vehicle-pivot binding");
  std::vector<unsigned char> bytes(65536);uint64_t used=256;const uint64_t base=0x100000,module=0x100000000;
  auto alloc=[&](size_t n){auto address=base+used;used+=(n+15)&~size_t(15);return address;};
  auto put=[&]<class T>(uint64_t address,T value){std::memcpy(bytes.data()+address-base,&value,sizeof(value));};
  const auto type=alloc(256),statics=alloc(32),list=alloc(32),array=alloc(64),brain=alloc(512),output=alloc(32),native=alloc(32);
  put(type+0xb8,statics);put(statics,list);put(list+0x10,array);put(list+0x18,int(1));put(array+0x18,uint64_t(1));put(array+0x20,brain);
  put(brain+0x60,output);put(output+0x10,native);put(brain+0x90,60.f);put(brain+0x100,Vec3{10,2,30});put(brain+0x130,Vec3{});
  auto read=[&](uint64_t address,void* destination,size_t count){
   if(address==module+0x8f2d478&&count==8){std::memcpy(destination,&type,8);return true;}
   if(address<base||address+count>base+bytes.size())return false;
   std::memcpy(destination,bytes.data()+address-base,count);return true;
  };
  Camera camera;camera.pos={10,2,30};camera.valid=true;
  world_features::FovReader fov;
  check(fov.sample(module,camera,69.5f,true,read)==60&&fov.automatic,"automatic FOV reads active matching Cinemachine brain");
  put(brain+0x90,35.f);check(fov.sample(module,camera,69.5f,true,read)==35,"automatic FOV follows aiming zoom immediately");
  put(brain+0x90,8.f);check(fov.sample(module,camera,69.5f,true,read)==8,"automatic FOV supports narrow scopes");
  put(brain+0x100,Vec3{500,2,30});check(fov.sample(module,camera,69.5f,true,read)==69.5f&&!fov.automatic,"unrelated brain falls back to configured FOV");
  check(fov.sample(module,camera,69.5f,false,read)==69.5f,"manual FOV switch remains available");
  put(brain+0x90,58.f);put(brain+0x100,Vec3{10,6,18});put(brain+0x130,Vec3{0,1,0});
  put(brain+0x10c,rotation_aim::Quaternion{});put(brain+0x13c,rotation_aim::Quaternion{});put(brain+0xa0,0.f);
  check(fov.sample(module,camera,69.5f,true,read)==58&&fov.finalCameraKnown&&fov.finalCamera.pos.y==7&&fov.finalCamera.pos.z==18,
    "vehicle follow camera uses corrected final position beyond two meters");
  put(brain+0xa0,90.f);
  check(fov.sample(module,camera,69.5f,true,read)==58&&fov.finalCameraKnown&&std::fabs(fov.finalCamera.right.y-1)<.001f,
    "final camera includes lens roll instead of assuming world up");
  put(brain+0xa0,0.f);
  check(fov.sample(module,camera,69.5f,false,read)==58&&fov.finalCameraKnown&&fov.finalCamera.fov==58&&
    fov.finalCamera.pos.y==7&&fov.finalCamera.pos.z==18,
    "rendered camera stays active even with manual FOV switch off");
  put(brain+0x100,Vec3{500,2,30});
  check(fov.sample(module,camera,69.5f,true,read)==69.5f&&!fov.finalCameraKnown&&!fov.rejection.empty(),
    "unrelated final camera is rejected with diagnostic reason");
  auto dictionary=[&](std::initializer_list<std::pair<uint64_t,uint64_t>> rows){
   auto object=alloc(64),items=alloc(32+24*rows.size());put(object+0x18,items);put(object+0x20,int(rows.size()));put(items+0x18,uint64_t(rows.size()));
   size_t index=0;for(auto row:rows){const auto entry=items+32+index++*24;put(entry,int(1));put(entry+8,row.first);put(entry+16,row.second);}return object;
  };
  auto listOf=[&](std::initializer_list<uint64_t> rows){
   auto object=alloc(32),items=alloc(32+8*rows.size());put(object+0x10,items);put(object+0x18,int(rows.size()));put(items+0x18,uint64_t(rows.size()));
   size_t index=0;for(auto item:rows)put(items+32+index++*8,item);return object;
  };
  auto primitive=[&]<class T>(T value){auto object=alloc(48);put(object+0x18,value);return object;};
  const auto world=alloc(1024),battle=alloc(1024),access=alloc(64),parties=alloc(48),group=alloc(64),otherGroup=alloc(64);
  put(battle+0x1b0,access);put(access+0x10,world);put(access+0x18,parties);put(parties+0x18,dictionary({{101,group},{102,group},{103,otherGroup}}));
  const auto membership=world_features::parties(battle,world,read);
  check(membership.size()==3&&world_features::sameParty(membership.at(101),membership.at(102))&&!world_features::sameParty(membership.at(101),membership.at(103)),"party reader uses actual current-group entity mapping");
  const auto vehicle=alloc(384),transform=alloc(128),velocity=alloc(32),seats=alloc(64),map=alloc(48),seat=alloc(64),seatKey=alloc(32),description=alloc(64);
  put(world+0x58,dictionary({{500,vehicle}}));put(vehicle+0x28,transform);
  put(transform+0x10,primitive(Vec3{10,2,40}));put(transform+0x18,primitive(rotation_aim::Quaternion{}));put(transform+0x2c,Vec3{});
  put(vehicle+0xa8,Vec3{});put(vehicle+0xb4,Vec3{2,1.5f,4});put(vehicle+0x60,velocity);put(velocity+0x10,primitive(Vec3{3,0,4}));
  put(vehicle+0x30,seats);put(seats+0x10,map);put(map+0x18,listOf({seat}));put(map+0x10,listOf({0}));
  put(seat+0x20,primitive(uint8_t(1)));put(seat+0x28,primitive(int(101)));
  put(seatKey+0x18,int(0));put(description+0x14,Vec3{-.5f,.4f,0});put(description+0x2c,uint8_t(1));
  put(seats+0x18,dictionary({{seatKey,description}}));
  const std::unordered_map<int,std::string> names={{101,"Driver fixture"}};
  auto records=world_features::vehicles(world,camera,read,names,true,300,{});
  check(records.size()==1&&records[0].boundsKnown&&std::fabs(records[0].distance-10)<.001f&&records[0].speedKnown&&std::fabs(records[0].speedKmh-18)<.001f,"vehicle reader reports real bounds distance and velocity in kmh");
  check(records.size()==1&&records[0].seats.size()==1&&records[0].seats[0].driverKnown&&records[0].seats[0].driver&&records[0].seats[0].name=="Driver fixture"&&records[0].seats[0].worldKnown,"driver occupant and seat anchor derive from replicated seat description");
  put(description+0x2c,uint8_t(0));records=world_features::vehicles(world,camera,read,names,true,300,{});
  check(records.size()==1&&!records[0].seats[0].driver,"passenger does not become driver from index or ownership");
  check(world_features::vehicles(world,camera,read,names,false,300,{}).empty(),"disabled vehicle ESP skips optional vehicle reads");
  check(world_features::vehicles(world,camera,read,names,false,1,{500}).size()==1,"occupied vehicle remains available for pose binding outside ESP range");
  auto original=values;values.checks[34].set(true);values.checks[58].set(true);values.checks[96].set(true);values.ranges[22]=300;
  panel.save("world-features-roundtrip.json");values.checks[34].set(false);values.checks[58].set(false);values.checks[96].set(false);
  check(panel.load("world-features-roundtrip.json")&&values.checks[34].enabled&&values.checks[58].enabled&&values.checks[96].enabled&&values.ranges[22]==300,"FOV party and vehicle controls persist in XYZ profiles");
  values=original;std::filesystem::remove("world-features-roundtrip.json");
 }
 {
  Runtime runtime;runtime.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,0};
  Visual actor;actor.headPos={0,1.7f,10};actor.rootPos={0,.9f,10};
  actor.top={960,440};actor.bottom={960,540};actor.width=40;actor.rotation={1,0,0,0,1,0,0,0,1};
  auto closeActor=runtime.convert(actor,1920,1080,0);
  actor.headPos.z=100;actor.rootPos.z=100;actor.top={960,530};actor.bottom={960,540};actor.width=4;
  auto distantActor=runtime.convert(actor,1920,1080,0);
  check(closeActor.headRadius<=5.5f&&distantActor.headRadius<1.f,"head circle scales with body and has no distant two-pixel floor");
  float hatLeft=INFINITY,hatRight=-INFINITY,hoopLeft=INFINITY,hoopRight=-INFINITY;
  for(auto point:closeActor.hat){hatLeft=std::min(hatLeft,point.x);hatRight=std::max(hatRight,point.x);}
  for(auto point:closeActor.hoop){hoopLeft=std::min(hoopLeft,point.x);hoopRight=std::max(hoopRight,point.x);}
  check(hatRight-hatLeft<55&&hoopRight-hoopLeft<65,"hat and hoop use compact world-space radii");
  rotation_aim::InputState input;rotation_aim::Angles angles{.1f,.5f,true,false};
  input.yaw=angles.yaw;input.pitch=angles.pitch;input.rotation=rotation_aim::compose(angles,0);
  Camera camera;camera.valid=true;camera.fov=60;rotation_aim::basis(input.rotation,camera);
  auto next=rotation_aim::prepare(input,camera,100,0,1080,1,1.f/60);
  const float expected=input.yaw+std::atan2(100.f,1080.f*.5f/std::tan(60.f*rotation_aim::radians*.5f));
  check(next&&std::fabs(next->yaw-expected)<.0001f,"native smooth one immediately applies geometric angle and validates radians with full quaternion");
  auto slow=rotation_aim::prepare(input,camera,100,0,1080,40,1.f/60);
  check(slow&&slow->yaw>input.yaw&&slow->yaw<next->yaw,"native high smooth remains gradual without acquisition delay");
  
  
  {
   const rotation_aim::Quaternion live{-0.0156122716f,0.9843205810f,-0.1298936754f,-0.1183081493f};
   const float liveRoll=0.0f,liveYaw=-9.1855401993f,livePitch=0.2624093592f;
   const float eyeX=0,eyeY=1.7f,eyeZ=0;
   auto aim=[&](float dx,float dy,float dz,float smooth){
    return rotation_aim::aimStep(liveRoll,liveYaw,livePitch,eyeX+dx*10,eyeY+dy*10,eyeZ+dz*10,
      eyeX,eyeY,eyeZ,eyeX,eyeY,eyeZ,smooth,1.f/60);
   };
   auto same=aim(-0.2288504541f,-0.2594082057f,-0.9382617474f,0);
   check(same&&std::fabs(same->yaw-liveYaw)<.002f&&std::fabs(same->pitch-livePitch)<.002f,"direct aim with zero smooth preserves already aligned live angles");
   const float qd=same?std::fabs(same->rotation.x-live.x)+std::fabs(same->rotation.y-live.y)+
     std::fabs(same->rotation.z-live.z)+std::fabs(same->rotation.w-live.w):9.f;
   const float qn=same?std::fabs(same->rotation.x+live.x)+std::fabs(same->rotation.y+live.y)+
     std::fabs(same->rotation.z+live.z)+std::fabs(same->rotation.w+live.w):9.f;
   check(std::min(qd,qn)<.01f,"direct aim keeps the live Unity ZXY quaternion coherent");
   auto right=aim(1.f,0.f,0.f,0);
   auto partial=aim(1.f,0.f,0.f,40);
   const float quarter=std::atan2(1.f,0.f);
   check(right&&std::fabs(std::remainder(right->yaw-quarter,2.f*3.14159265358979323846f))<.002f,
     "direct aim turns to +X in radians");
   const float fullDelta=right?std::remainder(right->yaw-liveYaw,2.f*3.14159265358979323846f):0.f;
   const float partDelta=partial?std::remainder(partial->yaw-liveYaw,2.f*3.14159265358979323846f):0.f;
   check(partial&&std::fabs(partDelta)>.01f&&std::fabs(partDelta)<std::fabs(fullDelta)*.5f&&
     partDelta*fullDelta>0.f,"direct aim smooth 40 moves gradually toward the target without delay");
   auto up=aim(0.f,.5f,.8660254f,0);
   check(up&&up->pitch<0.f&&std::fabs(up->pitch+.5235988f)<.002f,"direct aim uses positive-down pitch radians");
   check(!aim(0,0,0,1),"direct aim rejects zero direction");
   auto snap=aim(1.f,0.f,0.f,1);
   check(snap&&std::fabs(std::remainder(snap->yaw-quarter,2.f*3.14159265358979323846f))<.0001f,
     "direct aim smooth 1 snaps fully without residual jitter");
   auto hold=aim(-.22885f,-.25941f,-.93827f,0);
   check(hold&&hold->yaw==liveYaw&&hold->pitch==livePitch,"direct aim dead zone keeps aligned view untouched");
   
   const float offsetLocal[3]={.45f,.35f,-2.6f};
   const rotation_aim::Angles start{liveYaw,livePitch,true,false};
   const auto startQ=rotation_aim::compose(start,liveRoll);
   float offsetWorld[3];rotation_aim::rotateVector(startQ,offsetLocal,offsetWorld,false);
   const float camX=eyeX+offsetWorld[0],camY=eyeY+offsetWorld[1],camZ=eyeZ+offsetWorld[2];
   const float targetX=8.3f,targetY=2.1f,targetZ=14.7f;
   auto solved=rotation_aim::aimStep(liveRoll,liveYaw,livePitch,targetX,targetY,targetZ,
     eyeX,eyeY,eyeZ,camX,camY,camZ,0,1.f/60);
   bool aligned=false;
   if(solved){
    const rotation_aim::Angles result{solved->yaw,solved->pitch,true,false};
    const auto rq=rotation_aim::compose(result,liveRoll);
    float rw[3];rotation_aim::rotateVector(rq,offsetLocal,rw,false);
    const float px=eyeX+rw[0],py=eyeY+rw[1],pz=eyeZ+rw[2];
    const float dx=targetX-px,dy=targetY-py,dz=targetZ-pz,len=std::sqrt(dx*dx+dy*dy+dz*dz);
    float fw[3]={2*(rq.x*rq.z+rq.w*rq.y),2*(rq.y*rq.z-rq.w*rq.x),1-2*(rq.x*rq.x+rq.y*rq.y)};
    const float dot=(fw[0]*dx+fw[1]*dy+fw[2]*dz)/len;
    aligned=dot>.99999f;
   }
   check(aligned,"orbit-compensated aim points the moving third-person camera ray at the target");
  }
 }
 {
  std::vector<unsigned char> bytes(65536);uint64_t used=256;constexpr uint64_t base=0x200000;
  auto make=[&](size_t count){auto result=base+used;used+=(count+15)&~size_t(15);return result;};
  auto put=[&]<class T>(uint64_t address,T value){std::memcpy(bytes.data()+address-base,&value,sizeof(value));};
  auto read=[&](uint64_t address,void* destination,size_t count){
   if(address<base||address+count>base+bytes.size())return false;
   std::memcpy(destination,bytes.data()+address-base,count);return true;
  };
  auto primitive=[&](float value){auto data=make(48);put(data+0x18,value);return data;};
  auto inlineTransform=make(48),wrappedTransform=make(64);
  put(inlineTransform+0x10,Vec3{12,4,23});put(inlineTransform+0x20,.7f);
  put(wrappedTransform+0x10,primitive(14.f));put(wrappedTransform+0x18,primitive(5.f));put(wrappedTransform+0x20,primitive(28.f));put(wrappedTransform+0x30,primitive(1.f));
  auto direct=actor_sources::transform(inlineTransform,read),wrapped=actor_sources::transform(wrappedTransform,read);
  check(direct&&direct->first.x==12&&direct->first.y==4&&direct->second==.7f,"inline CharacterTransform uses actual float fields");
  check(wrapped&&wrapped->first.x==14&&wrapped->first.y==5&&wrapped->first.z==28&&wrapped->second==1,"wrapped TransformModel never projects pointer bytes as coordinates");
  auto dictionary=[&](std::initializer_list<std::pair<int,uint64_t>> entries){
   const auto object=make(64),array=make(32+24*entries.size());put(object+0x18,array);put(object+0x20,int(entries.size()));put(array+0x18,uint64_t(entries.size()));
   size_t n=0;for(auto entry:entries){auto row=array+32+24*n++;put(row,int(1));put(row+8,entry.first);put(row+16,entry.second);}return object;
  };
  auto world=make(64),entities=make(256),characterClass=make(32),entityClass=make(32),localClass=make(32);
  auto first=make(128),remoteServer=make(128),remoteVisual=make(128),localEntity=make(64),remoteEntity=make(80),client=make(128);
  put(first,characterClass);put(remoteServer,characterClass);put(remoteVisual,characterClass);
  put(localEntity,localClass);put(localEntity+0x20,first);put(entities+0x88,localEntity);
  put(remoteEntity,entityClass);put(remoteEntity+0x20,remoteVisual);put(remoteEntity+0x28,remoteServer);put(remoteEntity+0x30,client);
  put(world+0x18,dictionary({{1,first}}));put(entities+0x50,dictionary({{1,localEntity},{2,remoteEntity}}));
  auto actors=actor_sources::collect(entities,world,characterClass,entityClass,read);
  check(actors.size()==2&&actors[1].id==2&&actors[1].model==remoteVisual&&actors[1].server==remoteServer&&actors[1].client==client,
    "nearby client actor absent from server dictionary is retained with visual and server sources separated");
  put(world+0x18,dictionary({{1,first},{2,remoteServer}}));actors=actor_sources::collect(entities,world,characterClass,entityClass,read);
  check(actors.size()==2&&actors[1].model==remoteVisual,"server and simulated actor merge by entity id without duplicate ghost");
 }
 auto actor=xyz::previewActor({20,60},{280,406},1);auto state=values;
 {
  auto boxes=values;boxes.checks[0].set(true);boxes.checks[5].set(false);
  for(int k=17;k<=20;k++)boxes.checks[k].set(false);
  auto renderBoxes=[&](){
   ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
   auto result=xyz::renderActor(ImGui::GetBackgroundDrawList(),ImGui::GetIO().Fonts->Fonts[1],actor,boxes,1);
   ImGui::Render();return result;
  };
  auto off=renderBoxes();
  check(!off.parts[10]&&!off.parts[11]&&!off.parts[12]&&!off.parts[13],"all box switches off draws no box style");
  boxes.checks[20].set(true);auto corner=renderBoxes();
  check(corner.parts[13]&&!corner.parts[10],"corner box is independent from complete 2D box");
  boxes.checks[20].set(false);boxes.checks[17].set(true);auto full=renderBoxes();
  check(full.parts[10]&&!full.parts[13],"complete 2D box can toggle without corner box");
 }
 auto count=[&](const xyz::EspActor& a,const xyz::DisplayState& s){
  ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
  auto m=xyz::renderActor(ImGui::GetBackgroundDrawList(),ImGui::GetIO().Fonts->Fonts[1],a,s,1);
  ImGui::Render();return m.actors;
 };
 state.checks[0].set(false);check(!count(actor,state),"ESP master switch");
 state.checks[0].set(true);state.checks[1].set(false);actor.local=true;
 check(!count(actor,state),"self filter");actor.local=false;
 actor.npc=true;state.checks[2].set(false);check(!count(actor,state),"NPC filter");
 state.checks[2].set(true);check(!count(actor,state),"NPC remains excluded even with obsolete inclusion flag");actor.npc=false;
 {
  auto original=values;
  values.checks[2].set(true);values.checks[33].set(true);
  panel.save("npc-disabled-roundtrip.json");
  check(panel.load("npc-disabled-roundtrip.json")&&!values.checks[2].enabled&&!values.checks[33].enabled,
        "legacy profiles cannot enable NPCs");
  values=original;std::filesystem::remove("npc-disabled-roundtrip.json");
 }
 actor.hp=0;state.checks[3].set(false);check(!count(actor,state),"dead filter");
 state.checks[3].set(true);check(count(actor,state),"dead inclusion");actor.hp=100;
 actor.distance=5001;check(!count(actor,state),"maximum distance");
 actor.distance=20;actor.visible=false;state.checks[5].set(true);check(!count(actor,state),"occluded sample filter");
 actor.visible=true;check(count(actor,state),"visible sample inclusion");
 {
  auto clean=state;for(int k=7;k<26;k++)clean.checks[k].set(false);
  clean.checks[7].set(true);clean.checks[27].set(false);clean.checks[28].set(false);
  clean.checks[5].set(false);
  ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
  auto dl=ImGui::GetBackgroundDrawList();
  xyz::renderActor(dl,ImGui::GetIO().Fonts->Fonts[1],actor,clean,1);
  int blacks=0;
  for(auto& v:dl->VtxBuffer)if((v.col>>24)>40&&(v.col&0xffffff)==0)blacks++;
  check(blacks==0,"clean skeleton has no black outline");
  ImGui::Render();
 }
 {
  Runtime rr;
  rr.snapshotAgeMs=251;check(!rr.snapshotFresh(),"stale reader snapshot blocks aim");
  rr.snapshotAgeMs=5;check(rr.snapshotFresh(),"fresh reader snapshot accepted immediately");
  rr.matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,1,0};
  Visual v;v.id=1;v.name="RR fixture";v.distance=10;v.hp=100;v.maxHp=100;
  v.headPos={0,1.75f,10};v.rootPos={0,.9f,10};v.top={960,440};v.bottom={960,540};v.width=40;
  v.rotation={1,0,0,0,1,0,0,0,1};
  rr.trails[1].push_back({{-1,.9f,10},0});rr.trails[1].push_back({{0,.9f,10},1});
  auto converted=rr.convert(v,1920,1080,1);
  check(converted.distance==10,"RR distances remain meters");
  check(converted.hat.size()==40&&converted.hoop.size()==40&&converted.box3d,"RR actor projects hat ring and oriented box");
  check(converted.trail.size()==2&&converted.hatTip.y<converted.hat.front().y,"RR movement trail and cone geometry");
  {
   Visual seated=v;seated.inVehicle=true;seated.poseValid=true;
   seated.rootPos={0,.5f,10};seated.headPos={0,1.1f,10};
   
   
   const Vec3 joints[]={{0,1.1f,10},{0,.9f,10},{0,.8f,10},{0,.5f,10},
    {-.2f,.65f,10.2f},{.2f,.65f,10.2f},{-.15f,.2f,10.45f},{.15f,.2f,10.45f}};
   for(int j=0;j<20;j++){seated.world[j]=joints[j%8];seated.hasWorld[j]=true;}
   seated.hasLookDirection=true;seated.lookDirection={0,-.6f,.8f};
   auto pose=rr.convert(seated,1920,1080,1);
   auto oldTop=project(seated.rootPos+Vec3{0,.95f,0},rr.matrix,1920,1080);
   float high=INFINITY;for(auto corner:pose.corners)high=std::min(high,corner.y);
   check(pose.box3d&&oldTop&&high>oldTop->y,"seated 3D box follows animated height instead of standing dimensions");
   check(pose.look.y>pose.head.y,"look ray follows actual downward pitch");
   seated.hasLookDirection=false;
   auto unknown=rr.convert(seated,1920,1080,1);
   check(unknown.look.x==unknown.head.x&&unknown.look.y==unknown.head.y,"unknown gaze does not invent yaw-only line");
   seated.poseValid=false;
   check(!rr.convert(seated,1920,1080,1).box3d,"missing occupant pose does not draw standing box on vehicle pivot");
  }
  rr.latest.stamp=GetTickCount64();rr.latest.width=1920;rr.latest.height=1080;
  rr.latest.actors={v};rr.latest.matrix=rr.matrix;
  rr.consumeSnapshot(1920,1080);
  check(rr.actors.size()==1,"completed reader data consumed without a bind delay");
  auto aimConfig=values;aimConfig.checks[0].set(true);aimConfig.checks[32].set(false);aimConfig.ranges[0]=600;aimConfig.ranges[1]=1500;
  ImGui::GetIO().DeltaTime=1.f/60;ImGui_ImplDX11_NewFrame();ImGui::NewFrame();
  rr.draw(aimConfig,ImGui::GetIO().Fonts->Fonts[1],1920,1080,1,1.f/60,false);ImGui::Render();
  check(rr.aimState.target==1&&rr.aimState.inputCalls==0,"target selected on first rendered frame without sending input");
  rr.latest.stamp=GetTickCount64()-500;rr.consumeSnapshot(1920,1080);
  check(rr.actors.empty(),"stale snapshots cannot draw displaced actors");
  rr.latest.stamp=GetTickCount64();rr.consumeSnapshot(1280,720);
  check(rr.actors.empty(),"viewport change rejects old projection matrix");

 }
 for(float scale:{.65f,1.f,1.5f}){
  bool ok=t.init(scale);for(int tab=0;tab<xyz::PageCount&&ok;tab++){panel.select(tab,true);t.advance(true);ok=panel.verified(19)&&ImGui::GetDrawData()->TotalVtxCount>500;}
  check(ok,"layout scale "+std::to_string(scale));
 }
 std::array<float,16> matrix={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
 auto center=project({0,0,0},matrix,1920,1080);
 check(center&&center->x==960&&center->y==540,"world projection");
 check(!project({NAN,0,0},matrix,1920,1080),"invalid world coordinates");
 out<<"Failures: "<<fail<<"\n";return fail?85:0;
}
}

