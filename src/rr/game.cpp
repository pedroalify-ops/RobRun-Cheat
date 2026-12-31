#include "game.hpp"
#include "sdk_offsets.hpp"
namespace sdk=robrun::sdk::resolvido;
#include "pose_binding.hpp"
#include "actor_sources.hpp"
#include "player_identity.hpp"
#include "rotation_aim.hpp"
#include "frame_pose_cache.hpp"
#include <chrono>
#include "mem.hpp"
#include <algorithm>
#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <thread>
#include <unordered_set>

static const uint32_t SCAN_CHUNK = 0x400000;
static const uint64_t NEAR_RANGE = 0x40000000ULL;        
static const uint64_t LOW_RW_LIMIT = 0x20400000000ULL;   
static const int MAX_DICT_ENTRIES = 4096;

static std::wstring exe_dir() {
    wchar_t path[MAX_PATH]{};
    GetModuleFileNameW(nullptr, path, MAX_PATH);
    std::wstring s(path);
    size_t slash = s.find_last_of(L"\\/");
    return slash == std::wstring::npos ? L"." : s.substr(0, slash);
}

static void gom_trace(const char* fmt, ...) {
    const std::wstring path = exe_dir() + L"\\rreye.gom.log";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"ab") != 0 || !f) return;
    char b[512]{};
    va_list ap; va_start(ap, fmt); vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap); va_end(ap);
    SYSTEMTIME st{}; GetLocalTime(&st);
    fprintf(f, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, b);
    fclose(f);
}
static bool class_is(uint64_t klass, const char* name) {
    char b[96]{};
    struct Known {const char* name;uint64_t rva;const char* obfuscated;};
    const Known known[]={
        {"BattleModel",sdk::BattleModel::TypeInfo,"pen"},
        {"BattleCharacterModel",sdk::BattleCharacterModel::TypeInfo,"aoy"},
        {"BattleEntitiesModel",sdk::BattleEntitiesModel::TypeInfo,"pct"},
        {"WorldEntitiesModel",sdk::WorldEntitiesModel::TypeInfo,"rlw"},
        {"BattleCameraModel",sdk::BattleCameraModel::TypeInfo,"hxq"},
        {"GameModel",sdk::GameModel::TypeInfo,"agk"},
        {"HealthModel",sdk::HealthModel::TypeInfo,"rqa"},
        {"BoolData",sdk::BoolData::TypeInfo,"jjt"}};
    for(const auto& k:known)if(strcmp(k.name,name)==0){
        auto actual=rd_u64(g_gameAssemblyBase+k.rva);
        if(pl(actual))return klass==actual;
        return u_class_name(klass,b,sizeof(b))&&(strcmp(b,k.obfuscated)==0||strcmp(b,name)==0);
    }
    return u_class_name(klass,b,sizeof(b))&&strcmp(b,name)==0;
}

static bool obj_is(uint64_t obj, const char* name) {
    return pl(obj) && class_is(rd_u64(obj), name);
}


static int role_kind_of(const std::string& role) {
    std::string s;
    s.reserve(role.size());
    for (char c : role) s.push_back(static_cast<char>(tolower(static_cast<unsigned char>(c))));
    auto has = [&](const char* p) { return s.find(p) != std::string::npos; };
    if (has("robber") || has("criminal") || has("bandit") || has("bandid") || has("robb") || has("ladr") || has("thief")) return 1;
    if (has("police") || has("polic") || has("cop")) return 2;
    if (has("civil") || has("citizen") || has("civ")) return 3;
    return 0;
}

static std::wstring ascii_to_wide(const std::string& s) {
    std::wstring w;
    w.reserve(s.size());
    for (char c : s) w.push_back(static_cast<wchar_t>(static_cast<unsigned char>(c)));
    return w;
}


static std::string ref_string(uint64_t addr) {
    uint64_t ref = rd_u64(addr);
    if (!pl(ref)) return {};
    uint64_t desc = rd_u64(ref + 0x18);
    if (!pl(desc)) return {};
    uint64_t str = rd_u64(desc + 0x10);
    return u_string(str, 64);
}

static const uint8_t* find_bytes(const uint8_t* p, const uint8_t* end, const char* pat, size_t n) {
    if (static_cast<size_t>(end - p) < n) return nullptr;
    const uint8_t* cur = p;
    const uint8_t* last = end - n;
    while (cur <= last) {
        const uint8_t* q = static_cast<const uint8_t*>(memchr(cur, 'B', static_cast<size_t>(last - cur + 1)));
        if (!q) return nullptr;
        if (memcmp(q, pat, n) == 0) return q;
        cur = q + 1;
    }
    return nullptr;
}

void Game::clear_instance() {
    dbgCameraSkew=-1.f;
    dbgPoseMs=0; dbgPoseReads=dbgPoseHits=0;
    battle = 0; ents = 0; world = 0; camObj = 0; inputObj = 0;
    cam.valid = false;
    clear_native_camera();
    failCount = 0; camFail = 0;
    localId = 0; localRole.clear(); localAlive = false;
    charRigs.clear();vehicles.clear();poseDiagnostics.clear();fovReader.clear();partyMembers=0;
    identityRoster={};identityWorld=0;nextIdentityRefresh=0;
    charRigScanAt = 0;
    rigScanHead = rigScanCursor = 0;
    rigScanNodes = 0;
}

bool Game::load_cache(uint32_t& pid, uint64_t& kb, uint64_t& kc, uint64_t& cb, uint64_t& gr) {
    pid = 0; kb = 0; kc = 0; cb = 0; gr = 0;
    const std::wstring path = exe_dir() + L"\\rreye_cache.txt";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"rb") != 0 || !f) return false;
    char line[256];
    while (fgets(line, sizeof(line), f)) {
        unsigned long long v = 0;
        if (sscanf_s(line, "pid=%u", &pid) == 1) continue;
        if (sscanf_s(line, "kBattle=%llx", &v) == 1) { kb = v; continue; }
        if (sscanf_s(line, "kChar=%llx", &v) == 1) { kc = v; continue; }
        if (sscanf_s(line, "battle=%llx", &v) == 1) { cb = v; continue; }
        if (sscanf_s(line, "gomRva=%llx", &v) == 1) { gr = v; continue; }
    }
    fclose(f);
    return pid != 0;
}

void Game::save_cache() const {
    const std::wstring path = exe_dir() + L"\\rreye_cache.txt";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"wb") != 0 || !f) return;
    fprintf(f, "pid=%u\nkBattle=%llx\nkChar=%llx\nbattle=%llx\ngomRva=%llx\n",
            g_pid,
            static_cast<unsigned long long>(kBattle),
            static_cast<unsigned long long>(kChar),
            static_cast<unsigned long long>(lastBattleHint),
            static_cast<unsigned long long>(gomRva));
    fclose(f);
}

bool Game::find_klasses(const std::vector<MemRegion>& regs, std::string& log) {
    struct StrHit { int kind; uint64_t addr; };
    static const char* pats[2] = { "BattleModel", "BattleCharacterModel" };
    static const size_t plens[2] = { 12, 21 }; 

    const uint64_t t0 = GetTickCount64();
    std::vector<uint8_t> buf(SCAN_CHUNK);
    std::vector<StrHit> hits;
    uint64_t bytes = 0;

    for (const auto& r : regs) {
        if (!((r.type == MEM_IMAGE || r.type == MEM_MAPPED) && r.size >= 0x100000)) continue;
        for (uint64_t off = 0; off < r.size; off += SCAN_CHUNK) {
            const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(SCAN_CHUNK, r.size - off));
            if (!mem_read(r.base + off, buf.data(), n)) continue;
            bytes += n;
            for (int k = 0; k < 2; ++k) {
                const uint8_t* p = buf.data();
                const uint8_t* end = p + n;
                while (true) {
                    const uint8_t* q = find_bytes(p, end, pats[k], plens[k]);
                    if (!q) break;
                    hits.push_back({ k, r.base + off + static_cast<uint64_t>(q - buf.data()) });
                    p = q + 1;
                }
            }
        }
    }
    if (hits.empty()) { log += " | no class-name strings"; return false; }

    uint64_t minHit = ~0ULL, maxHit = 0;
    for (const auto& h : hits) { minHit = std::min(minHit, h.addr); maxHit = std::max(maxHit, h.addr); }
    const uint64_t tStr = GetTickCount64();

    auto scan_rw = [&](bool lowOnly) {
        for (const auto& r : regs) {
            if (!(r.type == MEM_PRIVATE && (r.protect & 0xEE) && r.size >= 0x10000)) continue;
            const bool low = r.base < LOW_RW_LIMIT;
            if (lowOnly != low) continue;
            for (uint64_t off = 0; off < r.size; off += SCAN_CHUNK) {
                const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(SCAN_CHUNK, r.size - off));
                if (!mem_read(r.base + off, buf.data(), n)) continue;
                const uint8_t* p = buf.data();
                const uint32_t lim = n & ~7u;
                for (uint32_t i = 0; i + 8 <= lim; i += 8) {
                    uint64_t v;
                    memcpy(&v, p + i, 8);
                    if (v < minHit || v > maxHit) continue;
                    for (const auto& h : hits) {
                        if (h.addr != v) continue;
                        const uint64_t klass = r.base + off + i - 0x10;
                        if (h.kind == 0 && !kBattle && class_is(klass, "BattleModel")) kBattle = klass;
                        if (h.kind == 1 && !kChar && class_is(klass, "BattleCharacterModel")) kChar = klass;
                        break;
                    }
                    if (kBattle && kChar) return true;
                }
            }
        }
        return kBattle && kChar;
    };

    if (!kBattle || !kChar) scan_rw(true);
    if (!kBattle || !kChar) scan_rw(false);

    const uint64_t tEnd = GetTickCount64();
    char b[256];
    snprintf(b, sizeof(b), " | klass scan: img=%lluMB hits=%zu strings=%.2fs rw=%.2fs kBattle=0x%llX kChar=0x%llX",
             static_cast<unsigned long long>(bytes / (1024 * 1024)), hits.size(),
             (tStr - t0) / 1000.0, (tEnd - tStr) / 1000.0,
             static_cast<unsigned long long>(kBattle), static_cast<unsigned long long>(kChar));
    log += b;
    return kBattle != 0 && kChar != 0;
}

bool Game::validate_battle(uint64_t b, std::string* why, bool commit) {
    auto fail = [&](const char* msg) { if (why) *why = msg; return false; };
    if (!pl(b) || !kBattle) return fail("bad ptr / kBattle");
    if (rd_u64(b) != kBattle) return fail("klass mismatch");
    const uint64_t e = rd_u64(b + sdk::BattleModel::_BattleEntitiesModel_k__BackingField);
    const uint64_t c = rd_u64(b + sdk::BattleModel::_BattleCameraModel_k__BackingField);
    const uint64_t i = rd_u64(b + 0x50);
    if (!pl(e) || !pl(c) || !pl(i)) return fail("null child");
    if (!class_is(rd_u64(e), "BattleEntitiesModel")) return fail("ents class");
    if (!class_is(rd_u64(c), "BattleCameraModel")) return fail("camera class");

    const uint64_t w = rd_u64(e + sdk::BattleEntitiesModel::_worldEntitiesModel);
    if (!pl(w) || !class_is(rd_u64(w), "WorldEntitiesModel")) return fail("world class");
    Vec3 fwd{};
    if(!mem_read(c+sdk::BattleCameraModel::_Forward_k__BackingField,&fwd,sizeof(fwd)))return fail("camera read");
    const float lf=fwd.length();
    if(!(lf>.8f&&lf<1.25f))return fail("camera stale");
    if (!commit) return true;
    if (w != world) { world = w; ++worldEpoch; clear_native_camera(); }
    ents = e; camObj = c; inputObj = i;
    return true;
}




static bool read_ascii(uint64_t ptr, char* out, size_t n) {
    out[0] = 0;
    if (!pl(ptr) || n < 2) return false;
    static const size_t tries[] = { 96, 64, 32, 16, 8 };
    char tmp[96]{};
    bool ok = false;
    for (size_t t : tries) {
        const size_t want = std::min(t, sizeof(tmp));
        if (mem_read(ptr, tmp, want)) { ok = true; break; }
    }
    if (!ok) return false;
    size_t i = 0;
    while (i + 1 < sizeof(tmp) && i + 1 < n && tmp[i]) {
        const unsigned char c = static_cast<unsigned char>(tmp[i]);
        if (c < 32 || c > 126) return false;
        out[i++] = tmp[i];
    }
    out[i] = 0;
    return i > 0;
}

static uint64_t entry_component(uint64_t object) {
    const uint64_t array = rd_u64(object + 0x20);
    const int count = rd_i32(object + 0x30);
    if (!pl(array) || count < 1 || count > 256) return 0;
    for (int i = 0; i < count; ++i) {
        const uint64_t native = rd_u64(array + static_cast<uint64_t>(i) * 0x10 + 8);
        if (!pl(native)) continue;
        const uint64_t handle = rd_u64(native + 0x18) & ~7ULL;
        uint64_t managed = pl(handle) ? rd_u64(handle) : 0;
        if (obj_is(managed, "UnityEntry")) return managed;
        managed = rd_u64(native + 0x28);
        if (obj_is(managed, "UnityEntry")) return managed;
    }
    return 0;
}














static inline uint64_t heap_ptr(uint64_t v) {
    return (v >= 0x10000000000ULL && v < 0x700000000000ULL && (v & 7) == 0) ? v : 0;
}

static uint32_t gom_hash_mask(int32_t tagId) {
    const uint32_t searchKey = static_cast<uint32_t>(tagId);
    const uint32_t t = 4097u * searchKey + 2127912214u;
    const uint32_t hash1 = t ^ (t >> 19) ^ 0xC761C23Cu;
    const uint32_t x = 33u * hash1;
    const uint32_t y = 9u * (((x + 374761393u) << 9) ^ (x - 369570787u)) - 42973499u;
    const uint32_t finalHash = (y ^ (y >> 16) ^ 0xB55A4F09u);
    return finalHash & 0xFFFFFFFCu;
}



static uint64_t scan_field_object(uint64_t obj, size_t maxOff, uint64_t klass, const char* clsName) {
    uint8_t buf[0x1000];
    const size_t n = std::min(maxOff, sizeof(buf));
    if (!pl(obj) || maxOff < 0x20 || !mem_read(obj, buf, n)) return 0;
    for (size_t off = 0x10; off + 8 <= n; off += 8) {
        uint64_t p = 0;
        memcpy(&p, buf + off, 8);
        if (!pl(p) || (p & 7) != 0) continue;
        const uint64_t k = rd_u64(p);
        if (klass ? (k == klass) : class_is(k, clsName)) return p;
    }
    return 0;
}




static bool battle_from_game_obj(uint64_t game, uint64_t kBattle, uint64_t& battleOut, const char* tag) {
    if (!pl(game)) return false;
    uint64_t model = rd_u64(game + 0xD0);
    if (pl(model)) {
        uint64_t bm = rd_u64(model + sdk::GameModel::_battleModel);
        if (pl(bm) && rd_u64(bm) == kBattle) { battleOut = bm; return true; }
        bm = scan_field_object(model, 0x400, kBattle, nullptr);
        if (pl(bm) && rd_u64(bm) == kBattle) { battleOut = bm; return true; }
    }
    uint8_t gbuf[0x800];
    if (!mem_read(game, gbuf, sizeof(gbuf))) return false;
    for (size_t off = 0x8; off + 8 <= sizeof(gbuf); off += 8) {
        uint64_t p = 0; memcpy(&p, gbuf + off, 8);
        if (!pl(p) || p == game || p == model) continue;
        uint64_t bm = rd_u64(p + sdk::GameModel::_battleModel);
        if (pl(bm) && rd_u64(bm) == kBattle) { battleOut = bm; return true; }
        bm = scan_field_object(p, 0x400, kBattle, nullptr);
        if (pl(bm) && rd_u64(bm) == kBattle) { battleOut = bm; return true; }
    }
    if (tag) gom_trace("  %s: game=0x%llX no battle chain", tag, (unsigned long long)game);
    return false;
}
static bool gom_entry_from_go(uint64_t go, uint64_t kBattle, uint64_t& battleOut) {
    const uint64_t pool = rd_u64(go + 0x20);
    const int count = rd_i32(go + 0x30, 0);
    if (!pl(pool) || count < 1 || count > 256) return false;
    uint8_t buf[256 * 0x10];
    if (!mem_read(pool, buf, static_cast<size_t>(count) * 0x10)) return false;
    gom_trace("entry_go: go=0x%llX pool=0x%llX count=%d", (unsigned long long)go, (unsigned long long)pool, count);
    for (int i = 0; i < count; ++i) {
        uint64_t nc = 0;
        memcpy(&nc, buf + static_cast<size_t>(i) * 0x10 + 8, 8);
        if (!pl(nc)) continue;
        const uint64_t raw = rd_u64(nc + 0x18);
        const uint64_t h = raw & ~7ULL;
        uint64_t managed = pl(h) ? rd_u64(h) : 0;
        char cn[96]{}; u_class_name(rd_u64(managed), cn, sizeof(cn));
        gom_trace("  comp[%d] nc=0x%llX raw=0x%llX managed=0x%llX cls=%s", i, (unsigned long long)nc, (unsigned long long)raw, (unsigned long long)managed, cn);
        for (int alt = 0; alt < 2; ++alt) {
            const uint64_t m = alt == 0 ? managed : rd_u64(nc + 0x28);
            if (!pl(m)) continue;
            const uint64_t game = rd_u64(m + 0x28);
            uint64_t bm = 0;
            if (battle_from_game_obj(game, kBattle, bm, nullptr)) {
                char gk[96]{}, bk[96]{};
                u_class_name(rd_u64(game), gk, sizeof(gk));
                u_class_name(rd_u64(bm), bk, sizeof(bk));
                gom_trace("  chain: entry=0x%llX cls=%s game=0x%llX(%s) bm=0x%llX(%s) kBattle=0x%llX",
                    (unsigned long long)m, cn, (unsigned long long)game, gk, (unsigned long long)bm, bk, (unsigned long long)kBattle);
                battleOut = bm;
                return true;
            }
        }
    }
    return false;
}


static bool gom_walk_nodes(uint64_t head, int maxNodes, uint64_t kBattle, uint64_t& battleOut, int* countOut, int* hitAt) {
    int n = 0;
    uint64_t node = head;
    while (heap_ptr(node) && n < maxNodes) {
        uint64_t nb[3];
        if (!mem_read(node, nb, sizeof(nb))) break;
        const uint64_t next = nb[1], native = nb[2];
        if (heap_ptr(native)) {
            char nm[64]{};
            const uint64_t np = rd_u64(native + 0x50);
            if (pl(np) && read_ascii(np, nm, sizeof(nm))) {
                if (strstr(nm, "Unity") || strstr(nm, "Entry")) gom_trace("walk: idx=%d name=%s native=0x%llX", n, nm, (unsigned long long)native);
                if (strcmp(nm, "UnityEntry") == 0 && gom_entry_from_go(native, kBattle, battleOut)) {
                    if (countOut) *countOut = n + 1;
                    if (hitAt) *hitAt = n;
                    return true;
                }
            }
        }
        ++n;
        if (!heap_ptr(next) || next == head) break;
        node = next;
    }
    if (countOut) *countOut = n;
    return false;
}

static bool gom_manager_sniff(uint64_t manager, int* bucketCountOut, int* validBucketsOut) {
    const uint64_t head = rd_u64(manager + robrun::sdk::unity_native::active_head);
    if (!heap_ptr(head)) return false;
    uint64_t hb[2];
    if (!mem_read(head, hb, sizeof(hb))) return false;
    if (!heap_ptr(hb[0]) || !heap_ptr(hb[1]) || hb[1] == head) return false;
    if (rd_u64(hb[1]) != head) return false;
    if (rd_u64(hb[0] + 8) != head) return false;
    const uint64_t buckets = rd_u64(manager + 0);
    const int count = rd_i32(manager + 8, 0);
    if (!heap_ptr(buckets) || count < 1 || count > 0x100000) return false;
    if (bucketCountOut) *bucketCountOut = count;
    const int lim = std::min(count, 64);
    uint8_t bb[64 * 0x18];
    if (!mem_read(buckets, bb, static_cast<size_t>(lim) * 0x18)) return false;
    int valid = 0;
    for (int i = 0; i < lim; ++i) {
        const uint8_t* b = bb + static_cast<size_t>(i) * 0x18;
        uint32_t mask = 0, key = 0;
        uint64_t value = 0;
        memcpy(&mask, b, 4); memcpy(&key, b + 8, 4); memcpy(&value, b + 0x10, 8);
        if (gom_hash_mask(static_cast<int32_t>(key)) != mask) continue;
        if (!heap_ptr(value)) continue;
        const uint64_t lh = rd_u64(value);
        if (!heap_ptr(lh)) continue;
        ++valid;
    }
    if (validBucketsOut) *validBucketsOut = valid;
    return valid > 0;
}

static bool gom_scan_buckets(uint64_t manager, uint64_t kBattle, uint64_t& battleOut, int* bucketIdx, int* nodesOut) {
    const uint64_t buckets = rd_u64(manager + 0);
    const int count = rd_i32(manager + 8, 0);
    const int lim = std::min(count, 256);
    int validB = 0, totalNodes = 0;
    for (int i = 0; i < lim; ++i) {
        const uint64_t b = buckets + static_cast<uint64_t>(i) * 0x18;
        uint64_t bd[3];
        if (!mem_read(b, bd, sizeof(bd))) continue;
        const uint32_t mask = static_cast<uint32_t>(bd[0]);
        const uint32_t key = static_cast<uint32_t>(bd[1] & 0xFFFFFFFFu);
        const uint64_t value = bd[2];
        if (gom_hash_mask(static_cast<int32_t>(key)) != mask) continue;
        if (!heap_ptr(value)) continue;
        const uint64_t lh = rd_u64(value);
        if (!heap_ptr(lh)) continue;
        ++validB;
        int nodes = 0, hit = -1;
        if (gom_walk_nodes(lh, 4096, kBattle, battleOut, &nodes, &hit)) {
            if (bucketIdx) *bucketIdx = i;
            if (nodesOut) *nodesOut = nodes;
            return true;
        }
        totalNodes += nodes;
        if(totalNodes>16000)break;
    }
    gom_trace("buckets: count=%d lim=%d valid=%d nodes=%d", count, lim, validB, totalNodes);
    return false;
}

static bool gom_entry_battle(uint64_t manager, uint64_t kBattle, uint64_t& battleOut, int* where = nullptr) {
    const uint64_t head = rd_u64(manager + robrun::sdk::unity_native::active_head);
    int nodes = 0, hit = -1;
    if (gom_walk_nodes(head, 12000, kBattle, battleOut, &nodes, &hit)) {
        if (where) *where = 0;
        return true;
    }
    gom_trace("entry: manager=0x%llX list nodes=%d head=0x%llX", (unsigned long long)manager, nodes, (unsigned long long)head);
    if (gom_scan_buckets(manager, kBattle, battleOut, nullptr, nullptr)) {
        if (where) *where = 1;
        return true;
    }
    return false;
}

struct GomCandidate { uint64_t slot; uint64_t manager; };

static bool gom_scan_image_candidates(uint64_t module, std::vector<GomCandidate>& out, std::string* dbg) {
    auto say = [&](const char* fmt, ...) {
        if (!dbg) return;
        char b[256]{};
        va_list ap; va_start(ap, fmt); vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap); va_end(ap);
        *dbg += b;
    };
    uint8_t nt[0x400]{};
    const uint64_t lfanew = rd_u32(module + 0x3C, 0);
    gom_trace("scan: module=0x%llX lfanew=0x%llX", (unsigned long long)module, (unsigned long long)lfanew);
    if (!lfanew || lfanew > 0x300 || !mem_read(module + lfanew, nt, sizeof(nt))) {
        say(" | gom: no PE");
        return false;
    }
    if (memcmp(nt, "PE\0\0", 4) != 0) { say(" | gom: bad PE"); return false; }
    const uint16_t nsec = *reinterpret_cast<const uint16_t*>(nt + 6);
    const uint16_t optSize = *reinterpret_cast<const uint16_t*>(nt + 20);
    const uint32_t sizeOfImage = *reinterpret_cast<const uint32_t*>(nt + 24 + 0x38);
    if (nsec < 1 || nsec > 32) { say(" | gom: bad sections"); return false; }

    struct Sec { uint32_t va; uint32_t vsize; };
    std::vector<Sec> secs;
    const uint64_t secBase = lfanew + 24 + optSize;
    for (uint16_t i = 0; i < nsec; ++i) {
        uint8_t sh[40]{};
        if (!mem_read(module + secBase + static_cast<uint64_t>(i) * 40, sh, sizeof(sh))) break;
        char nm[9]{}; memcpy(nm, sh, 8);
        const uint32_t vsize = *reinterpret_cast<const uint32_t*>(sh + 8);
        const uint32_t va = *reinterpret_cast<const uint32_t*>(sh + 12);
        if ((strcmp(nm, ".data") == 0 || strcmp(nm, ".rdata") == 0) && vsize >= 8 && va < sizeOfImage) {
            const uint32_t capped = std::min(vsize, sizeOfImage - va);
            secs.push_back({ va, capped });
        }
    }
    gom_trace("scan: nsec=%u optSize=%u sizeOfImage=0x%X secs=%zu", nsec, optSize, sizeOfImage, secs.size());
    for (const auto& s : secs) gom_trace("scan: sec va=0x%X vsize=0x%X", s.va, s.vsize);
    if (secs.empty()) { say(" | gom: no .data/.rdata"); return false; }

    const uint64_t chunk = SCAN_CHUNK;
    std::vector<uint8_t> buf(chunk);
    std::unordered_set<uint64_t> seen;
    uint64_t bytes = 0;
    for (const auto& s : secs) {
        for (uint64_t off = 0; off < s.vsize; off += chunk) {
            const uint32_t n = static_cast<uint32_t>(std::min<uint64_t>(chunk, s.vsize - off));
            if (!mem_read(module + s.va + off, buf.data(), n)) { gom_trace("scan: read fail va=0x%X off=0x%llX n=0x%X", s.va, (unsigned long long)off, n); continue; }
            bytes += n;
            gom_trace("scan: read ok va=0x%X off=0x%llX n=0x%X cands=%zu", s.va, (unsigned long long)off, n, out.size());
            const uint32_t lim = n & ~7u;
            for (uint32_t i = 0; i + 8 <= lim; i += 8) {
                uint64_t v; memcpy(&v, buf.data() + i, 8);
                if (!heap_ptr(v)) continue;
                if (v >= module && v < module + sizeOfImage) continue;
                if (seen.insert(v).second) out.push_back({ module + s.va + off + i, v });
            }
        }
    }
    say(" | gom: scan %lluMB cands=%zu", static_cast<unsigned long long>(bytes / (1024 * 1024)), out.size());
    return true;
}

bool Game::find_gom(uint64_t& slotOut, uint64_t& managerOut, uint64_t& battleOut, uint64_t& rvaOut, std::string* dbg) const {
    auto say = [&](const char* fmt, ...) {
        if (!dbg) return;
        char b[256]{};
        va_list ap; va_start(ap, fmt); vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap); va_end(ap);
        *dbg += b;
    };
    const uint64_t t0 = GetTickCount64();
    const uint64_t module = find_module_peb(L"UnityPlayer.dll");
    if (!module) { say(" | gom: no UnityPlayer"); return false; }
    gom_trace("find_gom: module=0x%llX", (unsigned long long)module);
    std::vector<GomCandidate> cands;
    if (!gom_scan_image_candidates(module, cands, dbg)) return false;
    const uint64_t tA = GetTickCount64();
    gom_trace("find_gom: cands=%zu scan done (%.2fs)", cands.size(), (GetTickCount64() - t0) / 1000.0);
    if (cands.empty()) { say(" | gom: no candidates"); return false; }

    std::atomic<size_t> next{ 0 };
    std::atomic<bool> hit{ false };
    std::atomic<uint64_t> hitSlot{ 0 }, hitMgr{ 0 }, hitBattle{ 0 };
    std::atomic<int> passA{ 0 }, headOk{ 0 }, bucketOk{ 0 };
    unsigned hw = std::thread::hardware_concurrency();
    if (hw == 0) hw = 4;
    const unsigned nthreads = std::max(2u, std::min(8u, hw));

    auto worker = [&]() {
        while (!hit.load(std::memory_order_relaxed)) {
            const size_t i = next.fetch_add(1, std::memory_order_relaxed);
            if (i >= cands.size()) break;
            const GomCandidate& c = cands[i];
            uint64_t h[4];
            if (!mem_read(c.manager, h, sizeof(h))) continue;
            const uint64_t buckets = h[0];
            const uint32_t count = static_cast<uint32_t>(h[1] & 0xFFFFFFFFu);
            const uint64_t head = h[3];
            if (!heap_ptr(buckets) || !heap_ptr(head)) continue;
            if (count < 16 || count > 0x100000) continue;
            passA.fetch_add(1, std::memory_order_relaxed);
            const uint64_t hp = rd_u64(head), hn = rd_u64(head + 8);
            if (!heap_ptr(hp) || !heap_ptr(hn) || hn == head) continue;
            if (rd_u64(hn) != head || rd_u64(hp + 8) != head) continue;
            headOk.fetch_add(1, std::memory_order_relaxed);
            int bc = 0, vb = 0;
            if (!gom_manager_sniff(c.manager, &bc, &vb)) continue;
            bucketOk.fetch_add(1, std::memory_order_relaxed);
            uint64_t bm = 0;
            int where = -1;
            if (gom_entry_battle(c.manager, kBattle, bm, &where)) {
                bool exp = false;
                if (hit.compare_exchange_strong(exp, true)) {
                    hitSlot.store(c.slot); hitMgr.store(c.manager); hitBattle.store(bm);
                }
                return;
            }
        }
    };
    std::vector<std::thread> threads;
    threads.reserve(nthreads);
    for (unsigned t = 0; t < nthreads && t < cands.size(); ++t) threads.emplace_back(worker);
    for (auto& th : threads) th.join();
    gom_trace("find_gom: workers done passA=%d headOk=%d bucketOk=%d hit=%d (%.2fs)", passA.load(), headOk.load(), bucketOk.load(), (int)hit.load(), (GetTickCount64() - tA) / 1000.0);
    say(" | gom: cands=%zu passA=%d headOk=%d bucketOk=%d threads=%u (%.2fs)",
        cands.size(), passA.load(), headOk.load(), bucketOk.load(), nthreads, (GetTickCount64() - tA) / 1000.0);
    if (!hit.load()) { say(" | gom: no entry among managers (%.2fs)", (GetTickCount64() - t0) / 1000.0); return false; }
    slotOut = hitSlot.load(); managerOut = hitMgr.load(); battleOut = hitBattle.load(); rvaOut = slotOut - module;
    say(" | gom: hit rva=0x%llX mgr=0x%llX (total %.2fs)",
        static_cast<unsigned long long>(rvaOut), static_cast<unsigned long long>(managerOut),
        (GetTickCount64() - t0) / 1000.0);
    return true;
}
bool Game::entry_battle(uint64_t& battleOut, std::string* dbg, bool allowFind) {
    auto say = [&](const char* fmt, ...) {
        if (!dbg) return;
        char b[256]{};
        va_list ap; va_start(ap, fmt); vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap); va_end(ap);
        *dbg += b;
    };
    const uint64_t module = find_module_peb(L"UnityPlayer.dll");
    const uint64_t up = module ? module : find_module_base(g_pid, L"UnityPlayer.dll");
    if (!up) { say(" | entry: no UnityPlayer"); return false; }
    if (gomRva && gomRva < 0x20000000ULL) {
        const uint64_t mgr = rd_u64(up + gomRva);
        if (pl(mgr) && gom_entry_battle(mgr, kBattle, battleOut)) { gomAddr = mgr; return true; }
    }
    if (gomAddr && gom_entry_battle(gomAddr, kBattle, battleOut)) return true;
    gomAddr = 0;
    if (allowFind) {
        uint64_t slot = 0, mgr = 0, rva = 0;
        if (find_gom(slot, mgr, battleOut, rva, dbg)) {
            gomAddr = mgr; gomRva = rva;
            return true;
        }
    }
    say(" | entry: no gom");
    return false;
}
bool Game::find_instance(const std::vector<MemRegion>& regs, uint64_t hint, bool useNear, uint64_t& out, bool& fromNear) {
    fromNear = false;
    if (!kBattle) return false;
    const uint64_t hlo = (hint && hint > NEAR_RANGE) ? hint - NEAR_RANGE : 0;
    const uint64_t hhi = hint + NEAR_RANGE;

    struct Job { uint64_t base; uint32_t size; uint64_t dist; };
    std::vector<Job> jobs;
    for (const auto& r : regs) {
        if (!(r.type == MEM_PRIVATE && (r.protect & 0xEE) && r.size >= 0x10000)) continue;
        if (useNear && hint && (r.base + r.size < hlo || r.base > hhi)) continue;
        for (uint64_t off = 0; off < r.size; off += SCAN_CHUNK) {
            Job j;
            j.base = r.base + off;
            j.size = static_cast<uint32_t>(std::min<uint64_t>(SCAN_CHUNK, r.size - off));
            const uint64_t mid = j.base + j.size / 2;
            j.dist = (hint && mid > hint) ? (mid - hint) : (hint > mid ? hint - mid : 0);
            jobs.push_back(j);
        }
    }
    if (jobs.empty()) return false;
    if (useNear && hint) {
        std::stable_sort(jobs.begin(), jobs.end(), [](const Job& a, const Job& b) { return a.dist < b.dist; });
    }

    std::vector<uint8_t> buf(SCAN_CHUNK);
    for (const Job& j : jobs) {
        if (!mem_read(j.base, buf.data(), j.size)) continue;
        const uint8_t* p = buf.data();
        const uint32_t lim = j.size & ~7u;
        for (uint32_t i = 0; i + 8 <= lim; i += 8) {
            uint64_t v;
            memcpy(&v, p + i, 8);
            if (v != kBattle) continue;
            const uint64_t pos = j.base + i;
            if (validate_battle(pos, nullptr, true)) {
                out = pos;
                fromNear = useNear;
                return true;
            }
        }
    }
    return false;
}

bool Game::resolve(std::string& log) {
    const auto started=GetTickCount64();
    kBattle=rd_u64(g_gameAssemblyBase+sdk::BattleModel::TypeInfo);
    kChar=rd_u64(g_gameAssemblyBase+sdk::BattleCharacterModel::TypeInfo);
    gomRva=robrun::sdk::unity_native::unity_game_object_manager;
    if(!pl(kBattle)||!pl(kChar)){log="TypeInfo supplied not readable";return false;}
    uint64_t found=0;
    if(battle&&validate_battle(battle)){log="current battle validated";return true;}
    if(lastBattleHint&&validate_battle(lastBattleHint)){battle=lastBattleHint;log="cached battle validated";return true;}
    if(entry_battle(found,&log,false)&&validate_battle(found)){
        battle=found;lastBattleHint=found;save_cache();
        lastScanSec=float(GetTickCount64()-started)/1000;
        log="supplied TypeInfo and GOM resolved";
        update_camera(60);return true;
    }
    log="waiting for a valid BattleModel through supplied GOM";return false;
}

bool Game::refresh() {
    if (!battle || !kBattle) return false;
    bool ok = (rd_u64(battle) == kBattle);
    if (!ok) {
        
        uint64_t eb = 0;
        if (entry_battle(eb, nullptr, true) && eb != battle && validate_battle(eb)) {
            battle = eb;
            lastBattleHint = eb;
            clear_native_camera();
            ++worldEpoch;
            failCount = 0;
            save_cache();
            return true;
        }
    }
    if (ok) {
        const uint64_t e = rd_u64(battle + sdk::BattleModel::_BattleEntitiesModel_k__BackingField);
        const uint64_t c = rd_u64(battle + sdk::BattleModel::_BattleCameraModel_k__BackingField);
        const uint64_t i = rd_u64(battle + 0x50);
        const uint64_t w = pl(e) ? rd_u64(e + sdk::BattleEntitiesModel::_worldEntitiesModel) : 0;
        if (!pl(e) || !pl(c) || !pl(i) || !pl(w) || !class_is(rd_u64(w), "WorldEntitiesModel")) ok = false;
        else {
            if (w != world) { world = w; ++worldEpoch; clear_native_camera(); }
            ents = e; camObj = c; inputObj = i;
        }
    }
    if (!ok) {
        if (++failCount >= 8) clear_instance();
        return false;
    }
    failCount = 0;
    return true;
}

void Game::clear_native_camera(){nativeCam=0;managedCam=0;camFovOff=0;actualFov=0;}

bool Game::update_camera(float fov) {
    if (!pl(camObj)) { cam.valid = false; if (++camFail >= 30) { camFail = 0; clear_instance(); } return false; }
    rotation_aim::Quaternion orientation;
    if(!mem_read(camObj+sdk::BattleCameraModel::_Position_k__BackingField,&cam.pos,sizeof(Vec3))||
       !mem_read(camObj+sdk::BattleCameraModel::_Orientation_k__BackingField,&orientation,sizeof(orientation))){cam.valid=false;return false;}
    cam.fov = finite_clamp(fov,20.0f,150.0f,60.0f);
    
    
    cam.valid = rotation_aim::basis(orientation,cam);dbgCameraSkew=cam.valid?0.f:-1.f;
    if (!cam.valid) {
        if (++camFail >= 30) { camFail = 0; clear_instance(); }
        return false;
    }
    if(cam.valid){
        cam.fov=fovReader.sample(g_gameAssemblyBase,cam,cam.fov,automaticFov,
            [](uint64_t address,void* data,size_t bytes){return mem_read(address,data,bytes);});
        if(fovReader.finalCameraKnown)cam=fovReader.finalCamera;
    }
    camFail = 0;
    return true;
}






namespace { void skel_trace(const char* fmt, ...); }
static bool skel_early(uint64_t obj, uint64_t sm, uint64_t cfg, uint64_t arr, const char* why, int a = 0, int b = 0) {
    static uint64_t last = 0;
    const uint64_t n = GetTickCount64();
    if (n - last >= 4000) {
        last = n;
        skel_trace("early %s obj=0x%llX sm=0x%llX cfg=0x%llX arr=0x%llX a=%d b=%d",
            why, (unsigned long long)obj, (unsigned long long)sm, (unsigned long long)cfg,
            (unsigned long long)arr, a, b);
    }
    return false;
}

namespace {
struct SkQuat { float x = 0, y = 0, z = 0, w = 1; };
inline SkQuat sk_qmul(const SkQuat& a, const SkQuat& b) {
    return { a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y,
             a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
             a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w,
             a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z };
}
inline SkQuat sk_qnorm(SkQuat q) {
    const float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    if (!(l > 1e-6f) || !std::isfinite(l)) return { 0, 0, 0, 1 };
    return { q.x / l, q.y / l, q.z / l, q.w / l };
}
inline Vec3 sk_qrot(const SkQuat& q, const Vec3& v) {
    const Vec3 u{ q.x, q.y, q.z };
    const Vec3 t = u.cross(v) * 2.0f;
    return v + t * q.w + u.cross(t);
}
inline Vec3 sk_to_local(const Vec3& world, const Vec3& feet, float yawRad) {
    
    const float c = std::cos(yawRad), s = std::sin(yawRad);
    const float dx = world.x - feet.x, dy = world.y - feet.y, dz = world.z - feet.z;
    return Vec3(c * dx - s * dz, dy, s * dx + c * dz);
}
struct SkRawBone { Vec3 start{}, end{}; int parent = -1; int depth = 0; bool ok = false; };

void skel_trace(const char* fmt, ...) {
    const std::wstring path = exe_dir() + L"\\rreye.skel.log";
    FILE* f = nullptr;
    if (_wfopen_s(&f, path.c_str(), L"ab") != 0 || !f) return;
    char b[512]{};
    va_list ap; va_start(ap, fmt); vsnprintf_s(b, sizeof(b), _TRUNCATE, fmt, ap); va_end(ap);
    SYSTEMTIME st{}; GetLocalTime(&st);
    fprintf(f, "[%02u:%02u:%02u.%03u] %s\n", st.wHour, st.wMinute, st.wSecond, st.wMilliseconds, b);
    fclose(f);
}

bool read_skeleton(uint64_t obj, const Vec3& feet, float yawDeg, PlayerInfo& p) {
    const uint64_t sm = rd_u64(obj + sdk::BattleCharacterModel::_SkeletonModel_k__BackingField);
    if (!pl(sm)) return skel_early(obj, sm, 0, 0, "sm");
    const uint64_t cfg = rd_u64(sm + 0x10);
    const uint64_t arr = rd_u64(sm + 0x18);
    if (!pl(cfg) || !pl(arr)) return skel_early(obj, sm, cfg, arr, "cfg/arr");
    const int bc = rd_i32(cfg + 0x10, 0);
    const int bds = rd_i32(cfg + 0x14, 0);
    const int offLo = rd_i32(cfg + 0x18, 0);
    const int offMo = rd_i32(cfg + 0x1C, 0);
    const int offLn = rd_i32(cfg + 0x20, 0);
    const uint64_t hierArr = rd_u64(cfg + 0x28);
    const int mc = rd_i32(cfg + 0x30, 0);
    const int rootI = rd_i32(cfg + 0x34, -1);
    const int legsI = rd_i32(cfg + 0x38, -1);
    const int sp2I = rd_i32(cfg + 0x3C, -1);
    const int sp3I = rd_i32(cfg + 0x40, -1);
    const int neckI = rd_i32(cfg + 0x44, -1);
    const int head1I = rd_i32(cfg + 0x48, -1);
    const int head2I = rd_i32(cfg + 0x4C, -1);
    if (bc <= 0 || bc > 400 || bds < 4 || bds > 64 || mc <= 0 || mc > 8) return skel_early(obj, sm, cfg, arr, "cfgval", bc, bds);
    if (offLo < 0 || offMo < 0 || offLn < 0) return skel_early(obj, sm, cfg, arr, "off<0");
    if (offLo + 4 > bds || offMo + 4 > bds || offLn + 1 > bds) return skel_early(obj, sm, cfg, arr, "off>bds");
    if (rootI < 0 || rootI >= bc) return skel_early(obj, sm, cfg, arr, "root", rootI);

    const int dataLen = rd_i32(arr + 0x18, 0);
    if (dataLen <= 0) return skel_early(obj, sm, cfg, arr, "dataarr", dataLen);
    const size_t need = static_cast<size_t>(bc) * static_cast<size_t>(bds);
    if (static_cast<size_t>(dataLen) < need || need > 32768) return skel_early(obj, sm, cfg, arr, "datalen", dataLen, (int)need);
    
    std::vector<float> f(need, 0.0f);
    if (!mem_read(arr + 0x20, f.data(), need * sizeof(float))) return skel_early(obj, sm, cfg, arr, "dataread", dataLen);

    std::vector<int32_t> h(static_cast<size_t>(bc) * static_cast<size_t>(mc), -1);
    int dbgHLen = -1; bool dbgHRead = false;
    if (pl(hierArr)) {
        const int hLen = rd_i32(hierArr + 0x18, 0);
        dbgHLen = hLen;
        const size_t hNeed = static_cast<size_t>(bc) * static_cast<size_t>(mc);
        if (hLen > 0 && static_cast<size_t>(hLen) >= hNeed && hNeed <= 8192)
            dbgHRead = mem_read(hierArr + 0x20, h.data(), hNeed * sizeof(int32_t));
    }
    
    {
        static uint64_t lastDiag = 0;
        const uint64_t nowd = GetTickCount64();
        if (nowd - lastDiag >= 4000) {
            lastDiag = nowd;
            char hb[256]{}; size_t hp = 0;
            for (int i = 0; i < 14 && i < static_cast<int>(h.size()) && hp + 8 < sizeof(hb); ++i)
                hp += static_cast<size_t>(snprintf(hb + hp, sizeof(hb) - hp, "%d,", h[i]));
            skel_trace("diag hierArr=0x%llX hLen=%d hRead=%d h=[%s] f0=%.3f %.3f %.3f %.3f | %.3f %.3f %.3f %.3f | %.3f",
                (unsigned long long)hierArr, dbgHLen, dbgHRead ? 1 : 0, hb,
                f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7], f[8]);
        }
    }

    const SkQuat worldOrient = sk_qnorm({ 0.0f, std::sin(yawDeg * 0.5f), 0.0f, std::cos(yawDeg * 0.5f) });
    std::vector<SkRawBone> bones(bc);
    std::vector<uint8_t> visited(bc, 0);
    struct SkFrame { int b; Vec3 pos; SkQuat pw; int parent; int depth; };
    std::vector<SkFrame> stack;
    stack.reserve(bc);
    stack.push_back({ rootI, feet, worldOrient, -1, 0 });
    int visitedCount = 0;
    while (!stack.empty()) {
        const SkFrame fr = stack.back(); stack.pop_back();
        if (fr.b < 0 || fr.b >= bc || visited[fr.b]) continue;
        visited[fr.b] = 1;
        const size_t base = static_cast<size_t>(fr.b) * static_cast<size_t>(bds);
        if (base + static_cast<size_t>(bds) > f.size()) continue;
        const SkQuat lp = sk_qnorm({ f[base + offLo], f[base + offLo + 1], f[base + offLo + 2], f[base + offLo + 3] });
        const SkQuat mo = sk_qnorm({ f[base + offMo], f[base + offMo + 1], f[base + offMo + 2], f[base + offMo + 3] });
        float len = f[base + offLn];
        if (!std::isfinite(len) || std::fabs(len) > 10.0f) len = 0.0f;
        const SkQuat q1 = sk_qmul(fr.pw, lp);
        const Vec3 delta = sk_qrot(q1, Vec3(0.0f, 1.0f, 0.0f)) * len;
        SkRawBone& rb = bones[fr.b];
        rb.start = fr.pos; rb.end = fr.pos + delta; rb.parent = fr.parent; rb.depth = fr.depth;
        rb.ok = rb.start.finite() && rb.end.finite();
        ++visitedCount;
        const SkQuat childPW = sk_qmul(worldOrient, mo);
        for (int i = mc - 1; i >= 0; --i) {
            const int c = h[static_cast<size_t>(fr.b) * static_cast<size_t>(mc) + static_cast<size_t>(i)];
            if (c < 0 || c >= bc || visited[c]) continue;
            stack.push_back({ c, fr.pos + delta, childPW, fr.b, fr.depth + 1 });
        }
    }

    
    static uint64_t lastRawLog = 0;
    const uint64_t now = GetTickCount64();
    if (now - lastRawLog >= 4000) {
        lastRawLog = now;
        skel_trace("raw obj=0x%llX sm=0x%llX cfg=0x%llX bc=%d bds=%d lo=%d mo=%d ln=%d mc=%d root=%d legs=%d sp2=%d sp3=%d neck=%d h1=%d h2=%d visited=%d dlen=%d",
            (unsigned long long)obj, (unsigned long long)sm, (unsigned long long)cfg, bc, bds, offLo, offMo, offLn, mc,
            rootI, legsI, sp2I, sp3I, neckI, head1I, head2I, visitedCount, dataLen);
    }

    
    p.boneSegs.clear();
    for (int b = 0; b < bc && p.boneSegs.size() < 160; ++b) {
        if (!bones[b].ok || bones[b].depth > 48) continue;
        const float l = (bones[b].end - bones[b].start).length();
        if (l < 0.004f || l > 1.2f) continue;
        p.boneSegs.push_back({ bones[b].start, bones[b].end });
    }

    auto valid = [&](int i) { return i >= 0 && i < bc && bones[i].ok; };
    if (!valid(rootI) || !valid(legsI) || !valid(neckI) || !valid(head1I)) return false;
    const int chestI = valid(bones[neckI].parent < 0 ? -1 : bones[neckI].parent) ? bones[neckI].parent : (valid(sp3I) ? sp3I : -1);
    if (!valid(chestI)) return false;

    auto is_anc = [&](int anc, int x) {
        for (int it = 0; it < 64 && x >= 0 && x < bc; ++it) {
            if (x == anc) return true;
            x = bones[x].parent;
        }
        return false;
    };
    auto first_child = [&](int b) -> int {
        for (int i = 0; i < mc; ++i) {
            const int c = h[static_cast<size_t>(b) * static_cast<size_t>(mc) + static_cast<size_t>(i)];
            if (c >= 0 && c < bc && bones[c].ok) return c;
        }
        return -1;
    };
    struct Chain { std::vector<int> v; float len = 0; };
    auto build_chain = [&](int c) -> Chain {
        Chain ch;
        int cur = c;
        for (int it = 0; it < 20 && cur >= 0 && cur < bc && bones[cur].ok; ++it) {
            ch.v.push_back(cur);
            ch.len += (bones[cur].end - bones[cur].start).length();
            cur = first_child(cur);
        }
        return ch;
    };

    Vec3 L[SK_COUNT]{};
    bool usedArm[2]{ false, false }, usedLeg[2]{ false, false };

    
    const int hipsI = legsI;
    const int spineI = valid(sp2I) ? sp2I : chestI;
    L[SK_HIPS] = bones[hipsI].start;
    L[SK_SPINE] = bones[spineI].start;
    L[SK_CHEST] = bones[chestI].start;
    L[SK_NECK] = bones[neckI].start;
    L[SK_HEAD] = bones[head1I].start;
    L[SK_HEADTOP] = valid(head2I) ? bones[head2I].end : bones[head1I].end;

    
    std::vector<Chain> arms;
    for (int b = 0; b < bc; ++b) {
        if (!bones[b].ok || bones[b].parent != chestI) continue;
        if (is_anc(b, neckI)) continue;
        Chain ch = build_chain(b);
        if (!ch.v.empty() && ch.len > 0.02f) arms.push_back(std::move(ch));
    }
    std::sort(arms.begin(), arms.end(), [](const Chain& a, const Chain& b) { return a.len > b.len; });
    for (size_t k = 0; k < arms.size() && k < 2; ++k) {
        const auto& cv = arms[k].v;
        const int n = static_cast<int>(cv.size());
        int sh, ua, el, wr, he;
        Vec3 handEnd;
        if (n >= 4) {
            sh = cv[0]; ua = cv[1]; el = cv[2]; wr = cv[3]; handEnd = bones[cv[3]].end;
        } else if (n == 3) {
            sh = cv[0]; ua = cv[0]; el = cv[1]; wr = cv[2]; handEnd = bones[cv[2]].end;
        } else if (n == 2) {
            sh = cv[0]; ua = cv[0]; el = cv[1]; wr = cv[1]; handEnd = bones[cv[1]].end;
        } else {
            sh = cv[0]; ua = cv[0]; el = cv[0]; wr = cv[0]; handEnd = bones[cv[0]].end;
        }
        int side = sk_to_local(bones[el].start, feet, yawDeg).x > 0.0f ? 0 : 1;
        if (usedArm[side]) { if (!usedArm[1 - side]) side = 1 - side; else continue; }
        usedArm[side] = true;
        const int o = side == 0 ? SK_SHOULDER_A : SK_SHOULDER_B;
        L[o + 0] = bones[sh].start;
        L[o + 1] = bones[ua].start;
        L[o + 2] = bones[el].start;
        L[o + 3] = bones[wr].start;
        L[o + 4] = handEnd;
    }

    
    std::vector<Chain> legs;
    for (int b = 0; b < bc; ++b) {
        if (!bones[b].ok || bones[b].parent != hipsI) continue;
        if (is_anc(b, spineI)) continue;
        Chain ch = build_chain(b);
        if (!ch.v.empty() && ch.len > 0.02f) legs.push_back(std::move(ch));
    }
    std::sort(legs.begin(), legs.end(), [](const Chain& a, const Chain& b) { return a.len > b.len; });
    for (size_t k = 0; k < legs.size() && k < 2; ++k) {
        const auto& cv = legs[k].v;
        const int n = static_cast<int>(cv.size());
        int th = cv[0], kn, an, toe, tnd;
        Vec3 toeEnd;
        if (n >= 4) {
            th = cv[0]; kn = cv[1]; an = cv[2]; toe = cv[3]; toeEnd = bones[cv[3]].end;
        } else if (n == 3) {
            th = cv[0]; kn = cv[1]; an = cv[2]; toe = cv[2]; toeEnd = bones[cv[2]].end;
        } else if (n == 2) {
            th = cv[0]; kn = cv[1]; an = cv[1]; toe = cv[1]; toeEnd = bones[cv[1]].end;
        } else {
            th = cv[0]; kn = cv[0]; an = cv[0]; toe = cv[0]; toeEnd = bones[cv[0]].end;
        }
        int side = sk_to_local(bones[an].start, feet, yawDeg).x > 0.0f ? 0 : 1;
        if (usedLeg[side]) { if (!usedLeg[1 - side]) side = 1 - side; else continue; }
        usedLeg[side] = true;
        const int o = side == 0 ? SK_THIGH_A : SK_THIGH_B;
        L[o + 0] = bones[th].start;
        L[o + 1] = bones[kn].start;
        L[o + 2] = bones[an].start;
        L[o + 3] = bones[toe].start;
        L[o + 4] = toeEnd;
        (void)tnd;
    }

    for (int i = 0; i < SK_COUNT; ++i) p.skel[i] = L[i];
    p.skelValid = usedArm[0] && usedArm[1] && usedLeg[0] && usedLeg[1];
    return p.skelValid;
}






static bool tr_like(uint64_t nat) {
    if (!pl(nat)) return false;
    const uint64_t hier = rd_u64(nat + 0x28);
    const int idx = rd_i32(nat + 0x30, -1);
    const int cc = rd_i32(nat + 0x58, -1);
    return pl(hier) && idx >= 0 && idx < 500000 && cc >= 0 && cc < 4096;
}
static bool unity_world_pos(uint64_t nat, Vec3& out, FramePoseCache* cache = nullptr) {
    const uint64_t hier = rd_u64(nat + 0x28);
    const int idx = rd_i32(nat + 0x30, -1);
    if (!pl(hier) || idx < 0 || idx > 500000) return false;
    const uint64_t mats = rd_u64(hier + 0x18);
    const uint64_t parr = rd_u64(hier + 0x20);
    if (!pl(mats) || !pl(parr)) return false;
    auto load = [&](int index, FramePoseCache::Node& node) {
        if (cache) return cache->get(mats,parr,index,node,
            [](uint64_t address,void* data,size_t bytes) { return mem_read(address,data,bytes); });
        return mem_read(mats+uint64_t(index)*48,node.trs,sizeof(node.trs)) &&
               mem_read(parr+uint64_t(index)*4,&node.parent,sizeof(node.parent));
    };
    FramePoseCache::Node node;
    if (!load(idx,node)) return false;
    Vec3 v{node.trs[0],node.trs[1],node.trs[2]};
    int cur=node.parent,guard=0;
    while (cur >= 0 && guard++ < 128) {
        if (cur > 500000 || !load(cur,node)) return false;
        const float* pm=node.trs;
        v.x *= pm[8]; v.y *= pm[9]; v.z *= pm[10];
        const float qx=pm[4],qy=pm[5],qz=pm[6],qw=pm[7];
        const float cx=qy*v.z-qz*v.y+qw*v.x;
        const float cy=qz*v.x-qx*v.z+qw*v.y;
        const float cz=qx*v.y-qy*v.x+qw*v.z;
        v={v.x+2.f*(qy*cz-qz*cy),v.y+2.f*(qz*cx-qx*cz),v.z+2.f*(qx*cy-qy*cx)};
        v.x+=pm[0];v.y+=pm[1];v.z+=pm[2];
        cur=node.parent;
    }
    if (cur>=0) return false;
    out=v; return v.finite();
}
static void collect_rig_bones(uint64_t root, uint64_t out[SK_COUNT]) {
    static const char* const names[SK_COUNT] = {
        "M_spine_1_jnt", "M_spine_2_jnt", "M_spine_3_jnt", "M_neck_jnt", "M_head_1_jnt", "M_head_2_jnt",
        "R_arm_0_jnt", "R_arm_1_jnt", "R_arm_2_jnt", "R_arm_3_jnt", nullptr,
        "L_arm_0_jnt", "L_arm_1_jnt", "L_arm_2_jnt", "L_arm_3_jnt", nullptr,
        "R_leg_1_jnt", "R_leg_2_jnt", "R_leg_3_jnt", "R_foot_1_jnt", "R_foot_2_jnt",
        "L_leg_1_jnt", "L_leg_2_jnt", "L_leg_3_jnt", "L_foot_1_jnt", "L_foot_2_jnt"
    };
    for (int i = 0; i < SK_COUNT; ++i) out[i] = 0;
    int found = 0;
    for (int i = 0; i < SK_COUNT; ++i) if (!names[i]) ++found; 
    std::vector<uint64_t> st{ root };
    int guard = 0;
    while (!st.empty() && guard++ < 4000 && found < SK_COUNT) {
        const uint64_t cur = st.back(); st.pop_back();
        if (!pl(cur)) continue;
        const uint64_t go = rd_u64(cur + 0x20);
        if (pl(go)) {
            char nm[64]{};
            if (read_ascii(rd_u64(go + 0x50), nm, sizeof(nm))) {
                for (int i = 0; i < SK_COUNT; ++i) {
                    if (names[i] && !out[i] && strcmp(nm, names[i]) == 0) { out[i] = cur; ++found; break; }
                }
            }
        }
        const int cc = rd_i32(cur + 0x58, 0);
        const uint64_t arr = rd_u64(cur + 0x48);
        if (cc > 0 && cc < 512 && pl(arr)) {
            for (int k = cc - 1; k >= 0; --k) {
                const uint64_t ch = rd_u64(arr + (uint64_t)k * 8);
                if (pl(ch)) st.push_back(ch);
            }
        }
    }
}
} 

void Game::sync_char_rigs(std::vector<PlayerInfo>& ps) {
    const uint64_t now = GetTickCount64();
    
    
    static thread_local FramePoseCache poseCache;
    poseCache.begin_frame();
    const auto poseStart=std::chrono::steady_clock::now();
    for (auto& r : charRigs) {
        if (!r.rootNat) { r.ok = false; continue; }
        r.stamp = now;
        Vec3 rp{};
        if (!unity_world_pos(r.rootNat, rp, &poseCache)) { r.ok = false; r.rootNat = 0; continue; }
        r.rootPos = rp;
        bool ok = true;r.readMask=0;
        if(now>=r.nextBoneRefresh){
            bool missing=false;
            for(int joint:{0,1,2,3,4,6,7,8,9,11,12,13,14,16,17,18,19,21,22,23,24})
                if(!r.bones[joint]){missing=true;break;}
            if(missing){collect_rig_bones(r.rootNat,r.bones);r.handsDiscovered=false;}
            r.nextBoneRefresh=now+500;
        }
        for (int i = 0; i < SK_COUNT; ++i) {
            if (r.bones[i]) {
                if (!unity_world_pos(r.bones[i], r.joints[i], &poseCache))ok=false;
                else r.readMask|=uint32_t(1)<<i;
            }
            else if (i == SK_HEADTOP || i == SK_HANDEND_A || i == SK_HANDEND_B || i == SK_TOEEND_A || i == SK_TOEEND_B)
                r.joints[i] = Vec3{};
            else { ok = false; break; }
        }
        if (!ok) { r.ok = false; continue; }
        auto derive = [&](int idx, int from, int toward, float len) {
            if (r.bones[idx]) return;
            const Vec3 d = (r.joints[from] - r.joints[toward]).normalized();
            r.joints[idx] = r.joints[from] + d * len;
        };
        derive(SK_HANDEND_A, SK_HAND_A, SK_FOREARM_A, 0.14f);
        derive(SK_HANDEND_B, SK_HAND_B, SK_FOREARM_B, 0.14f);
        derive(SK_TOEEND_A, SK_TOE_A, SK_FOOT_A, 0.10f);
        derive(SK_TOEEND_B, SK_TOE_B, SK_FOOT_B, 0.10f);
        derive(SK_HEADTOP, SK_HEAD, SK_NECK, 0.17f);
        r.handPose.clear();
        if(detailedSkeleton){
            
            
            if(!r.handsDiscovered){
                auto children=[](uint64_t transform){
                    std::vector<uint64_t> result;
                    const int count=rd_i32(transform+0x58,0);
                    const uint64_t array=rd_u64(transform+0x48);
                    if(count<1||count>128||!pl(array))return result;
                    result.resize(size_t(count));
                    if(!mem_read(array,result.data(),result.size()*sizeof(uint64_t)))result.clear();
                    return result;
                };
                auto name=[](uint64_t transform){
                    char text[96]{};const auto go=rd_u64(transform+0x20);
                    if(pl(go)&&read_ascii(rd_u64(go+0x50),text,sizeof(text)))return std::string(text);
                    return std::string{};
                };
                r.hands[0]=hand_skeleton::discover(r.bones[SK_HAND_A],children,name);
                r.hands[1]=hand_skeleton::discover(r.bones[SK_HAND_B],children,name);
                r.handsDiscovered=true;
            }
            
            
            if((r.rootPos-cam.pos).length()<=80.f)
                for(const auto& hand:r.hands)
                    for(const auto& segment:hand_skeleton::pose(hand,[&](uint64_t transform,Vec3& point){
                        return unity_world_pos(transform,point,&poseCache);
                    }))r.handPose.push_back({segment.a,segment.b,true});
        }
        r.ok = true;
    }
    dbgPoseMs=std::chrono::duration<float,std::milli>(std::chrono::steady_clock::now()-poseStart).count();
    dbgPoseReads=poseCache.reads; dbgPoseHits=poseCache.hits;
    bool needScan = false;
    for (const auto& p : ps) {
        if (p.dead) continue;
        bool found = false;
        for (const auto& r : charRigs) {
            const bool owner = r.ownerObj == p.obj && r.ownerId == p.id;
            const pose_binding::Actor actor{p.obj,p.id,p.poseAnchor(),p.inVehicle,p.seatAnchorKnown};
            if (r.ok && ((owner && pose_binding::within_range(actor,r.rootPos,true)) ||
                (!r.ownerObj && pose_binding::within_range(actor,r.rootPos,false)))) { found = true; break; }
        }
        if (!found) { needScan = true; break; }
    }
    if (!needScan) {
        rigScanHead = rigScanCursor = 0;
        rigScanNodes = 0;
    } else {
        if (!rigScanCursor && now - charRigScanAt >= 1200) {
            charRigScanAt = now;
            uint64_t mgr = gomAddr;
            if (!pl(mgr) && gomRva) {
                const uint64_t up = find_module_peb(L"UnityPlayer.dll");
                if (up) mgr = rd_u64(up + gomRva);
            }
            rigScanHead = pl(mgr) ? rd_u64(mgr + robrun::sdk::unity_native::active_head) : 0;
            rigScanCursor = rigScanHead;
            rigScanNodes = 0;
        }
        
        
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(2);
        for (int slice = 0; slice < 256 && pl(rigScanCursor); ++slice) {
            if (slice && std::chrono::steady_clock::now() >= deadline) break;
            uint64_t nb[3]{};
            if (!mem_read(rigScanCursor, nb, sizeof(nb))) { rigScanCursor = 0; break; }
            const uint64_t next = nb[1], go = nb[2];
            ++rigScanNodes;
            bool added = false;
            if (pl(go)) {
                char nm[64]{};
                if (read_ascii(rd_u64(go + 0x50), nm, sizeof(nm)) && strcmp(nm, "mainRigBody") == 0) {
                    const uint64_t pool = rd_u64(go + 0x20);
                    const int cnt = rd_i32(go + 0x30, 0);
                    uint64_t nat = 0;
                    if (pl(pool) && cnt > 0 && cnt < 64) {
                        for (int i = 0; i < std::min(cnt, 8) && !nat; ++i) {
                            const uint64_t candidate = rd_u64(pool + (uint64_t)i * 0x10 + 8);
                            if (tr_like(candidate)) nat = candidate;
                        }
                    }
                    bool known = false;
                    for (const auto& r : charRigs) if (r.rootNat == nat) { known = true; break; }
                    Vec3 rp{};
                    if (!known && nat && unity_world_pos(nat, rp)) {
                        bool match = false;
                        for (const auto& p : ps) {
                            const pose_binding::Actor actor{p.obj,p.id,p.poseAnchor(),p.inVehicle,p.seatAnchorKnown};
                            if (!p.dead && pose_binding::within_range(actor,rp,false)) { match = true; break; }
                        }
                        if (match) {
                            CharRig rig;
                            rig.rootNat = nat; rig.rootPos = rp;
                            collect_rig_bones(nat, rig.bones);
                            static constexpr int required[] = { 0,1,2,3,4,6,7,8,9,11,12,13,14,16,17,18,19,21,22,23,24 };
                            bool complete = true;
                            for (int joint : required) if (!rig.bones[joint]) { complete = false; break; }
                            if (complete || (rig.bones[SK_HIPS] && rig.bones[SK_HEAD])) {
                                
                                
                                rig.ok = false;
                                charRigs.push_back(rig);
                                added = true;
                            }
                        }
                    }
                }
            }
            rigScanCursor = next;
            if (!pl(next) || next == rigScanHead || rigScanNodes >= 200000) {
                gom_trace("rigs: incremental scan nodes=%u cached=%zu", rigScanNodes, charRigs.size());
                rigScanHead = rigScanCursor = 0;
                charRigScanAt = now;
                break;
            }
            
            if (added) break;
        }
    }
    
    
    charRigs.erase(std::remove_if(charRigs.begin(), charRigs.end(), [&](const CharRig& r) {
        if (!r.rootNat) return true;
        for (const auto& p : ps) {
            if (p.dead) continue;
            const pose_binding::Actor actor{p.obj,p.id,p.poseAnchor(),p.inVehicle,p.seatAnchorKnown};
            if (r.ownerObj == p.obj && r.ownerId == p.id &&
                pose_binding::within_range(actor,r.rootPos,true)) return false;
            if (!r.ownerObj && pose_binding::within_range(actor,r.rootPos,false)) return false;
        }
        return true;
    }), charRigs.end());
    std::vector<pose_binding::Actor> actors;
    std::vector<size_t> actorIndex;
    for (size_t i=0;i<ps.size();++i) {
        ps[i].skelValid=false;ps[i].boneSegs.clear();
        if (!ps[i].dead) { actors.push_back({ps[i].obj,ps[i].id,ps[i].poseAnchor(),ps[i].inVehicle,ps[i].seatAnchorKnown}); actorIndex.push_back(i); }
    }
    std::vector<pose_binding::Rig> rigs;
    for (const auto& r : charRigs) rigs.push_back({r.ownerObj,r.ownerId,r.rootPos,r.ok});
    const auto matches=pose_binding::bind(actors,rigs);
    static uint64_t lastBindingLog=0;
    if (now-lastBindingLog>=4000) {
        lastBindingLog=now;
        size_t bound=0,valid=0;
        for (int match : matches) if (match>=0) ++bound;
        for (const auto& rig : rigs) if (rig.valid) ++valid;
        gom_trace("rig binding: players=%zu rigs=%zu valid=%zu bound=%zu",actors.size(),rigs.size(),valid,bound);
    }
    for (size_t i=0;i<charRigs.size();++i) {
        charRigs[i].ownerObj=rigs[i].owner; charRigs[i].ownerId=rigs[i].ownerId;
    }
    for (size_t i=0;i<matches.size();++i) {
        if (matches[i]<0) continue;
        auto& p=ps[actorIndex[i]];
        const auto& rig=charRigs[size_t(matches[i])];
        for (int joint=0;joint<SK_COUNT;++joint) p.skel[joint]=rig.joints[joint];
        p.skelValid=true;
        p.head=p.skel[SK_HEADTOP];
        if(detailedSkeleton){
            static constexpr int edges[][2]={
                {SK_HIPS,SK_SPINE},{SK_SPINE,SK_CHEST},{SK_CHEST,SK_NECK},{SK_NECK,SK_HEAD},{SK_HEAD,SK_HEADTOP},
                {SK_CHEST,SK_SHOULDER_A},{SK_SHOULDER_A,SK_UPPERARM_A},{SK_UPPERARM_A,SK_FOREARM_A},{SK_FOREARM_A,SK_HAND_A},
                {SK_CHEST,SK_SHOULDER_B},{SK_SHOULDER_B,SK_UPPERARM_B},{SK_UPPERARM_B,SK_FOREARM_B},{SK_FOREARM_B,SK_HAND_B},
                {SK_HIPS,SK_THIGH_A},{SK_THIGH_A,SK_SHIN_A},{SK_SHIN_A,SK_FOOT_A},{SK_FOOT_A,SK_TOE_A},{SK_TOE_A,SK_TOEEND_A},
                {SK_HIPS,SK_THIGH_B},{SK_THIGH_B,SK_SHIN_B},{SK_SHIN_B,SK_FOOT_B},{SK_FOOT_B,SK_TOE_B},{SK_TOE_B,SK_TOEEND_B}};
            for(auto edge:edges)
                if(rig.bones[edge[0]]&&rig.bones[edge[1]])
                    p.boneSegs.push_back({p.skel[edge[0]],p.skel[edge[1]],false});
            p.boneSegs.insert(p.boneSegs.end(),rig.handPose.begin(),rig.handPose.end());
        }
    }
}

void Game::collect_players(std::vector<PlayerInfo>& out) {
    out.clear();
    dbgChars = 0; dbgLocalHits = 0;identitySamples.clear();dbgNpcExcluded=0;
    if (!pl(battle)) return;
    const uint64_t e = rd_u64(battle + sdk::BattleModel::_BattleEntitiesModel_k__BackingField);
    if (!pl(e)) return;
    const uint64_t w = rd_u64(e + sdk::BattleEntitiesModel::_worldEntitiesModel);
    if (!pl(w)) return;
    const auto sources=actor_sources::collect(e,w,kChar,rd_u64(g_gameAssemblyBase+0x8eff068),
        [](uint64_t address,void* data,size_t bytes){return mem_read(address,data,bytes);});
    if(identityWorld!=w||GetTickCount64()>=nextIdentityRefresh){
        auto read=[](uint64_t address,void* data,size_t bytes){return mem_read(address,data,bytes);};
        identityRoster=player_identity::roster(battle,read);
        player_identity::entity_models(e,identityRoster,read);
        player_identity::npc_models(w,identityRoster,read);
        identityWorld=w;nextIdentityRefresh=GetTickCount64()+250;
    }
    const auto& roster=identityRoster;
    dbgRosterPlayers=int(roster.entities.size());dbgUnknownActors=0;
    const uint64_t playerEntity=rd_u64(e+0x88);
    const uint64_t localServer=pl(playerEntity)?rd_u64(playerEntity+0x20):0;

    std::vector<PlayerInfo> tmp;
    tmp.reserve(sources.size());
    for(const auto& source:sources){
        const int key=source.id;
        const uint64_t obj=source.model;
        const uint64_t server=source.server;
        if(!pl(obj))continue;
        uint8_t hdr[0x60];
        if (!mem_read(obj, hdr, sizeof(hdr))) continue;
        uint64_t klass = 0;
        memcpy(&klass, hdr, 8);
        if (kChar) { if (klass != kChar) continue; }
        else if (!class_is(klass, "BattleCharacterModel")) continue;
        ++dbgChars;
        const bool playerLink=pl(rd_u64(obj+sdk::BattleCharacterModel::_PlayerBattleModel_k__BackingField));
        const auto identity=obj==localServer?player_identity::Kind::Player:
            player_identity::classify(key,playerLink,roster,obj);
        identitySamples.push_back({key,identity==player_identity::Kind::Player,identity==player_identity::Kind::Npc,{},{}});
        if(!player_identity::eligible(identity)){++dbgNpcExcluded;continue;}
        if(identity==player_identity::Kind::Unknown)++dbgUnknownActors;

        const uint64_t tr = rd_u64(obj + sdk::BattleCharacterModel::_Transform_k__BackingField);
        if (!pl(tr)) continue;
        auto visualTransform=actor_sources::transform(tr,[](uint64_t address,void* bytes,size_t count){return mem_read(address,bytes,count);});
        if(!visualTransform)continue;
        Vec3 visualPosition=visualTransform->first;float visualYaw=visualTransform->second;
        std::string positionSource=source.source;
        
        
        if(pl(source.client)){
            const auto movement=rd_u64(source.client+0x30);Vec3 clientPosition;
            if(pl(movement)&&mem_read(movement+0x10,&clientPosition,sizeof(clientPosition))&&
                actor_sources::validPosition(clientPosition)&&(clientPosition-visualPosition).length()<30.f){
                visualPosition=clientPosition;positionSource="client-movement";
            }
        }
        const uint64_t data = rd_u64(server + sdk::BattleCharacterModel::_Data_k__BackingField);
        if (!pl(data)) continue;
        const uint64_t common = rd_u64(data + 0x20);
        std::string role, weapon;
        if (pl(common)) {
            role = ref_string(common + 0x20);
            weapon = ref_string(common + 0xB8);
        }
        

        PlayerInfo p;
        p.obj = obj;p.serverObj=server;p.clientObj=source.client;p.positionSource=positionSource;
        p.id = key;
        auto nickname=rd_u64(obj+sdk::BattleCharacterModel::_Nickname_k__BackingField);
        
        const uint64_t nicknameData=pl(nickname)?rd_u64(nickname+0x10):0;
        auto nicknameValue=pl(nicknameData)?u_string(rd_u64(nicknameData+0x18),96):std::string{};
        if(nicknameValue.empty()){
            const uint64_t publicData=rd_u64(data+0x30);
            const uint64_t publicName=pl(publicData)?rd_u64(publicData+0x48):0;
            if(pl(publicName))nicknameValue=u_string(rd_u64(publicName+0x18),96);
        }
        p.name=nicknameValue.empty()?L"ID "+std::to_wstring(key):ascii_to_wide(nicknameValue);
        identitySamples.back().name=nicknameValue;identitySamples.back().role=role;
        p.role = ascii_to_wide(role);
        p.roleKind = role_kind_of(role);
        p.weapon = ascii_to_wide(weapon);
        
        
        const uint64_t inVehicleModel = rd_u64(obj + sdk::BattleCharacterModel::_InVehicleModel_k__BackingField);
        
        if (pl(inVehicleModel) && pl(rd_u64(inVehicleModel))) {
            const uint64_t entity = rd_u64(inVehicleModel + 0x10);
            int32_t value = -1;
            if (pl(entity) && mem_read(entity + 0x18, &value, sizeof(value))) {
                p.vehicleEntityId = value;
                p.inVehicle = value >= 0 && value < 10000000;
                const uint64_t seatData=rd_u64(inVehicleModel+0x18);
                const uint64_t seatDescription=pl(seatData)?rd_u64(seatData+0x18):0;
                if(pl(seatDescription))p.seatKey=u_string(rd_u64(seatDescription+0x10),64);
            }
        }
        if(pl(common)){
            const uint64_t replicatedVehicle=rd_u64(common+0xf0);int vehicle=-1;
            if(pl(replicatedVehicle)&&mem_read(replicatedVehicle+0x18,&vehicle,sizeof(vehicle))&&vehicle>=-1&&vehicle<10000000){
                p.vehicleEntityId=vehicle;p.inVehicle=vehicle>=0;
            }
        }
        p.feet = visualPosition;identitySamples.back().position=visualPosition;identitySamples.back().positionSource=positionSource;
        p.yaw = visualYaw;
        
        const uint64_t lookModel = rd_u64(obj + sdk::BattleCharacterModel::_LookDirection_k__BackingField);
        Vec3 direction{};
        if (pl(lookModel) && mem_read(lookModel + 0x10, &direction, sizeof(direction))) {
            const float length = direction.length();
            if (direction.finite() && length > .5f && length < 1.5f) {
                p.lookDirection = direction * (1.f / length);
                p.hasLookDirection = true;
            }
        }
        p.head = p.feet + Vec3(0.0f, 1.75f, 0.0f);
        p.distance = (p.feet - cam.pos).length();
        

        const bool isLocalFlag = playerLink;
        if (isLocalFlag) ++dbgLocalHits;
        p.isPlayer=obj==localServer||player_identity::confirmed(p.id,isLocalFlag,roster,obj);
        
        

        int hp = -1;
        const uint64_t priv = rd_u64(data + 0x28);
        if (pl(priv)) {
            const uint64_t hm = rd_u64(priv + 0x38);
            if (pl(hm) && class_is(rd_u64(hm), "IntData")) {
                const int32_t v = rd_i32(hm + 0x18, -1);
                if (v >= 0 && v <= 2000) { hp = v; p.hasHealth = true; }
            }
        }
        
        
        const uint64_t privateModel=rd_u64(obj+sdk::BattleCharacterModel::_PrivateModel_k__BackingField);
        const uint64_t healthModel=pl(privateModel)?rd_u64(privateModel+sdk::BattleCharacterPrivateModel::_Health_k__BackingField):0;
        if(pl(healthModel)&&class_is(rd_u64(healthModel),"HealthModel")){
            uint64_t value=rd_u64(healthModel+sdk::HealthModel::_health);
            int amount=pl(value)?rd_i32(value+0x18,-1):rd_i32(healthModel+sdk::HealthModel::_health,-1);
            int maximum=rd_i32(healthModel+sdk::HealthModel::_maxAmount,100);
            if(amount>=0&&maximum>0&&maximum<=2000&&amount<=maximum){hp=amount;p.hasHealth=true;p.maxHealth=maximum;}
        }
        const uint64_t deadModel=rd_u64(obj+sdk::BattleCharacterModel::_IsDead_k__BackingField);
        const uint64_t deadData=pl(deadModel)?rd_u64(deadModel+0x10):0;
        if(pl(deadData)){
            uint8_t value=0;
            if(mem_read(deadData+0x18,&value,sizeof(value))&&value<=1)p.dead=value!=0;
        }
        p.health = p.dead?0:hp;
        if (p.hasHealth && hp == 0) p.dead = true;

        const uint64_t pub = rd_u64(data + 0x30);
        if (pl(pub)) {
            const uint64_t am = rd_u64(pub + 0x38);
            if (pl(am)) p.armor = rd_u8(am + 0x18, 0) ? 1 : 0;
        }

        tmp.push_back(p);
    }

    
    int localIdx = -1;
    float bestD = 1e30f;
    for (size_t i = 0; i < tmp.size(); ++i) {
        if(pl(localServer)){
            if(tmp[i].obj==localServer||tmp[i].serverObj==localServer){localIdx=static_cast<int>(i);tmp[i].isPlayer=true;break;}
            continue;
        }
        if (!pl(rd_u64(tmp[i].obj + sdk::BattleCharacterModel::_PlayerBattleModel_k__BackingField))) continue;
        const float dx = tmp[i].feet.x - cam.pos.x, dy = tmp[i].feet.y - cam.pos.y, dz = tmp[i].feet.z - cam.pos.z;
        const float dd = dx * dx + dy * dy + dz * dz;
        if (dd < bestD) { bestD = dd; localIdx = static_cast<int>(i); }
    }
    
    
    std::unordered_map<int,std::string> actorNames;std::unordered_set<int> requiredVehicles;
    for(const auto& actor:tmp){
        actorNames[actor.id]=actor.name.empty()?"ID "+std::to_string(actor.id):
            std::string(actor.name.begin(),actor.name.end());
        if(actor.inVehicle)requiredVehicles.insert(actor.vehicleEntityId);
    }
    vehicles=world_features::vehicles(w,cam,[](uint64_t address,void* data,size_t bytes){return mem_read(address,data,bytes);},
        actorNames,vehicleEspEnabled,vehicleMaxDistance,requiredVehicles);
    for(auto& actor:tmp)if(actor.inVehicle)
        for(const auto& vehicle:vehicles)if(vehicle.id==actor.vehicleEntityId)
            for(const auto& seat:vehicle.seats)
                if(seat.occupied&&seat.entity==actor.id&&seat.worldKnown){
                    actor.seatAnchor=seat.world;actor.seatAnchorKnown=true;break;
                }
    const auto group=world_features::parties(battle,w,[](uint64_t address,void* data,size_t bytes){return mem_read(address,data,bytes);});
    const int thisLocalId=localIdx>=0?tmp[size_t(localIdx)].id:-1;
    const int thisLocalRole=localIdx>=0?tmp[size_t(localIdx)].roleKind:0;
    const auto localParty=group.contains(thisLocalId)?group.at(thisLocalId):0;
    partyMembers=0;
    if(localParty)for(const auto& item:group)if(item.second==localParty)partyMembers++;
    for(auto& actor:tmp){
        const auto party=group.contains(actor.id)?group.at(actor.id):0;
        actor.samePolice=world_features::alliedPolice(thisLocalRole,actor.roleKind);
        actor.sameParty=world_features::sameParty(localParty,party);
        actor.teammate=actor.samePolice||actor.sameParty;
    }
    
    
    sync_char_rigs(tmp);
    if (localIdx >= 0) {
        localId = tmp[localIdx].id;
        localRole = tmp[localIdx].role;
        localRoleKind = tmp[localIdx].roleKind;
        localAlive = !tmp[localIdx].dead;
        {
            static uint64_t lastSkelLog = 0;
            const uint64_t now = GetTickCount64();
            if (now - lastSkelLog >= 4000) {
                lastSkelLog = now;
                const PlayerInfo& lp = tmp[localIdx];
                char b[640]{};
                if (lp.skelValid) {
                    const Vec3& hh = lp.skel[SK_HEAD];
                    const Vec3& hp = lp.skel[SK_HIPS];
                    const Vec3& ha = lp.skel[SK_HAND_A];
                    const Vec3& hb = lp.skel[SK_HAND_B];
                    const Vec3& fa = lp.skel[SK_FOOT_A];
                    const Vec3& pa = lp.skel[SK_TOEEND_A];
                    const float dxf = (pa - fa).length();
                    snprintf(b, sizeof(b), "local obj=0x%llX valid=1 segs=%zu hips=(%.2f,%.2f,%.2f) head=(%.2f,%.2f,%.2f) dH=%.2f handA=(%.2f,%.2f,%.2f) handB=(%.2f,%.2f,%.2f) footA=(%.2f,%.2f,%.2f) footLen=%.2f",
                        (unsigned long long)lp.obj, lp.boneSegs.size(), hp.x, hp.y, hp.z, hh.x, hh.y, hh.z,
                        hh.y - hp.y, ha.x, ha.y, ha.z, hb.x, hb.y, hb.z, fa.x, fa.y, fa.z, dxf);
                } else {
                    snprintf(b, sizeof(b), "local obj=0x%llX valid=0 segs=%zu feet=(%.2f,%.2f,%.2f) yaw=%.1f",
                        (unsigned long long)lp.obj, lp.boneSegs.size(), lp.feet.x, lp.feet.y, lp.feet.z, lp.yaw);
                }
                skel_trace("%s", b);
            }
        }
        for (size_t i = 0; i < tmp.size(); ++i) {
            tmp[i].local = (static_cast<int>(i) == localIdx);
            
            const bool teamRole = (localRoleKind == 1 || localRoleKind == 2) && tmp[i].roleKind == localRoleKind;
            const bool lobbyRole = localRoleKind == 0 && !localRole.empty() && tmp[i].role == localRole;
            tmp[i].teammate = !tmp[i].local && (tmp[i].samePolice || tmp[i].sameParty);
        }
    } else {
        localId = 0;
        localRoleKind = 0;
        localRole.clear();
        localAlive = false;
    }
    poseDiagnostics.clear();
    if(poseDiagnosticsEnabled)for(const auto& actor:tmp){
        PoseSample sample;sample.id=actor.id;sample.vehicle=actor.vehicleEntityId;
        sample.bound=actor.skelValid;sample.seatAnchorKnown=actor.seatAnchorKnown;
        const CharRig* chosen=nullptr;float nearest=INFINITY;
        for(const auto& rig:charRigs){
            if(rig.ownerObj&&rig.ownerObj!=actor.obj)continue;
            const float distance=(rig.rootPos-actor.poseAnchor()).length();
            if(distance<nearest){nearest=distance;chosen=&rig;}
        }
        if(chosen){
            sample.bindingDistance=nearest;
            for(int joint=0;joint<SK_COUNT;joint++)if(chosen->readMask&(uint32_t(1)<<joint))sample.bodyBones++;
            for(int joint:{0,1,2,3,4,6,7,8,9,11,12,13,14,16,17,18,19,21,22,23,24})
                if(!(chosen->readMask&(uint32_t(1)<<joint)))sample.missingRequired.push_back(joint);
            sample.fingerSegments=int(chosen->handPose.size());
        }
        sample.suspicious=sample.bound&&sample.bindingDistance>(actor.seatAnchorKnown?1.8f:actor.inVehicle?4.f:2.f);
        sample.status=sample.suspicious?"binding_suspicious":sample.bound?"valid":
            chosen?"bones_missing_or_unreadable":"rig_missing";
        poseDiagnostics.push_back(std::move(sample));
    }
    out.swap(tmp);
}

