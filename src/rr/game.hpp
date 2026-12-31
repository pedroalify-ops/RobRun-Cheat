#pragma once
#include "mem.hpp"
#include "math.hpp"
#include "hand_skeleton.hpp"
#include "player_identity.hpp"
#include "world_features.hpp"
#include <string>
#include <vector>


enum SkelJoint : int {
    SK_HIPS = 0, SK_SPINE, SK_CHEST, SK_NECK, SK_HEAD, SK_HEADTOP,
    SK_SHOULDER_A, SK_UPPERARM_A, SK_FOREARM_A, SK_HAND_A, SK_HANDEND_A,
    SK_SHOULDER_B, SK_UPPERARM_B, SK_FOREARM_B, SK_HAND_B, SK_HANDEND_B,
    SK_THIGH_A, SK_SHIN_A, SK_FOOT_A, SK_TOE_A, SK_TOEEND_A,
    SK_THIGH_B, SK_SHIN_B, SK_FOOT_B, SK_TOE_B, SK_TOEEND_B,
    SK_COUNT
};
struct BoneSeg { Vec3 a{}, b{}; bool hand=false; };

struct PlayerInfo {
    uint64_t obj = 0;
    uint64_t serverObj=0,clientObj=0;
    std::string positionSource;
    int id = 0;
    std::wstring name;
    Vec3 feet{};
    Vec3 head{};
    Vec3 lookDirection{};
    bool hasLookDirection = false;
    float yaw = 0.0f;
    int health = -1;
    int maxHealth = 100;
    int armor = -1;
    bool hasHealth = false;
    bool isPlayer = false;
    bool npc = false;
    bool local = false;
    bool teammate = false;
    bool samePolice = false,sameParty = false;
    bool dead = false;
    bool inVehicle = false;
    int vehicleEntityId = -1;
    std::string seatKey;
    Vec3 seatAnchor{};
    bool seatAnchorKnown=false;
    Vec3 poseAnchor()const{return seatAnchorKnown?seatAnchor:feet;}
    int roleKind = 0;   
    std::wstring role;
    std::wstring weapon;
    float distance = 0.0f;
    Vec3 aimPoint{};   
    
    bool skelValid = false;
    Vec3 skel[SK_COUNT]{};
    std::vector<BoneSeg> boneSegs;
};

class Game {
public:
    
    bool resolve(std::string& log);
    
    void clear_instance();

    
    bool refresh();
    bool update_camera(float fov);
    

    


    void clear_native_camera();
    void collect_players(std::vector<PlayerInfo>& out);
    bool ready() const { return battle != 0 && kBattle != 0; }
    std::string diag() const;

    bool detailedSkeleton = false;
    bool automaticFov=true,vehicleEspEnabled=false,poseDiagnosticsEnabled=true;
    float vehicleMaxDistance=1000;
    world_features::FovReader fovReader;
    std::vector<world_features::Vehicle> vehicles;
    struct PoseSample {
        int id=0,vehicle=-1,bodyBones=0,fingerSegments=0;
        std::string status;
        bool bound=false,seatAnchorKnown=false,suspicious=false;
        float bindingDistance=-1;
        std::vector<int> missingRequired;
    };
    std::vector<PoseSample> poseDiagnostics;
    unsigned partyMembers=0;
    Camera cam;
    uint64_t kBattle = 0, kChar = 0;
    uint64_t battle = 0, ents = 0, world = 0, camObj = 0, inputObj = 0;
    uint64_t lastBattleHint = 0;
    uint64_t gomAddr = 0, gomRva = 0;
    uint64_t nativeCam = 0;      
    uint64_t managedCam = 0;     
    uint32_t camFovOff = 0;      
    float actualFov = 0.0f;      

    
    int localId = 0;
    int localRoleKind = 0;
    std::wstring localRole;
    bool localAlive = false;
    int dbgRosterPlayers = 0;
    player_identity::Roster identityRoster;
    uint64_t identityWorld=0,nextIdentityRefresh=0;
    int dbgUnknownActors = 0;
    int dbgNpcExcluded = 0;
    struct IdentitySample {int id=0;bool player=false,npc=false;std::string name,role,positionSource;Vec3 position{};};
    std::vector<IdentitySample> identitySamples;
    int dbgChars = 0;
    int dbgLocalHits = 0;
    int failCount = 0;
    int camFail = 0;
    uint32_t worldEpoch = 0;
    float dbgPoseMs = 0;
    float dbgCameraSkew = -1;
    unsigned dbgPoseReads = 0, dbgPoseHits = 0;

    
    struct CharRig {
        uint64_t rootNat = 0;
        uint64_t ownerObj = 0;
        int ownerId = 0;
        uint64_t bones[SK_COUNT]{};
        Vec3 joints[SK_COUNT]{};
        std::vector<hand_skeleton::Bone> hands[2];
        std::vector<BoneSeg> handPose;
        bool handsDiscovered=false;
        uint32_t readMask=0;
        uint64_t nextBoneRefresh=0;
        Vec3 rootPos{};
        uint64_t stamp = 0;
        bool ok = false;
    };
    std::vector<CharRig> charRigs;
    uint64_t charRigScanAt = 0;
    uint64_t rigScanHead = 0, rigScanCursor = 0;
    uint32_t rigScanNodes = 0;

    
    float lastScanSec = 0.0f;

private:
    void sync_char_rigs(std::vector<PlayerInfo>& ps);
    bool find_klasses(const std::vector<MemRegion>& regs, std::string& log);
    bool find_gom(uint64_t& slotOut, uint64_t& managerOut, uint64_t& battleOut, uint64_t& rvaOut, std::string* dbg = nullptr) const;
    bool entry_battle(uint64_t& battleOut, std::string* dbg = nullptr, bool allowFind = false);
    bool validate_battle(uint64_t b, std::string* why = nullptr, bool commit = true);
    bool find_instance(const std::vector<MemRegion>& regs, uint64_t hint, bool useNear, uint64_t& out, bool& fromNear);
    bool load_cache(uint32_t& pid, uint64_t& kb, uint64_t& kc, uint64_t& cb, uint64_t& gr);
    void save_cache() const;
};
