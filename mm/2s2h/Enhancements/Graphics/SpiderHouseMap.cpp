#include <libultraship/bridge/consolevariablebridge.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"
#include "2s2h/ShipInit.hpp"
#include <cmath>

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
#include "macros.h"
}

#define CVAR_NAME "gEnhancements.Dungeons.SpiderHouseMap"
#define CVAR CVarGetInteger(CVAR_NAME, 0)

typedef struct {
    s8 room;
    s16 minX;
    s16 maxX;
    s16 minZ;
    s16 maxZ;
} SpiderHouseRoomRect;

typedef struct {
    s16 sceneId;
    s8 room;
    u8 flag;
    s16 x;
    s16 y;
    s16 z;
} SpiderHouseSkulltula;

// Swamp Spider House (SCENE_KINSTA1) world bounds: X=[-960, 860], Z=[-2820, 700]
static const SpiderHouseRoomRect sSwampRooms[] = {
    { 0, -90, 90, 160, 660 },     // Entrance tunnel
    { 0, -190, 190, -160, 180 },  // Entrance lobby
    { 1, -370, 370, -1240, -170 }, // Main central room
    { 2, -350, 350, -1710, -1250 }, // Monument / north room
    { 2, -90, 90, -2250, -1710 }, // North hall
    { 3, -910, -390, -900, -180 }, // West / pot room
    { 4, 410, 810, -1520, -520 }, // East / tree room
    { 5, -300, 300, -2770, -2250 }, // Far north / gold room
};

// Oceanside Spider House (SCENE_KINDAN2) world bounds: X=[-1260, 1960], Z=[-2050, 820]
static const SpiderHouseRoomRect sOceanRooms[] = {
    { 0, -150, 150, -400, 750 },    // Entrance tunnel
    { 0, -320, 320, -990, -400 },   // Entry hall
    { 1, -330, 120, -2000, -990 },  // Main room / stairs
    { 2, -1220, -350, -1530, -350 }, // West upper / library
    { 3, 130, 740, -1560, -980 },   // East / dining room
    { 3, 740, 1300, -1380, -1140 }, // East hall
    { 4, 1300, 1930, -1560, -980 }, // Far east / mask room
    { 5, -940, -350, -2000, -1180 }, // West lower / storage room
};

static const SpiderHouseSkulltula sSpiderHouseSkulltulas[] = {
    // SCENE_KINSTA1 (30 Gold Skulltulas)
    { SCENE_KINSTA1, 1,  0,    0, 431, -1200 },
    { SCENE_KINSTA1, 1,  8,  120, -20,  -360 },
    { SCENE_KINSTA1, 1,  9, -360, 112,  -748 },
    { SCENE_KINSTA1, 1, 11,  301, 357,  -180 },
    { SCENE_KINSTA1, 1, 12,  360, 109,  -617 },
    { SCENE_KINSTA1, 1, 15,  208,  38,  -845 },
    { SCENE_KINSTA1, 1, 19, -208, 330, -1083 },
    { SCENE_KINSTA1, 1, 30,  -90,   0,  -211 },
    { SCENE_KINSTA1, 2,  1,    0, 374, -1680 },
    { SCENE_KINSTA1, 2,  4,  150, 330, -1560 },
    { SCENE_KINSTA1, 2, 18,  -12, 432, -1574 },
    { SCENE_KINSTA1, 2, 25, -176, 108, -1410 },
    { SCENE_KINSTA1, 3,  2, -420, 340,  -875 },
    { SCENE_KINSTA1, 3, 10, -876,   0,  -270 },
    { SCENE_KINSTA1, 3, 13, -897, 214,  -839 },
    { SCENE_KINSTA1, 3, 14, -660, 274,  -600 },
    { SCENE_KINSTA1, 3, 27, -750,   0,  -876 },
    { SCENE_KINSTA1, 4,  5,  514,   0,  -599 },
    { SCENE_KINSTA1, 4, 16,  701,  91, -1082 },
    { SCENE_KINSTA1, 4, 17,  702,  91,  -758 },
    { SCENE_KINSTA1, 4, 20,  791,  44, -1334 },
    { SCENE_KINSTA1, 4, 22,  540, 582, -1490 },
    { SCENE_KINSTA1, 4, 23,  484, 592,  -849 },
    { SCENE_KINSTA1, 4, 28,  585, 592,  -790 },
    { SCENE_KINSTA1, 5,  6,  210, 120, -2250 },
    { SCENE_KINSTA1, 5,  7,  -66, 120, -2712 },
    { SCENE_KINSTA1, 5, 21,   34, 404, -2490 },
    { SCENE_KINSTA1, 5, 24,   -9, 407, -2542 },
    { SCENE_KINSTA1, 5, 26,  150, 470, -2639 },
    { SCENE_KINSTA1, 5, 29,  -50, 407, -2483 },

    // SCENE_KINDAN2 (30 Gold Skulltulas)
    { SCENE_KINDAN2, 0, 12,    30,  325,  -390 },
    { SCENE_KINDAN2, 0, 13,   -40,  450,  -120 },
    { SCENE_KINDAN2, 0, 15,  -122,  570,  -878 },
    { SCENE_KINDAN2, 1,  5,    55,  100, -1010 },
    { SCENE_KINDAN2, 1,  6,  -196,  420, -1204 },
    { SCENE_KINDAN2, 1, 11,    65,  -12, -1722 },
    { SCENE_KINDAN2, 1, 14,   -83,  -98, -1988 },
    { SCENE_KINDAN2, 1, 23,    63,  236, -1721 },
    { SCENE_KINDAN2, 1, 24,    60,  236, -1554 },
    { SCENE_KINDAN2, 1, 27,    61,  -50, -1384 },
    { SCENE_KINDAN2, 1, 29,  -285,  234, -1377 },
    { SCENE_KINDAN2, 1, 30,  -220,   22, -1571 },
    { SCENE_KINDAN2, 2,  2,  -810,  276,  -364 },
    { SCENE_KINDAN2, 2,  3,  -780,  210, -1500 },
    { SCENE_KINDAN2, 2,  4,  -371,  300,  -687 },
    { SCENE_KINDAN2, 2,  8,  -390,  400, -1400 },
    { SCENE_KINDAN2, 2, 20,  -966,  290, -1332 },
    { SCENE_KINDAN2, 2, 21, -1168,  208,  -788 },
    { SCENE_KINDAN2, 2, 28, -1073,  218,  -899 },
    { SCENE_KINDAN2, 3,  7,   138,   70, -1020 },
    { SCENE_KINDAN2, 3, 16,   419,  100, -1292 },
    { SCENE_KINDAN2, 3, 17,   439,  100, -1243 },
    { SCENE_KINDAN2, 3, 18,   402,  100, -1241 },
    { SCENE_KINDAN2, 3, 19,   479,  -60, -1531 },
    { SCENE_KINDAN2, 3, 25,   663, -120, -1503 },
    { SCENE_KINDAN2, 5,  1,  -882,   -8, -1630 },
    { SCENE_KINDAN2, 5,  9,  -796,   65, -1544 },
    { SCENE_KINDAN2, 5, 10,  -593,  -27, -1374 },
    { SCENE_KINDAN2, 5, 22,  -503, -120, -1876 },
    { SCENE_KINDAN2, 5, 26,  -713,   85, -1593 },
};

static inline void FillRectClamped(Gfx** gfxP, s32 ulx, s32 uly, s32 lrx, s32 lry) {
    if (ulx < 0) {
        ulx = 0;
    }
    if (uly < 0) {
        uly = 0;
    }
    if (lrx > SCREEN_WIDTH) {
        lrx = SCREEN_WIDTH;
    }
    if (lry > SCREEN_HEIGHT) {
        lry = SCREEN_HEIGHT;
    }
    if (ulx >= lrx || uly >= lry) {
        return;
    }
    gDPFillRectangle((*gfxP)++, ulx, uly, lrx, lry);
}

static inline void DrawRectBorder(Gfx** gfxP, s32 ulx, s32 uly, s32 lrx, s32 lry) {
    FillRectClamped(gfxP, ulx, uly, lrx, uly + 1);
    FillRectClamped(gfxP, ulx, lry - 1, lrx, lry);
    FillRectClamped(gfxP, ulx, uly + 1, ulx + 1, lry - 1);
    FillRectClamped(gfxP, lrx - 1, uly + 1, lrx, lry - 1);
}

static Actor* FindActiveSkulltulaByFlag(PlayState* play, u8 flag) {
    static const s32 sCategories[] = { ACTORCAT_ENEMY, ACTORCAT_NPC };
    for (size_t c = 0; c < ARRAY_COUNT(sCategories); c++) {
        Actor* actor = play->actorCtx.actorLists[sCategories[c]].first;
        while (actor != NULL) {
            if (actor->id == ACTOR_EN_SW && actor->update != NULL && (actor->params & 3) != 0 &&
                (((actor->params & 0x7C) >> 2) == flag)) {
                return actor;
            }
            actor = actor->next;
        }
    }
    return NULL;
}

static void DrawSpiderHouseMap(PlayState* play, Gfx** gfxP, s32 boxX, s32 boxY, s32 boxW, s32 boxH, u8 alpha,
                               bool isPauseMap) {
    const SpiderHouseRoomRect* rooms = NULL;
    size_t numRooms = 0;
    f32 worldMinX = 0.0f;
    f32 worldMaxX = 1.0f;
    f32 worldMinZ = 0.0f;
    f32 worldMaxZ = 1.0f;

    if (play->sceneId == SCENE_KINSTA1) {
        rooms = sSwampRooms;
        numRooms = ARRAY_COUNT(sSwampRooms);
        worldMinX = -960.0f;
        worldMaxX = 860.0f;
        worldMinZ = -2820.0f;
        worldMaxZ = 700.0f;
    } else if (play->sceneId == SCENE_KINDAN2) {
        rooms = sOceanRooms;
        numRooms = ARRAY_COUNT(sOceanRooms);
        worldMinX = -1260.0f;
        worldMaxX = 1960.0f;
        worldMinZ = -2050.0f;
        worldMaxZ = 820.0f;
    } else {
        return;
    }

    s32 pad = isPauseMap ? 6 : 4;
    f32 availW = (f32)(boxW - pad * 2);
    f32 availH = (f32)(boxH - pad * 2);
    f32 worldW = worldMaxX - worldMinX;
    f32 worldH = worldMaxZ - worldMinZ;
    f32 scaleX = availW / worldW;
    f32 scaleZ = availH / worldH;
    f32 scale = (scaleX < scaleZ) ? scaleX : scaleZ;

    f32 drawnW = worldW * scale;
    f32 drawnH = worldH * scale;
    f32 originX = (f32)boxX + pad + (availW - drawnW) * 0.5f;
    f32 originY = (f32)boxY + pad + (availH - drawnH) * 0.5f;

    auto mapX = [&](f32 wx) -> s32 { return (s32)lroundf(originX + (wx - worldMinX) * scale); };
    auto mapY = [&](f32 wz) -> s32 { return (s32)lroundf(originY + (wz - worldMinZ) * scale); };

    auto scaleAlpha = [&](u8 a) -> u8 { return (u8)(((u16)a * (u16)alpha) / 255); };

    gDPPipeSync((*gfxP)++);
    gDPSetCycleType((*gfxP)++, G_CYC_1CYCLE);
    gDPSetRenderMode((*gfxP)++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode((*gfxP)++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);

    // Semi-transparent dark backdrop & outer frame
    gDPSetPrimColor((*gfxP)++, 0, 0, 10, 18, 28, scaleAlpha(isPauseMap ? 185 : 165));
    FillRectClamped(gfxP, boxX, boxY, boxX + boxW, boxY + boxH);
    gDPSetPrimColor((*gfxP)++, 0, 0, 110, 170, 210, scaleAlpha(220));
    DrawRectBorder(gfxP, boxX, boxY, boxX + boxW, boxY + boxH);

    s8 curRoom = play->roomCtx.curRoom.num;

    // Draw non-current rooms first, then current room on top
    for (int pass = 0; pass < 2; pass++) {
        bool drawCurrent = (pass == 1);
        for (size_t i = 0; i < numRooms; i++) {
            bool isCur = (rooms[i].room == curRoom);
            if (isCur != drawCurrent) {
                continue;
            }
            s32 x1 = mapX((f32)rooms[i].minX);
            s32 x2 = mapX((f32)rooms[i].maxX);
            s32 y1 = mapY((f32)rooms[i].minZ);
            s32 y2 = mapY((f32)rooms[i].maxZ);

            if (isCur) {
                gDPSetPrimColor((*gfxP)++, 0, 0, 50, 185, 235, scaleAlpha(215));
                FillRectClamped(gfxP, x1, y1, x2, y2);
                gDPSetPrimColor((*gfxP)++, 0, 0, 180, 245, 255, scaleAlpha(255));
                DrawRectBorder(gfxP, x1, y1, x2, y2);
            } else {
                gDPSetPrimColor((*gfxP)++, 0, 0, 35, 85, 130, scaleAlpha(190));
                FillRectClamped(gfxP, x1, y1, x2, y2);
                gDPSetPrimColor((*gfxP)++, 0, 0, 80, 150, 200, scaleAlpha(220));
                DrawRectBorder(gfxP, x1, y1, x2, y2);
            }
        }
    }

    // Draw transition doorways
    if (play->transitionActors.list != NULL && play->transitionActors.count > 0) {
        gDPSetPrimColor((*gfxP)++, 0, 0, 255, 165, 40, scaleAlpha(235));
        for (s32 i = 0; i < play->transitionActors.count; i++) {
            const TransitionActorEntry* ta = &play->transitionActors.list[i];
            s32 dx = mapX((f32)ta->pos.x);
            s32 dy = mapY((f32)ta->pos.z);
            FillRectClamped(gfxP, dx - 1, dy - 1, dx + 2, dy + 2);
        }
    }

    // Draw uncollected Gold Skulltulas: other rooms first, current room on top
    bool pulse = ((play->gameplayFrames / 12) & 1) != 0;
    for (int pass = 0; pass < 2; pass++) {
        bool drawCurrent = (pass == 1);
        for (size_t i = 0; i < ARRAY_COUNT(sSpiderHouseSkulltulas); i++) {
            const SpiderHouseSkulltula* entry = &sSpiderHouseSkulltulas[i];
            if (entry->sceneId != play->sceneId) {
                continue;
            }
            if (play->actorCtx.sceneFlags.chest & (1U << entry->flag)) {
                continue;
            }
            bool isCur = (entry->room == curRoom);
            if (isCur != drawCurrent) {
                continue;
            }

            f32 wx = (f32)entry->x;
            f32 wz = (f32)entry->z;
            if (isCur) {
                Actor* activeSpider = FindActiveSkulltulaByFlag(play, entry->flag);
                if (activeSpider != NULL) {
                    wx = activeSpider->world.pos.x;
                    wz = activeSpider->world.pos.z;
                }
            }

            s32 sx = mapX(wx);
            s32 sy = mapY(wz);

            if (isCur) {
                s32 r = isPauseMap ? (pulse ? 3 : 2) : 2;
                gDPSetPrimColor((*gfxP)++, 0, 0, 30, 20, 0, scaleAlpha(245));
                FillRectClamped(gfxP, sx - r - 1, sy - r - 1, sx + r + 2, sy + r + 2);
                if (pulse) {
                    gDPSetPrimColor((*gfxP)++, 0, 0, 255, 250, 110, scaleAlpha(255));
                } else {
                    gDPSetPrimColor((*gfxP)++, 0, 0, 255, 220, 30, scaleAlpha(255));
                }
                FillRectClamped(gfxP, sx - r, sy - r, sx + r + 1, sy + r + 1);
            } else {
                s32 r = isPauseMap ? 2 : 1;
                gDPSetPrimColor((*gfxP)++, 0, 0, 35, 25, 0, scaleAlpha(220));
                FillRectClamped(gfxP, sx - r - 1, sy - r - 1, sx + r + 2, sy + r + 2);
                gDPSetPrimColor((*gfxP)++, 0, 0, 225, 175, 30, scaleAlpha(235));
                FillRectClamped(gfxP, sx - r, sy - r, sx + r + 1, sy + r + 1);
            }
        }
    }

    // Draw live player position & facing indicator
    Player* player = GET_PLAYER(play);
    if (player != NULL) {
        s32 px = mapX(player->actor.world.pos.x);
        s32 py = mapY(player->actor.world.pos.z);

        f32 rad = BINANG_TO_RAD(player->actor.shape.rot.y);
        s32 fx = px + (s32)lroundf(sinf(rad) * (isPauseMap ? 4.0f : 3.0f));
        s32 fy = py + (s32)lroundf(cosf(rad) * (isPauseMap ? 4.0f : 3.0f));

        // Dark outline
        gDPSetPrimColor((*gfxP)++, 0, 0, 0, 20, 0, scaleAlpha(245));
        FillRectClamped(gfxP, px - 2, py - 2, px + 3, py + 3);
        FillRectClamped(gfxP, fx - 1, fy - 1, fx + 2, fy + 2);

        // Bright lime-yellow player marker & facing pixel
        gDPSetPrimColor((*gfxP)++, 0, 0, 140, 255, 80, scaleAlpha(255));
        FillRectClamped(gfxP, px - 1, py - 1, px + 2, py + 2);
        FillRectClamped(gfxP, fx, fy, fx + 1, fy + 1);
    }

    gDPPipeSync((*gfxP)++);
}

extern "C" s32 SpiderHouseMap_IsActive(PlayState* play) {
    return play != NULL && (play->sceneId == SCENE_KINSTA1 || play->sceneId == SCENE_KINDAN2) && CVAR;
}

extern "C" void SpiderHouseMap_DrawPauseMap(PlayState* play) {
    if (!SpiderHouseMap_IsActive(play)) {
        return;
    }

    PauseContext* pauseCtx = &play->pauseCtx;
    if ((pauseCtx->pageIndex != PAUSE_MAP) || (pauseCtx->state == PAUSE_STATE_SAVEPROMPT) ||
        IS_PAUSE_STATE_GAMEOVER(pauseCtx) || (pauseCtx->state != PAUSE_STATE_MAIN) ||
        (pauseCtx->mainState != PAUSE_MAIN_STATE_IDLE) || (pauseCtx->alpha == 0)) {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Gfx* gfx = POLY_OPA_DISP;
    DrawSpiderHouseMap(play, &gfx, 82, 68, 158, 108, (u8)pauseCtx->alpha, true);
    POLY_OPA_DISP = gfx;
    Gfx_SetupDL42_Opa(play->state.gfxCtx);
    CLOSE_DISPS(play->state.gfxCtx);
}

static void DrawSpiderHouseMinimap(PlayState* play) {
    if (!SpiderHouseMap_IsActive(play) || play->pauseCtx.state != PAUSE_STATE_OFF || R_MINIMAP_DISABLED ||
        CutsceneManager_GetCurrentCsId() != CS_ID_NONE || play->transitionMode != TRANS_MODE_OFF ||
        Message_GetState(&play->msgCtx) != TEXT_STATE_NONE) {
        return;
    }

    OPEN_DISPS(play->state.gfxCtx);
    Gfx* gfx = OVERLAY_DISP;
    DrawSpiderHouseMap(play, &gfx, 222, 138, 84, 90, 255, false);
    OVERLAY_DISP = gfx;
    CLOSE_DISPS(play->state.gfxCtx);
}

void RegisterSpiderHouseMap() {
    COND_HOOK(OnInterfaceDrawStart, CVAR, []() {
        if (gPlayState != NULL) {
            DrawSpiderHouseMinimap(gPlayState);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterSpiderHouseMap, { CVAR_NAME });
