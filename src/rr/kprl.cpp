#include "kprl.hpp"
#include "drvmap.hpp"
#include <cstdio>
#include <cstring>
#include <vector>

static constexpr DWORD RR_IOCTL_READ   = 0x00220000;
static constexpr DWORD RR_IOCTL_WRITE  = 0x00220004;
static constexpr DWORD RR_IOCTL_GETPEB = 0x00220008;
static constexpr DWORD RR_IOCTL_HIDE   = 0x0022000C;

#pragma pack(push, 1)
struct RrReq {
    uint32_t pid;
    uint32_t size;
    uint64_t addr;
};
#pragma pack(pop)
static_assert(sizeof(RrReq) == 16, "RrReq must be 16 bytes");

static std::wstring format_winerr(DWORD code) {
    wchar_t* buf = nullptr;
    DWORD n = FormatMessageW(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS,
                             nullptr, code, MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPWSTR)&buf, 0, nullptr);
    std::wstring s;
    if (n && buf) {
        s.assign(buf, n);
        while (!s.empty() && (s.back() == L'\r' || s.back() == L'\n' || s.back() == L' ')) s.pop_back();
    }
    LocalFree(buf);
    wchar_t num[48];
    swprintf_s(num, 48, L"%lu", code);
    if (!s.empty()) s += L" ";
    s += L"(";
    s += num;
    s += L")";
    return s;
}

KprlDriver::~KprlDriver() { closeDevice(); }

bool KprlDriver::read(uint32_t pid, uint64_t src, void* dst, uint32_t size) const {
    if (dev_ == INVALID_HANDLE_VALUE || !pid || !src || !dst || !size) return false;
    RrReq req{ pid, size, src };
    std::vector<uint8_t> out(size);
    DWORD ret = 0;
    BOOL ok = DeviceIoControl(dev_, RR_IOCTL_READ, &req, sizeof(req), out.data(), size, &ret, nullptr);
    if (!ok || ret != size) return false;
    std::memcpy(dst, out.data(), size);
    return true;
}

bool KprlDriver::write(uint32_t pid, uint64_t addr, const void* src, uint32_t size) const {
    if (dev_ == INVALID_HANDLE_VALUE || !pid || !addr || !src || !size) return false;
    std::vector<uint8_t> in(sizeof(RrReq) + size);
    RrReq req{ pid, size, addr };
    std::memcpy(in.data(), &req, sizeof(req));
    std::memcpy(in.data() + sizeof(req), src, size);
    DWORD ret = 0;
    return DeviceIoControl(dev_, RR_IOCTL_WRITE, in.data(), static_cast<DWORD>(in.size()), nullptr, 0, &ret, nullptr) != FALSE;
}

bool KprlDriver::ioctl(DWORD code, const void* in, DWORD inSize, void* out, DWORD outSize) const {
    if (dev_ == INVALID_HANDLE_VALUE) return false;
    DWORD ret = 0;
    return DeviceIoControl(dev_, code, const_cast<void*>(in), inSize, out, outSize, &ret, nullptr) != FALSE;
}

bool KprlDriver::get_peb(uint32_t pid, uint64_t& peb) const {
    peb = 0;
    if (dev_ == INVALID_HANDLE_VALUE || !pid) return false;
    uint64_t out = 0;
    DWORD ret = 0;
    if (!DeviceIoControl(dev_, RR_IOCTL_GETPEB, &pid, sizeof(pid), &out, sizeof(out), &ret, nullptr)) return false;
    if (ret != sizeof(out) || !out) return false;
    peb = out;
    return true;
}

void KprlDriver::closeDevice() {
    if (dev_ != INVALID_HANDLE_VALUE) {
        CloseHandle(dev_);
        dev_ = INVALID_HANDLE_VALUE;
    }
}

bool KprlDriver::openDevice(std::wstring& err) {
    closeDevice();
    const std::wstring& name = rr::device_name();
    if (name.empty()) {
        err = L"driver device name unavailable";
        return false;
    }
    const std::wstring path = L"\\\\.\\" + name;
    dev_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr, OPEN_EXISTING,
        FILE_ATTRIBUTE_NORMAL, nullptr);
    if (dev_ == INVALID_HANDLE_VALUE) {
        err = L"CreateFile(driver device) failed: " + format_winerr(GetLastError());
        return false;
    }
    
    
    DWORD ret = 0;
    DeviceIoControl(dev_, RR_IOCTL_HIDE, nullptr, 0, nullptr, 0, &ret, nullptr);
    return true;
}

void KprlDriver::shutdown(bool) { closeDevice(); }
