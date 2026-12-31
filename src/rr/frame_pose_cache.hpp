#pragma once
#include <array>
#include <cstddef>
#include <cstdint>



class FramePoseCache {
public:
    struct Node { float trs[12]{}; int parent=-1; };
    void begin_frame() {
        if (++epoch_==0) { for (auto& entry : entries_) entry.epoch=0; epoch_=1; }
        reads=hits=0;
    }
    template<class Read>
    bool get(uint64_t matrices,uint64_t parents,int index,Node& out,Read read) {
        if (!matrices || !parents || index<0 || index>500000) return false;
        const uint64_t address=matrices+uint64_t(index)*48;
        const std::size_t slot=std::size_t(((address>>4)^(parents>>4))*11400714819323198485ull)&(entries_.size()-1);
        auto fetch=[&](Node& value) {
            ++reads;
            if (!read(address,value.trs,sizeof(value.trs))) return false;
            ++reads;
            return read(parents+uint64_t(index)*4,&value.parent,sizeof(value.parent));
        };
        
        for (std::size_t probe=0;probe<8;++probe) {
            auto& entry=entries_[(slot+probe)&(entries_.size()-1)];
            if (entry.epoch==epoch_ && entry.address==address && entry.parents==parents) {
                out=entry.node; ++hits; return true;
            }
            if (entry.epoch!=epoch_) {
                Node value;
                if (!fetch(value)) return false;
                entry.address=address; entry.parents=parents; entry.node=value; entry.epoch=epoch_;
                out=value; return true;
            }
        }
        
        return fetch(out);
    }
    unsigned reads=0,hits=0;
private:
    struct Entry { uint64_t address=0,parents=0; Node node{}; uint32_t epoch=0; };
    std::array<Entry,2048> entries_{};
    uint32_t epoch_=0;
};
