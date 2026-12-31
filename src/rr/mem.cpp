#include "mem.hpp"
#include <tlhelp32.h>
#include <algorithm>
#include <cwchar>
#include <cstring>

KprlDriver g_driver;
uint32_t g_pid = 0;
uint64_t g_gameBase = 0;
uint64_t g_gameAssemblyBase = 0;

static HANDLE readHandle=nullptr;
static uint32_t readPid=0;
void reader_close(){if(readHandle)CloseHandle(readHandle);readHandle=nullptr;readPid=0;}
bool reader_attach(uint32_t pid){
    if(readPid==pid&&(readHandle||g_driver.deviceOpen()))return true;
    reader_close();readPid=pid;
    
    
    if(g_driver.deviceOpen())return true;
    readHandle=OpenProcess(PROCESS_VM_READ|PROCESS_QUERY_INFORMATION,FALSE,pid);
    if(readHandle)return true;
    std::wstring error;if(g_driver.openDevice(error))return true;
    readPid=0;return false;
}

bool pl(uint64_t v) { return v >= 0x10000ULL && v < 0x00007FFFFFFFFFFFULL; }

static inline bool addr_ok(uint64_t addr, size_t size = 1) {
    if (addr < 0x10000) return false;
    if (addr >= 0x0000800000000000ULL) return false;
    uint64_t end = addr + (uint64_t)size;
    if (end < addr) return false;
    if (end >= 0x0000800000000000ULL) return false;
    return true;
}

bool mem_read(uint64_t addr, void* dst, size_t size) {
    if (!addr || !dst || !size || !g_pid || (!readHandle&&!g_driver.deviceOpen())) return false;
    if (!addr_ok(addr, size)) return false;
    if (size > 0x400000) return false;
    uint8_t* out = static_cast<uint8_t*>(dst);
    size_t done = 0;
    while (done < size) {
        uint32_t chunk = static_cast<uint32_t>(std::min<size_t>(size - done, 0x1000));
        if (!addr_ok(addr + done, chunk)) return false;
        SIZE_T count=0;
        if(g_driver.deviceOpen()){if(!g_driver.read(g_pid,addr+done,out+done,chunk))return false;}
        else if(readHandle){if(!ReadProcessMemory(readHandle,reinterpret_cast<LPCVOID>(addr+done),out+done,chunk,&count)||count!=chunk)return false;}
        else return false;
        done += chunk;
    }
    return true;
}

bool mem_read_try(uint64_t addr, void* dst, size_t size) {
    static const size_t tries[] = { 0x60, 0x40, 0x20, 0x10, 8 };
    for (size_t t : tries) {
        size_t n = std::min(t, size);
        if (mem_read(addr, dst, n)) return true;
    }
    return false;
}

uint64_t rd_ptr(uint64_t addr) { return rd<uint64_t>(addr, 0); }
uint64_t rd_u64(uint64_t addr, uint64_t def) { return rd<uint64_t>(addr, def); }
uint32_t rd_u32(uint64_t addr, uint32_t def) { return rd<uint32_t>(addr, def); }
int32_t rd_i32(uint64_t addr, int32_t def) { return rd<int32_t>(addr, def); }
uint16_t rd_u16(uint64_t addr, uint16_t def) { return rd<uint16_t>(addr, def); }
uint8_t rd_u8(uint64_t addr, uint8_t def) { return rd<uint8_t>(addr, def); }
float rd_f32(uint64_t addr, float def) { return rd<float>(addr, def); }

std::string u_string(uint64_t strObj, size_t maxChars) {
    if (!pl(strObj)) return {};
    const int32_t len = rd_i32(strObj + 0x10, 0);
    if (len <= 0 || static_cast<size_t>(len) > maxChars) return {};
    std::vector<uint16_t> buf(static_cast<size_t>(len) + 1, 0);
    if (!mem_read(strObj + 0x14, buf.data(), static_cast<size_t>(len) * 2)) return {};
    std::string out;
    out.reserve(static_cast<size_t>(len));
    for (int32_t i = 0; i < len; ++i) {
        uint16_t c = buf[i];
        if (c == 0) break;
        if (c < 0x20 || c > 0x7E) continue;
        out.push_back(static_cast<char>(c));
    }
    return out;
}

bool u_class_name(uint64_t klass, char* out, size_t outSize) {
    if (!out || outSize < 2) return false;
    out[0] = 0;
    if (!pl(klass)) return false;
    uint64_t p = rd_u64(klass + 0x10);
    if (!pl(p)) return false;
    char tmp[96]{};
    if (!mem_read_try(p, tmp, 0x60)) return false;
    size_t i = 0;
    while (i + 1 < sizeof(tmp) && i + 1 < outSize && tmp[i]) {
        unsigned char c = static_cast<unsigned char>(tmp[i]);
        if (c < 32 || c > 126) return false;
        out[i] = tmp[i];
        ++i;
    }
    out[i] = 0;
    return i > 0;
}

std::string u_class_name_str(uint64_t klass) {
    char b[96]{};
    if (!u_class_name(klass, b, sizeof(b))) return {};
    return std::string(b);
}

uint32_t find_process(const wchar_t* exeName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe{};
    pe.dwSize = sizeof(pe);
    uint32_t pid = 0;
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, exeName) == 0) {
                pid = pe.th32ProcessID;
                break;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return pid;
}

uint64_t find_module_base(uint32_t pid, const wchar_t* moduleName) {
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPMODULE | TH32CS_SNAPMODULE32, pid);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    MODULEENTRY32W me{};
    me.dwSize = sizeof(me);
    uint64_t base = 0;
    if (Module32FirstW(snap, &me)) {
        do {
            if (_wcsicmp(me.szModule, moduleName) == 0) {
                base = reinterpret_cast<uint64_t>(me.modBaseAddr);
                break;
            }
        } while (Module32NextW(snap, &me));
    }
    CloseHandle(snap);
    return base;
}

uint64_t find_module_peb(const wchar_t* moduleName) {
    if (!moduleName || !*moduleName) return 0;
    if(auto base=find_module_base(g_pid,moduleName))return base;
    uint64_t peb = 0;
    if (!g_driver.get_peb(g_pid, peb) || !peb) return 0;
    const uint64_t ldr = rd_ptr(peb + 0x18);
    if (!ldr) return 0;
    const uint64_t head = ldr + 0x10;
    uint64_t entry = rd_ptr(head);
    int guard = 0;
    while (entry && entry != head && guard++ < 512) {
        const uint64_t base = rd_ptr(entry + 0x30);
        const uint16_t len = rd_u16(entry + 0x58);
        const uint64_t buf = rd_ptr(entry + 0x60);
        if (base && buf && len >= 4 && len < 520) {
            wchar_t nm[260]{};
            size_t chars = static_cast<size_t>(len / 2);
            if (chars > 259) chars = 259;
            if (mem_read(buf, nm, chars * sizeof(wchar_t))) {
                nm[chars] = 0;
                if (_wcsicmp(nm, moduleName) == 0) return base;
            }
        }
        entry = rd_ptr(entry);
    }
    return 0;
}

bool mem_walk_modules(uint64_t& exeBase, uint64_t& asmBase) {
    exeBase = find_module_peb(L"ROB RUN.exe");
    asmBase = find_module_peb(L"GameAssembly.dll");
    return exeBase != 0 || asmBase != 0;
}

bool enum_regions(uint32_t pid, std::vector<MemRegion>& out) {
    out.clear();
    HANDLE ph = OpenProcess(PROCESS_QUERY_INFORMATION | PROCESS_VM_READ, FALSE, pid);
    if (!ph) return false;
    MEMORY_BASIC_INFORMATION mbi{};
    uint64_t a = 0x10000;
    while (a < 0x00007FFFFFFF0000ULL) {
        SIZE_T q = VirtualQueryEx(ph, reinterpret_cast<LPCVOID>(static_cast<uintptr_t>(a)), &mbi, sizeof(mbi));
        if (!q) break;
        const uint64_t base = reinterpret_cast<uint64_t>(mbi.BaseAddress);
        const uint64_t size = static_cast<uint64_t>(mbi.RegionSize);
        if (mbi.State == MEM_COMMIT && size) {
            MemRegion r;
            r.base = base; r.size = size; r.protect = mbi.Protect; r.type = mbi.Type;
            out.push_back(r);
        }
        const uint64_t nxt = base + size;
        if (nxt <= a) break;
        a = nxt;
    }
    CloseHandle(ph);
    return !out.empty();
}
