#pragma once


#include <cstdint>
#include <vector>
#include <unordered_set>
#include <cstring>

namespace player_identity {
inline bool pointer(uint64_t value){return value>=0x10000&&value<0x0000800000000000ULL;}
struct Roster {std::unordered_set<int> entities,npcs;std::unordered_set<uint64_t> actors;bool readable=false;};
enum class Kind { Unknown, Player, Npc };
template<class Read>
Roster roster(uint64_t battle,Read read){
    auto u64=[&](uint64_t address){uint64_t value=0;read(address,&value,sizeof(value));return value;};
    auto i32=[&](uint64_t address){int32_t value=-1;read(address,&value,sizeof(value));return value;};
    Roster result;
    const uint64_t slots=u64(battle+0x4c0),dictionary=pointer(slots)?u64(slots+0x10):0;
    if(!pointer(dictionary))return result;
    const uint64_t array=u64(dictionary+0x18);const int count=i32(dictionary+0x20);
    if(!pointer(array)||count<0||count>4096)return result;
    const uint64_t capacity=u64(array+0x18);
    if(capacity>4096||uint64_t(count)>capacity)return result;
    std::vector<unsigned char> entries(size_t(count)*0x18);
    if(!entries.empty()&&!read(array+0x20,entries.data(),entries.size()))return result;
    result.readable=true;
    for(int index=0;index<count;index++){
        const auto* entry=entries.data()+size_t(index)*0x18;
        int32_t hash=-1;uint64_t slot=0;
        std::memcpy(&hash,entry,4);std::memcpy(&slot,entry+0x10,8);
        if(hash<0||!pointer(slot))continue;
        const uint64_t data=u64(slot+0x10);
        if(!pointer(data))continue;
        const uint64_t entity=u64(data+0x20),publicId=u64(data+0x28),eos=u64(data+0x38);
        if(!pointer(entity))continue;
        const int id=i32(entity+0x18);
        const int64_t account=pointer(publicId)?int64_t(u64(publicId+0x18)):0;
        const uint64_t eosString=pointer(eos)?u64(eos+0x18):0;
        const int eosLength=pointer(eosString)?i32(eosString+0x10):0;
        if(id>=0&&id<10000000&&(account>0||(eosLength>0&&eosLength<=128)))result.entities.insert(id);
    }
    return result;
}
template<class Read>
void entity_models(uint64_t entities,Roster& roster,Read read){
    auto u64=[&](uint64_t address){uint64_t value=0;read(address,&value,sizeof(value));return value;};
    auto i32=[&](uint64_t address){int32_t value=-1;read(address,&value,sizeof(value));return value;};
    const uint64_t localEntity=u64(entities+0x88),playerClass=pointer(localEntity)?u64(localEntity):0;
    if(!pointer(playerClass))return;
    auto include=[&](uint64_t model){
        unsigned char header[0x30]{};
        if(!pointer(model)||!read(model,header,sizeof(header)))return;
        uint64_t type=0,server=0;int64_t publicId=0;
        std::memcpy(&type,header,8);std::memcpy(&server,header+0x20,8);std::memcpy(&publicId,header+0x28,8);
        if(type!=playerClass||!pointer(server)||publicId<=0)return;
        roster.actors.insert(server);
        const int id=i32(server+0x38);
        if(id>=0&&id<10000000)roster.entities.insert(id);
    };
    include(localEntity);
    const uint64_t dictionary=u64(entities+0x50);
    if(!pointer(dictionary))return;
    const int count=i32(dictionary+0x20);const uint64_t array=u64(dictionary+0x18);
    if(count<0||count>4096||!pointer(array))return;
    const uint64_t capacity=u64(array+0x18);
    if(capacity>4096||capacity<uint64_t(count))return;
    std::vector<unsigned char> entries(size_t(count)*0x18);
    if(!entries.empty()&&!read(array+0x20,entries.data(),entries.size()))return;
    for(int index=0;index<count;index++){
        const auto* entry=entries.data()+size_t(index)*0x18;
        int32_t hash=-1;uint64_t model=0;
        std::memcpy(&hash,entry,4);std::memcpy(&model,entry+0x10,8);
        if(hash>=0)include(model);
    }
}
inline bool confirmed(int entity,bool playerModel,const Roster& roster,uint64_t actor=0){
    return playerModel||roster.entities.contains(entity)||(actor&&roster.actors.contains(actor));
}
template<class Read>
void npc_models(uint64_t world,Roster& roster,Read read){
    auto u64=[&](uint64_t address){uint64_t value=0;read(address,&value,sizeof(value));return value;};
    auto i32=[&](uint64_t address){int32_t value=-1;read(address,&value,sizeof(value));return value;};
    
    
    for(const uint64_t offset:{0x120ULL,0x3d0ULL}){
        const uint64_t dictionary=u64(world+offset);
        if(!pointer(dictionary))continue;
        const uint64_t array=u64(dictionary+0x18);const int count=i32(dictionary+0x20);
        if(count<0||count>4096||!pointer(array))continue;
        const uint64_t capacity=u64(array+0x18);
        if(capacity>4096||capacity<uint64_t(count))continue;
        std::vector<unsigned char> entries(size_t(count)*0x18);
        if(!entries.empty()&&!read(array+0x20,entries.data(),entries.size()))continue;
        for(int index=0;index<count;index++){
            const auto* entry=entries.data()+size_t(index)*0x18;
            int32_t hash=-1,key=-1;uint64_t value=0;
            std::memcpy(&hash,entry,4);std::memcpy(&key,entry+8,4);std::memcpy(&value,entry+0x10,8);
            if(hash>=0&&key>=0&&key<10000000&&pointer(value)&&pointer(u64(value)))roster.npcs.insert(key);
        }
    }
}
inline Kind classify(int entity,bool playerModel,const Roster& roster,uint64_t actor=0){
    if(confirmed(entity,playerModel,roster,actor))return Kind::Player;
    return roster.npcs.contains(entity)?Kind::Npc:Kind::Unknown;
}
inline bool eligible(Kind kind){return kind!=Kind::Npc;}
}
