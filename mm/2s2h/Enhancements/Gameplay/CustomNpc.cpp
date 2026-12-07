#include <libultraship/libultraship.h>
#include <stb_image.h>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/ShipInit.hpp"
#include "2s2h/CustomMessage/CustomMessage.h"
#include "2s2h/NameTag/NameTag.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"
#include "BossRush.h"

extern "C" {
#include "macros.h"
#include "variables.h"
#include "functions.h"
#include "objects/object_cs/object_cs.h"

extern PlayState* gPlayState;
void Gfx_TextureCacheDelete(const uint8_t* texAddr);
}

namespace {

constexpr int kFaceTexSize = 128;
constexpr float kPi = 3.14159265358979323846f;

struct RgbColor {
    u8 r;
    u8 g;
    u8 b;
};

struct CustomNpcConfig {
    bool enabled = true;
    std::string faceImage = "npc_face.png";
    std::string name = "";
    std::string greeting = "Hi there! I'm hanging out here in Termina Field! Come talk to me again soon!";
    std::string bossRushPrompt = "Enter the %yHall of Fallen Foes%w?\n(Boss Rush)%g\n\xC2Yes\nNo";
    std::string bossRushReturnPrompt = "Go back to %yTermina Field%w?%g\n\xC2Yes\nNo";
    std::string bossRushBattleQuitPrompt = "Return to the %yHall%w now?%g\n\xC2Yes\nNo";
    bool bossRushUnlockAll = false;
    f32 scale = 0.009f;
    bool wander = true;
    f32 wanderRadius = 120.0f;
    s16 sceneId = SCENE_00KEIKOKU;
    Vec3f pos = { -270.0f, -77.0f, 1950.0f };
    RgbColor bowTieColor = { 20, 185, 245 };
    RgbColor hairColor = { 58, 44, 34 };
    RgbColor shirtColor = { 248, 250, 255 };
    RgbColor skinColor = { 232, 192, 162 };
    bool skinColorOverride = false;
};

struct Vec3 {
    f32 x;
    f32 y;
    f32 z;
};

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

struct CustomNpcState {
    SkelAnime skelAnime;
    Vec3s jointTable[OBJECT_CS_LIMB_MAX];
    Vec3s morphTable[OBJECT_CS_LIMB_MAX];
    ColliderCylinder collider;
    s32 animIndex = 0;
    s32 mode = 0; // 0 = idle, 1 = wander, 2 = talk
    s16 idleTimer = 40;
    s16 moveTimer = 0;
    s16 targetYaw = 0;
    s16 headYaw = 0;
    s16 headPitch = 0;
    f32 moveSpeed = 0.0f;
    Vec3f wanderTarget = { 0.0f, 0.0f, 0.0f };
    u16 blinkTimer = 90;
    u8 blinkPhase = 0;
};

static CustomNpcConfig sConfig;
static bool sAssetsLoaded = false;
static bool sUsingCustomFace = false;
static bool sSpawningCustomNpc = false;

alignas(8) static u8 sFaceTex[kFaceTexSize * kFaceTexSize * 4];
alignas(8) static u8 sFaceTexBlink[kFaceTexSize * kFaceTexSize * 4];
alignas(8) static u8 sShirtTex[32 * 32];
static Gfx sShirtColorDL[2];

static BuiltMesh sFaceMesh;
static BuiltMesh sSkinMesh;
static BuiltMesh sHairMesh;
static BuiltMesh sBowTieMesh;
static bool sMeshesBuilt = false;

static std::unordered_map<Actor*, std::unique_ptr<CustomNpcState>> sNpcStates;

static Vec3 NormalizeVec(Vec3 v) {
    f32 len = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
    if (len < 1e-6f) {
        return { 0.0f, 1.0f, 0.0f };
    }
    return { v.x / len, v.y / len, v.z / len };
}

static Vtx MakeVtx(Vec3 pos, Vec3 norm, s16 tcS, s16 tcT) {
    Vec3 n = NormalizeVec(norm);
    auto toS8 = [](f32 val) -> s8 {
        int iv = static_cast<int>(std::lround(std::clamp(val, -1.0f, 1.0f) * 127.0f));
        return static_cast<s8>(std::clamp(iv, -127, 127));
    };
    Vtx v{};
    v.n.ob[0] = static_cast<s16>(std::lround(pos.x));
    v.n.ob[1] = static_cast<s16>(std::lround(pos.y));
    v.n.ob[2] = static_cast<s16>(std::lround(pos.z));
    v.n.flag = 0;
    v.n.tc[0] = tcS;
    v.n.tc[1] = tcT;
    v.n.n[0] = toS8(n.x);
    v.n.n[1] = toS8(n.y);
    v.n.n[2] = toS8(n.z);
    v.n.a = 255;
    return v;
}

static void AddTri(BuiltMesh& mesh, Vec3 p0, Vec3 n0, s16 s0, s16 t0, Vec3 p1, Vec3 n1, s16 s1, s16 t1, Vec3 p2,
                   Vec3 n2, s16 s2, s16 t2) {
    Vec3 e1 = { p1.x - p0.x, p1.y - p0.y, p1.z - p0.z };
    Vec3 e2 = { p2.x - p0.x, p2.y - p0.y, p2.z - p0.z };
    Vec3 cr = {
        e1.y * e2.z - e1.z * e2.y,
        e1.z * e2.x - e1.x * e2.z,
        e1.x * e2.y - e1.y * e2.x,
    };
    Vec3 avgN = { n0.x + n1.x + n2.x, n0.y + n1.y + n2.y, n0.z + n1.z + n2.z };
    f32 d = cr.x * avgN.x + cr.y * avgN.y + cr.z * avgN.z;
    if (d < 0.0f) {
        std::swap(p1, p2);
        std::swap(n1, n2);
        std::swap(s1, s2);
        std::swap(t1, t2);
    }

    if (mesh.batches.empty() || mesh.batches.back().verts.size() + 3 > 32) {
        mesh.batches.emplace_back();
    }
    MeshBatch& b = mesh.batches.back();
    u8 idx = static_cast<u8>(b.verts.size());
    b.verts.push_back(MakeVtx(p0, n0, s0, t0));
    b.verts.push_back(MakeVtx(p1, n1, s1, t1));
    b.verts.push_back(MakeVtx(p2, n2, s2, t2));
    b.tris.push_back({ idx, static_cast<u8>(idx + 1), static_cast<u8>(idx + 2) });
}

template <typename EvalFn>
static void AddGridPatch(BuiltMesh& mesh, int rows, int cols, EvalFn eval) {
    // Requires (rows + 1) * (cols + 1) <= 32 so the entire patch fits in one gSPVertex batch.
    mesh.batches.emplace_back();
    MeshBatch& b = mesh.batches.back();
    for (int r = 0; r <= rows; r++) {
        f32 vr = static_cast<f32>(r) / static_cast<f32>(rows);
        for (int c = 0; c <= cols; c++) {
            f32 uc = static_cast<f32>(c) / static_cast<f32>(cols);
            Vec3 pos{}, norm{};
            s16 tcS = 0;
            s16 tcT = 0;
            eval(vr, uc, pos, norm, tcS, tcT);
            b.verts.push_back(MakeVtx(pos, norm, tcS, tcT));
        }
    }
    int stride = cols + 1;
    for (int r = 0; r < rows; r++) {
        for (int c = 0; c < cols; c++) {
            u8 i00 = static_cast<u8>(r * stride + c);
            u8 i10 = static_cast<u8>(r * stride + c + 1);
            u8 i01 = static_cast<u8>((r + 1) * stride + c);
            u8 i11 = static_cast<u8>((r + 1) * stride + c + 1);

            auto pushOriented = [&](u8 a, u8 bb, u8 cc) {
                const Vtx& va = b.verts[a];
                const Vtx& vb = b.verts[bb];
                const Vtx& vc = b.verts[cc];
                Vec3 e1 = { static_cast<f32>(vb.n.ob[0] - va.n.ob[0]), static_cast<f32>(vb.n.ob[1] - va.n.ob[1]),
                            static_cast<f32>(vb.n.ob[2] - va.n.ob[2]) };
                Vec3 e2 = { static_cast<f32>(vc.n.ob[0] - va.n.ob[0]), static_cast<f32>(vc.n.ob[1] - va.n.ob[1]),
                            static_cast<f32>(vc.n.ob[2] - va.n.ob[2]) };
                Vec3 cr = {
                    e1.y * e2.z - e1.z * e2.y,
                    e1.z * e2.x - e1.x * e2.z,
                    e1.x * e2.y - e1.y * e2.x,
                };
                Vec3 avgN = { static_cast<f32>(va.n.n[0] + vb.n.n[0] + vc.n.n[0]),
                              static_cast<f32>(va.n.n[1] + vb.n.n[1] + vc.n.n[1]),
                              static_cast<f32>(va.n.n[2] + vb.n.n[2] + vc.n.n[2]) };
                if (cr.x * avgN.x + cr.y * avgN.y + cr.z * avgN.z < 0.0f) {
                    b.tris.push_back({ a, cc, bb });
                } else {
                    b.tris.push_back({ a, bb, cc });
                }
            };

            pushOriented(i00, i01, i11);
            pushOriented(i00, i11, i10);
        }
    }
}

static void EvalHeadPoint(f32 latDeg, f32 lonDeg, f32 scale, Vec3& outPos, Vec3& outNorm) {
    constexpr f32 cx = 520.0f;
    constexpr f32 cy = 40.0f;
    constexpr f32 cz = 0.0f;
    constexpr f32 rx = 590.0f;
    constexpr f32 ry = 560.0f;
    constexpr f32 rz = 540.0f;

    f32 lat = latDeg * (kPi / 180.0f);
    f32 lon = lonDeg * (kPi / 180.0f);
    f32 cl = std::cos(lat);
    f32 sl = std::sin(lat);
    f32 chinTaper = (sl < 0.0f) ? (1.0f - 0.14f * (-sl)) : 1.0f;

    f32 dx = rx * scale * sl;
    f32 dy = ry * scale * cl * std::cos(lon);
    f32 dz = rz * scale * chinTaper * cl * std::sin(lon);

    outPos = { cx + dx, cy + dy, cz + dz };
    outNorm = NormalizeVec({ dx / (rx * rx), dy / (ry * ry), dz / (rz * rz) });
}

static void BuildBox(BuiltMesh& mesh, Vec3 center, Vec3 half) {
    Vec3 p[8] = {
        { center.x - half.x, center.y - half.y, center.z - half.z },
        { center.x + half.x, center.y - half.y, center.z - half.z },
        { center.x + half.x, center.y + half.y, center.z - half.z },
        { center.x - half.x, center.y + half.y, center.z - half.z },
        { center.x - half.x, center.y - half.y, center.z + half.z },
        { center.x + half.x, center.y - half.y, center.z + half.z },
        { center.x + half.x, center.y + half.y, center.z + half.z },
        { center.x - half.x, center.y + half.y, center.z + half.z },
    };
    auto quad = [&](int a, int b, int c, int d, Vec3 n) {
        AddTri(mesh, p[a], n, 0, 0, p[b], n, 0, 0, p[c], n, 0, 0);
        AddTri(mesh, p[a], n, 0, 0, p[c], n, 0, 0, p[d], n, 0, 0);
    };
    quad(0, 1, 2, 3, { 0, 0, -1 });
    quad(4, 7, 6, 5, { 0, 0, 1 });
    quad(0, 4, 5, 1, { 0, -1, 0 });
    quad(3, 2, 6, 7, { 0, 1, 0 });
    quad(1, 5, 6, 2, { 1, 0, 0 });
    quad(0, 3, 7, 4, { -1, 0, 0 });
}

static void BuildMeshes() {
    if (sMeshesBuilt) {
        return;
    }
    sMeshesBuilt = true;

    sFaceMesh.Clear();
    sSkinMesh.Clear();
    sHairMesh.Clear();
    sBowTieMesh.Clear();

    // Front face spherical patch: lat in [-46, +44], lon in [-52, +52], split into four 4x4 patches.
    constexpr f32 kLatMin = -46.0f;
    constexpr f32 kLatMax = 44.0f;
    constexpr f32 kLonMin = -52.0f;
    constexpr f32 kLonMax = 52.0f;
    constexpr f32 kLatMid = 0.5f * (kLatMin + kLatMax);
    constexpr f32 kLonMid = 0.5f * (kLonMin + kLonMax);

    auto addFaceSubPatch = [&](f32 latTop, f32 latBot, f32 lonL, f32 lonR) {
        AddGridPatch(sFaceMesh, 4, 4, [&](f32 vr, f32 uc, Vec3& pos, Vec3& norm, s16& tcS, s16& tcT) {
            f32 lat = latTop + vr * (latBot - latTop);
            f32 lon = lonL + uc * (lonR - lonL);
            EvalHeadPoint(lat, lon, 1.0f, pos, norm);
            f32 u = (lon - kLonMin) / (kLonMax - kLonMin);
            f32 v = (kLatMax - lat) / (kLatMax - kLatMin);
            tcS = static_cast<s16>(std::lround(std::clamp(u, 0.0f, 1.0f) * 127.0f * 32.0f));
            tcT = static_cast<s16>(std::lround(std::clamp(v, 0.0f, 1.0f) * 127.0f * 32.0f));
        });
    };

    addFaceSubPatch(kLatMax, kLatMid, kLonMin, kLonMid);
    addFaceSubPatch(kLatMax, kLatMid, kLonMid, kLonMax);
    addFaceSubPatch(kLatMid, kLatMin, kLonMin, kLonMid);
    addFaceSubPatch(kLatMid, kLatMin, kLonMid, kLonMax);
    sFaceMesh.Compile();

    // Skin shell: back/sides/top/bottom seamlessly meeting the face patch boundary.
    auto addSkinRegion = [&](f32 latTop, f32 latBot, int rSteps, f32 lonStart, f32 lonEnd, int cSteps) {
        AddGridPatch(sSkinMesh, rSteps, cSteps, [&](f32 vr, f32 uc, Vec3& pos, Vec3& norm, s16& tcS, s16& tcT) {
            f32 lat = latTop + vr * (latBot - latTop);
            f32 lon = lonStart + uc * (lonEnd - lonStart);
            EvalHeadPoint(lat, lon, 1.0f, pos, norm);
            tcS = 0;
            tcT = 0;
        });
    };

    // Back & sides matching [-46, +44]
    addSkinRegion(kLatMax, kLatMin, 4, kLonMax, 180.0f, 4);
    addSkinRegion(kLatMax, kLatMin, 4, 180.0f, 360.0f + kLonMin, 4);
    // Top dome & bottom chin dome
    addSkinRegion(89.5f, kLatMax, 3, -180.0f, 0.0f, 5);
    addSkinRegion(89.5f, kLatMax, 3, 0.0f, 180.0f, 5);
    addSkinRegion(kLatMin, -89.5f, 3, -180.0f, 0.0f, 5);
    addSkinRegion(kLatMin, -89.5f, 3, 0.0f, 180.0f, 5);

    // Neck cylinder (connects head base to collar)
    AddGridPatch(sSkinMesh, 2, 8, [&](f32 vr, f32 uc, Vec3& pos, Vec3& norm, s16& tcS, s16& tcT) {
        f32 ang = uc * 2.0f * kPi;
        f32 x = 40.0f - vr * 250.0f;
        f32 rad = 210.0f;
        f32 cy = 20.0f;
        pos = { x, cy + rad * std::cos(ang), rad * std::sin(ang) };
        norm = NormalizeVec({ 0.0f, std::cos(ang), std::sin(ang) });
        tcS = 0;
        tcT = 0;
    });

    // Two sculpted ears on the sides of the head
    for (int side : { -1, 1 }) {
        f32 zCenter = side * 545.0f;
        AddGridPatch(sSkinMesh, 3, 5, [&](f32 vr, f32 uc, Vec3& pos, Vec3& norm, s16& tcS, s16& tcT) {
            f32 lat = (0.5f - vr) * kPi;
            f32 lon = uc * 2.0f * kPi;
            f32 dx = 115.0f * std::sin(lat);
            f32 dy = 78.0f * std::cos(lat) * std::cos(lon);
            f32 dz = 55.0f * std::cos(lat) * std::sin(lon);
            pos = { 475.0f + dx, 10.0f + dy, zCenter + dz };
            norm = NormalizeVec({ dx / 115.0f, dy / 78.0f, dz / 55.0f });
            tcS = 0;
            tcT = 0;
        });
    }
    sSkinMesh.Compile();

    // Hair cap: back, crown, sides, and sculpted bangs on the forehead.
    auto addHairRegion = [&](f32 latTop, f32 latBot, int rSteps, f32 lonStart, f32 lonEnd, int cSteps, f32 scale) {
        AddGridPatch(sHairMesh, rSteps, cSteps, [&](f32 vr, f32 uc, Vec3& pos, Vec3& norm, s16& tcS, s16& tcT) {
            f32 lat = latTop + vr * (latBot - latTop);
            f32 lon = lonStart + uc * (lonEnd - lonStart);
            EvalHeadPoint(lat, lon, scale, pos, norm);
            tcS = 0;
            tcT = 0;
        });
    };

    // Crown dome
    addHairRegion(89.5f, 38.0f, 3, -180.0f, 0.0f, 5, 1.065f);
    addHairRegion(89.5f, 38.0f, 3, 0.0f, 180.0f, 5, 1.065f);
    // Back & side hair down to nape
    addHairRegion(38.0f, -38.0f, 4, 62.0f, 180.0f, 4, 1.06f);
    addHairRegion(38.0f, -38.0f, 4, 180.0f, 298.0f, 4, 1.06f);
    // Sideburns in front of ears
    addHairRegion(40.0f, -8.0f, 3, -64.0f, -46.0f, 2, 1.055f);
    addHairRegion(40.0f, -8.0f, 3, 46.0f, 64.0f, 2, 1.055f);

    // 7 sculpted forehead bangs hanging down from lat +46 to staggered heights
    const f32 bangLons[] = { -42.0f, -28.0f, -14.0f, 0.0f, 14.0f, 28.0f, 42.0f };
    const f32 bangBots[] = { 18.0f, 24.0f, 17.0f, 25.0f, 19.0f, 23.0f, 18.0f };
    for (int i = 0; i < 7; i++) {
        f32 lonC = bangLons[i];
        f32 latBot = bangBots[i];
        Vec3 topL{}, topR{}, tip{}, nTopL{}, nTopR{}, nTip{};
        EvalHeadPoint(48.0f, lonC - 8.5f, 1.07f, topL, nTopL);
        EvalHeadPoint(48.0f, lonC + 8.5f, 1.07f, topR, nTopR);
        EvalHeadPoint(latBot, lonC, 1.035f, tip, nTip);
        AddTri(sHairMesh, topL, nTopL, 0, 0, tip, nTip, 0, 0, topR, nTopR, 0, 0);
    }
    sHairMesh.Compile();

    // 3D Bow tie on the front upper torso collar (OBJECT_CS_LIMB_08 local space)
    BuildBox(sBowTieMesh, { 705.0f, 395.0f, 0.0f }, { 42.0f, 32.0f, 40.0f });
    for (int side : { -1, 1 }) {
        Vec3 innerTop = { 735.0f, 395.0f, side * 26.0f };
        Vec3 innerBot = { 675.0f, 395.0f, side * 26.0f };
        Vec3 outerTopF = { 785.0f, 420.0f, side * 185.0f };
        Vec3 outerBotF = { 625.0f, 420.0f, side * 185.0f };
        Vec3 outerTopB = { 785.0f, 365.0f, side * 185.0f };
        Vec3 outerBotB = { 625.0f, 365.0f, side * 185.0f };
        Vec3 innerTopF = { 735.0f, 425.0f, side * 26.0f };
        Vec3 innerBotF = { 675.0f, 425.0f, side * 26.0f };
        Vec3 innerTopB = { 735.0f, 368.0f, side * 26.0f };
        Vec3 innerBotB = { 675.0f, 368.0f, side * 26.0f };
        Vec3 outerMid = { 705.0f, 392.0f, side * 185.0f };

        // Front face
        AddTri(sBowTieMesh, innerTopF, { 0, 1, 0 }, 0, 0, innerBotF, { 0, 1, 0 }, 0, 0, outerBotF, { 0, 1, 0 }, 0, 0);
        AddTri(sBowTieMesh, innerTopF, { 0, 1, 0 }, 0, 0, outerBotF, { 0, 1, 0 }, 0, 0, outerTopF, { 0, 1, 0 }, 0, 0);
        // Back face
        AddTri(sBowTieMesh, innerTopB, { 0, -1, 0 }, 0, 0, outerBotB, { 0, -1, 0 }, 0, 0, innerBotB, { 0, -1, 0 }, 0, 0);
        AddTri(sBowTieMesh, innerTopB, { 0, -1, 0 }, 0, 0, outerTopB, { 0, -1, 0 }, 0, 0, outerBotB, { 0, -1, 0 }, 0, 0);
        // Top & bottom rims
        AddTri(sBowTieMesh, innerTopF, { 1, 0, 0 }, 0, 0, outerTopF, { 1, 0, 0 }, 0, 0, outerTopB, { 1, 0, 0 }, 0, 0);
        AddTri(sBowTieMesh, innerTopF, { 1, 0, 0 }, 0, 0, outerTopB, { 1, 0, 0 }, 0, 0, innerTopB, { 1, 0, 0 }, 0, 0);
        AddTri(sBowTieMesh, innerBotF, { -1, 0, 0 }, 0, 0, outerBotB, { -1, 0, 0 }, 0, 0, outerBotF, { -1, 0, 0 }, 0, 0);
        AddTri(sBowTieMesh, innerBotF, { -1, 0, 0 }, 0, 0, innerBotB, { -1, 0, 0 }, 0, 0, outerBotB, { -1, 0, 0 }, 0, 0);
        // Outer cap
        Vec3 outN = { 0.0f, 0.0f, static_cast<f32>(side) };
        AddTri(sBowTieMesh, outerTopF, outN, 0, 0, outerBotF, outN, 0, 0, outerBotB, outN, 0, 0);
        AddTri(sBowTieMesh, outerTopF, outN, 0, 0, outerBotB, outN, 0, 0, outerTopB, outN, 0, 0);
        (void)innerTop;
        (void)innerBot;
        (void)outerMid;
    }
    sBowTieMesh.Compile();
}

static void BuildProceduralFaceTextures(RgbColor skin) {
    auto drawFace = [&](u8* buf, bool blinking) {
        for (int y = 0; y < kFaceTexSize; y++) {
            for (int x = 0; x < kFaceTexSize; x++) {
                u8 r = skin.r;
                u8 g = skin.g;
                u8 b = skin.b;

                // Soft rosy cheeks
                for (int cx : { 34, 94 }) {
                    f32 dx = (x - cx) / 14.0f;
                    f32 dy = (y - 78) / 10.0f;
                    f32 d2 = dx * dx + dy * dy;
                    if (d2 < 1.0f) {
                        f32 w = (1.0f - d2) * 0.25f;
                        r = static_cast<u8>(std::min(255.0f, r + 35.0f * w));
                        g = static_cast<u8>(std::max(0.0f, g - 12.0f * w));
                        b = static_cast<u8>(std::max(0.0f, b - 10.0f * w));
                    }
                }

                // Eyebrows
                for (int ex : { 42, 86 }) {
                    if (std::abs(x - ex) <= 10 && std::abs(y - 44) <= 2) {
                        r = sConfig.hairColor.r;
                        g = sConfig.hairColor.g;
                        b = sConfig.hairColor.b;
                    }
                }

                // Eyes
                for (int ex : { 42, 86 }) {
                    if (blinking) {
                        if (std::abs(x - ex) <= 9 && std::abs(y - 59) <= 1) {
                            r = 40;
                            g = 28;
                            b = 24;
                        }
                    } else {
                        f32 dx = (x - ex) / 8.5f;
                        f32 dy = (y - 58) / 7.5f;
                        f32 d2 = dx * dx + dy * dy;
                        if (d2 < 1.0f) {
                            if (d2 < 0.55f) {
                                // Dark iris/pupil
                                r = 28;
                                g = 22;
                                b = 20;
                                // Specular highlight
                                f32 hx = (x - (ex - 2)) / 2.2f;
                                f32 hy = (y - 55) / 2.2f;
                                if (hx * hx + hy * hy < 1.0f) {
                                    r = 250;
                                    g = 250;
                                    b = 255;
                                }
                            } else {
                                // Sclera
                                r = 245;
                                g = 245;
                                b = 248;
                            }
                        }
                    }
                }

                // Small nose shadow
                if (std::abs(x - 64) <= 4 && y >= 71 && y <= 75) {
                    r = static_cast<u8>(r * 0.88f);
                    g = static_cast<u8>(g * 0.84f);
                    b = static_cast<u8>(b * 0.82f);
                }

                // Gentle smile
                f32 mx = (x - 64) / 14.0f;
                f32 smileY = 92.0f + 3.0f * (1.0f - mx * mx);
                if (std::abs(mx) <= 1.0f && std::abs(y - smileY) <= 1.7f) {
                    r = 165;
                    g = 95;
                    b = 92;
                }

                size_t idx = (y * kFaceTexSize + x) * 4;
                buf[idx + 0] = r;
                buf[idx + 1] = g;
                buf[idx + 2] = b;
                buf[idx + 3] = 255;
            }
        }
    };

    drawFace(sFaceTex, false);
    drawFace(sFaceTexBlink, true);
}

static std::filesystem::path ResolveCustomizedDir() {
    std::filesystem::path appCustom(Ship::Context::GetPathRelativeToAppDirectory("customized"));
    if (std::filesystem::exists(appCustom) && std::filesystem::is_directory(appCustom)) {
        return appCustom;
    }
    std::filesystem::path cwdCustom("customized");
    if (std::filesystem::exists(cwdCustom) && std::filesystem::is_directory(cwdCustom)) {
        return cwdCustom;
    }
    return appCustom;
}

static bool LoadFaceImageToBuffer(const std::filesystem::path& imgPath) {
    int w = 0;
    int h = 0;
    int comp = 0;
    unsigned char* src = stbi_load(imgPath.string().c_str(), &w, &h, &comp, 4);
    if (src == nullptr || w <= 0 || h <= 0) {
        return false;
    }

    // If a full portrait photo is given directly, crop tightly around the upper-center face.
    f32 srcX0 = 0.0f;
    f32 srcY0 = 0.0f;
    f32 srcW = static_cast<f32>(w);
    f32 srcH = static_cast<f32>(h);
    if (h > static_cast<int>(w * 1.15f)) {
        f32 size = w * 0.37f;
        srcX0 = w * 0.465f - size * 0.5f;
        srcY0 = h * 0.365f - size * 0.5f;
        srcW = size;
        srcH = size;
    }

    auto sampleSrc = [&](f32 sx, f32 sy, int ch) -> f32 {
        sx = std::clamp(sx, 0.0f, static_cast<f32>(w - 1));
        sy = std::clamp(sy, 0.0f, static_cast<f32>(h - 1));
        int x0 = static_cast<int>(std::floor(sx));
        int y0 = static_cast<int>(std::floor(sy));
        int x1 = std::min(x0 + 1, w - 1);
        int y1 = std::min(y0 + 1, h - 1);
        f32 fx = sx - x0;
        f32 fy = sy - y0;
        f32 v00 = src[(y0 * w + x0) * 4 + ch];
        f32 v10 = src[(y0 * w + x1) * 4 + ch];
        f32 v01 = src[(y1 * w + x0) * 4 + ch];
        f32 v11 = src[(y1 * w + x1) * 4 + ch];
        f32 v0 = v00 * (1.0f - fx) + v10 * fx;
        f32 v1 = v01 * (1.0f - fx) + v11 * fx;
        return v0 * (1.0f - fy) + v1 * fy;
    };

    for (int y = 0; y < kFaceTexSize; y++) {
        f32 sy = srcY0 + (static_cast<f32>(y) + 0.5f) / static_cast<f32>(kFaceTexSize) * srcH - 0.5f;
        for (int x = 0; x < kFaceTexSize; x++) {
            f32 sx = srcX0 + (static_cast<f32>(x) + 0.5f) / static_cast<f32>(kFaceTexSize) * srcW - 0.5f;
            size_t idx = (y * kFaceTexSize + x) * 4;
            sFaceTex[idx + 0] = static_cast<u8>(std::clamp(std::lround(sampleSrc(sx, sy, 0)), 0L, 255L));
            sFaceTex[idx + 1] = static_cast<u8>(std::clamp(std::lround(sampleSrc(sx, sy, 1)), 0L, 255L));
            sFaceTex[idx + 2] = static_cast<u8>(std::clamp(std::lround(sampleSrc(sx, sy, 2)), 0L, 255L));
            sFaceTex[idx + 3] = 255;
        }
    }

    stbi_image_free(src);

    if (!sConfig.skinColorOverride) {
        // Sample border pixels (which match the blended skin rim of npc_face.png)
        u32 sumR = 0;
        u32 sumG = 0;
        u32 sumB = 0;
        u32 count = 0;
        for (int i = 0; i < kFaceTexSize; i++) {
            for (int row : { 1, kFaceTexSize - 2 }) {
                size_t idx = (row * kFaceTexSize + i) * 4;
                sumR += sFaceTex[idx + 0];
                sumG += sFaceTex[idx + 1];
                sumB += sFaceTex[idx + 2];
                count++;
            }
        }
        if (count > 0) {
            sConfig.skinColor = {
                static_cast<u8>(sumR / count),
                static_cast<u8>(sumG / count),
                static_cast<u8>(sumB / count),
            };
        }
    }

    return true;
}

static void ParseRgbColor(const nlohmann::json& j, const char* key, RgbColor& out) {
    if (j.contains(key) && j[key].is_array() && j[key].size() == 3) {
        out.r = static_cast<u8>(std::clamp(j[key][0].get<int>(), 0, 255));
        out.g = static_cast<u8>(std::clamp(j[key][1].get<int>(), 0, 255));
        out.b = static_cast<u8>(std::clamp(j[key][2].get<int>(), 0, 255));
    }
}

static void LoadCustomNpcAssets() {
    sConfig = CustomNpcConfig{};
    std::filesystem::path dir = ResolveCustomizedDir();

    std::filesystem::path cfgPath = dir / "npc_config.json";
    if (std::filesystem::exists(cfgPath)) {
        std::ifstream ifs(cfgPath);
        if (ifs.is_open()) {
            nlohmann::json j = nlohmann::json::parse(ifs, nullptr, false);
            if (!j.is_discarded() && j.is_object()) {
                if (j.contains("enabled") && j["enabled"].is_boolean()) {
                    sConfig.enabled = j["enabled"].get<bool>();
                }
                if (j.contains("faceImage") && j["faceImage"].is_string()) {
                    sConfig.faceImage = j["faceImage"].get<std::string>();
                }
                if (j.contains("name") && j["name"].is_string()) {
                    sConfig.name = j["name"].get<std::string>();
                }
                if (j.contains("greeting") && j["greeting"].is_string()) {
                    sConfig.greeting = j["greeting"].get<std::string>();
                }
                if (j.contains("bossRushPrompt") && j["bossRushPrompt"].is_string()) {
                    sConfig.bossRushPrompt = j["bossRushPrompt"].get<std::string>();
                }
                if (j.contains("bossRushReturnPrompt") && j["bossRushReturnPrompt"].is_string()) {
                    sConfig.bossRushReturnPrompt = j["bossRushReturnPrompt"].get<std::string>();
                }
                if (j.contains("bossRushBattleQuitPrompt") && j["bossRushBattleQuitPrompt"].is_string()) {
                    sConfig.bossRushBattleQuitPrompt = j["bossRushBattleQuitPrompt"].get<std::string>();
                }
                if (j.contains("bossRushUnlockAll") && j["bossRushUnlockAll"].is_boolean()) {
                    sConfig.bossRushUnlockAll = j["bossRushUnlockAll"].get<bool>();
                }
                if (j.contains("scale") && j["scale"].is_number()) {
                    sConfig.scale = std::clamp(j["scale"].get<f32>(), 0.003f, 0.03f);
                }
                if (j.contains("wander") && j["wander"].is_boolean()) {
                    sConfig.wander = j["wander"].get<bool>();
                }
                if (j.contains("wanderRadius") && j["wanderRadius"].is_number()) {
                    sConfig.wanderRadius = std::clamp(j["wanderRadius"].get<f32>(), 20.0f, 500.0f);
                }
                if (j.contains("sceneId") && j["sceneId"].is_number_integer()) {
                    sConfig.sceneId = static_cast<s16>(j["sceneId"].get<int>());
                }
                if (j.contains("pos") && j["pos"].is_array() && j["pos"].size() == 3) {
                    sConfig.pos.x = j["pos"][0].get<f32>();
                    sConfig.pos.y = j["pos"][1].get<f32>();
                    sConfig.pos.z = j["pos"][2].get<f32>();
                }
                ParseRgbColor(j, "bowTieColor", sConfig.bowTieColor);
                ParseRgbColor(j, "hairColor", sConfig.hairColor);
                ParseRgbColor(j, "shirtColor", sConfig.shirtColor);
                if (j.contains("skinColor")) {
                    ParseRgbColor(j, "skinColor", sConfig.skinColor);
                    sConfig.skinColorOverride = true;
                }
            }
        }
    }

    sUsingCustomFace = false;
    std::vector<std::string> candidates;
    if (!sConfig.faceImage.empty()) {
        candidates.push_back(sConfig.faceImage);
    }
    candidates.push_back("npc_face.png");
    candidates.push_back("npc_face.jpg");
    candidates.push_back("portrait_ref.jpg");

    for (const std::string& filename : candidates) {
        std::filesystem::path candidate = dir / filename;
        if (std::filesystem::exists(candidate) && LoadFaceImageToBuffer(candidate)) {
            sUsingCustomFace = true;
            break;
        }
    }

    if (!sUsingCustomFace) {
        BuildProceduralFaceTextures(sConfig.skinColor);
    }

    Gfx_TextureCacheDelete(sFaceTex);
    Gfx_TextureCacheDelete(sFaceTexBlink);

    std::memset(sShirtTex, 252, sizeof(sShirtTex));
    Gfx_TextureCacheDelete(sShirtTex);

    sShirtColorDL[0] = gsDPSetPrimColor(0, 0, sConfig.shirtColor.r, sConfig.shirtColor.g, sConfig.shirtColor.b, 255);
    BossRush::SetUnlockAllOverride(sConfig.bossRushUnlockAll);
    sShirtColorDL[1] = gsSPEndDisplayList();

    BuildMeshes();
    sAssetsLoaded = true;
}

static void CustomNpc_ChangeAnim(CustomNpcState* state, s32 animIndex, f32 playSpeed) {
    struct AnimEntry {
        AnimationHeader* header;
        u8 mode;
    };
    static const AnimEntry sAnims[] = {
        { (AnimationHeader*)&gBomberIdleAnim, ANIMMODE_LOOP },        // 0: idle
        { (AnimationHeader*)&object_cs_Anim_01007C, ANIMMODE_LOOP },  // 1: walk
        { (AnimationHeader*)&object_cs_Anim_004C1C, ANIMMODE_LOOP },  // 2: cheerful talk
        { (AnimationHeader*)&object_cs_Anim_0031C4, ANIMMODE_LOOP },  // 3: look around
    };
    if (animIndex < 0 || animIndex >= 4) {
        return;
    }
    state->animIndex = animIndex;
    f32 endFrame = Animation_GetLastFrame(&sAnims[animIndex].header->common);
    Animation_Change(&state->skelAnime, sAnims[animIndex].header, playSpeed, 0.0f, endFrame, sAnims[animIndex].mode,
                     -6.0f);
}

static ColliderCylinderInit sCustomNpcColliderInit = {
    {
        COL_MATERIAL_NONE,
        AT_NONE,
        AC_NONE,
        OC1_ON | OC1_TYPE_PLAYER,
        OC2_TYPE_2,
        COLSHAPE_CYLINDER,
    },
    {
        ELEM_MATERIAL_UNK0,
        { 0x00000000, 0x00, 0x00 },
        { 0xF7CFFFFF, 0x00, 0x00 },
        ATELEM_NONE | ATELEM_SFX_NORMAL,
        ACELEM_NONE,
        OCELEM_ON,
    },
    { 12, 36, 0, { 0, 0, 0 } },
};

} // namespace

static void CustomNpc_Init(Actor* actor, PlayState* play) {
    auto state = std::make_unique<CustomNpcState>();
    CustomNpcState* st = state.get();
    sNpcStates[actor] = std::move(state);

    actor->room = -1;
    actor->category = ACTORCAT_NPC;
    actor->flags = ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_FRIENDLY | ACTOR_FLAG_UPDATE_CULLING_DISABLED;
    actor->colChkInfo.mass = MASS_IMMOVABLE;
    actor->gravity = -1.0f;
    actor->attentionRangeType = ATTENTION_RANGE_0;
    actor->textId = CUSTOM_MESSAGE_ID;
    actor->cullingVolumeDistance = 1500.0f;
    actor->cullingVolumeScale = 350.0f;
    actor->cullingVolumeDownward = 350.0f;

    ActorShape_Init(&actor->shape, 0.0f, ActorShadow_DrawCircle, 19.0f);
    Actor_SetScale(actor, sConfig.scale);

    SkelAnime_InitFlex(play, &st->skelAnime, (FlexSkeletonHeader*)&object_cs_Skel_00F82C,
                       (AnimationHeader*)&gBomberIdleAnim, st->jointTable, st->morphTable, OBJECT_CS_LIMB_MAX);
    Collider_InitAndSetCylinder(play, &st->collider, actor, &sCustomNpcColliderInit);

    // Snap cleanly onto ground geometry
    Actor_UpdateBgCheckInfo(play, actor, 20.0f, 20.0f, 50.0f,
                            UPDBGCHECKINFO_FLAG_1 | UPDBGCHECKINFO_FLAG_4 | UPDBGCHECKINFO_FLAG_8);
    if (actor->floorHeight > BGCHECK_Y_MIN) {
        actor->world.pos.y = actor->floorHeight;
        actor->home.pos.y = actor->floorHeight;
    }

    st->targetYaw = actor->world.rot.y;
    st->wanderTarget = actor->home.pos;
    CustomNpc_ChangeAnim(st, 0, 1.0f);

    if (!sConfig.name.empty()) {
        NameTagOptions opts{};
        opts.tag = "custom_npc";
        opts.yOffset = 18;
        opts.textColor = { 255, 255, 255, 255 };
        NameTag_RegisterForActorWithOptions(actor, sConfig.name.c_str(), opts);
    }
}

static void CustomNpc_Update(Actor* actor, PlayState* play) {
    auto it = sNpcStates.find(actor);
    if (it == sNpcStates.end()) {
        return;
    }
    CustomNpcState* st = it->second.get();

    SkelAnime_Update(&st->skelAnime);

    if (!sUsingCustomFace) {
        if (st->blinkTimer > 0) {
            st->blinkTimer--;
            st->blinkPhase = 0;
        } else {
            st->blinkPhase++;
            if (st->blinkPhase >= 6) {
                st->blinkPhase = 0;
                st->blinkTimer = static_cast<u16>(Rand_S16Offset(70, 90));
            }
        }
    }

    if (st->mode == 2 || (play->msgCtx.talkActor == actor && Message_GetState(&play->msgCtx) != TEXT_STATE_NONE)) {
        // Talking to Link
        Math_SmoothStepToS(&actor->world.rot.y, actor->yawTowardsPlayer, 4, 0x1000, 0x40);
        Math_SmoothStepToS(&st->headYaw, 0, 4, 0x400, 0x20);
        Math_SmoothStepToS(&st->headPitch, 0, 4, 0x400, 0x20);
        st->moveSpeed = 0.0f;

        if (Message_GetState(&play->msgCtx) == TEXT_STATE_CHOICE &&
            play->msgCtx.textboxEndType == TEXTBOX_ENDTYPE_TWO_CHOICE) {
            if (CHECK_BTN_ALL(CONTROLLER1(&play->state)->press.button, BTN_B)) {
                Audio_PlaySfx(NA_SE_SY_CANCEL);
                Message_CloseTextbox(play);
                st->mode = 0;
                st->idleTimer = Rand_S16Offset(40, 60);
                CustomNpc_ChangeAnim(st, 0, 1.0f);
                return;
            }
            if (CHECK_BTN_ALL(CONTROLLER1(&play->state)->press.button, BTN_A)) {
                if (play->msgCtx.choiceIndex == 0) {
                    Audio_PlaySfx(NA_SE_SY_DECIDE);
                    Message_CloseTextbox(play);
                    st->mode = 0;
                    st->idleTimer = Rand_S16Offset(40, 60);
                    CustomNpc_ChangeAnim(st, 0, 1.0f);

                    if (BossRush::IsInHub()) {
                        BossRush::ReturnToTermina(true);
                    } else if (BossRush::IsInArenaBattle()) {
                        BossRush::EnterHub(true);
                    } else {
                        BossRush::SetReturnLocation(sConfig.sceneId,
                                                    { sConfig.pos.x, sConfig.pos.y, sConfig.pos.z + 75.0f }, (s16)0x8000);
                        BossRush::EnterHub(true);
                    }
                    return;
                } else {
                    Audio_PlaySfx(NA_SE_SY_CANCEL);
                    Message_CloseTextbox(play);
                    st->mode = 0;
                    st->idleTimer = Rand_S16Offset(40, 60);
                    CustomNpc_ChangeAnim(st, 0, 1.0f);
                    return;
                }
            }
        }

        if (Actor_TextboxIsClosing(actor, play) || Message_GetState(&play->msgCtx) == TEXT_STATE_NONE) {
            st->mode = 0;
            st->idleTimer = Rand_S16Offset(40, 60);
            CustomNpc_ChangeAnim(st, 0, 1.0f);
        }
    } else {
        if (actor->xzDistToPlayer < 170.0f) {
            // Pause and look at Link when nearby
            if (st->mode == 1) {
                st->mode = 0;
                st->idleTimer = 40;
                st->moveSpeed = 0.0f;
                CustomNpc_ChangeAnim(st, 0, 1.0f);
            }
            Math_SmoothStepToS(&actor->world.rot.y, actor->yawTowardsPlayer, 8, 0x600, 0x20);
            s16 yawDiff = BINANG_SUB(actor->yawTowardsPlayer, actor->world.rot.y);
            s16 clampedYaw = std::clamp<s16>(yawDiff, -0x2800, 0x2800);
            Math_SmoothStepToS(&st->headYaw, clampedYaw, 4, 0x400, 0x20);
            Math_SmoothStepToS(&st->headPitch, 0, 4, 0x400, 0x20);
        } else {
            Math_SmoothStepToS(&st->headYaw, 0, 6, 0x300, 0x20);
            Math_SmoothStepToS(&st->headPitch, 0, 6, 0x300, 0x20);

            if (sConfig.wander && !BossRush::IsActive()) {
                if (st->mode == 0) {
                    st->moveSpeed = 0.0f;
                    if (st->idleTimer > 0) {
                        st->idleTimer--;
                    } else {
                        Vec3f candidate = actor->home.pos;
                        f32 angle = Rand_ZeroOne() * 2.0f * kPi;
                        f32 dist = (0.35f + 0.65f * Rand_ZeroOne()) * sConfig.wanderRadius;
                        candidate.x += std::cos(angle) * dist;
                        candidate.z += std::sin(angle) * dist;

                        Vec3f hitPos{};
                        CollisionPoly* hitPoly = nullptr;
                        s32 bgId = 0;
                        Vec3f startPos = actor->world.pos;
                        startPos.y += 20.0f;
                        Vec3f endPos = candidate;
                        endPos.y += 20.0f;
                        if (!BgCheck_EntityLineTest1(&play->colCtx, &startPos, &endPos, &hitPos, &hitPoly, true, false,
                                                     false, true, &bgId)) {
                            st->wanderTarget = candidate;
                            st->targetYaw = Math_Vec3f_Yaw(&actor->world.pos, &st->wanderTarget);
                            st->moveTimer = Rand_S16Offset(45, 55);
                            st->mode = 1;
                            CustomNpc_ChangeAnim(st, 1, 1.0f);
                        } else {
                            st->idleTimer = 25;
                        }
                    }
                } else if (st->mode == 1) {
                    Math_SmoothStepToS(&actor->world.rot.y, st->targetYaw, 6, 0x600, 0x20);
                    f32 dx = st->wanderTarget.x - actor->world.pos.x;
                    f32 dz = st->wanderTarget.z - actor->world.pos.z;
                    f32 dist = std::sqrt(dx * dx + dz * dz);

                    if (st->moveTimer <= 0 || dist < 12.0f || (actor->bgCheckFlags & BGCHECKFLAG_WALL)) {
                        st->mode = 0;
                        st->moveSpeed = 0.0f;
                        st->idleTimer = Rand_S16Offset(50, 80);
                        CustomNpc_ChangeAnim(st, (Rand_ZeroOne() < 0.3f) ? 3 : 0, 1.0f);
                    } else {
                        st->moveTimer--;
                        Math_ApproachF(&st->moveSpeed, 1.2f, 0.25f, 0.2f);
                        actor->world.pos.x += Math_SinS(actor->world.rot.y) * st->moveSpeed;
                        actor->world.pos.z += Math_CosS(actor->world.rot.y) * st->moveSpeed;
                    }
                }
            }
        }

        if (Actor_TalkOfferAccepted(actor, &play->state)) {
            st->mode = 2;
            st->moveSpeed = 0.0f;
            CustomNpc_ChangeAnim(st, 2, 1.0f);
        } else if (actor->xzDistToPlayer < 120.0f) {
            CustomMessage::Entry msgOpts{};
            msgOpts.textboxType = 0;
            msgOpts.icon = 0xFE;
            std::string prompt = sConfig.bossRushPrompt;
            if (BossRush::IsInHub()) {
                prompt = sConfig.bossRushReturnPrompt;
            } else if (BossRush::IsInArenaBattle()) {
                prompt = sConfig.bossRushBattleQuitPrompt;
            }
            CustomMessage::SetActiveCustomMessage(prompt, msgOpts);
            Actor_OfferTalk(actor, play, 85.0f);
        }
    }

    actor->shape.rot.y = actor->world.rot.y;
    Actor_MoveWithGravity(actor);
    Actor_UpdateBgCheckInfo(play, actor, 20.0f, 20.0f, 50.0f,
                            UPDBGCHECKINFO_FLAG_1 | UPDBGCHECKINFO_FLAG_4 | UPDBGCHECKINFO_FLAG_8 |
                                UPDBGCHECKINFO_FLAG_10);
    if (BossRush::IsActive() && actor->world.pos.y < 0.0f) {
        actor->world.pos.y = 0.0f;
        actor->velocity.y = 0.0f;
    }
    Actor_SetFocus(actor, 36.0f);
    Collider_UpdateCylinder(actor, &st->collider);
    CollisionCheck_SetOC(play, &play->colChkCtx, &st->collider.base);
}

static s32 CustomNpc_OverrideLimbDraw(PlayState* play, s32 limbIndex, Gfx** dList, Vec3f* pos, Vec3s* rot,
                                      Actor* actor) {
    auto it = sNpcStates.find(actor);
    if (it == sNpcStates.end()) {
        return false;
    }
    CustomNpcState* st = it->second.get();

    // Hide Bomber hat, badge, and original head so our custom head/hair/face replaces them cleanly.
    if (limbIndex == OBJECT_CS_LIMB_0F || limbIndex == OBJECT_CS_LIMB_12 || limbIndex == OBJECT_CS_LIMB_13 ||
        limbIndex == OBJECT_CS_LIMB_14) {
        *dList = NULL;
    }

    if (limbIndex == OBJECT_CS_LIMB_11) {
        rot->x += st->headYaw;
        rot->z += st->headPitch;
    }

    return false;
}

static void CustomNpc_PostLimbDraw(PlayState* play, s32 limbIndex, Gfx** dList, Vec3s* rot, Actor* actor) {
    auto it = sNpcStates.find(actor);
    if (it == sNpcStates.end()) {
        return;
    }
    CustomNpcState* st = it->second.get();

    if (limbIndex == OBJECT_CS_LIMB_08) {
        OPEN_DISPS(play->state.gfxCtx);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);
        gDPSetCombineLERP(POLY_OPA_DISP++, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, 1, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, 1);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, sConfig.bowTieColor.r, sConfig.bowTieColor.g, sConfig.bowTieColor.b,
                        255);
        gSPDisplayList(POLY_OPA_DISP++, sBowTieMesh.dlist.data());
        Gfx_SetupDL25_Opa(play->state.gfxCtx);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
        CLOSE_DISPS(play->state.gfxCtx);
    } else if (limbIndex == OBJECT_CS_LIMB_12) {
        OPEN_DISPS(play->state.gfxCtx);
        Gfx_SetupDL25_Opa(play->state.gfxCtx);
        MATRIX_FINALIZE_AND_LOAD(POLY_OPA_DISP++, play->state.gfxCtx);

        // Skin (back/sides/top/chin/neck/ears)
        gDPSetCombineLERP(POLY_OPA_DISP++, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, 1, PRIMITIVE, 0, SHADE, 0, 0, 0, 0, 1);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, sConfig.skinColor.r, sConfig.skinColor.g, sConfig.skinColor.b, 255);
        gSPDisplayList(POLY_OPA_DISP++, sSkinMesh.dlist.data());

        // Hair cap & bangs
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, sConfig.hairColor.r, sConfig.hairColor.g, sConfig.hairColor.b, 255);
        gSPDisplayList(POLY_OPA_DISP++, sHairMesh.dlist.data());

        // Front face textured patch
        const u8* facePtr = (!sUsingCustomFace && st->blinkPhase > 0) ? sFaceTexBlink : sFaceTex;
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
        gDPSetCombineMode(POLY_OPA_DISP++, G_CC_MODULATEIDECALA, G_CC_PASS2);
        gDPLoadTextureTile(POLY_OPA_DISP++, facePtr, G_IM_FMT_RGBA, G_IM_SIZ_32b, kFaceTexSize, kFaceTexSize, 0, 0,
                           kFaceTexSize - 1, kFaceTexSize - 1, 0, G_TX_CLAMP, G_TX_CLAMP, G_TX_NOMASK, G_TX_NOMASK,
                           G_TX_NOLOD, G_TX_NOLOD);
        gSPDisplayList(POLY_OPA_DISP++, sFaceMesh.dlist.data());

        Gfx_SetupDL25_Opa(play->state.gfxCtx);
        gDPSetPrimColor(POLY_OPA_DISP++, 0, 0, 255, 255, 255, 255);
        CLOSE_DISPS(play->state.gfxCtx);
    }
}

static void CustomNpc_Draw(Actor* actor, PlayState* play) {
    auto it = sNpcStates.find(actor);
    if (it == sNpcStates.end()) {
        return;
    }
    CustomNpcState* st = it->second.get();

    OPEN_DISPS(play->state.gfxCtx);

    Gfx_SetupDL25_Opa(play->state.gfxCtx);
    Gfx_SetupDL25_Xlu(play->state.gfxCtx);

    gSPSegment(POLY_OPA_DISP++, 0x08, reinterpret_cast<uintptr_t>(Lib_SegmentedToVirtual((void*)object_cs_Tex_00C520)));
    gSPSegment(POLY_OPA_DISP++, 0x09, reinterpret_cast<uintptr_t>(Lib_SegmentedToVirtual(sShirtTex)));
    gSPSegment(POLY_OPA_DISP++, 0x0A, reinterpret_cast<uintptr_t>(Lib_SegmentedToVirtual(sShirtColorDL)));

    Scene_SetRenderModeXlu(play, 0, 1);
    SkelAnime_DrawFlexOpa(play, st->skelAnime.skeleton, st->skelAnime.jointTable, st->skelAnime.dListCount,
                          CustomNpc_OverrideLimbDraw, CustomNpc_PostLimbDraw, actor);

    CLOSE_DISPS(play->state.gfxCtx);
}

static void CustomNpc_Destroy(Actor* actor, PlayState* play) {
    auto it = sNpcStates.find(actor);
    if (it != sNpcStates.end()) {
        Collider_DestroyCylinder(play, &it->second->collider);
        sNpcStates.erase(it);
    }
    NameTag_RemoveAllForActor(actor);
}

static void SpawnCustomNpcIfNeeded() {
    if (gPlayState == nullptr) {
        return;
    }

    LoadCustomNpcAssets();
    if (!sConfig.enabled) {
        return;
    }

    bool spawnInTermina = (gPlayState->sceneId == sConfig.sceneId && !BossRush::IsActive());
    bool spawnInHub = (gPlayState->sceneId == SCENE_KYOJINNOMA && BossRush::IsInHub());
    bool spawnInArena = (gPlayState->sceneId == SCENE_KYOJINNOMA && BossRush::IsInArenaBattle());
    if (!spawnInTermina && !spawnInHub && !spawnInArena) {
        return;
    }

    for (Actor* a = gPlayState->actorCtx.actorLists[ACTORCAT_NPC].first; a != nullptr; a = a->next) {
        if (a->update == CustomNpc_Update) {
            return;
        }
    }

    Vec3f spawnPos = { sConfig.pos.x, sConfig.pos.y + 80.0f, sConfig.pos.z };
    s16 spawnYaw = (s16)0xA000;
    if (spawnInHub) {
        spawnPos = { 0.0f, 40.0f, -90.0f };
        spawnYaw = 0;
    } else if (spawnInArena) {
        spawnPos = { 0.0f, 40.0f, 355.0f };
        spawnYaw = (s16)0x8000;
    }

    sSpawningCustomNpc = true;
    Actor_Spawn(&gPlayState->actorCtx, gPlayState, ACTOR_ITEM_INBOX, spawnPos.x, spawnPos.y, spawnPos.z, 0, spawnYaw, 0,
                0);
    sSpawningCustomNpc = false;
}

static void RegisterCustomNpc() {
    LoadCustomNpcAssets();

    COND_HOOK(OnSceneSpawnActors, true, []() { SpawnCustomNpcIfNeeded(); });

    COND_ID_HOOK(ShouldActorInit, ACTOR_ITEM_INBOX, true, [](void* actorRef, bool* should) {
        if (!sSpawningCustomNpc) {
            return;
        }
        Actor* actor = static_cast<Actor*>(actorRef);
        actor->category = ACTORCAT_NPC;
        actor->flags = ACTOR_FLAG_ATTENTION_ENABLED | ACTOR_FLAG_FRIENDLY | ACTOR_FLAG_UPDATE_CULLING_DISABLED;
        actor->room = -1;
        actor->init = CustomNpc_Init;
        actor->update = CustomNpc_Update;
        actor->draw = CustomNpc_Draw;
        actor->destroy = CustomNpc_Destroy;
    });
}

static RegisterShipInitFunc initFunc(RegisterCustomNpc, {});
