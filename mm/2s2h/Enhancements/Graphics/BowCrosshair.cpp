#include <libultraship/bridge/consolevariablebridge.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/Enhancements/FrameInterpolation/FrameInterpolation.h"
#include "2s2h/ShipInit.hpp"

extern "C" {
#include "z64.h"
#include "functions.h"
#include "variables.h"
#include "macros.h"
}

#define CVAR_NAME "gEnhancements.Graphics.BowCrosshair"
#define CVAR CVarGetInteger(CVAR_NAME, 0)

static void DrawBowCrosshair(PlayState* play) {
    if (play == NULL || play->pauseCtx.state != PAUSE_STATE_OFF ||
        Message_GetState(&play->msgCtx) != TEXT_STATE_NONE || CutsceneManager_GetCurrentCsId() != CS_ID_NONE ||
        play->transitionMode != TRANS_MODE_OFF || play->activeCamId != CAM_ID_MAIN) {
        return;
    }

    Player* player = GET_PLAYER(play);
    if (player == NULL || (player->stateFlags1 & PLAYER_STATE1_20)) {
        return;
    }

    Camera* mainCam = Play_GetCamera(play, CAM_ID_MAIN);

    bool isHoldingBow = (player->heldItemAction >= PLAYER_IA_BOW) && (player->heldItemAction <= PLAYER_IA_BOW_LIGHT);
    bool isFirstPersonBowAim =
        isHoldingBow && ((player->unk_AA5 == PLAYER_UNKAA5_3) ||
                         (mainCam != NULL && (mainCam->mode == CAM_MODE_BOWARROW || mainCam->mode == CAM_MODE_BOWARROWZ)));
    bool isSwampBoatArchery = CHECK_EVENTINF(EVENTINF_35) &&
                              (gSaveContext.minigameStatus == MINIGAME_STATUS_ACTIVE) && (mainCam != NULL) &&
                              (mainCam->setting == CAM_SET_BOAT_CRUISE);

    if (!isFirstPersonBowAim && !isSwampBoatArchery) {
        return;
    }

    s32 cx = SCREEN_WIDTH / 2;
    s32 cy = SCREEN_HEIGHT / 2;

    OPEN_DISPS(play->state.gfxCtx);

    gDPPipeSync(OVERLAY_DISP++);
    gDPSetCycleType(OVERLAY_DISP++, G_CYC_1CYCLE);
    gDPSetRenderMode(OVERLAY_DISP++, G_RM_XLU_SURF, G_RM_XLU_SURF2);
    gDPSetCombineMode(OVERLAY_DISP++, G_CC_PRIMITIVE, G_CC_PRIMITIVE);

    // Dark outline
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 0, 0, 0, 180);
    gDPFillRectangle(OVERLAY_DISP++, cx - 2, cy - 2, cx + 2, cy + 2);
    gDPFillRectangle(OVERLAY_DISP++, cx - 2, cy - 12, cx + 2, cy - 3);
    gDPFillRectangle(OVERLAY_DISP++, cx - 2, cy + 3, cx + 2, cy + 12);
    gDPFillRectangle(OVERLAY_DISP++, cx - 12, cy - 2, cx - 3, cy + 2);
    gDPFillRectangle(OVERLAY_DISP++, cx + 3, cy - 2, cx + 12, cy + 2);

    // White crosshair arms
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 255, 255, 225);
    gDPFillRectangle(OVERLAY_DISP++, cx - 1, cy - 11, cx + 1, cy - 4);
    gDPFillRectangle(OVERLAY_DISP++, cx - 1, cy + 4, cx + 1, cy + 11);
    gDPFillRectangle(OVERLAY_DISP++, cx - 11, cy - 1, cx - 4, cy + 1);
    gDPFillRectangle(OVERLAY_DISP++, cx + 4, cy - 1, cx + 11, cy + 1);

    // Red center dot
    gDPSetPrimColor(OVERLAY_DISP++, 0, 0, 255, 60, 60, 235);
    gDPFillRectangle(OVERLAY_DISP++, cx - 1, cy - 1, cx + 1, cy + 1);

    gDPPipeSync(OVERLAY_DISP++);

    CLOSE_DISPS(play->state.gfxCtx);
}

void RegisterBowCrosshair() {
    COND_HOOK(OnInterfaceDrawStart, CVAR, []() {
        if (gPlayState != NULL) {
            DrawBowCrosshair(gPlayState);
        }
    });
}

static RegisterShipInitFunc initFunc(RegisterBowCrosshair, { CVAR_NAME });
