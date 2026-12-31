#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <cstdint>
#include <string>







class KprlDriver {
public:
    ~KprlDriver();

    void shutdown(bool forceRemove = true);

    bool openDevice(std::wstring& err);
    void closeDevice();

    
    bool read(uint32_t pid, uint64_t src, void* dst, uint32_t size) const;

    
    bool write(uint32_t pid, uint64_t addr, const void* src, uint32_t size) const;

    
    bool ioctl(DWORD code, const void* in, DWORD inSize, void* out, DWORD outSize) const;

    
    bool get_peb(uint32_t pid, uint64_t& peb) const;

    bool deviceOpen() const { return dev_ != INVALID_HANDLE_VALUE; }

private:
    HANDLE dev_ = INVALID_HANDLE_VALUE;
};
