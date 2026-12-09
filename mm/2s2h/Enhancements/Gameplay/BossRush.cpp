#include "BossRush.h"

#include <libultraship/libultraship.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <unordered_map>
#include <vector>

#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "2s2h/NameTag/NameTag.h"
#include "2s2h/Network/Anchor/Anchor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"

extern "C" {
#include "macros.h"
#include "variables.h"
#include "functions.h"
#include "overlays/actors/ovl_Bg_Umajump/z_bg_umajump.h"
#include "objects/gameplay_keep/gameplay_keep.h"
#include "assets/archives/icon_item_static/icon_item_static_yar.h"

#include "objects/object_dekubaba/object_dekubaba.h"
#include "objects/object_tl/object_tl.h"
#include "objects/object_grasshopper/object_grasshopper.h"
#include "objects/object_dinofos/object_dinofos.h"
#include "objects/object_bigslime/object_bigslime.h"
#include "objects/object_boss01/object_boss01.h"

#include "objects/object_wf/object_wf.h"
#include "objects/object_fz/object_fz.h"
#include "objects/object_snowman/object_snowman.h"
#include "objects/object_wiz/object_wiz.h"
#include "objects/object_boss_hakugin/object_boss_hakugin.h"

#include "objects/object_boss05/object_boss05.h"
#include "objects/object_slime/object_slime.h"
#include "objects/object_rat/object_rat.h"
#include "objects/object_boss04/object_boss04.h"
#include "objects/object_boss03/object_boss03.h"

#include "objects/object_am/object_am.h"
#include "objects/object_pp/object_pp.h"
#include "objects/object_rd/object_rd.h"
#include "objects/object_jso/object_jso.h"
#include "objects/object_death/object_death.h"
#include "objects/object_boss02/object_boss02.h"

extern PlayState* gPlayState;
}

namespace {

constexpr f32 kPi = 3.14159265358979323846f;
constexpr s16 kStageSentinelParams = 0x7A42;
constexpr s16 kPedestalSentinelBaseParams = 0x6100;
constexpr int kMaxPedestalLimbs = 64;

enum class StatueDrawKind {
    FLEX_SKEL,
    RIGID_SKEL,
    FREEZARD_DL,
    CHUCHU_DL,
    TWINMOLD_RIGID_SKEL,
    GOMESS_FLEX_SKEL,
    BIO_BABA_FLEX_SKEL,
    DINOLFOS_FLEX_SKEL,
    SNAPPER_FLEX_SKEL,
    WOLFOS_FLEX_SKEL,
    GIBDO_FLEX_SKEL,
    ARMOS_RIGID_SKEL,
    WIZ_FLEX_SKEL,
    RAT_FLEX_SKEL,
    GYORG_FLEX_SKEL,
    GOHT_FLEX_SKEL,
};

struct EnemySpawnSpec {
    ActorId actorId;
    s16 params;
    f32 x;
    f32 y;
    f32 z;
    s16 yaw;
};

struct EncounterDef {
    int id;
    const char* name;
    int quadrant; // 0=Woodfall(N), 1=Snowhead(E), 2=GreatBay(S), 3=StoneTower(W)
    int tier;     // 0=Front Mob, 1=Mid Miniboss, 2=Back Boss
    int slotInTier;
    bool isTempleBoss;
    s32 bossEntrance;
    u16 clearedWeekEventReg;
    u16 bgmId;
    bool needsWizPlatforms;

    StatueDrawKind statueKind;
    SkeletonHeader* skel;
    AnimationHeader* anim;
    u8 limbCount;
    f32 statueScale;
    f32 statueYOffset;
    Color_RGBA8 envColor;

    std::vector<ObjectId> requiredObjects;
    std::vector<EnemySpawnSpec> spawns;
};

static const std::vector<EncounterDef>& GetEncounters() {
    static const std::vector<EncounterDef> kEncounters = {
        // =========================================================================
        // Quadrant 0: NORTH (-Z) — Woodfall Temple (QUEST_REMAINS_ODOLWA)
        // =========================================================================
        {
            0, "Deku Baba", 0, 0, 0, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::RIGID_SKEL, (SkeletonHeader*)gDekuBabaSkel, (AnimationHeader*)gDekuBabaFastChompAnim,
            DEKUBABA_LIMB_MAX, 0.0085f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_DEKUBABA },
            {
                { ACTOR_EN_DEKUBABA, 0, -140.0f, 0.0f, -80.0f, 0 },
                { ACTOR_EN_DEKUBABA, 0,    0.0f, 0.0f, -170.0f, 0 },
                { ACTOR_EN_DEKUBABA, 0,  140.0f, 0.0f, -80.0f, 0 },
            },
        },
        {
            1, "Snapper", 0, 0, 1, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::SNAPPER_FLEX_SKEL, (SkeletonHeader*)gSnapperSkel, (AnimationHeader*)gSnapperIdleAnim,
            SNAPPER_LIMB_MAX, 0.0085f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_TL },
            {
                { ACTOR_EN_KAME, 0, -120.0f, 0.0f, -100.0f, 0 },
                { ACTOR_EN_KAME, 0,  120.0f, 0.0f, -100.0f, 0 },
            },
        },
        {
            2, "Dragonfly", 0, 0, 2, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::RIGID_SKEL, (SkeletonHeader*)gDragonflySkel, (AnimationHeader*)gDragonflyHoverAnim,
            DRAGONFLY_LIMB_MAX, 0.009f, 22.0f, { 255, 255, 255, 255 },
            { OBJECT_GRASSHOPPER },
            {
                { ACTOR_EN_GRASSHOPPER, 0, -140.0f, 70.0f, -90.0f, 0 },
                { ACTOR_EN_GRASSHOPPER, 0,    0.0f, 90.0f, -150.0f, 0 },
                { ACTOR_EN_GRASSHOPPER, 0,  140.0f, 70.0f, -90.0f, 0 },
            },
        },
        {
            3, "Dinolfos", 0, 1, 0, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::DINOLFOS_FLEX_SKEL, (SkeletonHeader*)gDinolfosSkel, (AnimationHeader*)gDinolfosIdleAnim,
            DINOLFOS_LIMB_MAX, 0.0095f, 0.0f, { 20, 40, 40, 255 },
            { OBJECT_DINOFOS },
            {
                { ACTOR_EN_DINOFOS, 0, 0.0f, 0.0f, -140.0f, 0 },
            },
        },
        {
            4, "Gekko & Snapper", 0, 1, 1, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gGekkoSkel, (AnimationHeader*)gGekkoBoxingStanceAnim,
            GEKKO_LIMB_MAX, 0.012f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_BIGSLIME, OBJECT_TL, OBJECT_FR },
            {
                { ACTOR_EN_PAMETFROG, 1, 0.0f, 0.0f, -140.0f, 0 },
            },
        },
        {
            5, "Odolwa", 0, 2, 0, true, ENTRANCE(ODOLWAS_LAIR, 0), WEEKEVENTREG_CLEARED_WOODFALL_TEMPLE, NA_BGM_BOSS, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gOdolwaSkel, (AnimationHeader*)gOdolwaReadyAnim,
            ODOLWA_LIMB_MAX, 0.0055f, 0.0f, { 255, 255, 255, 255 },
            {},
            {},
        },

        // =========================================================================
        // Quadrant 1: EAST (+X) — Snowhead Temple (QUEST_REMAINS_GOHT)
        // =========================================================================
        {
            6, "White Wolfos", 1, 0, 0, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::WOLFOS_FLEX_SKEL, (SkeletonHeader*)gWolfosWhiteSkel, (AnimationHeader*)gWolfosWaitAnim,
            WOLFOS_WHITE_LIMB_MAX, 0.0095f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_WF },
            {
                { ACTOR_EN_WF, 1, -110.0f, 0.0f, -110.0f, 0 },
                { ACTOR_EN_WF, 1,  110.0f, 0.0f, -110.0f, 0 },
            },
        },
        {
            7, "Freezard", 1, 0, 1, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::FREEZARD_DL, nullptr, nullptr,
            0, 0.0075f, 0.0f, { 200, 200, 200, 255 },
            { OBJECT_FZ },
            {
                { ACTOR_EN_FZ, 0, -110.0f, 0.0f, -110.0f, 0 },
                { ACTOR_EN_FZ, 0,  110.0f, 0.0f, -110.0f, 0 },
            },
        },
        {
            8, "Eeno", 1, 0, 2, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gEenoSkel, (AnimationHeader*)gEenoIdleAnim,
            EENO_LIMB_MAX, 0.0085f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_SNOWMAN },
            {
                { ACTOR_EN_SNOWMAN, 0, -130.0f, 0.0f, -90.0f, 0 },
                { ACTOR_EN_SNOWMAN, 0,    0.0f, 0.0f, -160.0f, 0 },
                { ACTOR_EN_SNOWMAN, 0,  130.0f, 0.0f, -90.0f, 0 },
            },
        },
        {
            9, "Fire Wizzrobe", 1, 1, 0, false, 0, 0, NA_BGM_MINI_BOSS, true,
            StatueDrawKind::WIZ_FLEX_SKEL, (SkeletonHeader*)gWizrobeSkel, (AnimationHeader*)gWizrobeIdleAnim,
            WIZROBE_LIMB_MAX, 0.011f, 0.0f, { 255, 160, 110, 255 },
            { OBJECT_WIZ },
            {
                { ACTOR_EN_WIZ, (s16)0xFF00, 0.0f, 0.0f, -160.0f, 0 },
            },
        },
        {
            10, "Giant Eeno", 1, 1, 1, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gEenoSkel, (AnimationHeader*)gEenoIdleAnim,
            EENO_LIMB_MAX, 0.013f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_SNOWMAN },
            {
                { ACTOR_EN_SNOWMAN, 1, 0.0f, 0.0f, -140.0f, 0 },
            },
        },
        {
            11, "Goht", 1, 2, 0, true, ENTRANCE(GOHTS_LAIR, 0), WEEKEVENTREG_CLEARED_SNOWHEAD_TEMPLE, NA_BGM_BOSS, false,
            StatueDrawKind::GOHT_FLEX_SKEL, (SkeletonHeader*)gGohtSkel, (AnimationHeader*)gGohtRunAnim,
            GOHT_LIMB_MAX, 0.0055f, 0.0f, { 255, 255, 255, 255 },
            {},
            {},
        },

        // =========================================================================
        // Quadrant 2: SOUTH (+Z) — Great Bay Temple (QUEST_REMAINS_GYORG)
        // =========================================================================
        {
            12, "Bio Deku Baba", 2, 0, 0, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::BIO_BABA_FLEX_SKEL, (SkeletonHeader*)gBioDekuBabaHeadSkel, (AnimationHeader*)gBioDekuBabaHeadIdleAnim,
            BIO_DEKU_BABA_HEAD_LIMB_MAX, 0.011f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_BOSS05 },
            {
                { ACTOR_BOSS_05, 4, -130.0f, 0.0f, -90.0f, 0 },
                { ACTOR_BOSS_05, 4,    0.0f, 0.0f, -160.0f, 0 },
                { ACTOR_BOSS_05, 4,  130.0f, 0.0f, -90.0f, 0 },
            },
        },
        {
            13, "Chuchu Trio", 2, 0, 1, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::CHUCHU_DL, nullptr, nullptr,
            0, 0.010f, 0.0f, { 0, 100, 220, 255 },
            { OBJECT_SLIME },
            {
                { ACTOR_EN_SLIME, 0, -130.0f, 0.0f, -90.0f, 0 },
                { ACTOR_EN_SLIME, 1,    0.0f, 0.0f, -160.0f, 0 },
                { ACTOR_EN_SLIME, 2,  130.0f, 0.0f, -90.0f, 0 },
            },
        },
        {
            14, "Real Bombchu", 2, 0, 2, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::RAT_FLEX_SKEL, (SkeletonHeader*)gRealBombchuSkel, (AnimationHeader*)gRealBombchuRunAnim,
            REAL_BOMBCHU_LIMB_MAX, 0.012f, 0.0f, { 255, 0, 40, 255 },
            { OBJECT_RAT },
            {
                { ACTOR_EN_RAT, 0, -130.0f, 0.0f, -90.0f, 0 },
                { ACTOR_EN_RAT, 0,    0.0f, 0.0f, -160.0f, 0 },
                { ACTOR_EN_RAT, 0,  130.0f, 0.0f, -90.0f, 0 },
            },
        },
        {
            15, "Wart", 2, 1, 0, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gWartSkel, (AnimationHeader*)gWartIdleAnim,
            WART_LIMB_MAX, 0.0055f, 34.0f, { 255, 255, 255, 255 },
            { OBJECT_BOSS04 },
            {
                { ACTOR_BOSS_04, 0, 0.0f, 120.0f, -140.0f, 0 },
            },
        },
        {
            16, "Ice Wizzrobe", 2, 1, 1, false, 0, 0, NA_BGM_MINI_BOSS, true,
            StatueDrawKind::WIZ_FLEX_SKEL, (SkeletonHeader*)gWizrobeSkel, (AnimationHeader*)gWizrobeIdleAnim,
            WIZROBE_LIMB_MAX, 0.011f, 0.0f, { 130, 220, 255, 255 },
            { OBJECT_WIZ },
            {
                { ACTOR_EN_WIZ, (s16)0xFF01, 0.0f, 0.0f, -160.0f, 0 },
            },
        },
        {
            17, "Gyorg", 2, 2, 0, true, ENTRANCE(GYORGS_LAIR, 0), WEEKEVENTREG_CLEARED_GREAT_BAY_TEMPLE, NA_BGM_BOSS, false,
            StatueDrawKind::GYORG_FLEX_SKEL, (SkeletonHeader*)gGyorgSkel, (AnimationHeader*)gGyorgFastSwimmingAnim,
            GYORG_LIMB_MAX, 0.0038f, 26.0f, { 150, 150, 150, 0 },
            {},
            {},
        },

        // =========================================================================
        // Quadrant 3: WEST (-X) — Stone Tower Temple (QUEST_REMAINS_TWINMOLD)
        // =========================================================================
        {
            18, "Armos", 3, 0, 0, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::ARMOS_RIGID_SKEL, (SkeletonHeader*)object_am_Skel_005948, (AnimationHeader*)gArmosPushedBackAnim,
            OBJECT_AM_LIMB_MAX, 0.0085f, 0.0f, { 0, 0, 0, 0 },
            { OBJECT_AM },
            {
                { ACTOR_EN_AM, 0, -110.0f, 0.0f, -110.0f, 0 },
                { ACTOR_EN_AM, 0,  110.0f, 0.0f, -110.0f, 0 },
            },
        },
        {
            19, "Hiploop", 3, 0, 1, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gHiploopSkel, (AnimationHeader*)gHiploopIdleAnim,
            HIPLOOP_LIMB_MAX, 0.011f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_PP },
            {
                { ACTOR_EN_PP, 0, -110.0f, 0.0f, -110.0f, 0 },
                { ACTOR_EN_PP, 0,  110.0f, 0.0f, -110.0f, 0 },
            },
        },
        {
            20, "Gibdo", 3, 0, 2, false, 0, 0, NA_BGM_ENEMY, false,
            StatueDrawKind::GIBDO_FLEX_SKEL, (SkeletonHeader*)gGibdoSkel, (AnimationHeader*)gGibdoRedeadIdleAnim,
            GIBDO_LIMB_MAX, 0.0085f, 0.0f, { 0, 0, 0, 255 },
            { OBJECT_RD },
            {
                { ACTOR_EN_RD, 0, -110.0f, 0.0f, -110.0f, 0 },
                { ACTOR_EN_RD, 0,  110.0f, 0.0f, -110.0f, 0 },
            },
        },
        {
            21, "Garo Master", 3, 1, 0, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::FLEX_SKEL, (SkeletonHeader*)gGaroMasterSkel, (AnimationHeader*)gGaroIdleAnim,
            GARO_MASTER_LIMB_MAX, 0.010f, 0.0f, { 255, 255, 255, 255 },
            { OBJECT_JSO },
            {
                { ACTOR_EN_JSO2, 0, 0.0f, 0.0f, -140.0f, 0 },
            },
        },
        {
            22, "Gomess", 3, 1, 1, false, 0, 0, NA_BGM_MINI_BOSS, false,
            StatueDrawKind::GOMESS_FLEX_SKEL, (SkeletonHeader*)gGomessSkel, (AnimationHeader*)gGomessFloatAnim,
            GOMESS_LIMB_MAX, 0.0052f, 24.0f, { 30, 30, 0, 255 },
            { OBJECT_DEATH },
            {
                { ACTOR_EN_DEATH, 0, 0.0f, 0.0f, -140.0f, 0 },
            },
        },
        {
            23, "Twinmold", 3, 2, 0, true, ENTRANCE(TWINMOLDS_LAIR, 0), WEEKEVENTREG_CLEARED_STONE_TOWER_TEMPLE, NA_BGM_BOSS, false,
            StatueDrawKind::TWINMOLD_RIGID_SKEL, (SkeletonHeader*)gTwinmoldHeadSkel, (AnimationHeader*)gTwinmoldHeadFlyAnim,
            TWINMOLD_HEAD_LIMB_MAX, 0.010f, 20.0f, { 255, 255, 255, 255 },
            {},
            {},
        },
    };
    return kEncounters;
}

static const char* GetTempleNameForQuadrant(int quadrant) {
    switch (quadrant) {
        case 0:
            return "Woodfall Temple";
        case 1:
            return "Snowhead Temple";
        case 2:
            return "Great Bay Temple";
        case 3:
            return "Stone Tower Temple";
        default:
            return "a Temple";
    }
}

static Color_RGBA8 GetQuadrantAccent(int quadrant) {
    switch (quadrant) {
        case 0:
            return { 65, 210, 110, 255 }; // Woodfall emerald
        case 1:
            return { 95, 215, 255, 255 }; // Snowhead ice cyan
        case 2:
            return { 70, 145, 255, 255 }; // Great Bay ocean blue
        case 3:
            return { 245, 195, 75, 255 }; // Stone Tower gold
        default:
            return { 200, 200, 200, 255 };
    }
}

// ============================================================================
// Global State
// ============================================================================

BossRush::Mode sMode = BossRush::Mode::NONE;
int sActiveEncounterId = -1;
bool sUnlockAllOverride = false;

s16 sReturnSceneId = SCENE_00KEIKOKU;
Vec3f sReturnPos = { -270.0f, -77.0f, 2025.0f };
s16 sReturnYaw = (s16)0x8000;

bool sHasSavedClearFlag = false;
u16 sSavedClearWeekEventReg = 0;
bool sSavedClearFlagOriginal = false;

int sArenaGraceTimer = 0;
int sArenaVictoryTimer = 0;
bool sArenaVictoryShown = false;

bool sSpawningBossRushActor = false;
int sSpawningPedestalEncounterId = -1;

// ============================================================================
// Mesh & Collision Builders
// ============================================================================

struct MeshBatch {
    std::vector<Vtx> verts;
    std::vector<std::array<u8, 3>> tris;
};

struct BuiltMesh {
    std::vector<MeshBatch> batches;
    std::vector<Gfx> dlist;

    void Clear() {
        batches.clear();
        dlist.clear();
    }

    bool Empty() const {
        return dlist.size() <= 1;
    }

    void Compile() {
        dlist.clear();
        for (const MeshBatch& batch : batches) {
            if (batch.verts.empty() || batch.tris.empty()) {
                continue;
            }
            dlist.push_back(gsSPVertex(batch.verts.data(), batch.verts.size(), 0));
            for (size_t i = 0; i < batch.tris.size(); i += 2) {
                if (i + 1 < batch.tris.size()) {
                    const auto& t0 = batch.tris[i];
                    const auto& t1 = batch.tris[i + 1];
                    dlist.push_back(gsSP2Triangles(t0[0], t0[1], t0[2], 0, t1[0], t1[1], t1[2], 0));
                } else {
                    const auto& t0 = batch.tris[i];
                    dlist.push_back(gsSP1Triangle(t0[0], t0[1], t0[2], 0));
                }
            }
        }
        dlist.push_back(gsSPEndDisplayList());
    }
};

static Color_RGBA8 Col(u8 r, u8 g, u8 b, u8 a = 255) {
    return Color_RGBA8{ r, g, b, a };
}

static Color_RGBA8 ScaleCol(Color_RGBA8 c, f32 s, u8 a = 255) {
    auto cl = [](f32 v) -> u8 { return (u8)std::clamp((int)std::lround(v), 0, 255); };
    return Col(cl(c.r * s), cl(c.g * s), cl(c.b * s), a);
}

static Color_RGBA8 LerpCol(Color_RGBA8 a, Color_RGBA8 b, f32 t) {
    return Col((u8)(a.r + (b.r - a.r) * t), (u8)(a.g + (b.g - a.g) * t), (u8)(a.b + (b.b - a.b) * t),
               (u8)(a.a + (b.a - a.a) * t));
}

static Vtx MakeVtx(f32 x, f32 y, f32 z, f32 s, f32 t, Color_RGBA8 c) {
    Vtx v{};
    v.v.ob[0] = (s16)std::lround(x);
    v.v.ob[1] = (s16)std::lround(y);
    v.v.ob[2] = (s16)std::lround(z);
    v.v.flag = 0;
    v.v.tc[0] = (s16)std::clamp((long)std::lround(s * 32.0f), -32768L, 32767L);
    v.v.tc[1] = (s16)std::clamp((long)std::lround(t * 32.0f), -32768L, 32767L);
    v.v.cn[0] = c.r;
    v.v.cn[1] = c.g;
    v.v.cn[2] = c.b;
    v.v.cn[3] = c.a;
    return v;
}

static void AppendMeshTri(BuiltMesh& mesh, const Vtx& v0, const Vtx& v1, const Vtx& v2) {
    if (mesh.batches.empty() || mesh.batches.back().verts.size() + 3 > 30) {
        mesh.batches.emplace_back();
    }
    MeshBatch& b = mesh.batches.back();
    u8 base = (u8)b.verts.size();
    b.verts.push_back(v0);
    b.verts.push_back(v1);
    b.verts.push_back(v2);
    b.tris.push_back({ base, (u8)(base + 1), (u8)(base + 2) });
}

static void AppendMeshQuad(BuiltMesh& mesh, const Vtx& v0, const Vtx& v1, const Vtx& v2, const Vtx& v3) {
    if (mesh.batches.empty() || mesh.batches.back().verts.size() + 4 > 30) {
        mesh.batches.emplace_back();
    }
    MeshBatch& b = mesh.batches.back();
    u8 base = (u8)b.verts.size();
    b.verts.push_back(v0);
    b.verts.push_back(v1);
    b.verts.push_back(v2);
    b.verts.push_back(v3);
    b.tris.push_back({ base, (u8)(base + 1), (u8)(base + 2) });
    b.tris.push_back({ base, (u8)(base + 2), (u8)(base + 3) });
}

// ============================================================================
// Procedural Textures (generated once at runtime, RGBA32)
// ============================================================================

alignas(16) u8 sTexFlagstone[64 * 64 * 4];
alignas(16) u8 sTexBrick[64 * 64 * 4];
alignas(16) u8 sTexFrieze[64 * 32 * 4];
alignas(16) u8 sTexStars[128 * 128 * 4];
alignas(16) u8 sTexGlow[32 * 32 * 4];
alignas(16) u8 sTexBeam[32 * 64 * 4];
alignas(16) u8 sTexEmblem[128 * 128 * 4];
alignas(16) u8 sTexCloth[32 * 64 * 4];
alignas(16) u8 sTexRunes[64 * 16 * 4];
bool sTexturesBuilt = false;

static u32 HashU(u32 a, u32 b, u32 c) {
    u32 h = (a * 0x8DA6B343u) ^ (b * 0xD8163841u) ^ (c * 0xCB1AB31Fu) ^ 0x9E3779B9u;
    h ^= h >> 13;
    h *= 0x5BD1E995u;
    h ^= h >> 15;
    h *= 0x27D4EB2Fu;
    h ^= h >> 16;
    return h;
}

static f32 HashF(u32 a, u32 b, u32 c) {
    return (HashU(a, b, c) & 0xFFFFFF) / 16777215.0f;
}

static f32 PeriodicNoise(f32 x, f32 y, int px, int py, u32 seed) {
    int x0 = (int)std::floor(x);
    int y0 = (int)std::floor(y);
    f32 fx = x - x0;
    f32 fy = y - y0;
    fx = fx * fx * (3.0f - 2.0f * fx);
    fy = fy * fy * (3.0f - 2.0f * fy);
    auto lattice = [&](int ix, int iy) {
        ix = ((ix % px) + px) % px;
        iy = ((iy % py) + py) % py;
        return HashF((u32)ix, (u32)iy, seed);
    };
    f32 a = lattice(x0, y0);
    f32 b = lattice(x0 + 1, y0);
    f32 c = lattice(x0, y0 + 1);
    f32 d = lattice(x0 + 1, y0 + 1);
    return (a + (b - a) * fx) + ((c + (d - c) * fx) - (a + (b - a) * fx)) * fy;
}

static f32 PeriodicFbm(f32 u, f32 v, int basePeriod, u32 seed, int octaves) {
    f32 sum = 0.0f;
    f32 amp = 0.5f;
    f32 norm = 0.0f;
    int p = basePeriod;
    for (int o = 0; o < octaves; o++) {
        sum += amp * PeriodicNoise(u * p, v * p, p, p, seed + o * 101);
        norm += amp;
        amp *= 0.5f;
        p *= 2;
    }
    return sum / norm;
}

static void PutPx(u8* tex, int w, int x, int y, f32 r, f32 g, f32 b, f32 a) {
    u8* p = &tex[(y * w + x) * 4];
    p[0] = (u8)std::clamp((int)std::lround(r), 0, 255);
    p[1] = (u8)std::clamp((int)std::lround(g), 0, 255);
    p[2] = (u8)std::clamp((int)std::lround(b), 0, 255);
    p[3] = (u8)std::clamp((int)std::lround(a), 0, 255);
}

static void GenStoneTexture(u8* tex, int w, int h, int stoneW, int stoneH, u32 seed, f32 br, f32 bg, f32 bb) {
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            int row = y / stoneH;
            int offs = (row & 1) ? stoneW / 2 : 0;
            int sx = (x + offs) % w;
            int col = sx / stoneW;
            int lx = sx % stoneW;
            int ly = y % stoneH;
            u32 id = (u32)(row * 16 + col);
            f32 detail = PeriodicFbm(x / (f32)w, y / (f32)h, 4, seed, 4);
            f32 v;
            if (lx < 2 || ly < 2) {
                v = 0.26f + detail * 0.12f;
            } else {
                v = 0.80f + (HashF(id, seed, 7) - 0.5f) * 0.22f + (detail - 0.5f) * 0.34f;
                if (lx < 4 || ly < 4) {
                    v += 0.10f;
                } else if (lx >= stoneW - 2 || ly >= stoneH - 2) {
                    v -= 0.12f;
                }
                if (HashF((u32)x, (u32)y, seed + 3) > 0.975f) {
                    v -= 0.14f;
                }
            }
            f32 warm = (HashF(id, seed, 11) - 0.5f) * 0.10f;
            PutPx(tex, w, x, y, v * br * (1.0f + warm), v * bg, v * bb * (1.0f - warm), 255.0f);
        }
    }
}

static void GenFriezeTexture() {
    const int w = 64, h = 32;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            f32 n = PeriodicFbm(x / 64.0f, y / 32.0f, 4, 77, 3);
            f32 g = 0.80f + 0.20f * (1.0f - y / 31.0f) + (n - 0.5f) * 0.16f;
            if (y <= 1 || y >= 30) {
                g *= 0.55f;
            } else if (y == 2 || y == 29) {
                g *= 0.38f;
            } else if (y == 3) {
                g *= 1.24f;
            } else if (y == 28) {
                g *= 0.72f;
            } else {
                int cxI = x % 32;
                f32 cx = cxI + 0.5f - 16.0f;
                f32 cy = y + 0.5f - 16.0f;
                bool inBig = false, edge = false, inInv = false;
                if (cy >= -9.0f && cy <= 9.0f) {
                    f32 hw = (cy + 9.0f) / 18.0f * 10.4f;
                    if (std::fabs(cx) <= hw) {
                        inBig = true;
                        if (std::fabs(cx) > hw - 1.3f || cy > 7.8f) {
                            edge = true;
                        }
                    }
                    if (cy >= 0.0f) {
                        f32 hwi = (9.0f - cy) / 9.0f * 5.2f;
                        if (std::fabs(cx) <= hwi - 0.6f && cy > 0.6f) {
                            inInv = true;
                        }
                    }
                }
                f32 dx = std::min(cxI + 0.5f, 32.0f - cxI - 0.5f);
                bool diamond = dx + std::fabs(cy) < 4.5f;
                if (inBig && edge) {
                    g *= 0.48f;
                } else if (inBig && inInv) {
                    g *= 0.52f;
                } else if (inBig) {
                    g *= 1.25f;
                } else if (diamond) {
                    g *= 1.28f;
                } else {
                    g *= 0.80f;
                }
            }
            PutPx(sTexFrieze, w, x, y, 240.0f * g, 186.0f * g, 84.0f * g, 255.0f);
        }
    }
}

static void GenStarTexture() {
    const int w = 128;
    for (int y = 0; y < w; y++) {
        for (int x = 0; x < w; x++) {
            f32 n = PeriodicFbm(x / 128.0f, y / 128.0f, 3, 501, 4);
            f32 n2 = PeriodicFbm(x / 128.0f, y / 128.0f, 5, 733, 3);
            f32 n3 = n * n * n;
            f32 m3 = n2 * n2 * n2;
            PutPx(sTexStars, w, x, y, 6.0f + 78.0f * n3 + 12.0f * m3, 7.0f + 26.0f * n3 + 46.0f * m3,
                  18.0f + 98.0f * n3 + 82.0f * m3, 255.0f);
        }
    }
    auto addPx = [](int x, int y, f32 r, f32 g, f32 b) {
        x = (x + 128) % 128;
        y = (y + 128) % 128;
        u8* p = &sTexStars[(y * 128 + x) * 4];
        p[0] = (u8)std::min(255.0f, p[0] + r);
        p[1] = (u8)std::min(255.0f, p[1] + g);
        p[2] = (u8)std::min(255.0f, p[2] + b);
    };
    for (u32 k = 0; k < 280; k++) {
        int x = HashU(k, 1, 991) % 128;
        int y = HashU(k, 2, 991) % 128;
        f32 b = 95.0f + 160.0f * HashF(k, 3, 991) * HashF(k, 4, 991);
        f32 tint = HashF(k, 5, 991);
        f32 r = b * (tint > 0.7f ? 1.0f : 0.85f);
        f32 g = b * 0.93f;
        f32 bl = b * (tint < 0.3f ? 0.82f : 1.0f);
        addPx(x, y, r, g, bl);
        if (k < 26) {
            addPx(x + 1, y, r * 0.48f, g * 0.48f, bl * 0.48f);
            addPx(x - 1, y, r * 0.48f, g * 0.48f, bl * 0.48f);
            addPx(x, y + 1, r * 0.48f, g * 0.48f, bl * 0.48f);
            addPx(x, y - 1, r * 0.48f, g * 0.48f, bl * 0.48f);
        }
    }
}

static void GenGlowTexture() {
    for (int y = 0; y < 32; y++) {
        for (int x = 0; x < 32; x++) {
            f32 dx = (x + 0.5f - 16.0f) / 16.0f;
            f32 dy = (y + 0.5f - 16.0f) / 16.0f;
            f32 d = std::sqrt(dx * dx + dy * dy);
            f32 a = std::clamp(1.0f - d, 0.0f, 1.0f);
            a = a * a * (0.55f + 0.45f * a);
            PutPx(sTexGlow, 32, x, y, 255.0f, 255.0f, 255.0f, a * 255.0f);
        }
    }
}

static void GenBeamTexture() {
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 32; x++) {
            f32 tt = y / 63.0f;
            f32 streak = PeriodicNoise(x / 32.0f * 6.0f, 0.5f, 6, 1, 909);
            f32 a = std::pow(1.0f - tt, 1.5f) * (0.50f + 0.50f * streak);
            PutPx(sTexBeam, 32, x, y, 255.0f, 255.0f, 255.0f, a * 255.0f);
        }
    }
}

static f32 EmblemCoverage(f32 dx, f32 dy) {
    f32 r = std::sqrt(dx * dx + dy * dy) / 63.0f;
    if (r > 1.0f) {
        return 0.0f;
    }
    f32 ang = std::atan2(dx, -dy);
    if (r >= 0.92f && r <= 0.985f) {
        return 1.0f;
    }
    if (r >= 0.80f && r <= 0.825f) {
        return 1.0f;
    }
    const f32 step = 2.0f * kPi / 12.0f;
    f32 a = std::fmod(ang + 2.0f * kPi + step * 0.5f, step) - step * 0.5f;
    f32 arcPx = std::fabs(a) * r * 63.0f;
    int tickIdx = (int)std::lround((ang + 2.0f * kPi) / step) % 12;
    bool major = (tickIdx % 3) == 0;
    if (r > 0.835f && r < 0.905f && arcPx < (major ? 2.4f : 1.2f)) {
        return 1.0f;
    }
    if (major) {
        f32 rr = (r - 0.70f) * 63.0f;
        if (std::fabs(rr) + arcPx < 5.5f) {
            return 1.0f;
        }
    }
    if (r >= 0.58f && r <= 0.605f) {
        return 1.0f;
    }
    const f32 s2 = 2.0f * kPi / 8.0f;
    f32 a2 = std::fmod(ang + 2.0f * kPi, s2) - s2 * 0.5f;
    if (r > 0.40f && r < 0.58f && std::fabs(a2) * r * 63.0f < 0.9f) {
        return 1.0f;
    }
    // Triforce center
    if (dy >= -24.0f && dy <= 18.0f) {
        f32 hw = (dy + 24.0f) / 42.0f * 24.25f;
        if (std::fabs(dx) <= hw) {
            bool inv = false;
            if (dy > -2.2f) {
                f32 hwi = (18.0f - dy) / 21.0f * 12.1f;
                if (std::fabs(dx) < hwi - 0.8f) {
                    inv = true;
                }
            }
            if (!inv) {
                return 1.0f;
            }
        }
    }
    return 0.0f;
}

static void GenEmblemTexture() {
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            f32 cov = 0.0f;
            for (int sy = 0; sy < 2; sy++) {
                for (int sx = 0; sx < 2; sx++) {
                    cov += EmblemCoverage(x + 0.25f + sx * 0.5f - 64.0f, y + 0.25f + sy * 0.5f - 64.0f);
                }
            }
            PutPx(sTexEmblem, 128, x, y, 255.0f, 255.0f, 255.0f, cov * 0.25f * 255.0f);
        }
    }
}

static void GenClothTexture() {
    for (int y = 0; y < 64; y++) {
        for (int x = 0; x < 32; x++) {
            f32 n = PeriodicFbm(x / 32.0f, y / 64.0f, 4, 313, 3);
            f32 v = 0.74f + (n - 0.5f) * 0.25f + (((x & 1) ^ (y & 1)) ? 0.05f : 0.0f);
            if (((x + y) % 12) == 0 || ((x - y + 120) % 12) == 0) {
                v *= 0.82f;
            }
            v *= 0.86f + 0.14f * std::cos((x / 31.0f) * 2.0f * kPi * 1.5f);
            PutPx(sTexCloth, 32, x, y, v * 255.0f, v * 255.0f, v * 255.0f, 255.0f);
        }
    }
}

static f32 SegmentDist(f32 px, f32 py, f32 ax, f32 ay, f32 bx, f32 by) {
    f32 vx = bx - ax, vy = by - ay;
    f32 wx = px - ax, wy = py - ay;
    f32 len2 = vx * vx + vy * vy;
    f32 t = len2 > 0.0f ? std::clamp((wx * vx + wy * vy) / len2, 0.0f, 1.0f) : 0.0f;
    f32 dx = px - (ax + vx * t), dy = py - (ay + vy * t);
    return std::sqrt(dx * dx + dy * dy);
}

static void GenRuneTexture() {
    const int w = 64, h = 16;
    for (int y = 0; y < h; y++) {
        for (int x = 0; x < w; x++) {
            f32 a = 0.0f;
            if (y == 1 || y == 14) {
                a = 0.85f;
            } else if (y == 0 || y == 15) {
                a = 0.3f;
            }
            int cell = x / 16;
            f32 px = (x % 16) + 0.5f;
            f32 py = y + 0.5f;
            u32 strokes = 3 + HashU(cell, 0, 4242) % 3;
            for (u32 s = 0; s < strokes; s++) {
                u32 h0 = HashU(cell, s, 4243);
                u32 h1 = HashU(cell, s, 4244);
                f32 ax = 4.0f + (h0 % 3) * 4.0f, ay = 4.0f + ((h0 / 3) % 3) * 4.0f;
                f32 bx = 4.0f + (h1 % 3) * 4.0f, by = 4.0f + ((h1 / 3) % 3) * 4.0f;
                if (ax == bx && ay == by) {
                    by = (by > 8.0f) ? 4.0f : 12.0f;
                }
                f32 d = SegmentDist(px, py, ax, ay, bx, by);
                if (d <= 0.9f) {
                    a = std::max(a, 1.0f);
                } else if (d <= 1.6f) {
                    a = std::max(a, 0.45f);
                }
            }
            PutPx(sTexRunes, w, x, y, 255.0f, 255.0f, 255.0f, a * 255.0f);
        }
    }
}

static void BuildTextures() {
    if (sTexturesBuilt) {
        return;
    }
    sTexturesBuilt = true;
    GenStoneTexture(sTexFlagstone, 64, 64, 32, 32, 1337, 236.0f, 230.0f, 224.0f);
    GenStoneTexture(sTexBrick, 64, 64, 32, 16, 4242, 228.0f, 222.0f, 220.0f);
    GenFriezeTexture();
    GenStarTexture();
    GenGlowTexture();
    GenBeamTexture();
    GenEmblemTexture();
    GenClothTexture();
    GenRuneTexture();
}

// ============================================================================
// Baked Vertex Lighting & Geometry Primitives
// ============================================================================

struct BakeLight {
    f32 x, y, z;
    f32 r, g, b;
    f32 radius;
    f32 intensity;
};

std::vector<BakeLight> sBakeLights;
f32 sBakeAmbient[3] = { 1.0f, 1.0f, 1.0f };

static void ResetBake(f32 r = 1.0f, f32 g = 1.0f, f32 b = 1.0f) {
    sBakeLights.clear();
    sBakeAmbient[0] = r;
    sBakeAmbient[1] = g;
    sBakeAmbient[2] = b;
}

static Color_RGBA8 BakeColor(f32 x, f32 y, f32 z, Color_RGBA8 tint, f32 mul) {
    f32 l[3] = { sBakeAmbient[0], sBakeAmbient[1], sBakeAmbient[2] };
    for (const BakeLight& bl : sBakeLights) {
        f32 dx = x - bl.x, dy = y - bl.y, dz = z - bl.z;
        f32 d = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (d < bl.radius) {
            f32 f = 1.0f - d / bl.radius;
            f = f * f * bl.intensity;
            l[0] += bl.r * f;
            l[1] += bl.g * f;
            l[2] += bl.b * f;
        }
    }
    auto cl = [](f32 v) -> u8 { return (u8)std::clamp((int)std::lround(v), 0, 255); };
    return Col(cl(tint.r * l[0] * mul), cl(tint.g * l[1] * mul), cl(tint.b * l[2] * mul), tint.a);
}

static Vtx LitVtx(f32 x, f32 y, f32 z, f32 s, f32 t, Color_RGBA8 tint, f32 mul = 1.0f) {
    return MakeVtx(x, y, z, s, t, BakeColor(x, y, z, tint, mul));
}

// Flat annulus (or disc when r0 == 0) with planar XZ texture mapping (+Y normal)
static void AddFloorRing(BuiltMesh& m, f32 r0, f32 r1, f32 y, int segs, int steps, Color_RGBA8 cIn, Color_RGBA8 cOut,
                         f32 tpu, f32 angOff = 0.0f) {
    for (int j = 0; j < steps; j++) {
        f32 fa = (f32)j / steps, fb = (f32)(j + 1) / steps;
        f32 ra = r0 + (r1 - r0) * fa, rb = r0 + (r1 - r0) * fb;
        Color_RGBA8 ca = LerpCol(cIn, cOut, fa), cb = LerpCol(cIn, cOut, fb);
        for (int i = 0; i < segs; i++) {
            f32 a0 = angOff + (2.0f * kPi * i) / segs;
            f32 a1 = angOff + (2.0f * kPi * (i + 1)) / segs;
            f32 s0 = std::sin(a0), c0 = std::cos(a0), s1 = std::sin(a1), c1 = std::cos(a1);
            f32 xs[4] = { ra * s0, rb * s0, rb * s1, ra * s1 };
            f32 zs[4] = { ra * c0, rb * c0, rb * c1, ra * c1 };
            Color_RGBA8 cs[4] = { ca, cb, cb, ca };
            Vtx v[4];
            for (int k = 0; k < 4; k++) {
                v[k] = LitVtx(xs[k], y, zs[k], xs[k] * tpu, zs[k] * tpu, cs[k]);
            }
            AppendMeshQuad(m, v[0], v[1], v[2], v[3]);
        }
    }
}

// Cylindrical wall with seamless tiled UVs (inward=true faces center, inward=false faces outward)
static void AddWall(BuiltMesh& m, f32 r, f32 y0, f32 y1, int segs, int steps, bool inward, Color_RGBA8 cBot,
                    Color_RGBA8 cTop, f32 uRepeats, f32 texW, f32 vBot, f32 vTop, f32 angOff = 0.0f) {
    f32 segU = (uRepeats * texW) / (f32)segs;
    for (int j = 0; j < steps; j++) {
        f32 fa = (f32)j / steps, fb = (f32)(j + 1) / steps;
        f32 ya = y0 + (y1 - y0) * fa, yb = y0 + (y1 - y0) * fb;
        f32 va = vBot + (vTop - vBot) * fa, vb = vBot + (vTop - vBot) * fb;
        Color_RGBA8 ca = LerpCol(cBot, cTop, fa), cb = LerpCol(cBot, cTop, fb);
        for (int i = 0; i < segs; i++) {
            f32 a0 = angOff + (2.0f * kPi * i) / segs;
            f32 a1 = angOff + (2.0f * kPi * (i + 1)) / segs;
            f32 s0 = std::sin(a0), c0 = std::cos(a0), s1 = std::sin(a1), c1 = std::cos(a1);
            f32 u0 = (texW > 0.0f) ? std::fmod(i * segU, texW) : 0.0f;
            f32 u1 = u0 + segU;
            Vtx b0 = LitVtx(r * s0, ya, r * c0, u0, va, ca);
            Vtx t0 = LitVtx(r * s0, yb, r * c0, u0, vb, cb);
            Vtx t1 = LitVtx(r * s1, yb, r * c1, u1, vb, cb);
            Vtx b1 = LitVtx(r * s1, ya, r * c1, u1, va, ca);
            if (inward) {
                AppendMeshQuad(m, b0, t0, t1, b1);
            } else {
                AppendMeshQuad(m, b0, b1, t1, t0);
            }
        }
    }
}

// Oriented outward-facing box. Local X = tangent (cos yaw, 0, -sin yaw), local Z = radial (sin yaw, 0, cos yaw)
static void AddBox(BuiltMesh& m, f32 cx, f32 cy, f32 cz, f32 hx, f32 hy, f32 hz, f32 yaw, Color_RGBA8 tint, f32 tpu) {
    f32 cs = std::cos(yaw), sn = std::sin(yaw);
    auto P = [&](f32 lx, f32 ly, f32 lz, f32 s, f32 t, f32 mul) {
        f32 wx = cx + lx * cs + lz * sn;
        f32 wy = cy + ly;
        f32 wz = cz - lx * sn + lz * cs;
        return LitVtx(wx, wy, wz, s * tpu, t * tpu, tint, mul);
    };
    // Top (+Y) & Bottom (-Y)
    AppendMeshQuad(m, P(-hx, hy, -hz, -hx, -hz, 1.0f), P(-hx, hy, hz, -hx, hz, 1.0f), P(hx, hy, hz, hx, hz, 1.0f),
                   P(hx, hy, -hz, hx, -hz, 1.0f));
    AppendMeshQuad(m, P(-hx, -hy, -hz, -hx, -hz, 0.45f), P(hx, -hy, -hz, hx, -hz, 0.45f),
                   P(hx, -hy, hz, hx, hz, 0.45f), P(-hx, -hy, hz, -hx, hz, 0.45f));
    // +Z & -Z
    AppendMeshQuad(m, P(-hx, -hy, hz, -hx, hy, 0.82f), P(hx, -hy, hz, hx, hy, 0.82f), P(hx, hy, hz, hx, -hy, 0.82f),
                   P(-hx, hy, hz, -hx, -hy, 0.82f));
    AppendMeshQuad(m, P(hx, -hy, -hz, -hx, hy, 0.82f), P(-hx, -hy, -hz, hx, hy, 0.82f),
                   P(-hx, hy, -hz, hx, -hy, 0.82f), P(hx, hy, -hz, -hx, -hy, 0.82f));
    // +X & -X
    AppendMeshQuad(m, P(hx, -hy, hz, -hz, hy, 0.68f), P(hx, -hy, -hz, hz, hy, 0.68f), P(hx, hy, -hz, hz, -hy, 0.68f),
                   P(hx, hy, hz, -hz, -hy, 0.68f));
    AppendMeshQuad(m, P(-hx, -hy, -hz, -hz, hy, 0.68f), P(-hx, -hy, hz, hz, hy, 0.68f),
                   P(-hx, hy, hz, hz, -hy, 0.68f), P(-hx, hy, -hz, -hz, -hy, 0.68f));
}

// Starfield dome (inward facing, seamless 128x128 wrap)
static void AddDome(BuiltMesh& m, f32 R, f32 yBase, f32 H, int segs, int rings) {
    const f32 segU = (4.0f * 128.0f) / (f32)segs;
    const f32 ringV = (2.0f * 128.0f) / (f32)rings;
    for (int j = 0; j < rings; j++) {
        f32 p0 = (kPi * 0.5f) * j / rings;
        f32 p1 = (kPi * 0.5f) * (j + 1) / rings;
        f32 v0 = std::fmod(j * ringV, 128.0f);
        f32 v1 = v0 + ringV;
        for (int i = 0; i < segs; i++) {
            f32 a0 = (2.0f * kPi * i) / segs;
            f32 a1 = (2.0f * kPi * (i + 1)) / segs;
            f32 u0 = std::fmod(i * segU, 128.0f);
            f32 u1 = u0 + segU;
            auto P = [&](f32 a, f32 p, f32 u, f32 v, int jj) {
                f32 rr = R * std::cos(p);
                f32 hf = (f32)jj / rings;
                Color_RGBA8 c = LerpCol(Col(150, 120, 215), Col(255, 255, 255), std::min(1.0f, hf * 2.2f));
                return MakeVtx(rr * std::sin(a), yBase + H * std::sin(p), rr * std::cos(a), u, v, c);
            };
            AppendMeshQuad(m, P(a0, p0, u0, v0, j), P(a0, p1, u0, v1, j + 1), P(a1, p1, u1, v1, j + 1),
                           P(a1, p0, u1, v0, j));
        }
    }
}

// Soft glowing annulus for XLU effects (UV pinned to glow texture center, alpha via vertex colors)
static void AddGlowRing(BuiltMesh& m, f32 r0, f32 r1, f32 y, int segs, u8 a0, u8 a1) {
    for (int i = 0; i < segs; i++) {
        f32 t0 = (2.0f * kPi * i) / segs;
        f32 t1 = (2.0f * kPi * (i + 1)) / segs;
        f32 s0 = std::sin(t0), c0 = std::cos(t0), s1 = std::sin(t1), c1 = std::cos(t1);
        AppendMeshQuad(m, MakeVtx(r0 * s0, y, r0 * c0, 15.5f, 15.5f, Col(255, 255, 255, a0)),
                       MakeVtx(r1 * s0, y, r1 * c0, 15.5f, 15.5f, Col(255, 255, 255, a1)),
                       MakeVtx(r1 * s1, y, r1 * c1, 15.5f, 15.5f, Col(255, 255, 255, a1)),
                       MakeVtx(r0 * s1, y, r0 * c1, 15.5f, 15.5f, Col(255, 255, 255, a0)));
    }
}

// Flat textured square on the XZ plane (+Y normal), clamped UV 0..(texSize-1)
static void AddFlatSquare(BuiltMesh& m, f32 half, f32 y, f32 texMax, Color_RGBA8 c) {
    AppendMeshQuad(m, MakeVtx(-half, y, -half, 0, 0, c), MakeVtx(-half, y, half, 0, texMax, c),
                   MakeVtx(half, y, half, texMax, texMax, c), MakeVtx(half, y, -half, texMax, 0, c));
}

// ============================================================================
// Procedural DynaPoly Collision Builder
// ============================================================================

struct ColBuilder {
    std::vector<Vec3s> verts;
    std::vector<CollisionPoly> polys;
    std::vector<SurfaceType> surfaceTypes;
    BgCamInfo bgCamInfo{ CAM_SET_NORMAL0, 0, nullptr };
    CollisionHeader header{};

    void Clear() {
        verts.clear();
        polys.clear();
        surfaceTypes.clear();
        SurfaceType stone{};
        stone.data[0] = SURFACETYPE0(0, 0, FLOOR_TYPE_0, 0, WALL_TYPE_0, FLOOR_PROPERTY_0, 0, 0);
        stone.data[1] = SURFACETYPE1(SURFACE_MATERIAL_STONE, FLOOR_EFFECT_0, 0, 0, 0, 0, 0, 0);
        surfaceTypes.push_back(stone);
    }

    u16 AddVert(f32 x, f32 y, f32 z) {
        Vec3s v{ (s16)std::lround(x), (s16)std::lround(y), (s16)std::lround(z) };
        for (size_t i = 0; i < verts.size(); i++) {
            if (verts[i].x == v.x && verts[i].y == v.y && verts[i].z == v.z) {
                return (u16)i;
            }
        }
        verts.push_back(v);
        return (u16)(verts.size() - 1);
    }

    void AddTri(u16 ia, u16 ib, u16 ic) {
        const Vec3s& a = verts[ia];
        const Vec3s& b = verts[ib];
        const Vec3s& c = verts[ic];

        f32 abx = (f32)(b.x - a.x), aby = (f32)(b.y - a.y), abz = (f32)(b.z - a.z);
        f32 acx = (f32)(c.x - a.x), acy = (f32)(c.y - a.y), acz = (f32)(c.z - a.z);
        f32 nx = aby * acz - abz * acy;
        f32 ny = abz * acx - abx * acz;
        f32 nz = abx * acy - aby * acx;
        f32 len = std::sqrt(nx * nx + ny * ny + nz * nz);
        if (len < 1e-4f) {
            return;
        }
        nx /= len;
        ny /= len;
        nz /= len;

        CollisionPoly poly{};
        poly.type = 0;
        poly.flags_vIA = ia;
        poly.flags_vIB = ib;
        poly.vIC = ic;
        poly.normal.x = (s16)COLPOLY_SNORMAL(nx);
        poly.normal.y = (s16)COLPOLY_SNORMAL(ny);
        poly.normal.z = (s16)COLPOLY_SNORMAL(nz);
        f32 d = -(nx * a.x + ny * a.y + nz * a.z);
        poly.dist = (s16)std::clamp((long)std::lround(d), -32767L, 32767L);
        polys.push_back(poly);
    }

    void AddQuad(u16 i0, u16 i1, u16 i2, u16 i3) {
        AddTri(i0, i1, i2);
        AddTri(i0, i2, i3);
    }

    CollisionHeader* Finalize() {
        Vec3s minB{ 32767, 32767, 32767 };
        Vec3s maxB{ -32767, -32767, -32767 };
        for (const Vec3s& v : verts) {
            minB.x = std::min(minB.x, v.x);
            minB.y = std::min(minB.y, v.y);
            minB.z = std::min(minB.z, v.z);
            maxB.x = std::max(maxB.x, v.x);
            maxB.y = std::max(maxB.y, v.y);
            maxB.z = std::max(maxB.z, v.z);
        }
        header.minBounds = minB;
        header.maxBounds = maxB;
        header.numVertices = (u16)verts.size();
        header.vtxList = verts.data();
        header.numPolygons = (u16)polys.size();
        header.polyList = polys.data();
        header.surfaceTypeList = surfaceTypes.data();
        bgCamInfo = { CAM_SET_NORMAL0, 0, nullptr };
        header.bgCamList = &bgCamInfo;
        header.numWaterBoxes = 0;
        header.waterBoxes = nullptr;
        return &header;
    }
};

// ============================================================================
// Hub & Arena Visual Sets, Static Meshes & Pedestal Layout
// ============================================================================

struct FlameStyle {
    Color_RGBA8 prim;
    Color_RGBA8 env;
    f32 lr, lg, lb;
    f32 scale;
};

static FlameStyle GetFlameStyle(int quadrant, bool lit) {
    if (!lit) {
        return { Col(255, 155, 75), Col(210, 35, 0), 1.0f, 0.48f, 0.20f, 0.58f };
    }
    switch (quadrant) {
        case 0:
            return { Col(205, 255, 150), Col(20, 185, 45), 0.45f, 1.0f, 0.50f, 1.05f };
        case 1:
            return { Col(235, 255, 255), Col(60, 180, 255), 0.60f, 0.92f, 1.0f, 1.05f };
        case 2:
            return { Col(160, 210, 255), Col(25, 65, 255), 0.38f, 0.60f, 1.0f, 1.05f };
        case 3:
            return { Col(255, 255, 175), Col(255, 145, 0), 1.0f, 0.82f, 0.35f, 1.05f };
        default:
            return { Col(255, 255, 0), Col(255, 0, 0), 1.0f, 0.70f, 0.30f, 1.0f };
    }
}

static f32 QuadrantAngle(int quadrant) {
    static const f32 kQuadAngles[4] = { kPi, kPi * 0.5f, 0.0f, kPi * 1.5f };
    return kQuadAngles[quadrant & 3];
}

static int QuadrantForAngle(f32 ang) {
    int best = 0;
    f32 bestDiff = 1e9f;
    for (int q = 0; q < 4; q++) {
        f32 diff = std::fabs(std::remainder(ang - QuadrantAngle(q), 2.0f * kPi));
        if (diff < bestDiff) {
            bestDiff = diff;
            best = q;
        }
    }
    return best;
}

static const char* GetRemainsIconForQuadrant(int quadrant) {
    switch (quadrant & 3) {
        case 0:
            return gItemIconOdolwasRemainsTex;
        case 1:
            return gItemIconGohtsRemainsTex;
        case 2:
            return gItemIconGyorgsRemainsTex;
        case 3:
            return gItemIconTwinmoldsRemainsTex;
        default:
            return gItemIconOdolwasRemainsTex;
    }
}

struct FlameInstance {
    Vec3f pos;
    FlameStyle style;
};

struct BannerIcon {
    bool used = false;
    int quadrant = 0;
    bool lit = false;
    BuiltMesh mesh;
};

struct VisualSet {
    BuiltMesh floor, brick, gold, shade, cloth, dome;
    BuiltMesh emblem, runes;
    BannerIcon icons[4];
    std::vector<FlameInstance> flames;
    Color_RGBA8 emblemTint{ 240, 210, 135, 255 };
    Color_RGBA8 runeTint{ 140, 215, 255, 255 };
    f32 moteRadiusMin = 90.0f;
    f32 moteRadiusMax = 690.0f;
    f32 moteHeight = 360.0f;
    int moteCount = 44;
    bool isHub = true;
    u8 unlockMask = 0;
    int arenaQuadrant = 0;

    void Clear() {
        floor.Clear();
        brick.Clear();
        gold.Clear();
        shade.Clear();
        cloth.Clear();
        dome.Clear();
        emblem.Clear();
        runes.Clear();
        for (auto& ic : icons) {
            ic.used = false;
            ic.mesh.Clear();
        }
        flames.clear();
    }

    void Compile() {
        floor.Compile();
        brick.Compile();
        gold.Compile();
        shade.Compile();
        cloth.Compile();
        dome.Compile();
        emblem.Compile();
        runes.Compile();
        for (auto& ic : icons) {
            if (ic.used) {
                ic.mesh.Compile();
            }
        }
    }
};

VisualSet sVis;
bool sVisBuilt = false;

BuiltMesh sPedFloorMesh, sPedBrickMesh, sPedGoldMesh, sPedShadeMesh;
BuiltMesh sPedGlowRingMesh, sPedBeamMesh, sPedPoolMesh;
BuiltMesh sBillboardMesh, sTriforceMesh, sCrystalMesh;
bool sStaticMeshesBuilt = false;

ColBuilder sHubCol;
ColBuilder sArenaCol;
bool sCollisionBuilt = false;

constexpr Color_RGBA8 kGold = { 218, 176, 82, 255 };
constexpr Color_RGBA8 kGoldDark = { 150, 114, 48, 255 };

static u8 ComputeUnlockMask() {
    if (sUnlockAllOverride) {
        return 0x0F;
    }
    u8 mask = 0;
    if (CHECK_QUEST_ITEM(QUEST_REMAINS_ODOLWA)) mask |= 1 << 0;
    if (CHECK_QUEST_ITEM(QUEST_REMAINS_GOHT)) mask |= 1 << 1;
    if (CHECK_QUEST_ITEM(QUEST_REMAINS_GYORG)) mask |= 1 << 2;
    if (CHECK_QUEST_ITEM(QUEST_REMAINS_TWINMOLD)) mask |= 1 << 3;
    return mask;
}

static Vec3f GetPedestalPosition(const EncounterDef& enc, s16* outYaw) {
    f32 baseAngle = QuadrantAngle(enc.quadrant);
    f32 radius = 305.0f;
    f32 y = 26.0f;
    f32 offsetDeg = 0.0f;

    if (enc.tier == 0) {
        radius = 305.0f;
        y = 26.0f;
        offsetDeg = (enc.slotInTier - 1) * 23.0f;
    } else if (enc.tier == 1) {
        radius = 475.0f;
        y = 62.0f;
        offsetDeg = (enc.slotInTier == 0) ? -15.0f : 15.0f;
    } else {
        radius = 650.0f;
        y = 104.0f;
        offsetDeg = 0.0f;
    }

    f32 angle = baseAngle + offsetDeg * (kPi / 180.0f);
    Vec3f pos{ radius * std::sin(angle), y, radius * std::cos(angle) };
    if (outYaw != nullptr) {
        *outYaw = Math_Vec3f_Yaw(&pos, &gZeroVec3f);
    }
    return pos;
}

static void AddBanner(VisualSet& vs, int slot, f32 angle, f32 radius, f32 yTop, f32 yTip, f32 width, int quadrant,
                      bool lit) {
    f32 sa = std::sin(angle), ca = std::cos(angle);
    f32 tx = ca, tz = -sa;  // tangent (viewer left)
    f32 nx = -sa, nz = -ca; // inward normal
    auto W = [&](f32 u, f32 y, f32 inset, f32 s, f32 t, Color_RGBA8 c) {
        f32 x = radius * sa + tx * u + nx * inset;
        f32 z = radius * ca + tz * u + nz * inset;
        return LitVtx(x, y, z, s, t, c);
    };
    Color_RGBA8 tint = lit ? ScaleCol(GetQuadrantAccent(quadrant), 0.92f) : Col(76, 70, 94);
    f32 hw = width * 0.5f;
    f32 bodyBottom = yTip + width * 0.38f;
    f32 totalH = yTop - yTip;

    // Cloth body (inward-facing quads)
    const int rows = 5, cols = 2;
    for (int r = 0; r < rows; r++) {
        f32 ya = yTop - (yTop - bodyBottom) * r / rows;
        f32 yb = yTop - (yTop - bodyBottom) * (r + 1) / rows;
        for (int c = 0; c < cols; c++) {
            f32 ua = -hw + width * c / cols;
            f32 ub = -hw + width * (c + 1) / cols;
            auto S = [&](f32 u) { return (u + hw) / width * 31.0f; };
            auto T = [&](f32 y) { return (yTop - y) / totalH * 63.0f; };
            AppendMeshQuad(vs.cloth, W(ua, ya, 1.2f, S(ua), T(ya), tint), W(ub, ya, 1.2f, S(ub), T(ya), tint),
                           W(ub, yb, 1.2f, S(ub), T(yb), tint), W(ua, yb, 1.2f, S(ua), T(yb), tint));
        }
    }
    // Pointed tip (inward-facing)
    AppendMeshTri(vs.cloth, W(-hw, bodyBottom, 1.2f, 0.0f, (yTop - bodyBottom) / totalH * 63.0f, tint),
                  W(hw, bodyBottom, 1.2f, 31.0f, (yTop - bodyBottom) / totalH * 63.0f, tint),
                  W(0.0f, yTip, 1.2f, 15.5f, 63.0f, ScaleCol(tint, 0.78f)));

    // Gold border trim strips (inward-facing)
    Color_RGBA8 trim = lit ? kGold : Col(112, 96, 70);
    const f32 tw = 5.0f;
    AppendMeshQuad(vs.shade, W(-hw, yTop, 1.9f, 0, 0, trim), W(-hw + tw, yTop, 1.9f, 0, 0, trim),
                   W(-hw + tw, bodyBottom, 1.9f, 0, 0, trim), W(-hw, bodyBottom, 1.9f, 0, 0, trim));
    AppendMeshQuad(vs.shade, W(hw - tw, yTop, 1.9f, 0, 0, trim), W(hw, yTop, 1.9f, 0, 0, trim),
                   W(hw, bodyBottom, 1.9f, 0, 0, trim), W(hw - tw, bodyBottom, 1.9f, 0, 0, trim));
    AppendMeshQuad(vs.shade, W(-hw, bodyBottom, 1.9f, 0, 0, trim), W(-hw + tw, bodyBottom + tw * 0.4f, 1.9f, 0, 0, trim),
                   W(0.0f, yTip + tw * 1.6f, 1.9f, 0, 0, trim), W(0.0f, yTip, 1.9f, 0, 0, trim));
    AppendMeshQuad(vs.shade, W(hw - tw, bodyBottom + tw * 0.4f, 1.9f, 0, 0, trim), W(hw, bodyBottom, 1.9f, 0, 0, trim),
                   W(0.0f, yTip, 1.9f, 0, 0, trim), W(0.0f, yTip + tw * 1.6f, 1.9f, 0, 0, trim));
    AppendMeshQuad(vs.shade, W(-hw, yTop, 1.9f, 0, 0, trim), W(hw, yTop, 1.9f, 0, 0, trim),
                   W(hw, yTop - 8.0f, 1.9f, 0, 0, trim), W(-hw, yTop - 8.0f, 1.9f, 0, 0, trim));

    // Hanging rod with ornate golden finials
    Vec3f rodC{ radius * sa + nx * 4.5f, yTop + 4.0f, radius * ca + nz * 4.5f };
    AddBox(vs.shade, rodC.x, rodC.y, rodC.z, hw + 15.0f, 3.2f, 3.2f, angle, kGoldDark, 0.0f);
    AddBox(vs.shade, rodC.x + tx * (hw + 17.0f), rodC.y, rodC.z + tz * (hw + 17.0f), 5.5f, 5.5f, 5.5f, angle, kGold,
           0.0f);
    AddBox(vs.shade, rodC.x - tx * (hw + 17.0f), rodC.y, rodC.z - tz * (hw + 17.0f), 5.5f, 5.5f, 5.5f, angle, kGold,
           0.0f);

    // Boss Remains crest on the banner (inward-facing, un-mirrored)
    if (slot >= 0 && slot < 4) {
        BannerIcon& ic = vs.icons[slot];
        ic.used = true;
        ic.quadrant = quadrant;
        ic.lit = lit;
        f32 iconY = bodyBottom + (yTop - bodyBottom) * 0.50f;
        f32 is = width * 0.37f;
        Color_RGBA8 white = Col(255, 255, 255, 255);
        auto I = [&](f32 u, f32 y, f32 s, f32 t) {
            f32 x = radius * sa + tx * u + nx * 2.8f;
            f32 z = radius * ca + tz * u + nz * 2.8f;
            return MakeVtx(x, y, z, s, t, white);
        };
        AppendMeshQuad(ic.mesh, I(is, iconY + is, 0, 0), I(is, iconY - is, 0, 31), I(-is, iconY - is, 31, 31),
                       I(-is, iconY + is, 31, 0));
    }
}

static void AddEngagedPillar(VisualSet& vs, f32 ang, f32 r, f32 yBottom, f32 yTop, f32 halfW, f32 halfD, f32 sconceY,
                             const FlameStyle& style) {
    f32 sa = std::sin(ang), ca = std::cos(ang);
    f32 cy = (yBottom + yTop) * 0.5f;
    f32 hy = (yTop - yBottom) * 0.5f;
    AddBox(vs.brick, r * sa, cy, r * ca, halfW, hy, halfD, ang, Col(134, 128, 152), 0.5f);
    AddBox(vs.shade, r * sa, yBottom + 8.0f, r * ca, halfW + 5.0f, 8.0f, halfD + 4.0f, ang, kGoldDark, 0.0f);
    AddBox(vs.shade, r * sa, yTop - 7.0f, r * ca, halfW + 6.0f, 7.0f, halfD + 5.0f, ang, kGold, 0.0f);
    AddBox(vs.shade, r * sa, yTop - 18.0f, r * ca, halfW + 2.0f, 3.0f, halfD + 2.0f, ang, kGoldDark, 0.0f);

    // Golden wall sconce bracket + bowl facing inward
    f32 front = r - halfD;
    f32 bowlR = front - 10.0f;
    AddBox(vs.shade, (front - 3.5f) * sa, sconceY - 10.0f, (front - 3.5f) * ca, 3.0f, 9.0f, 4.0f, ang, kGoldDark, 0.0f);
    AddBox(vs.shade, bowlR * sa, sconceY - 2.0f, bowlR * ca, 8.5f, 4.0f, 8.5f, ang, kGold, 0.0f);
    AddBox(vs.shade, bowlR * sa, sconceY - 7.0f, bowlR * ca, 4.5f, 2.5f, 4.5f, ang, kGoldDark, 0.0f);

    vs.flames.push_back({ Vec3f{ bowlR * sa, sconceY + 2.0f, bowlR * ca }, style });
}

static void AddRuneRingAndEmblem(VisualSet& vs, f32 emblemHalf, f32 ringR0, f32 ringR1) {
    AddFlatSquare(vs.emblem, emblemHalf, 1.0f, 127.0f, Col(255, 255, 255, 255));
    const int segs = 64;
    for (int i = 0; i < segs; i++) {
        f32 a0 = (2.0f * kPi * i) / segs;
        f32 a1 = (2.0f * kPi * (i + 1)) / segs;
        f32 u0 = (f32)((i * 16) % 64);
        f32 u1 = u0 + 16.0f;
        f32 s0 = std::sin(a0), c0 = std::cos(a0), s1 = std::sin(a1), c1 = std::cos(a1);
        Color_RGBA8 w = Col(255, 255, 255, 255);
        AppendMeshQuad(vs.runes, MakeVtx(ringR0 * s0, 1.4f, ringR0 * c0, u0, 15, w),
                       MakeVtx(ringR1 * s0, 1.4f, ringR1 * c0, u0, 0, w),
                       MakeVtx(ringR1 * s1, 1.4f, ringR1 * c1, u1, 0, w),
                       MakeVtx(ringR0 * s1, 1.4f, ringR0 * c1, u1, 15, w));
    }
}

static void BuildHubVisuals(u8 unlockMask) {
    VisualSet& vs = sVis;
    vs.Clear();
    vs.isHub = true;
    vs.unlockMask = unlockMask;
    vs.moteRadiusMin = 90.0f;
    vs.moteRadiusMax = 690.0f;
    vs.moteHeight = 360.0f;
    vs.moteCount = 44;
    vs.emblemTint = Col(240, 210, 135, 255);
    vs.runeTint = Col(150, 220, 255, 255);

    // Baked lights: warm golden plaza center + 16 wall sconces + cleared boss quadrant glows
    ResetBake(0.42f, 0.41f, 0.54f);
    sBakeLights.push_back({ 0.0f, 250.0f, 0.0f, 1.0f, 0.88f, 0.65f, 580.0f, 0.85f });
    std::vector<std::pair<f32, FlameStyle>> pillars;
    for (int p = 0; p < 16; p++) {
        f32 ang = (p * 22.5f + 11.25f) * (kPi / 180.0f);
        int q = QuadrantForAngle(ang);
        bool lit = ((unlockMask >> q) & 1) != 0;
        FlameStyle style = GetFlameStyle(q, lit);
        pillars.push_back({ ang, style });
        f32 r = 700.0f;
        sBakeLights.push_back({ r * std::sin(ang), 236.0f, r * std::cos(ang), style.lr, style.lg, style.lb,
                                lit ? 390.0f : 260.0f, lit ? 1.20f : 0.55f });
    }
    for (int q = 0; q < 4; q++) {
        if ((unlockMask >> q) & 1) {
            Color_RGBA8 acc = GetQuadrantAccent(q);
            f32 a = QuadrantAngle(q);
            sBakeLights.push_back({ 640.0f * std::sin(a), 175.0f, 640.0f * std::cos(a), acc.r / 255.0f,
                                    acc.g / 255.0f, acc.b / 255.0f, 320.0f, 0.65f });
        }
    }

    // Floors (64 radial segments matching all walls seamlessly)
    AddFloorRing(vs.floor, 0.0f, 220.0f, 0.0f, 64, 7, Col(162, 158, 178), Col(142, 138, 160), 0.5f);
    AddFloorRing(vs.floor, 220.0f, 390.0f, 26.0f, 64, 5, Col(142, 138, 160), Col(130, 126, 152), 0.5f);
    AddFloorRing(vs.floor, 390.0f, 560.0f, 62.0f, 64, 5, Col(134, 130, 154), Col(122, 118, 146), 0.5f);
    AddFloorRing(vs.floor, 560.0f, 740.0f, 104.0f, 64, 6, Col(126, 122, 148), Col(112, 108, 136), 0.5f);

    // Gold Triforce frieze tier risers & trim lips (64 segments -> zero gaps)
    AddWall(vs.gold, 220.0f, 0.0f, 26.0f, 64, 1, true, Col(175, 165, 152), Col(242, 232, 215), 25.0f, 64.0f, 31.0f, 0.0f);
    AddWall(vs.gold, 390.0f, 26.0f, 62.0f, 64, 1, true, Col(175, 165, 152), Col(242, 232, 215), 44.0f, 64.0f, 31.0f, 0.0f);
    AddWall(vs.gold, 560.0f, 62.0f, 104.0f, 64, 1, true, Col(175, 165, 152), Col(242, 232, 215), 62.0f, 64.0f, 31.0f, 0.0f);
    AddFloorRing(vs.shade, 220.0f, 229.0f, 26.6f, 64, 1, kGold, kGoldDark, 0.0f);
    AddFloorRing(vs.shade, 390.0f, 399.0f, 62.6f, 64, 1, kGold, kGoldDark, 0.0f);
    AddFloorRing(vs.shade, 560.0f, 569.0f, 104.6f, 64, 1, kGold, kGoldDark, 0.0f);
    AddFloorRing(vs.shade, 208.0f, 213.0f, 0.6f, 64, 1, kGoldDark, kGoldDark, 0.0f);

    // Subtle colored compass chevrons on plaza pointing toward each Temple quadrant
    for (int q = 0; q < 4; q++) {
        bool lit = ((unlockMask >> q) & 1) != 0;
        Color_RGBA8 c = lit ? GetQuadrantAccent(q) : Col(76, 70, 96);
        Color_RGBA8 cDim = ScaleCol(c, 0.55f);
        f32 a = QuadrantAngle(q);
        f32 a0 = a - 0.095f, a1 = a + 0.095f;
        AppendMeshQuad(vs.shade, MakeVtx(186.0f * std::sin(a0), 0.9f, 186.0f * std::cos(a0), 0, 0, cDim),
                       MakeVtx(212.0f * std::sin(a0), 0.9f, 212.0f * std::cos(a0), 0, 0, c),
                       MakeVtx(212.0f * std::sin(a1), 0.9f, 212.0f * std::cos(a1), 0, 0, c),
                       MakeVtx(186.0f * std::sin(a1), 0.9f, 186.0f * std::cos(a1), 0, 0, cDim));
    }

    // Outer perimeter wall: gold dado frieze, stone brick colosseum wall, upper cornice
    AddWall(vs.gold, 740.0f, 104.0f, 134.0f, 64, 1, true, Col(165, 155, 145), Col(228, 218, 200), 72.0f, 64.0f, 31.0f, 0.0f);
    AddWall(vs.brick, 740.0f, 134.0f, 404.0f, 64, 6, true, Col(128, 124, 148), Col(80, 76, 104), 36.0f, 64.0f, 0.0f, -135.0f);
    AddWall(vs.gold, 704.0f, 404.0f, 426.0f, 64, 1, true, Col(155, 145, 135), Col(218, 208, 190), 70.0f, 64.0f, 31.0f, 0.0f);
    AddFloorRing(vs.shade, 704.0f, 740.0f, 426.0f, 64, 1, Col(120, 96, 50), Col(95, 76, 38), 0.0f);

    // 16 Engaged classical pillars with temple-colored sconce flames
    for (const auto& pl : pillars) {
        AddEngagedPillar(vs, pl.first, 726.0f, 104.0f, 404.0f, 18.0f, 14.0f, 236.0f, pl.second);
    }

    // 4 Diagonal Staircase Ramps (stone brick treads, gold rails, outward side skirts)
    for (int rIdx = 0; rIdx < 4; rIdx++) {
        f32 ang = (45.0f + rIdx * 90.0f) * (kPi / 180.0f);
        f32 sa = std::sin(ang), ca = std::cos(ang);
        f32 tx = ca, tz = -sa;
        const f32 halfW = 46.0f;
        struct RampSeg { f32 rA, yA, rB, yB; };
        const RampSeg segs[3] = {
            { 140.0f,  0.0f, 235.0f,  26.5f },
            { 305.0f, 26.0f, 405.0f,  62.5f },
            { 465.0f, 62.0f, 575.0f, 104.5f },
        };
        auto RW = [&](f32 r, f32 w, f32 y) { return Vec3f{ r * sa + w * tx, y, r * ca + w * tz }; };
        for (const auto& rs : segs) {
            const int N = 4;
            for (int k = 0; k < N; k++) {
                f32 f0 = (f32)k / N, f1 = (f32)(k + 1) / N;
                f32 r0 = rs.rA + (rs.rB - rs.rA) * f0, r1 = rs.rA + (rs.rB - rs.rA) * f1;
                f32 y0 = rs.yA + (rs.yB - rs.yA) * f0, y1 = rs.yA + (rs.yB - rs.yA) * f1;
                Vec3f a = RW(r0, -halfW, y0), b = RW(r1, -halfW, y1), c = RW(r1, halfW, y1), d = RW(r0, halfW, y0);
                Color_RGBA8 rt = Col(164, 158, 178);
                AppendMeshQuad(vs.brick, LitVtx(a.x, a.y, a.z, -halfW * 0.6f, -r0 * 0.6f, rt),
                               LitVtx(b.x, b.y, b.z, -halfW * 0.6f, -r1 * 0.6f, rt),
                               LitVtx(c.x, c.y, c.z, halfW * 0.6f, -r1 * 0.6f, rt),
                               LitVtx(d.x, d.y, d.z, halfW * 0.6f, -r0 * 0.6f, rt));
                for (int side = -1; side <= 1; side += 2) {
                    f32 wL = (side < 0) ? -halfW : (halfW - 5.0f);
                    f32 wR = (side < 0) ? (-halfW + 5.0f) : halfW;
                    Vec3f e0 = RW(r0, wL, y0 + 0.7f), e1 = RW(r1, wL, y1 + 0.7f);
                    Vec3f e2 = RW(r1, wR, y1 + 0.7f), e3 = RW(r0, wR, y0 + 0.7f);
                    AppendMeshQuad(vs.shade, LitVtx(e0.x, e0.y, e0.z, 0, 0, kGold),
                                   LitVtx(e1.x, e1.y, e1.z, 0, 0, kGold), LitVtx(e2.x, e2.y, e2.z, 0, 0, kGold),
                                   LitVtx(e3.x, e3.y, e3.z, 0, 0, kGold));

                    f32 wOut = side * halfW;
                    Vec3f s0 = RW(r0, wOut, y0), s1 = RW(r1, wOut, y1);
                    Vec3f s2 = RW(r1, wOut, rs.yA - 0.5f), s3 = RW(r0, wOut, rs.yA - 0.5f);
                    Color_RGBA8 sk = Col(114, 108, 132);
                    Vtx vs0 = LitVtx(s0.x, s0.y, s0.z, r0 * 0.5f, -y0 * 0.5f, sk, 0.75f);
                    Vtx vs1 = LitVtx(s1.x, s1.y, s1.z, r1 * 0.5f, -y1 * 0.5f, sk, 0.75f);
                    Vtx vs2 = LitVtx(s2.x, s2.y, s2.z, r1 * 0.5f, -rs.yA * 0.5f, sk, 0.75f);
                    Vtx vs3 = LitVtx(s3.x, s3.y, s3.z, r0 * 0.5f, -rs.yA * 0.5f, sk, 0.75f);
                    if (side > 0) {
                        AppendMeshQuad(vs.brick, vs0, vs1, vs2, vs3);
                    } else {
                        AppendMeshQuad(vs.brick, vs0, vs3, vs2, vs1);
                    }
                }
            }
        }
    }

    // 4 Royal Temple Tapestry Banners behind each Boss pedestal
    for (int q = 0; q < 4; q++) {
        AddBanner(vs, q, QuadrantAngle(q), 736.0f, 392.0f, 178.0f, 126.0f, q, ((unlockMask >> q) & 1) != 0);
    }

    // Overhead Cosmic Nebula & Star Dome + Central Emblem & Rune Ring
    AddDome(vs.dome, 742.0f, 404.0f, 560.0f, 48, 8);
    AddRuneRingAndEmblem(vs, 148.0f, 156.0f, 182.0f);

    vs.Compile();
    sVisBuilt = true;
}

static void BuildArenaVisuals(int quadrant) {
    VisualSet& vs = sVis;
    vs.Clear();
    vs.isHub = false;
    vs.arenaQuadrant = quadrant;
    vs.moteRadiusMin = 60.0f;
    vs.moteRadiusMax = 415.0f;
    vs.moteHeight = 310.0f;
    vs.moteCount = 28;
    Color_RGBA8 acc = GetQuadrantAccent(quadrant);
    vs.emblemTint = LerpCol(acc, Col(255, 232, 165), 0.35f);
    vs.runeTint = LerpCol(acc, Col(255, 255, 255), 0.30f);
    FlameStyle style = GetFlameStyle(quadrant, true);

    ResetBake(0.42f, 0.41f, 0.54f);
    sBakeLights.push_back({ 0.0f, 240.0f, 0.0f, 1.0f, 0.90f, 0.74f, 520.0f, 0.78f });
    for (int p = 0; p < 12; p++) {
        f32 ang = (p * 30.0f + 15.0f) * (kPi / 180.0f);
        sBakeLights.push_back({ 418.0f * std::sin(ang), 176.0f, 418.0f * std::cos(ang), style.lr, style.lg, style.lb,
                                310.0f, 1.05f });
    }

    AddFloorRing(vs.floor, 0.0f, 450.0f, 0.0f, 64, 9, Col(162, 156, 174), Col(130, 126, 148), 0.5f);
    AddFloorRing(vs.shade, 224.0f, 231.0f, 0.6f, 64, 1, kGoldDark, kGoldDark, 0.0f);
    AddWall(vs.gold, 450.0f, 0.0f, 30.0f, 64, 1, true, Col(165, 155, 145), Col(230, 220, 205), 44.0f, 64.0f, 31.0f, 0.0f);
    AddWall(vs.brick, 450.0f, 30.0f, 340.0f, 64, 6, true, Col(130, 126, 148), Col(78, 74, 102), 22.0f, 64.0f, 0.0f, -155.0f);
    AddWall(vs.gold, 418.0f, 340.0f, 360.0f, 64, 1, true, Col(155, 145, 135), Col(215, 205, 188), 41.0f, 64.0f, 31.0f, 0.0f);
    AddFloorRing(vs.shade, 418.0f, 450.0f, 360.0f, 64, 1, Col(120, 96, 50), Col(95, 76, 38), 0.0f);

    for (int p = 0; p < 12; p++) {
        f32 ang = (p * 30.0f + 15.0f) * (kPi / 180.0f);
        AddEngagedPillar(vs, ang, 438.0f, 0.0f, 340.0f, 17.0f, 12.0f, 172.0f, style);
    }

    AddBanner(vs, 0, kPi, 446.0f, 320.0f, 130.0f, 114.0f, quadrant, true);
    AddBanner(vs, 1, 0.0f, 446.0f, 320.0f, 130.0f, 114.0f, quadrant, true);

    AddDome(vs.dome, 452.0f, 340.0f, 380.0f, 48, 7);
    AddRuneRingAndEmblem(vs, 168.0f, 178.0f, 204.0f);

    vs.Compile();
    sVisBuilt = true;
}

static void BuildStaticMeshes() {
    if (sStaticMeshesBuilt) {
        return;
    }
    sStaticMeshesBuilt = true;
    ResetBake(1.0f, 1.0f, 1.0f);
    const f32 oct = kPi / 8.0f;

    // Ornate octagonal stepped stone & gold pedestal (front flat face toward +Z, outward walls!)
    sPedBrickMesh.Clear();
    sPedFloorMesh.Clear();
    sPedGoldMesh.Clear();
    sPedShadeMesh.Clear();
    AddWall(sPedBrickMesh, 42.0f, 0.0f, 9.0f, 8, 1, false, Col(82, 78, 98), Col(122, 118, 140), 6.0f, 64.0f, 14.0f, 0.0f, oct);
    AddFloorRing(sPedFloorMesh, 32.0f, 42.0f, 9.0f, 8, 1, Col(160, 156, 176), Col(134, 130, 154), 1.0f, oct);
    AddWall(sPedBrickMesh, 32.0f, 9.0f, 30.0f, 8, 2, false, Col(94, 90, 112), Col(142, 138, 162), 4.0f, 64.0f, 32.0f, 0.0f, oct);
    AddWall(sPedGoldMesh, 35.5f, 30.0f, 35.0f, 8, 1, false, Col(210, 198, 175), Col(252, 240, 218), 8.0f, 64.0f, 27.0f, 5.0f, oct);
    AddWall(sPedFloorMesh, 38.0f, 35.0f, 40.0f, 8, 1, false, Col(118, 114, 136), Col(164, 160, 182), 5.0f, 64.0f, 8.0f, 0.0f, oct);
    AddFloorRing(sPedFloorMesh, 0.0f, 38.0f, 40.0f, 8, 2, Col(188, 184, 202), Col(156, 152, 176), 1.0f, oct);
    // Beveled brass nameplate on +Z flat face (apothem at r=32 is 32*cos(pi/8)=29.56)
    AddBox(sPedShadeMesh, 0.0f, 19.5f, 30.2f, 12.0f, 6.5f, 2.0f, 0.0f, Col(176, 136, 58), 0.0f);
    AddBox(sPedShadeMesh, 0.0f, 19.5f, 32.2f, 9.5f, 4.3f, 0.7f, 0.0f, Col(245, 212, 122), 0.0f);
    sPedBrickMesh.Compile();
    sPedFloorMesh.Compile();
    sPedGoldMesh.Compile();
    sPedShadeMesh.Compile();

    // Pedestal additive glow ring (top rim)
    sPedGlowRingMesh.Clear();
    AddGlowRing(sPedGlowRingMesh, 26.0f, 32.5f, 40.7f, 24, 0, 255);
    AddGlowRing(sPedGlowRingMesh, 32.5f, 39.0f, 40.7f, 24, 255, 0);
    sPedGlowRingMesh.Compile();

    // Volumetric spotlight shaft rising above pedestal
    sPedBeamMesh.Clear();
    {
        const int segs = 16;
        for (int i = 0; i < segs; i++) {
            f32 a0 = (2.0f * kPi * i) / segs, a1 = (2.0f * kPi * (i + 1)) / segs;
            f32 u0 = (f32)((i % 4) * 8), u1 = u0 + 8.0f;
            f32 rb = 29.0f, rt = 20.0f, h = 115.0f;
            Color_RGBA8 cb = Col(255, 255, 255, 255), ct = Col(255, 255, 255, 0);
            AppendMeshQuad(sPedBeamMesh, MakeVtx(rb * std::sin(a0), 0.0f, rb * std::cos(a0), u0, 0, cb),
                           MakeVtx(rt * std::sin(a0), h, rt * std::cos(a0), u0, 63, ct),
                           MakeVtx(rt * std::sin(a1), h, rt * std::cos(a1), u1, 63, ct),
                           MakeVtx(rb * std::sin(a1), 0.0f, rb * std::cos(a1), u1, 0, cb));
        }
    }
    sPedBeamMesh.Compile();

    // Soft floor light pool around pedestal base
    sPedPoolMesh.Clear();
    AddFlatSquare(sPedPoolMesh, 78.0f, 0.9f, 31.0f, Col(255, 255, 255, 255));
    sPedPoolMesh.Compile();

    // Camera-facing billboard quad (+-100 units, scaled via matrix)
    sBillboardMesh.Clear();
    {
        Color_RGBA8 w = Col(255, 255, 255, 255);
        AppendMeshQuad(sBillboardMesh, MakeVtx(-100, 100, 0, 0, 0, w), MakeVtx(-100, -100, 0, 0, 31, w),
                       MakeVtx(100, -100, 0, 31, 31, w), MakeVtx(100, 100, 0, 31, 0, w));
    }
    sBillboardMesh.Compile();

    // Floating Golden Triforce Monument (centered at origin)
    sTriforceMesh.Clear();
    {
        const f32 L = 32.0f;
        const f32 h = L * 0.8660254f;
        const f32 d = 4.0f;
        struct Tri2 { f32 x0, y0, x1, y1, x2, y2; };
        const Tri2 tris[3] = {
            { -L * 0.5f, h, L * 0.5f, h, 0.0f, 2.0f * h },
            { -L, 0.0f, 0.0f, 0.0f, -L * 0.5f, h },
            { 0.0f, 0.0f, L, 0.0f, L * 0.5f, h },
        };
        Color_RGBA8 bright = Col(255, 236, 130), mid = Col(242, 192, 68), side = Col(178, 126, 36);
        for (const Tri2& t : tris) {
            f32 xs[3] = { t.x0, t.x1, t.x2 };
            f32 ys[3] = { t.y0 - h, t.y1 - h, t.y2 - h };
            // Front (+Z) & Back (-Z)
            AppendMeshTri(sTriforceMesh, MakeVtx(xs[0], ys[0], d, 0, 0, mid), MakeVtx(xs[1], ys[1], d, 0, 0, mid),
                          MakeVtx(xs[2], ys[2], d, 0, 0, bright));
            AppendMeshTri(sTriforceMesh, MakeVtx(xs[0], ys[0], -d, 0, 0, mid), MakeVtx(xs[2], ys[2], -d, 0, 0, bright),
                          MakeVtx(xs[1], ys[1], -d, 0, 0, mid));
            // Beveled side edges
            for (int e = 0; e < 3; e++) {
                int n = (e + 1) % 3;
                AppendMeshQuad(sTriforceMesh, MakeVtx(xs[e], ys[e], -d, 0, 0, side),
                               MakeVtx(xs[n], ys[n], -d, 0, 0, side), MakeVtx(xs[n], ys[n], d, 0, 0, side),
                               MakeVtx(xs[e], ys[e], d, 0, 0, side));
            }
        }
    }
    sTriforceMesh.Compile();

    // Locked-pedestal faceted amethyst mystery crystal (outward-facing octahedron)
    sCrystalMesh.Clear();
    {
        Vec3f top{ 0.0f, 15.0f, 0.0f }, bot{ 0.0f, -15.0f, 0.0f };
        Vec3f eq[4] = { { 8.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, 8.5f }, { -8.5f, 0.0f, 0.0f }, { 0.0f, 0.0f, -8.5f } };
        for (int i = 0; i < 4; i++) {
            const Vec3f& a = eq[i];
            const Vec3f& b = eq[(i + 1) % 4];
            Color_RGBA8 cTop = (i & 1) ? Col(175, 118, 245) : Col(125, 80, 200);
            Color_RGBA8 cBot = (i & 1) ? Col(82, 46, 145) : Col(58, 32, 110);
            AppendMeshTri(sCrystalMesh, MakeVtx(top.x, top.y, top.z, 0, 0, Col(235, 205, 255)),
                          MakeVtx(b.x, b.y, b.z, 0, 0, cTop), MakeVtx(a.x, a.y, a.z, 0, 0, cTop));
            AppendMeshTri(sCrystalMesh, MakeVtx(bot.x, bot.y, bot.z, 0, 0, Col(38, 18, 76)),
                          MakeVtx(a.x, a.y, a.z, 0, 0, cBot), MakeVtx(b.x, b.y, b.z, 0, 0, cBot));
        }
    }
    sCrystalMesh.Compile();
}

static void BuildCollision() {
    if (sCollisionBuilt) {
        return;
    }
    sCollisionBuilt = true;

    // Hub Collision Mesh (16 radial segments -> ~264 polys, <= 512 limit!)
    sHubCol.Clear();
    const int kColSeg = 16;
    u16 cCenter = sHubCol.AddVert(0.0f, 0.0f, 0.0f);

    std::vector<u16> ring0(kColSeg), ring1In(kColSeg), ring1Out(kColSeg);
    std::vector<u16> ring2In(kColSeg), ring2Out(kColSeg), ring3In(kColSeg), ring3Out(kColSeg), wallTop(kColSeg);

    for (int i = 0; i < kColSeg; i++) {
        f32 ang = (2.0f * kPi * i) / kColSeg;
        f32 s = std::sin(ang), c = std::cos(ang);
        ring0[i]    = sHubCol.AddVert(215.0f * s,   0.0f, 215.0f * c);
        ring1In[i]  = sHubCol.AddVert(235.0f * s,  26.0f, 235.0f * c);
        ring1Out[i] = sHubCol.AddVert(375.0f * s,  26.0f, 375.0f * c);
        ring2In[i]  = sHubCol.AddVert(405.0f * s,  62.0f, 405.0f * c);
        ring2Out[i] = sHubCol.AddVert(535.0f * s,  62.0f, 535.0f * c);
        ring3In[i]  = sHubCol.AddVert(575.0f * s, 104.0f, 575.0f * c);
        ring3Out[i] = sHubCol.AddVert(740.0f * s, 104.0f, 740.0f * c);
        wallTop[i]  = sHubCol.AddVert(740.0f * s, 440.0f, 740.0f * c);
    }

    for (int i = 0; i < kColSeg; i++) {
        int next = (i + 1) % kColSeg;
        sHubCol.AddTri(cCenter, ring0[i], ring0[next]);
        sHubCol.AddQuad(ring0[i], ring1In[i], ring1In[next], ring0[next]);
        sHubCol.AddQuad(ring1In[i], ring1Out[i], ring1Out[next], ring1In[next]);
        sHubCol.AddQuad(ring1Out[i], ring2In[i], ring2In[next], ring1Out[next]);
        sHubCol.AddQuad(ring2In[i], ring2Out[i], ring2Out[next], ring2In[next]);
        sHubCol.AddQuad(ring2Out[i], ring3In[i], ring3In[next], ring2Out[next]);
        sHubCol.AddQuad(ring3In[i], ring3Out[i], ring3Out[next], ring3In[next]);
        sHubCol.AddQuad(ring3Out[i], wallTop[i], wallTop[next], ring3Out[next]);
    }

    // 4 Walkable Ramps in collision (gentle slopes <= 23 deg, sitting cleanly above the step risers)
    for (int rIdx = 0; rIdx < 4; rIdx++) {
        f32 ang = (45.0f + rIdx * 90.0f) * (kPi / 180.0f);
        f32 sa = std::sin(ang), ca = std::cos(ang);
        f32 tx = ca, tz = -sa;
        f32 halfW = 50.0f;

        struct RampSeg { f32 rA, yA, rB, yB; };
        const RampSeg segs[3] = {
            { 140.0f,  0.0f, 236.0f,  26.5f },
            { 305.0f, 26.0f, 406.0f,  62.5f },
            { 465.0f, 62.0f, 576.0f, 104.5f },
        };
        for (const auto& rs : segs) {
            u16 v0 = sHubCol.AddVert(rs.rA * sa - halfW * tx, rs.yA, rs.rA * ca - halfW * tz);
            u16 v1 = sHubCol.AddVert(rs.rB * sa - halfW * tx, rs.yB, rs.rB * ca - halfW * tz);
            u16 v2 = sHubCol.AddVert(rs.rB * sa + halfW * tx, rs.yB, rs.rB * ca + halfW * tz);
            u16 v3 = sHubCol.AddVert(rs.rA * sa + halfW * tx, rs.yA, rs.rA * ca + halfW * tz);
            sHubCol.AddQuad(v0, v1, v2, v3);
        }
    }
    sHubCol.Finalize();

    // Battle Arena Collision Mesh (radius 450, height 380)
    sArenaCol.Clear();
    u16 aCenter = sArenaCol.AddVert(0.0f, 0.0f, 0.0f);
    u16 aCeilCenter = sArenaCol.AddVert(0.0f, 380.0f, 0.0f);
    std::vector<u16> aFloor(kColSeg), aCeil(kColSeg);
    for (int i = 0; i < kColSeg; i++) {
        f32 ang = (2.0f * kPi * i) / kColSeg;
        f32 s = std::sin(ang), c = std::cos(ang);
        aFloor[i] = sArenaCol.AddVert(450.0f * s, 0.0f, 450.0f * c);
        aCeil[i]  = sArenaCol.AddVert(450.0f * s, 380.0f, 450.0f * c);
    }
    for (int i = 0; i < kColSeg; i++) {
        int next = (i + 1) % kColSeg;
        sArenaCol.AddTri(aCenter, aFloor[i], aFloor[next]);
        sArenaCol.AddQuad(aFloor[i], aCeil[i], aCeil[next], aFloor[next]);
        sArenaCol.AddTri(aCeilCenter, aCeil[next], aCeil[i]);
    }
    sArenaCol.Finalize();
}

static void EnsureBossRushAssets() {
    BuildTextures();
    BuildStaticMeshes();
    BuildCollision();
}

#define BR_LOAD_TEX(pkt, tex, w, h, ms, mt, cms, cmt)                                                         \
    gDPLoadTextureTile(pkt, tex, G_IM_FMT_RGBA, G_IM_SIZ_32b, w, h, 0, 0, (w) - 1, (h) - 1, 0, cms, cmt, ms, mt, \
                       G_TX_NOLOD, G_TX_NOLOD)

// ============================================================================
// Object Loading Helper & Pedestal State
// ============================================================================

static bool EnsureObjectLoaded(PlayState* play, ObjectId objId) {
    if (objId <= 0 || objId >= OBJECT_ID_MAX) {
        return false;
    }
    s32 slot = Object_GetSlot(&play->objectCtx, (s16)objId);
    if (slot > OBJECT_SLOT_NONE) {
        return Object_IsLoaded(&play->objectCtx, slot) != 0;
    }
    if (play->objectCtx.numEntries >= 34) {
        return false;
    }
    s32 newSlot = Object_SpawnPersistent(&play->objectCtx, (s16)objId);
    return newSlot >= 0 && Object_IsLoaded(&play->objectCtx, newSlot) != 0;
}

static bool IsEncounterUnlocked(const EncounterDef& enc) {
    if (sUnlockAllOverride) {
        return true;
    }
    switch (enc.quadrant) {
        case 0:
            return CHECK_QUEST_ITEM(QUEST_REMAINS_ODOLWA) != 0;
        case 1:
            return CHECK_QUEST_ITEM(QUEST_REMAINS_GOHT) != 0;
        case 2:
            return CHECK_QUEST_ITEM(QUEST_REMAINS_GYORG) != 0;
        case 3:
            return CHECK_QUEST_ITEM(QUEST_REMAINS_TWINMOLD) != 0;
        default:
            return false;
    }
}

struct PedestalState {
    int encounterId = -1;
    bool unlocked = false;
    bool talking = false;
    bool skelInitialized = false;
    bool nameTagVisible = false;
    s32 objectSlot = OBJECT_SLOT_NONE;
    ColliderCylinder collider{};
    SkelAnime skelAnime{};
    Vec3s jointTable[kMaxPedestalLimbs]{};
    Vec3s morphTable[kMaxPedestalLimbs]{};
};

std::unordered_map<Actor*, std::unique_ptr<PedestalState>> sPedestals;

struct StageState {
    DynaPolyActor dyna{};
    bool dynaRegistered = false;
    bool actorsSpawned = false;
    bool isArenaStage = false;
    bool exitingArena = false;
    LightInfo centerLightInfo{};
    LightNode* centerLightNode = nullptr;
};

std::unordered_map<Actor*, std::unique_ptr<StageState>> sStages;

static void ApplyBossRushLighting(PlayState* play) {
    play->roomCtx.unk78 = 0;
    play->envCtx.skyboxDisabled = 1;
    play->envCtx.lightSettingOverride = LIGHT_SETTING_OVERRIDE_FULL_CONTROL;
    play->envCtx.lightBlendOverride = LIGHT_BLEND_OVERRIDE_NONE;
    play->envCtx.adjLightSettings = {};

    // Dramatic Hall of Fallen Foes lighting: warm golden key + cool mystical indigo fill + starry midnight fog
    play->envCtx.lightSettings.ambientColor[0] = 78;
    play->envCtx.lightSettings.ambientColor[1] = 74;
    play->envCtx.lightSettings.ambientColor[2] = 100;

    play->envCtx.lightSettings.light1Dir[0] = 45;
    play->envCtx.lightSettings.light1Dir[1] = 105;
    play->envCtx.lightSettings.light1Dir[2] = 55;
    play->envCtx.lightSettings.light1Color[0] = 255;
    play->envCtx.lightSettings.light1Color[1] = 232;
    play->envCtx.lightSettings.light1Color[2] = 192;

    play->envCtx.lightSettings.light2Dir[0] = -65;
    play->envCtx.lightSettings.light2Dir[1] = -35;
    play->envCtx.lightSettings.light2Dir[2] = -70;
    play->envCtx.lightSettings.light2Color[0] = 105;
    play->envCtx.lightSettings.light2Color[1] = 95;
    play->envCtx.lightSettings.light2Color[2] = 175;

    play->envCtx.lightSettings.fogColor[0] = 8;
    play->envCtx.lightSettings.fogColor[1] = 8;
    play->envCtx.lightSettings.fogColor[2] = 22;
    play->envCtx.lightSettings.fogNear = 978;
    play->envCtx.lightSettings.zFar = 5200;

    // Mirror immediately to lightCtx & dirLights so even frame 0 has zero green flash
    for (int i = 0; i < 3; i++) {
        play->lightCtx.ambientColor[i] = play->envCtx.lightSettings.ambientColor[i];
        play->lightCtx.fogColor[i] = play->envCtx.lightSettings.fogColor[i];
        play->envCtx.dirLight1.params.dir.color[i] = play->envCtx.lightSettings.light1Color[i];
        play->envCtx.dirLight2.params.dir.color[i] = play->envCtx.lightSettings.light2Color[i];
    }
    play->envCtx.dirLight1.params.dir.x = play->envCtx.lightSettings.light1Dir[0];
    play->envCtx.dirLight1.params.dir.y = play->envCtx.lightSettings.light1Dir[1];
    play->envCtx.dirLight1.params.dir.z = play->envCtx.lightSettings.light1Dir[2];
    play->envCtx.dirLight2.params.dir.x = play->envCtx.lightSettings.light2Dir[0];
    play->envCtx.dirLight2.params.dir.y = play->envCtx.lightSettings.light2Dir[1];
    play->envCtx.dirLight2.params.dir.z = play->envCtx.lightSettings.light2Dir[2];
    play->lightCtx.fogNear = play->envCtx.lightSettings.fogNear;
    play->lightCtx.zFar = play->envCtx.lightSettings.zFar;
}

static bool IsBossRushStageActor(const Actor* actor) {
    return actor != nullptr && actor->id == ACTOR_BG_UMAJUMP && actor->params == kStageSentinelParams;
}

static bool IsBossRushPedestalActor(const Actor* actor) {
    return actor != nullptr && actor->id == ACTOR_ITEM_INBOX &&
           actor->params >= kPedestalSentinelBaseParams &&
           actor->params < kPedestalSentinelBaseParams + 32;
}

static void RestoreSavedTempleClearFlag() {
    if (sHasSavedClearFlag) {
        if (sSavedClearFlagOriginal) {
            SET_WEEKEVENTREG(sSavedClearWeekEventReg);
        } else {
            CLEAR_WEEKEVENTREG(sSavedClearWeekEventReg);
        }
        sHasSavedClearFlag = false;
        sSavedClearWeekEventReg = 0;
        sSavedClearFlagOriginal = false;
    }
}

} // namespace

// ============================================================================
// Pedestal & Stage Actor Callbacks (File Scope so OPEN_DISPS works cleanly)
// ============================================================================

static void BossRushPedestal_Init(Actor* actor, PlayState* play) {
    auto state = std::make_unique<PedestalState>();
    state->encounterId = actor->params - kPedestalSentinelBaseParams;

    const auto& encs = GetEncounters();
    if (state->encounterId < 0 || state->encounterId >= (int)encs.size()) {
        Actor_Kill(actor);
        return;
    }

    const EncounterDef& enc = encs[state->encounterId];
    state->unlocked = IsEncounterUnlocked(enc);

    Actor_SetScale(actor, 1.0f);
    actor->attentionRangeType = ATTENTION_RANGE_6;
    actor->focus.pos = { actor->world.pos.x, actor->world.pos.y + 62.0f, actor->world.pos.z };
    actor->focus.rot = actor->world.rot;

    static ColliderCylinderInit sPedColInit = {
        { COL_MATERIAL_NONE, AT_NONE, AC_NONE, OC1_ON | OC1_TYPE_ALL, OC2_TYPE_2, COLSHAPE_CYLINDER },
        { ELEM_MATERIAL_UNK0, { 0x00000000, 0x00, 0x00 }, { 0x00000000, 0x00, 0x00 },
          ATELEM_NONE | ATELEM_SFX_NORMAL, ACELEM_NONE, OCELEM_ON },
        { 38, 60, 0, { 0, 0, 0 } },
    };
    Collider_InitCylinder(play, &state->collider);
    Collider_SetCylinder(play, &state->collider, actor, &sPedColInit);

    if (state->unlocked && !enc.requiredObjects.empty()) {
        // Arena mobs/minibosses already list their primary object first
        ObjectId primaryObj = enc.requiredObjects[0];
        if (EnsureObjectLoaded(play, primaryObj)) {
            state->objectSlot = Object_GetSlot(&play->objectCtx, (s16)primaryObj);
        }
    } else if (state->unlocked && enc.isTempleBoss) {
        // Temple bosses need their boss object loaded in the hub for their statue
        ObjectId bossObj = static_cast<ObjectId>(0);
        if (enc.id == 5) bossObj = OBJECT_BOSS01;
        else if (enc.id == 11) bossObj = OBJECT_BOSS_HAKUGIN;
        else if (enc.id == 17) bossObj = OBJECT_BOSS03;
        else if (enc.id == 23) bossObj = OBJECT_BOSS02;
        if (bossObj != static_cast<ObjectId>(0) && EnsureObjectLoaded(play, bossObj)) {
            state->objectSlot = Object_GetSlot(&play->objectCtx, (s16)bossObj);
        }
    }

    if (state->unlocked && state->objectSlot > OBJECT_SLOT_NONE && enc.skel != nullptr && enc.anim != nullptr &&
        enc.limbCount > 0 && enc.limbCount <= kMaxPedestalLimbs) {
        gSegments[6] = (uintptr_t)OS_K0_TO_PHYSICAL(play->objectCtx.slots[state->objectSlot].segment);
        if (enc.statueKind == StatueDrawKind::RIGID_SKEL ||
            enc.statueKind == StatueDrawKind::TWINMOLD_RIGID_SKEL ||
            enc.statueKind == StatueDrawKind::ARMOS_RIGID_SKEL) {
            SkelAnime_Init(play, &state->skelAnime, (SkeletonHeader*)Lib_SegmentedToVirtual(enc.skel),
                           (AnimationHeader*)Lib_SegmentedToVirtual(enc.anim), state->jointTable, state->morphTable,
                           enc.limbCount);
        } else {
            SkelAnime_InitFlex(play, &state->skelAnime, (FlexSkeletonHeader*)Lib_SegmentedToVirtual(enc.skel),
                               (AnimationHeader*)Lib_SegmentedToVirtual(enc.anim), state->jointTable, state->morphTable,
                               enc.limbCount);
        }
        state->skelInitialized = true;
    }

    sPedestals[actor] = std::move(state);
}

static void BossRushPedestal_Update(Actor* actor, PlayState* play) {
    auto it = sPedestals.find(actor);
    if (it == sPedestals.end()) {
        return;
    }
    PedestalState* st = it->second.get();
    const auto& encs = GetEncounters();
    if (st->encounterId < 0 || st->encounterId >= (int)encs.size()) {
        return;
    }
    const EncounterDef& enc = encs[st->encounterId];

    // Proximity-based temple-colored NameTag (keeps panoramic hall views clean & uncluttered)
    if (!st->nameTagVisible && actor->xzDistToPlayer < 205.0f) {
        NameTagOptions opts{};
        opts.yOffset = (enc.tier == 2) ? 34 : 20;
        if (st->unlocked) {
            opts.textColor = LerpCol(GetQuadrantAccent(enc.quadrant), Col(255, 255, 255), 0.42f);
        } else {
            opts.textColor = Col(190, 165, 235, 230);
        }
        NameTag_RegisterForActorWithOptions(actor, st->unlocked ? enc.name : "???", opts);
        st->nameTagVisible = true;
    } else if (st->nameTagVisible && actor->xzDistToPlayer > 245.0f) {
        NameTag_RemoveAllForActor(actor);
        st->nameTagVisible = false;
    }

    if (st->skelInitialized && st->objectSlot > OBJECT_SLOT_NONE) {
        gSegments[6] = (uintptr_t)OS_K0_TO_PHYSICAL(play->objectCtx.slots[st->objectSlot].segment);
        SkelAnime_Update(&st->skelAnime);
    }

    Collider_UpdateCylinder(actor, &st->collider);
    CollisionCheck_SetOC(play, &play->colChkCtx, &st->collider.base);

    if (st->talking) {
        u8 msgState = Message_GetState(&play->msgCtx);
        if (st->unlocked && msgState == TEXT_STATE_CHOICE &&
            play->msgCtx.textboxEndType == TEXTBOX_ENDTYPE_TWO_CHOICE &&
            CHECK_BTN_ALL(CONTROLLER1(&play->state)->press.button, BTN_A)) {
            if (play->msgCtx.choiceIndex == 0) {
                Audio_PlaySfx(NA_SE_SY_DECIDE);
                Message_CloseTextbox(play);
                st->talking = false;
                BossRush::StartEncounter(enc.id, true);
                return;
            } else {
                Audio_PlaySfx(NA_SE_SY_CANCEL);
                Message_CloseTextbox(play);
                st->talking = false;
                return;
            }
        }
        if (Actor_TextboxIsClosing(actor, play) || msgState == TEXT_STATE_NONE) {
            st->talking = false;
        }
    } else {
        if (Actor_TalkOfferAccepted(actor, &play->state)) {
            CustomMessage::Entry msgOpts{};
            msgOpts.textboxType = 0;
            msgOpts.icon = 0xFE;
            if (st->unlocked) {
                msgOpts.msg = std::string("%y") + enc.name + "%w\nChallenge this foe?%g\n\xC2Yes\nNo";
            } else {
                msgOpts.msg = std::string("%r???%w\nDefeat the boss of %y") + GetTempleNameForQuadrant(enc.quadrant) +
                              "%w\nto unlock this challenger.";
            }
            CustomMessage::SetActiveCustomMessage(msgOpts.msg, msgOpts);
            Message_StartTextbox(play, CUSTOM_MESSAGE_ID, actor);
            st->talking = true;
        } else if (actor->xzDistToPlayer < 115.0f) {
            Actor_OfferTalk(actor, play, 95.0f);
        }
    }
}

static void DrawPedestalStatue(PlayState* play, PedestalState* st, const EncounterDef& enc, Actor* actor) {
    if (!st->unlocked || st->objectSlot <= OBJECT_SLOT_NONE) {
        return;
    }

    void* objSeg = play->objectCtx.slots[st->objectSlot].segment;
    gSegments[6] = (uintptr_t)OS_K0_TO_PHYSICAL(objSeg);

    Matrix_Push();
    Matrix_Translate(actor->world.pos.x, actor->world.pos.y + 41.0f + enc.statueYOffset, actor->world.pos.z, MTXMODE_NEW);
    Matrix_RotateYS(actor->shape.rot.y, MTXMODE_APPLY);
    Matrix_Scale(enc.statueScale, enc.statueScale, enc.statueScale, MTXMODE_APPLY);

    OPEN_DISPS(play->state.gfxCtx);
    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    Scene_SetRenderModeXlu(play, 0, 1);
    gSPSegment(POLY_OPA_DISP++, 0x06, (uintptr_t)objSeg);
    gSPSegment(POLY_XLU_DISP++, 0x06, (uintptr_t)objSeg);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gDPSetEnvColor(POLY_OPA_DISP++, enc.envColor.r, enc.envColor.g, enc.envColor.b, enc.envColor.a);

    switch (enc.statueKind) {
        case StatueDrawKind::FREEZARD_DL: {
            Gfx_SetupDL25_Xlu(play->state.gfxCtx);
            gSPSegment(POLY_XLU_DISP++, 0x06, (uintptr_t)objSeg);
            gSPSegment(POLY_XLU_DISP++, 0x08,
                       (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 0, play->state.frames % 128, 0x20, 0x20, 1, 0,
                                                     (play->state.frames * 2) % 128, 0x20, 0x20, 0, 1, 0, 2));
            MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
            gDPSetCombineLERP(POLY_XLU_DISP++, TEXEL1, PRIMITIVE, PRIM_LOD_FRAC, TEXEL0, TEXEL1, TEXEL0, PRIMITIVE,
                              TEXEL0, PRIMITIVE, ENVIRONMENT, COMBINED, ENVIRONMENT, COMBINED, 0, ENVIRONMENT, 0);
            gDPSetPrimColor(POLY_XLU_DISP++, 0, 0x80, 155, 255, 255, 255);
            gDPSetEnvColor(POLY_XLU_DISP++, 200, 200, 200, 255);
            gSPDisplayList(POLY_XLU_DISP++, (Gfx*)object_fz_DL_001130);
            break;
        }
        case StatueDrawKind::CHUCHU_DL: {
            Gfx_SetupDL25_Xlu(play->state.gfxCtx);
            gSPSegment(POLY_XLU_DISP++, 0x06, (uintptr_t)objSeg);
            AnimatedMat_Draw(play, (AnimatedMaterial*)Lib_SegmentedToVirtual((void*)gChuchuSlimeFlowTexAnim));
            gDPSetPrimColor(POLY_XLU_DISP++, 0, 100, 90, 200, 255, 195);
            gDPSetEnvColor(POLY_XLU_DISP++, 0, 90, 220, 255);
            MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
            gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gChuchuBodyDL);
            gSPSegment(POLY_OPA_DISP++, 0x09, (uintptr_t)Lib_SegmentedToVirtual((void*)gChuchuEyeOpenTex));
            gDPSetEnvColor(POLY_OPA_DISP++, 0, 30, 70, 255);
            MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
            gSPDisplayList(POLY_OPA_DISP++, (Gfx*)gChuchuEyesDL);
            break;
        }
        case StatueDrawKind::TWINMOLD_RIGID_SKEL: {
            if (st->skelInitialized) {
                Mtx* mtxHead = (Mtx*)GRAPH_ALLOC(play->state.gfxCtx, 23 * sizeof(Mtx));
                for (int m = 0; m < 23; m++) {
                    guMtxIdent(&mtxHead[m]);
                }
                gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)Lib_SegmentedToVirtual((void*)gTwinmoldRedSkinTex));
                gSPSegment(POLY_OPA_DISP++, 0x0D, (uintptr_t)mtxHead);
                SkelAnime_DrawOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::GOMESS_FLEX_SKEL: {
            if (st->skelInitialized) {
                AnimatedMat_DrawStepOpa(play, (AnimatedMaterial*)Lib_SegmentedToVirtual((void*)&gGomessBodyMatAnim), 23);
                AnimatedMat_DrawOpa(play, (AnimatedMaterial*)Lib_SegmentedToVirtual((void*)&gGomessCoreMatAnim));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::BIO_BABA_FLEX_SKEL: {
            if (st->skelInitialized) {
                AnimatedMat_Draw(play, (AnimatedMaterial*)Lib_SegmentedToVirtual((void*)gBioDekuBabaHeadEyeFlashTexAnim));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::DINOLFOS_FLEX_SKEL: {
            if (st->skelInitialized) {
                gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)Lib_SegmentedToVirtual((void*)gDinolfosEyeOpenTex));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::SNAPPER_FLEX_SKEL: {
            if (st->skelInitialized) {
                gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)Lib_SegmentedToVirtual((void*)gSnapperEyeOpenTex));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::WOLFOS_FLEX_SKEL: {
            if (st->skelInitialized) {
                gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)Lib_SegmentedToVirtual((void*)gWolfosWhiteEyeOpenTex));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::GIBDO_FLEX_SKEL: {
            if (st->skelInitialized) {
                gSPSegment(POLY_OPA_DISP++, 0x08, (uintptr_t)D_801AEFA0);
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::GOHT_FLEX_SKEL: {
            if (st->skelInitialized) {
                gSPSegment(POLY_OPA_DISP++, 0x08,
                           (uintptr_t)Lib_SegmentedToVirtual((void*)gGohtMetalPlateWithCirclePatternTex));
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::RAT_FLEX_SKEL:
        case StatueDrawKind::WIZ_FLEX_SKEL:
        case StatueDrawKind::GYORG_FLEX_SKEL:
        case StatueDrawKind::FLEX_SKEL: {
            if (st->skelInitialized) {
                SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                                      nullptr, nullptr, actor);
            }
            break;
        }
        case StatueDrawKind::ARMOS_RIGID_SKEL:
        case StatueDrawKind::RIGID_SKEL: {
            if (st->skelInitialized) {
                SkelAnime_DrawOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, nullptr, nullptr, actor);
            }
            break;
        }
    }

    CLOSE_DISPS(play->state.gfxCtx);
    Matrix_Pop();
}

static void BossRushPedestal_Draw(Actor* actor, PlayState* play) {
    auto it = sPedestals.find(actor);
    if (it == sPedestals.end()) {
        return;
    }
    PedestalState* st = it->second.get();
    const auto& encs = GetEncounters();
    if (st->encounterId < 0 || st->encounterId >= (int)encs.size()) {
        return;
    }
    const EncounterDef& enc = encs[st->encounterId];

    EnsureBossRushAssets();

    const f32 time = (f32)play->gameplayFrames;
    const f32 pulse = 0.84f + 0.16f * std::sin(time * 0.065f + enc.id * 0.9f);
    const f32 nearBoost = (actor->xzDistToPlayer < 165.0f) ? 1.28f : 1.0f;

    OPEN_DISPS(play->state.gfxCtx);

    // 1. Opaque textured octagonal stone & gold plinth + brass nameplate
    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    Matrix_Push();
    Matrix_Translate(actor->world.pos.x, actor->world.pos.y, actor->world.pos.z, MTXMODE_NEW);
    Matrix_RotateYS(actor->shape.rot.y, MTXMODE_APPLY);
    MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);

    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIDECALA, G_CC_MODULATEIA_PRIM2);

    BR_LOAD_TEX(POLY_OPA_DISP++, sTexBrick, 64, 64, 6, 6, G_TX_WRAP, G_TX_WRAP);
    gSPDisplayList(POLY_OPA_DISP++, sPedBrickMesh.dlist.data());

    BR_LOAD_TEX(POLY_OPA_DISP++, sTexFlagstone, 64, 64, 6, 6, G_TX_WRAP, G_TX_WRAP);
    gSPDisplayList(POLY_OPA_DISP++, sPedFloorMesh.dlist.data());

    BR_LOAD_TEX(POLY_OPA_DISP++, sTexFrieze, 64, 32, 6, 5, G_TX_WRAP, G_TX_WRAP);
    gSPDisplayList(POLY_OPA_DISP++, sPedGoldMesh.dlist.data());

    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_PASS2);
    gSPDisplayList(POLY_OPA_DISP++, sPedShadeMesh.dlist.data());

    // Locked pedestal: floating slowly-spinning faceted amethyst sealed crystal
    if (!st->unlocked) {
        f32 bob = std::sin(time * 0.055f + enc.id * 1.1f) * 5.0f;
        Matrix_Push();
        Matrix_Translate(0.0f, 68.0f + bob, 0.0f, MTXMODE_APPLY);
        Matrix_RotateYS((s16)(play->gameplayFrames * 260 + enc.id * 2700), MTXMODE_APPLY);
        Matrix_RotateXS(0x0A00, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_OPA_DISP++, sCrystalMesh.dlist.data());
        Matrix_Pop();
    }

    gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING);

    // 2. XLU glow ring, floor light pool, and volumetric spotlight / crystal aura
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_FOG);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_PASS, G_RM_ZB_CLD_SURF2);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_MODULATEIA, G_CC_MODULATEIA_PRIM2);
    BR_LOAD_TEX(POLY_XLU_DISP++, sTexGlow, 32, 32, 5, 5, G_TX_CLAMP, G_TX_CLAMP);

    Color_RGBA8 acc = st->unlocked ? GetQuadrantAccent(enc.quadrant) : Col(145, 95, 225);

    // Floor light pool + top rim glow ring (in pedestal local space)
    MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);

    u8 poolAlpha = (u8)std::clamp((int)std::lround((st->unlocked ? 65.0f : 38.0f) * pulse * nearBoost), 0, 180);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, acc.r, acc.g, acc.b, poolAlpha);
    gSPDisplayList(POLY_XLU_DISP++, sPedPoolMesh.dlist.data());

    u8 ringAlpha = (u8)std::clamp((int)std::lround((st->unlocked ? 185.0f : 95.0f) * pulse * nearBoost), 0, 240);
    gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, acc.r, acc.g, acc.b, ringAlpha);
    gSPDisplayList(POLY_XLU_DISP++, sPedGlowRingMesh.dlist.data());

    if (st->unlocked) {
        // Volumetric rising spotlight beam around the statue
        f32 beamScaleY = (enc.tier == 2) ? 1.45f : (enc.tier == 1) ? 1.15f : 0.90f;
        f32 baseAlpha = (enc.tier == 2) ? 46.0f : (enc.tier == 1) ? 36.0f : 28.0f;
        u8 beamAlpha = (u8)std::clamp((int)std::lround(baseAlpha * pulse * nearBoost), 0, 110);

        gSPClearGeometryMode(POLY_XLU_DISP++, G_CULL_BACK);
        BR_LOAD_TEX(POLY_XLU_DISP++, sTexBeam, 32, 64, 5, 6, G_TX_WRAP, G_TX_CLAMP);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, acc.r, acc.g, acc.b, beamAlpha);

        Matrix_Push();
        Matrix_Translate(0.0f, 40.5f, 0.0f, MTXMODE_APPLY);
        Matrix_RotateYS((s16)(play->gameplayFrames * 65 + enc.id * 1800), MTXMODE_APPLY);
        Matrix_Scale(1.0f, beamScaleY, 1.0f, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sPedBeamMesh.dlist.data());
        Matrix_Pop();
        gSPSetGeometryMode(POLY_XLU_DISP++, G_CULL_BACK);
    } else {
        // Soft amethyst aura halo behind the floating locked crystal
        f32 bob = std::sin(time * 0.055f + enc.id * 1.1f) * 5.0f;
        u8 haloAlpha = (u8)std::clamp((int)std::lround(62.0f * pulse), 0, 120);
        gSPClearGeometryMode(POLY_XLU_DISP++, G_CULL_BACK);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 165, 110, 245, haloAlpha);
        Matrix_Push();
        Matrix_Translate(actor->world.pos.x, actor->world.pos.y + 68.0f + bob, actor->world.pos.z, MTXMODE_NEW);
        Matrix_ReplaceRotation(&play->billboardMtxF);
        Matrix_Scale(0.32f, 0.32f, 0.32f, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sBillboardMesh.dlist.data());
        Matrix_Pop();
        gSPSetGeometryMode(POLY_XLU_DISP++, G_CULL_BACK);
    }

    gSPSetGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_FOG);
    Matrix_Pop();

    CLOSE_DISPS(play->state.gfxCtx);

    DrawPedestalStatue(play, st, enc, actor);
}

static void BossRushPedestal_Destroy(Actor* actor, PlayState* play) {
    auto it = sPedestals.find(actor);
    if (it != sPedestals.end()) {
        if (it->second->skelInitialized) {
            SkelAnime_Free(&it->second->skelAnime, play);
        }
        Collider_DestroyCylinder(play, &it->second->collider);
        sPedestals.erase(it);
    }
    NameTag_RemoveAllForActor(actor);
}

static void SpawnArenaWave(PlayState* play, const EncounterDef& enc) {
    Flags_UnsetClear(play, play->roomCtx.curRoom.num);

    for (ObjectId objId : enc.requiredObjects) {
        EnsureObjectLoaded(play, objId);
    }

    if (enc.needsWizPlatforms) {
        static const Vec3f kWizPlatPos[4] = {
            { -180.0f, 0.0f, -180.0f },
            {  180.0f, 0.0f, -180.0f },
            {  180.0f, 0.0f,  180.0f },
            { -180.0f, 0.0f,  180.0f },
        };
        for (int i = 0; i < 4; i++) {
            Actor_Spawn(&play->actorCtx, play, ACTOR_EN_WIZ_BROCK, kWizPlatPos[i].x, kWizPlatPos[i].y, kWizPlatPos[i].z,
                        0, 0, 0, (s16)(i << 8));
        }
    }

    for (const EnemySpawnSpec& sp : enc.spawns) {
        Actor_Spawn(&play->actorCtx, play, sp.actorId, sp.x, sp.y, sp.z, 0, sp.yaw, 0, sp.params);
    }

    Audio_PlayBgm_StorePrevBgm(enc.bgmId);
}

static void BossRushStage_Init(Actor* actor, PlayState* play) {
    EnsureBossRushAssets();

    // Critical: Actor_Spawn defaults actor->scale to 0.01f, which would shrink DynaPoly collision by 100x!
    Actor_SetScale(actor, 1.0f);

    auto st = std::make_unique<StageState>();
    DynaPolyActor_Init(&st->dyna, 0);
    CollisionHeader* col = BossRush::IsInHub() ? sHubCol.Finalize() : sArenaCol.Finalize();
    st->dyna.bgId = DynaPoly_SetBgActor(play, &play->colCtx.dyna, actor, col);
    st->dynaRegistered = true;

    // Warm golden dynamic point light in the plaza so Link & nearby statues pick up real-time glow
    Lights_PointNoGlowSetInfo(&st->centerLightInfo, 0, 145, 0, 255, 215, 140, 420);
    st->centerLightNode = LightContext_InsertLight(play, &play->lightCtx, &st->centerLightInfo);

    actor->flags |= ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED;

    // Snap Link above our floor in case Player_Init ran before our DynaPoly was registered
    Player* player = GET_PLAYER(play);
    if (player != nullptr && player->actor.world.pos.y < 0.0f) {
        player->actor.world.pos.y = 4.0f;
        player->actor.home.pos.y = 4.0f;
        player->actor.floorHeight = 0.0f;
    }

    ApplyBossRushLighting(play);

    const bool isArena = BossRush::IsInArenaBattle();
    st->isArenaStage = isArena;
    st->exitingArena = false;
    sArenaGraceTimer = 30;
    sArenaVictoryTimer = 0;
    sArenaVictoryShown = false;

    sStages[actor] = std::move(st);

    if (!isArena) {
        Audio_PlayBgm_StorePrevBgm(NA_BGM_ASTRAL_OBSERVATORY);
    }
}

static void BossRushStage_Update(Actor* actor, PlayState* play) {
    auto it = sStages.find(actor);
    if (it == sStages.end()) {
        return;
    }
    StageState* st = it->second.get();

    // Enforce dark starry lighting BEFORE Environment_Update runs at the end of Play_UpdateMain
    ApplyBossRushLighting(play);

    // Subtle warm golden pulse on the central dynamic point light
    f32 pulse = 0.90f + 0.10f * std::sin((f32)play->gameplayFrames * 0.08f);
    Lights_PointSetColorAndRadius(&st->centerLightInfo, (u8)(255.0f * pulse), (u8)(212.0f * pulse),
                                  (u8)(135.0f * pulse), (s16)(410.0f + 25.0f * pulse));

    if (!st->actorsSpawned) {
        st->actorsSpawned = true;
        if (!st->isArenaStage) {
            const auto& encs = GetEncounters();
            for (const EncounterDef& enc : encs) {
                s16 yaw = 0;
                Vec3f pos = GetPedestalPosition(enc, &yaw);
                sSpawningPedestalEncounterId = enc.id;
                Actor_Spawn(&play->actorCtx, play, ACTOR_ITEM_INBOX, pos.x, pos.y, pos.z, 0, yaw, 0,
                            (s16)(kPedestalSentinelBaseParams + enc.id));
                sSpawningPedestalEncounterId = -1;
            }
        } else {
            const auto& encs = GetEncounters();
            if (sActiveEncounterId >= 0 && sActiveEncounterId < (int)encs.size()) {
                SpawnArenaWave(play, encs[sActiveEncounterId]);
            }
        }
    }

    if (st->isArenaStage && BossRush::IsInArenaBattle() && !st->exitingArena &&
        play->transitionTrigger == TRANS_TRIGGER_OFF) {
        if (sArenaGraceTimer > 0) {
            sArenaGraceTimer--;
            return;
        }

        if (!sArenaVictoryShown) {
            bool hasWart = false;
            bool hasGomess = false;
            int aliveCount = 0;

            for (Actor* a = play->actorCtx.actorLists[ACTORCAT_ENEMY].first; a != nullptr; a = a->next) {
                if (a->id == ACTOR_BOSS_04) {
                    hasWart = true;
                } else if (a->id == ACTOR_EN_DEATH) {
                    hasGomess = true;
                }
            }

            for (Actor* a = play->actorCtx.actorLists[ACTORCAT_ENEMY].first; a != nullptr; a = a->next) {
                if (a->update == nullptr) {
                    continue;
                }
                if (a->id == ACTOR_EN_TANRON2 && !hasWart) {
                    continue;
                }
                if (a->id == ACTOR_EN_MINIDEATH && !hasGomess) {
                    continue;
                }
                aliveCount++;
            }

            if (aliveCount == 0) {
                sArenaVictoryShown = true;
                sArenaVictoryTimer = 100;
                Audio_PlaySfx(NA_SE_SY_CORRECT_CHIME);
                gSaveContext.save.saveInfo.playerData.health = gSaveContext.save.saveInfo.playerData.healthCapacity;

                const auto& encs = GetEncounters();
                std::string foeName = (sActiveEncounterId >= 0 && sActiveEncounterId < (int)encs.size())
                                          ? encs[sActiveEncounterId].name
                                          : "Foe";
                CustomMessage::StartTextbox(std::string("%gVictory!%w\nYou defeated %y") + foeName + "%w!",
                                            { .textboxType = 0, .icon = 0xFE });
            }
        } else {
            if (sArenaVictoryTimer > 0) {
                sArenaVictoryTimer--;
            }
            if (sArenaVictoryTimer == 0 ||
                (sArenaVictoryTimer <= 90 && Message_GetState(&play->msgCtx) == TEXT_STATE_NONE)) {
                st->exitingArena = true;
                BossRush::EnterHub(false);
            }
        }
    }
}

static void BossRushStage_Draw(Actor* actor, PlayState* play) {
    auto it = sStages.find(actor);
    if (it == sStages.end()) {
        return;
    }
    StageState* st = it->second.get();

    EnsureBossRushAssets();

    bool inHub = !st->isArenaStage;
    if (inHub) {
        u8 mask = ComputeUnlockMask();
        if (!sVisBuilt || !sVis.isHub || sVis.unlockMask != mask) {
            BuildHubVisuals(mask);
        }
    } else {
        int q = 0;
        const auto& encs = GetEncounters();
        if (sActiveEncounterId >= 0 && sActiveEncounterId < (int)encs.size()) {
            q = encs[sActiveEncounterId].quadrant;
        }
        if (!sVisBuilt || sVis.isHub || sVis.arenaQuadrant != q) {
            BuildArenaVisuals(q);
        }
    }

    const f32 time = (f32)play->gameplayFrames;
    const f32 triforceBob = std::sin(time * 0.032f) * 9.0f;
    const f32 triforceY = 238.0f + triforceBob;
    const bool allCleared = inHub && (sVis.unlockMask == 0x0F);

    OPEN_DISPS(play->state.gfxCtx);

    // =========================================================================
    // 1. OPAQUE PASS — Textured architecture, banners, star dome & Triforce
    // =========================================================================
    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    gSPMatrix(POLY_OPA_DISP++, &gIdentityMtx, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gSPClearGeometryMode(POLY_OPA_DISP++, G_LIGHTING);
    gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
    gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIDECALA, G_CC_MODULATEIA_PRIM2);

    if (!sVis.floor.Empty()) {
        BR_LOAD_TEX(POLY_OPA_DISP++, sTexFlagstone, 64, 64, 6, 6, G_TX_WRAP, G_TX_WRAP);
        gSPDisplayList(POLY_OPA_DISP++, sVis.floor.dlist.data());
    }
    if (!sVis.brick.Empty()) {
        BR_LOAD_TEX(POLY_OPA_DISP++, sTexBrick, 64, 64, 6, 6, G_TX_WRAP, G_TX_WRAP);
        gSPDisplayList(POLY_OPA_DISP++, sVis.brick.dlist.data());
    }
    if (!sVis.gold.Empty()) {
        BR_LOAD_TEX(POLY_OPA_DISP++, sTexFrieze, 64, 32, 6, 5, G_TX_WRAP, G_TX_WRAP);
        gSPDisplayList(POLY_OPA_DISP++, sVis.gold.dlist.data());
    }
    if (!sVis.cloth.Empty()) {
        BR_LOAD_TEX(POLY_OPA_DISP++, sTexCloth, 32, 64, 5, 6, G_TX_CLAMP, G_TX_CLAMP);
        gSPDisplayList(POLY_OPA_DISP++, sVis.cloth.dlist.data());
    }
    if (!sVis.shade.Empty()) {
        gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_PASS2);
        gSPDisplayList(POLY_OPA_DISP++, sVis.shade.dlist.data());
    }

    // Cosmic Nebula & Star Dome (unfogged so stars shimmer crisply overhead)
    if (!sVis.dome.Empty()) {
        gSPClearGeometryMode(POLY_OPA_DISP++, G_FOG);
        gDPSetRenderMode(POLY_OPA_DISP++, G_RM_PASS, G_RM_AA_ZB_OPA_SURF2);
        gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIDECALA, G_CC_MODULATEIA_PRIM2);
        BR_LOAD_TEX(POLY_OPA_DISP++, sTexStars, 128, 128, 7, 7, G_TX_WRAP, G_TX_WRAP);
        Matrix_Push();
        Matrix_RotateYS((s16)(play->gameplayFrames * 5), MTXMODE_NEW);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_OPA_DISP++, sVis.dome.dlist.data());
        Matrix_Pop();
        gDPSetRenderMode(POLY_OPA_DISP++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_OPA_SURF2);
        gSPSetGeometryMode(POLY_OPA_DISP++, G_FOG);
    }

    // Floating Golden Triforce Monument in the Hub center
    if (inHub) {
        f32 triScale = allCleared ? 1.18f : 1.0f;
        gSPClearGeometryMode(POLY_OPA_DISP++, G_FOG);
        gDPSetRenderMode(POLY_OPA_DISP++, G_RM_PASS, G_RM_AA_ZB_OPA_SURF2);
        gDPSetCombineMode(POLY_OPA_DISP++, G_CC_SHADE, G_CC_PASS2);
        Matrix_Push();
        Matrix_Translate(0.0f, triforceY, 0.0f, MTXMODE_NEW);
        Matrix_RotateYS((s16)(play->gameplayFrames * 210), MTXMODE_APPLY);
        Matrix_Scale(triScale, triScale, triScale, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_OPA_DISP++, sTriforceMesh.dlist.data());
        Matrix_Pop();
        gDPSetRenderMode(POLY_OPA_DISP++, G_RM_FOG_SHADE_A, G_RM_AA_ZB_OPA_SURF2);
        gSPSetGeometryMode(POLY_OPA_DISP++, G_FOG);
    }

    gSPSetGeometryMode(POLY_OPA_DISP++, G_LIGHTING);

    // =========================================================================
    // 2. XLU PASS — Floor emblem, rotating runes, banner crests, flames & motes
    // =========================================================================
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_LIGHTING);
    gSPMatrix(POLY_XLU_DISP++, &gIdentityMtx, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_MODULATEIDECALA, G_CC_MODULATEIA_PRIM2);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_FOG_SHADE_A, G_RM_ZB_CLD_SURF2);

    // Grand Central Astral Medallion on the plaza floor
    if (!sVis.emblem.Empty()) {
        f32 embPulse = 0.86f + 0.14f * std::sin(time * 0.045f);
        BR_LOAD_TEX(POLY_XLU_DISP++, sTexEmblem, 128, 128, 7, 7, G_TX_CLAMP, G_TX_CLAMP);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, sVis.emblemTint.r, sVis.emblemTint.g, sVis.emblemTint.b,
                        (u8)(215.0f * embPulse));
        gSPDisplayList(POLY_XLU_DISP++, sVis.emblem.dlist.data());
    }

    // Boss Remains Crests on the Royal Banners
    for (int i = 0; i < 4; i++) {
        BannerIcon& ic = sVis.icons[i];
        if (!ic.used || ic.mesh.Empty()) {
            continue;
        }
        const char* tex = GetRemainsIconForQuadrant(ic.quadrant);
        gDPLoadTextureBlock(POLY_XLU_DISP++, tex, G_IM_FMT_RGBA, G_IM_SIZ_32b, 32, 32, 0, G_TX_NOMIRROR | G_TX_CLAMP,
                            G_TX_NOMIRROR | G_TX_CLAMP, 5, 5, G_TX_NOLOD, G_TX_NOLOD);
        if (ic.lit) {
            gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 255, 255, 245);
        } else {
            gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 95, 90, 125, 135);
        }
        gSPDisplayList(POLY_XLU_DISP++, ic.mesh.dlist.data());
    }

    // Rotating Glowing Ancient Rune Ring around the central plaza
    if (!sVis.runes.Empty()) {
        f32 runePulse = 0.72f + 0.28f * std::sin(time * 0.055f);
        gSPClearGeometryMode(POLY_XLU_DISP++, G_FOG);
        gDPSetRenderMode(POLY_XLU_DISP++, G_RM_PASS, G_RM_ZB_CLD_SURF2);
        BR_LOAD_TEX(POLY_XLU_DISP++, sTexRunes, 64, 16, 6, 4, G_TX_WRAP, G_TX_CLAMP);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, sVis.runeTint.r, sVis.runeTint.g, sVis.runeTint.b,
                        (u8)(155.0f * runePulse));
        Matrix_Push();
        Matrix_RotateYS((s16)(play->gameplayFrames * 28), MTXMODE_NEW);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sVis.runes.dlist.data());
        Matrix_Pop();
        gSPSetGeometryMode(POLY_XLU_DISP++, G_FOG);
    }

    // Soft Halos (Triforce aura, torch sconce halos, drifting firefly motes)
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);
    gSPClearGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_FOG | G_CULL_BACK);
    gDPSetRenderMode(POLY_XLU_DISP++, G_RM_PASS, G_RM_ZB_CLD_SURF2);
    gDPSetCombineMode(POLY_XLU_DISP++, G_CC_MODULATEIA, G_CC_MODULATEIA_PRIM2);
    BR_LOAD_TEX(POLY_XLU_DISP++, sTexGlow, 32, 32, 5, 5, G_TX_CLAMP, G_TX_CLAMP);

    // Triforce golden aura halo (Hub)
    if (inHub) {
        f32 haloPulse = 0.85f + 0.15f * std::sin(time * 0.06f);
        f32 haloScale = (allCleared ? 1.25f : 0.92f) * haloPulse;
        u8 haloAlpha = (u8)((allCleared ? 95.0f : 72.0f) * haloPulse);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, 255, 222, 115, haloAlpha);
        Matrix_Push();
        Matrix_Translate(0.0f, triforceY, 0.0f, MTXMODE_NEW);
        Matrix_ReplaceRotation(&play->billboardMtxF);
        Matrix_Scale(haloScale, haloScale, haloScale, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sBillboardMesh.dlist.data());
        Matrix_Pop();
    }

    // Warm/temple-colored glow halos on every wall sconce
    for (size_t i = 0; i < sVis.flames.size(); i++) {
        const FlameInstance& fl = sVis.flames[i];
        f32 flick = 0.94f + 0.06f * std::sin(time * 0.14f + (f32)i * 2.3f);
        f32 sc = 0.28f * fl.style.scale * flick;
        u8 alpha = (u8)(56.0f * flick * (0.55f + 0.45f * fl.style.scale));
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, (u8)(fl.style.lr * 255.0f), (u8)(fl.style.lg * 255.0f),
                        (u8)(fl.style.lb * 255.0f), alpha);
        FrameInterpolation_RecordOpenChild(actor, 100 + (int)i);
        Matrix_Push();
        Matrix_Translate(fl.pos.x, fl.pos.y + 18.0f, fl.pos.z, MTXMODE_NEW);
        Matrix_ReplaceRotation(&play->billboardMtxF);
        Matrix_Scale(sc, sc, sc, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sBillboardMesh.dlist.data());
        Matrix_Pop();
        FrameInterpolation_RecordCloseChild();
    }

    // Floating Magical Firefly Motes (swirl faster & brighter on Arena Victory!)
    const bool victoryBurst = !inHub && sArenaVictoryShown;
    const f32 speedMul = victoryBurst ? 3.2f : 1.0f;
    for (int m = 0; m < sVis.moteCount; m++) {
        f32 h0 = HashF((u32)m, 1, 7771);
        f32 h1 = HashF((u32)m, 2, 7771);
        f32 h2 = HashF((u32)m, 3, 7771);
        f32 h3 = HashF((u32)m, 4, 7771);

        f32 r = sVis.moteRadiusMin + (sVis.moteRadiusMax - sVis.moteRadiusMin) * h0;
        f32 angSpeed = (0.0020f + 0.0032f * h1) * ((m & 1) ? 1.0f : -1.0f) * speedMul;
        f32 ang = h2 * 2.0f * kPi + time * angSpeed;
        f32 rawRise = h3 * sVis.moteHeight + time * (0.28f + 0.35f * h1) * speedMul;
        int wrapCycle = (int)std::floor(rawRise / sVis.moteHeight);
        f32 rise = rawRise - wrapCycle * sVis.moteHeight;
        f32 y = 18.0f + rise;
        f32 x = r * std::sin(ang) + std::sin(time * 0.03f + m) * 14.0f;
        f32 z = r * std::cos(ang) + std::cos(time * 0.025f + m) * 14.0f;

        f32 fadeEnds = std::min(1.0f, std::min(rise / 40.0f, (sVis.moteHeight - rise) / 55.0f));
        f32 twinkle = 0.45f + 0.55f * std::sin(time * (0.07f + 0.05f * h2) + (f32)m * 1.7f);
        u8 alpha = (u8)std::clamp((int)std::lround((victoryBurst ? 225.0f : 155.0f) * fadeEnds * twinkle), 0, 255);
        if (alpha < 6) {
            continue;
        }

        Color_RGBA8 mc;
        if (victoryBurst) {
            mc = (m & 1) ? Col(255, 232, 125) : GetQuadrantAccent(sVis.arenaQuadrant);
        } else if (inHub) {
            int q = QuadrantForAngle(ang);
            bool qLit = ((sVis.unlockMask >> q) & 1) != 0;
            mc = (r < 230.0f || !qLit) ? Col(255, 224, 145) : LerpCol(GetQuadrantAccent(q), Col(255, 255, 255), 0.35f);
        } else {
            mc = LerpCol(GetQuadrantAccent(sVis.arenaQuadrant), Col(255, 240, 180), 0.45f);
        }

        f32 sc = (0.055f + 0.055f * h3) * (victoryBurst ? 1.55f : 1.0f) * (0.8f + 0.25f * twinkle);
        gDPSetPrimColor(POLY_XLU_DISP++, 0, 0, mc.r, mc.g, mc.b, alpha);
        FrameInterpolation_RecordOpenChild(actor, 1000 + m * 64 + (wrapCycle & 63));
        Matrix_Push();
        Matrix_Translate(x, y, z, MTXMODE_NEW);
        Matrix_ReplaceRotation(&play->billboardMtxF);
        Matrix_Scale(sc, sc, sc, MTXMODE_APPLY);
        MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
        gSPDisplayList(POLY_XLU_DISP++, sBillboardMesh.dlist.data());
        Matrix_Pop();
        FrameInterpolation_RecordCloseChild();
    }

    gSPSetGeometryMode(POLY_XLU_DISP++, G_LIGHTING | G_FOG | G_CULL_BACK);

    // Live Flickering Wall Sconce Flames (vanilla gEffFire1DL, temple-tinted, drawn on top of halos!)
    if (!sVis.flames.empty()) {
        Gfx_SetupDL25_Xlu(play->state.gfxCtx);
        s16 camYaw = BINANG_ROT180(Camera_GetCamDirYaw(GET_ACTIVE_CAM(play)));
        gSPSegment(POLY_XLU_DISP++, 0x08,
                   (uintptr_t)Gfx_TwoTexScrollEx(play->state.gfxCtx, 0, 0, 0, 0x20, 0x40, 1, 0,
                                                 ((play->gameplayFrames * -20) & 0x1FF), 0x20, 0x80, 0, 0, 0, -20));
        for (size_t i = 0; i < sVis.flames.size(); i++) {
            const FlameInstance& fl = sVis.flames[i];
            f32 flick = 0.94f + 0.06f * std::sin(time * 0.16f + (f32)i * 1.9f);
            f32 sc = fl.style.scale * 0.0031f * flick;
            gDPSetPrimColor(POLY_XLU_DISP++, 0x80, 0x80, fl.style.prim.r, fl.style.prim.g, fl.style.prim.b, 255);
            gDPSetEnvColor(POLY_XLU_DISP++, fl.style.env.r, fl.style.env.g, fl.style.env.b, 0);
            FrameInterpolation_RecordOpenChild(actor, 200 + (int)i);
            Matrix_Push();
            Matrix_Translate(fl.pos.x, fl.pos.y, fl.pos.z, MTXMODE_NEW);
            Matrix_RotateYS(camYaw, MTXMODE_APPLY);
            Matrix_Scale(sc, sc * 1.15f, sc, MTXMODE_APPLY);
            MATRIX_FINALIZE_AND_LOAD(POLY_XLU_DISP++, play->state.gfxCtx);
            gSPDisplayList(POLY_XLU_DISP++, (Gfx*)gEffFire1DL);
            Matrix_Pop();
            FrameInterpolation_RecordCloseChild();
        }
    }

    CLOSE_DISPS(play->state.gfxCtx);
}

static void BossRushStage_Destroy(Actor* actor, PlayState* play) {
    auto it = sStages.find(actor);
    if (it != sStages.end()) {
        if (it->second->centerLightNode != nullptr) {
            LightContext_RemoveLight(play, &play->lightCtx, it->second->centerLightNode);
            it->second->centerLightNode = nullptr;
        }
        if (it->second->dynaRegistered) {
            DynaPoly_DeleteBgActor(play, &play->colCtx.dyna, it->second->dyna.bgId);
        }
        sStages.erase(it);
    }
    if (play != nullptr) {
        play->envCtx.lightSettingOverride = LIGHT_SETTING_OVERRIDE_NONE;
    }
}

// ============================================================================
// Public BossRush API
// ============================================================================

namespace BossRush {

Mode GetMode() {
    return sMode;
}

bool IsInHub() {
    return sMode == Mode::HUB;
}

bool IsInArenaBattle() {
    return sMode == Mode::ARENA_BATTLE;
}

bool IsActive() {
    return sMode != Mode::NONE;
}

void SetUnlockAllOverride(bool unlockAll) {
    sUnlockAllOverride = unlockAll;
}

void SetReturnLocation(s16 sceneId, Vec3f pos, s16 yaw) {
    sReturnSceneId = sceneId;
    sReturnPos = pos;
    sReturnYaw = yaw;
}

static void WarpToGiantsChamber(Vec3f spawnPos, s16 spawnYaw) {
    if (gPlayState == nullptr) {
        return;
    }
    gPlayState->nextEntrance = ENTRANCE(GIANTS_CHAMBER, 0);
    gPlayState->transitionTrigger = TRANS_TRIGGER_START;
    gPlayState->transitionType = TRANS_TYPE_FADE_BLACK_FAST;
    gSaveContext.nextCutsceneIndex = 0;
    gSaveContext.nextTransitionType = TRANS_TYPE_FADE_BLACK_FAST;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].entrance = ENTRANCE(GIANTS_CHAMBER, 0);
    gSaveContext.respawn[RESPAWN_MODE_DOWN].roomIndex = 0;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].pos = spawnPos;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].yaw = spawnYaw;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].playerParams = 0xDFF;
    gSaveContext.respawnFlag = -8;
}

void EnterHub(bool broadcastCoop) {
    if (gPlayState == nullptr) {
        return;
    }
    s16 fromScene = gPlayState->sceneId;
    RestoreSavedTempleClearFlag();
    sMode = Mode::HUB;
    sActiveEncounterId = -1;
    sArenaGraceTimer = 30;
    sArenaVictoryTimer = 0;
    sArenaVictoryShown = false;

    if (broadcastCoop && Anchor::Instance != nullptr && Anchor::Instance->isConnected) {
        Anchor::Instance->SendPacket_BossRushWarp("HUB", -1, fromScene);
    }

    WarpToGiantsChamber({ 0.0f, 4.0f, 80.0f }, (s16)0x8000);
}

void ReturnToTermina(bool broadcastCoop) {
    if (gPlayState == nullptr) {
        return;
    }
    s16 fromScene = gPlayState->sceneId;
    RestoreSavedTempleClearFlag();
    sMode = Mode::NONE;
    sActiveEncounterId = -1;
    sArenaGraceTimer = 30;
    sArenaVictoryTimer = 0;
    sArenaVictoryShown = false;

    if (broadcastCoop && Anchor::Instance != nullptr && Anchor::Instance->isConnected) {
        Anchor::Instance->SendPacket_BossRushWarp("RETURN", -1, fromScene);
    }

    s32 targetEntrance = ENTRANCE(TERMINA_FIELD, 0);
    if (sReturnSceneId != SCENE_00KEIKOKU) {
        targetEntrance = gSaveContext.save.entrance;
    }

    gPlayState->nextEntrance = targetEntrance;
    gPlayState->transitionTrigger = TRANS_TRIGGER_START;
    gPlayState->transitionType = TRANS_TYPE_FADE_BLACK_FAST;
    gSaveContext.nextCutsceneIndex = 0;
    gSaveContext.nextTransitionType = TRANS_TYPE_FADE_BLACK_FAST;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].entrance = targetEntrance;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].roomIndex = 0;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].pos = sReturnPos;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].yaw = sReturnYaw;
    gSaveContext.respawn[RESPAWN_MODE_DOWN].playerParams = 0xDFF;
    gSaveContext.respawnFlag = -8;
}

void StartEncounter(int encounterId, bool broadcastCoop) {
    if (gPlayState == nullptr) {
        return;
    }
    const auto& encs = GetEncounters();
    if (encounterId < 0 || encounterId >= (int)encs.size()) {
        return;
    }
    const EncounterDef& enc = encs[encounterId];
    s16 fromScene = gPlayState->sceneId;

    if (broadcastCoop && Anchor::Instance != nullptr && Anchor::Instance->isConnected) {
        Anchor::Instance->SendPacket_BossRushWarp("ENCOUNTER", encounterId, fromScene);
    }

    sActiveEncounterId = encounterId;

    if (enc.isTempleBoss) {
        RestoreSavedTempleClearFlag();
        sSavedClearWeekEventReg = enc.clearedWeekEventReg;
        sSavedClearFlagOriginal = CHECK_WEEKEVENTREG(enc.clearedWeekEventReg) != 0;
        sHasSavedClearFlag = true;
        CLEAR_WEEKEVENTREG(enc.clearedWeekEventReg);

        sMode = Mode::TEMPLE_BOSS;
        gPlayState->nextEntrance = enc.bossEntrance;
        gPlayState->transitionTrigger = TRANS_TRIGGER_START;
        gPlayState->transitionType = TRANS_TYPE_FADE_BLACK_FAST;
        gSaveContext.nextCutsceneIndex = 0;
        gSaveContext.nextTransitionType = TRANS_TYPE_FADE_BLACK_FAST;
    } else {
        sArenaGraceTimer = 30;
        sArenaVictoryTimer = 0;
        sArenaVictoryShown = false;
        sMode = Mode::ARENA_BATTLE;
        WarpToGiantsChamber({ 0.0f, 4.0f, 280.0f }, (s16)0x8000);
    }
}

void HandleCoopWarp(const std::string& action, int encounterId, s16 fromSceneId) {
    if (gPlayState == nullptr || gPlayState->sceneId != fromSceneId) {
        return;
    }
    if (action == "HUB") {
        EnterHub(false);
    } else if (action == "RETURN") {
        ReturnToTermina(false);
    } else if (action == "ENCOUNTER") {
        StartEncounter(encounterId, false);
    }
}

} // namespace BossRush

// ============================================================================
// Hooks Registration
// ============================================================================

static void HandleTempleBossTransition() {
    if (gPlayState == nullptr || sMode != BossRush::Mode::TEMPLE_BOSS) {
        return;
    }
    if (gPlayState->transitionTrigger == TRANS_TRIGGER_START) {
        bool isBossScene = (gPlayState->sceneId == SCENE_MITURIN_BS ||
                            gPlayState->sceneId == SCENE_HAKUGIN_BS ||
                            gPlayState->sceneId == SCENE_SEA_BS ||
                            gPlayState->sceneId == SCENE_INISIE_BS);
        if (!isBossScene) {
            return;
        }

        RestoreSavedTempleClearFlag();

        bool hasBlueWarp = false;
        for (Actor* a = gPlayState->actorCtx.actorLists[ACTORCAT_ITEMACTION].first; a != nullptr; a = a->next) {
            if (a->id == ACTOR_DOOR_WARP1) {
                hasBlueWarp = true;
                break;
            }
        }
        if (!hasBlueWarp) {
            for (Actor* a = gPlayState->actorCtx.actorLists[ACTORCAT_BG].first; a != nullptr; a = a->next) {
                if (a->id == ACTOR_DOOR_WARP1) {
                    hasBlueWarp = true;
                    break;
                }
            }
        }

        if (hasBlueWarp && gPlayState->nextEntrance != gSaveContext.save.entrance) {
            sMode = BossRush::Mode::HUB;
            sActiveEncounterId = -1;
            gPlayState->nextEntrance = ENTRANCE(GIANTS_CHAMBER, 0);
            gSaveContext.nextCutsceneIndex = 0;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].entrance = ENTRANCE(GIANTS_CHAMBER, 0);
            gSaveContext.respawn[RESPAWN_MODE_DOWN].roomIndex = 0;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].pos.x = 0.0f;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].pos.y = 0.0f;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].pos.z = 80.0f;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].yaw = (s16)0x8000;
            gSaveContext.respawn[RESPAWN_MODE_DOWN].playerParams = 0xDFF;
            gSaveContext.respawnFlag = -8;
        } else {
            sMode = BossRush::Mode::NONE;
            sActiveEncounterId = -1;
        }
    }
}

static void SuppressGiantsChamberActor(void* actorRef, bool* should) {
    if (gPlayState != nullptr && gPlayState->sceneId == SCENE_KYOJINNOMA &&
        (BossRush::IsInHub() || BossRush::IsInArenaBattle())) {
        *should = false;
    }
}

static void RegisterBossRush() {
    COND_HOOK(OnSceneSpawnActors, true, []() {
        if (gPlayState == nullptr) {
            return;
        }

        // If we entered Giants' Chamber from BossRush, spawn the Stage controller
        if (gPlayState->sceneId == SCENE_KYOJINNOMA && (BossRush::IsInHub() || BossRush::IsInArenaBattle())) {
            sSpawningBossRushActor = true;
            Actor_Spawn(&gPlayState->actorCtx, gPlayState, ACTOR_BG_UMAJUMP, 0.0f, 0.0f, 0.0f, 0, 0, 0,
                        kStageSentinelParams);
            sSpawningBossRushActor = false;
        }
    });

    COND_ID_HOOK(ShouldActorInit, ACTOR_BG_UMAJUMP, true, [](void* actorRef, bool* should) {
        if (!sSpawningBossRushActor) {
            return;
        }
        Actor* actor = static_cast<Actor*>(actorRef);
        actor->flags = ACTOR_FLAG_UPDATE_CULLING_DISABLED | ACTOR_FLAG_DRAW_CULLING_DISABLED;
        actor->room = -1;
        actor->init = BossRushStage_Init;
        actor->update = BossRushStage_Update;
        actor->draw = BossRushStage_Draw;
        actor->destroy = BossRushStage_Destroy;
    });

    COND_ID_HOOK(ShouldActorInit, ACTOR_ITEM_INBOX, true, [](void* actorRef, bool* should) {
        if (sSpawningPedestalEncounterId < 0) {
            return;
        }
        Actor* actor = static_cast<Actor*>(actorRef);
        actor->category = ACTORCAT_NPC;
        actor->flags = ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_FRIENDLY | ACTOR_FLAG_UPDATE_CULLING_DISABLED |
                       ACTOR_FLAG_DRAW_CULLING_DISABLED;
        actor->room = -1;
        actor->init = BossRushPedestal_Init;
        actor->update = BossRushPedestal_Update;
        actor->draw = BossRushPedestal_Draw;
        actor->destroy = BossRushPedestal_Destroy;
    });

    // Suppress vanilla Giants' Chamber cutscene/fog actors while in Boss Rush Hub or Arena
    COND_ID_HOOK(ShouldActorInit, ACTOR_EN_GIANT, true, [](void* actorRef, bool* should) {
        SuppressGiantsChamberActor(actorRef, should);
    });
    COND_ID_HOOK(ShouldActorInit, ACTOR_DM_STATUE, true, [](void* actorRef, bool* should) {
        SuppressGiantsChamberActor(actorRef, should);
    });
    COND_ID_HOOK(ShouldActorInit, ACTOR_DEMO_KANKYO, true, [](void* actorRef, bool* should) {
        SuppressGiantsChamberActor(actorRef, should);
    });
    COND_ID_HOOK(ShouldActorInit, ACTOR_DM_CHAR00, true, [](void* actorRef, bool* should) {
        SuppressGiantsChamberActor(actorRef, should);
    });

    // Suppress duplicate Heart Containers & Boss Remains during Temple Boss rematches
    COND_ID_HOOK(ShouldActorInit, ACTOR_ITEM_B_HEART, true, [](void* actorRef, bool* should) {
        if (sMode == BossRush::Mode::TEMPLE_BOSS) {
            *should = false;
        }
    });

    COND_VB_SHOULD(VB_SPAWN_BOSS_REMAINS, true, {
        if (sMode == BossRush::Mode::TEMPLE_BOSS) {
            s32* ret = va_arg(args, s32*);
            *ret = 0;
            *should = false;
        }
    });

    // Intercept exits from Temple Boss rematches to restore clear flag & return to Hub
    COND_HOOK(OnGameStateUpdate, true, []() { HandleTempleBossTransition(); });
}

static RegisterShipInitFunc initFunc(RegisterBossRush, {});
