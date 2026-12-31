#pragma once


namespace review {
inline bool readerFixture(){
 namespace sdk=robrun::sdk::resolvido;
 struct Arena {
  void* slots=VirtualAlloc(nullptr,0x9000000,MEM_RESERVE,PAGE_NOACCESS);
  char* objects=static_cast<char*>(VirtualAlloc(nullptr,0x10000,MEM_RESERVE|MEM_COMMIT,PAGE_READWRITE));
  size_t used=0;
  ~Arena(){if(slots)VirtualFree(slots,0,MEM_RELEASE);if(objects)VirtualFree(objects,0,MEM_RELEASE);}
  uint64_t make(size_t n){if(!objects||used+n+16>=0x10000)return 0;auto p=reinterpret_cast<uint64_t>(objects+used);used+=(n+15)&~size_t(15);return p;}
  bool type(uint64_t rva,uint64_t value){
   auto p=reinterpret_cast<uint64_t>(slots)+rva;
   if(!slots||!VirtualAlloc(reinterpret_cast<void*>(p&~uint64_t(4095)),4096,MEM_COMMIT,PAGE_READWRITE))return false;
   std::memcpy(reinterpret_cast<void*>(p),&value,8);return true;
  }
 } arena;
 if(!arena.slots||!arena.objects)return false;
 auto put=[]<class T>(uint64_t address,const T& value){std::memcpy(reinterpret_cast<void*>(address),&value,sizeof(T));};
 auto klass=[&](uint64_t rva){auto k=arena.make(0x100);return arena.type(rva,k)?k:0;};
 auto kb=klass(sdk::BattleModel::TypeInfo),kc=klass(sdk::BattleCharacterModel::TypeInfo);
 auto ke=klass(sdk::BattleEntitiesModel::TypeInfo),kw=klass(sdk::WorldEntitiesModel::TypeInfo);
 auto kcam=klass(sdk::BattleCameraModel::TypeInfo),kh=klass(sdk::HealthModel::TypeInfo);
 if(!kb||!kc||!ke||!kw||!kcam||!kh)return false;
 auto battle=arena.make(0x700),entities=arena.make(0x100),world=arena.make(0x900),camera=arena.make(0x100),input=arena.make(0x40);
 put(battle,kb);put(entities,ke);put(world,kw);put(camera,kcam);
 put(battle+sdk::BattleModel::_BattleEntitiesModel_k__BackingField,entities);
 put(battle+sdk::BattleModel::_BattleCameraModel_k__BackingField,camera);
 put(battle+sdk::BattleModel::_BattleInputModel_k__BackingField,input);
 put(entities+sdk::BattleEntitiesModel::_worldEntitiesModel,world);
 put(camera+sdk::BattleCameraModel::_Position_k__BackingField,Vec3{0,1,0});
 put(camera+sdk::BattleCameraModel::_Orientation_k__BackingField,rotation_aim::Quaternion{});
 put(camera+sdk::BattleCameraModel::_Forward_k__BackingField,Vec3{0,0,1});
 put(camera+sdk::BattleCameraModel::_Right_k__BackingField,Vec3{1,0,0});
 put(camera+sdk::BattleCameraModel::_Up_k__BackingField,Vec3{0,1,0});
 auto dictionary=arena.make(0x40),array=arena.make(0x800);
 put(world+sdk::WorldEntitiesModel::_battleCharacters,dictionary);
 put(dictionary+0x18,array);put(dictionary+0x20,int32_t(70));put(array+0x18,uint64_t(70));
 for(int n=4;n<70;n++)put(array+0x20+n*0x18,int32_t(-1));
 
 
 auto slots=arena.make(0x40),slotDict=arena.make(0x40),slotEntries=arena.make(0x60);
 auto slot=arena.make(0x30),slotData=arena.make(0x50);
 put(battle+0x4c0,slots);put(slots+0x10,slotDict);put(slotDict+0x18,slotEntries);
 put(slotDict+0x20,int32_t(1));put(slotEntries+0x18,uint64_t(1));
 put(slotEntries+0x20,int32_t(1));put(slotEntries+0x30,slot);
 auto slotId=arena.make(0x30),slotPublicId=arena.make(0x30);
 put(slot+0x10,slotData);put(slotData+0x20,slotId);put(slotId+0x18,int32_t(101));
 put(slotData+0x28,slotPublicId);put(slotPublicId+0x18,int64_t(76561198000000000ULL));
 auto playerClass=arena.make(0x30),models=arena.make(0x40),modelEntries=arena.make(0x80);
 put(entities+0x50,models);put(models+0x18,modelEntries);put(models+0x20,int32_t(2));put(modelEntries+0x18,uint64_t(2));
 auto npcDictionary=arena.make(0x40),npcEntries=arena.make(0x60),npcModel=arena.make(0x30),npcClass=arena.make(0x30);
 put(world+0x120,npcDictionary);put(npcDictionary+0x18,npcEntries);
 put(npcDictionary+0x20,int32_t(1));put(npcEntries+0x18,uint64_t(1));
 put(npcEntries+0x20,int32_t(1));put(npcEntries+0x28,int32_t(103));put(npcEntries+0x30,npcModel);put(npcModel,npcClass);
 for(int n=0;n<4;n++){
  auto character=arena.make(0x400),transform=arena.make(0x40),data=arena.make(0x60);
  auto privateModel=arena.make(0x320),health=arena.make(0x40),amount=arena.make(0x30);
  auto nickname=arena.make(0x30),nicknameData=arena.make(0x30),nicknameString=arena.make(0x40);
  put(character,kc);put(health,kh);
  put(character+0x38,int32_t(100+n));
  if(n<2){
   auto entity=arena.make(0x40);put(entity,playerClass);put(entity+0x20,character);put(entity+0x28,int64_t(12345+n));
   put(modelEntries+0x20+n*0x18,int32_t(n+1));put(modelEntries+0x28+n*0x18,int32_t(100+n));put(modelEntries+0x30+n*0x18,entity);
   if(n==0)put(entities+0x88,entity);
  }
  put(character+sdk::BattleCharacterModel::_Transform_k__BackingField,transform);
  put(character+sdk::BattleCharacterModel::_Data_k__BackingField,data);
  auto common=arena.make(0x100),roleData=arena.make(0x30),roleDescription=arena.make(0x30),roleString=arena.make(0x40);
  put(data+0x20,common);put(common+0x20,roleData);put(roleData+0x18,roleDescription);put(roleDescription+0x10,roleString);
  const wchar_t* roles[]={L"cop",L"robber",L"citizen",L"cop"};
  const int roleLength=int(wcslen(roles[n]));put(roleString+0x10,roleLength);
  std::memcpy(reinterpret_cast<void*>(roleString+0x14),roles[n],size_t(roleLength)*2);
  put(character+sdk::BattleCharacterModel::_PrivateModel_k__BackingField,privateModel);
  put(privateModel+sdk::BattleCharacterPrivateModel::_Health_k__BackingField,health);
  put(health+sdk::HealthModel::_health,amount);put(amount+0x18,int32_t(90+n));
  put(health+sdk::HealthModel::_maxAmount,int32_t(125));
  put(transform+0x10,Vec3{float(n*3),0,10});
  if(n!=2)put(character+sdk::BattleCharacterModel::_Nickname_k__BackingField,nickname);
  put(nickname+0x10,nicknameData);put(nicknameData+0x18,nicknameString);
  put(nicknameString+0x10,int32_t(7));const wchar_t name[]=L"Fixture";
  std::memcpy(reinterpret_cast<void*>(nicknameString+0x14),name,14);
  auto publicData=arena.make(0x60);put(data+0x30,publicData);put(publicData+0x48,nicknameData);
  if(n==1){
   auto deadModel=arena.make(0x30),deadData=arena.make(0x30);
   put(character+sdk::BattleCharacterModel::_IsDead_k__BackingField,deadModel);
   put(deadModel+0x10,deadData);put(deadData+0x18,uint8_t(0));
   put(deadModel+0x18,uint8_t(1)); 
  }
  if(n==0)put(character+sdk::BattleCharacterModel::_PlayerBattleModel_k__BackingField,arena.make(0x30));
  auto entry=array+0x20+n*0x18;
  put(entry,int32_t(n+1));put(entry+8,int32_t(100+n));put(entry+0x10,character);
 }
 auto previousPid=g_pid;auto previousBase=g_gameAssemblyBase;
 g_pid=GetCurrentProcessId();g_gameAssemblyBase=reinterpret_cast<uint64_t>(arena.slots);
 bool ok=reader_attach(g_pid);
 if(ok){
  Game game;game.kBattle=kb;game.kChar=kc;game.battle=battle;
  ok=game.refresh()&&game.update_camera(69.5f);
  std::vector<PlayerInfo> players;if(ok)game.collect_players(players);
  ok=ok&&game.world==world&&game.cam.pos.y==1&&game.cam.fov==69.5f&&players.size()==3;
  if(ok)ok=players[0].name==L"Fixture"&&players[0].local&&players[0].hasHealth&&players[0].health==90&&
            players[0].maxHealth==125&&!players[1].local&&players[1].health==91&&
            players[0].isPlayer&&players[1].isPlayer&&!players[2].isPlayer&&!players[2].npc&&
            players[2].id==102&&game.dbgUnknownActors==1&&game.dbgNpcExcluded==1&&game.dbgRosterPlayers==2&&
            players[0].roleKind==2&&players[1].roleKind==1&&players[2].roleKind==3&&
            players[2].name==L"Fixture"&&!players[1].dead;
 }
 reader_close();g_pid=previousPid;g_gameAssemblyBase=previousBase;
 return ok;
}
}
