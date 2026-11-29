#include "2s2h/Network/Anchor/Anchor.h"
#include <nlohmann/json.hpp>
#include <libultraship/libultraship.h>
#include "2s2h/GameInteractor/GameInteractor.h"
#include "2s2h/BenPort.h"

/**
 * SET_FLAG
 *
 * Fired when a flag is set in the save context
 */

void Anchor::SendPacket_SetFlag(s16 sceneId, s16 flagType, s16 flag) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = SET_FLAG;
    payload["targetTeamId"] = CVarGetString("gNetwork.Anchor.TeamId", "default");
    payload["addToQueue"] = true;
    payload["sceneId"] = sceneId;
    payload["flagType"] = flagType;
    payload["flag"] = flag;

    QueueOutgoingPacket(payload);
}

extern "C" {
#include "variables.h"
#include "functions.h"
#include "overlays/actors/ovl_En_Si/z_en_si.h"
#include "overlays/actors/ovl_En_Sw/z_en_sw.h"
}

void Anchor::ReconcileCurrentSceneFlagActors() {
    if (gPlayState == nullptr) {
        return;
    }

    // Remove live Gold Skulltula tokens whose treasure/chest flag is already set
    Actor* itemAction = gPlayState->actorCtx.actorLists[ACTORCAT_ITEMACTION].first;
    while (itemAction != nullptr) {
        Actor* next = itemAction->next;
        if (itemAction->update != nullptr) {
            if (itemAction->id == ACTOR_EN_SI) {
                s32 chestFlag = ENSI_GET_CHEST_FLAG(itemAction);
                if (chestFlag >= 0 && chestFlag < 0x20 && Flags_GetTreasure(gPlayState, chestFlag)) {
                    Actor_Kill(itemAction);
                }
            } else if (itemAction->id == ACTOR_EN_ELFORG) {
                u16 fairyFlag = static_cast<u16>((itemAction->params & 0xFE00) >> 9);
                if (Flags_GetCollectible(gPlayState, fairyFlag)) {
                    Actor_Kill(itemAction);
                }
            }
        }
        itemAction = next;
    }

    // Remove live Gold Skulltulas (both wall/ceiling NPC and fallen ENEMY) whose chest flag is already set
    s32 categories[2] = { ACTORCAT_ENEMY, ACTORCAT_NPC };
    for (s32 cat : categories) {
        Actor* sw = gPlayState->actorCtx.actorLists[cat].first;
        while (sw != nullptr) {
            Actor* next = sw->next;
            if (sw->update != nullptr && sw->id == ACTOR_EN_SW && ENSW_GET_3(sw) != 0) {
                s32 chestFlag = ENSW_GET_3FC(sw);
                if (chestFlag >= 0 && chestFlag < 0x20 && Flags_GetTreasure(gPlayState, chestFlag)) {
                    Actor_Kill(sw);
                }
            }
            sw = next;
        }
    }

    // Remove live freestanding collectibles (heart piece, small key, rupee) whose collectible flag is already set
    Actor* misc = gPlayState->actorCtx.actorLists[ACTORCAT_MISC].first;
    while (misc != nullptr) {
        Actor* next = misc->next;
        if (misc->update != nullptr && misc->id == ACTOR_EN_ITEM00) {
            EnItem00* item00 = reinterpret_cast<EnItem00*>(misc);
            if (item00->collectibleFlag >= 0 && Flags_GetCollectible(gPlayState, item00->collectibleFlag)) {
                Actor_Kill(misc);
            }
        }
        misc = next;
    }
}

void Anchor::HandlePacket_SetFlag(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags) {
        return;
    }

    s16 sceneId = payload["sceneId"].get<s16>();
    s16 flagType = payload["flagType"].get<s16>();
    u16 flag = static_cast<u16>(payload["flag"].get<s16>());

    isApplyingRemoteFlag = true;

    if (sceneId == SCENE_MAX) {
        switch (static_cast<FlagType>(flagType)) {
            case FLAG_WEEK_EVENT_REG:
                Flags_SetWeekEventReg(flag);
                break;
            case FLAG_WEEK_EVENT_REG_HORSE_RACE:
                Flags_SetWeekEventRegHorseRace(flag);
                break;
            case FLAG_EVENT_INF:
                Flags_SetEventInf(flag);
                break;
            case FLAG_RANDO_INF:
                Flags_SetRandoInf(static_cast<RandoInf>(flag));
                break;
            default:
                break;
        }
    } else if (sceneId >= 0 && sceneId < ARRAY_COUNT(gSaveContext.cycleSceneFlags)) {
        s16 origSceneId = Play_GetOriginalSceneId(sceneId);
        if (origSceneId < 0 || origSceneId >= ARRAY_COUNT(gSaveContext.cycleSceneFlags)) {
            origSceneId = sceneId;
        }
        u32 bit = 1U << (flag & 0x1F);
        bool inCurrentScene =
            (gPlayState != nullptr) &&
            (Play_GetOriginalSceneId(gPlayState->sceneId) == origSceneId || gPlayState->sceneId == sceneId);

        switch (static_cast<FlagType>(flagType)) {
            case FLAG_CYCL_SCENE_CHEST:
                gSaveContext.cycleSceneFlags[origSceneId].chest |= bit;
                if (sceneId != origSceneId) {
                    gSaveContext.cycleSceneFlags[sceneId].chest |= bit;
                }
                if (inCurrentScene) {
                    gPlayState->actorCtx.sceneFlags.chest |= bit;
                    ReconcileCurrentSceneFlagActors();
                }
                break;
            case FLAG_CYCL_SCENE_SWITCH: {
                u32 wordIdx = (flag & ~0x1F) >> 5;
                if (wordIdx == 0) {
                    gSaveContext.cycleSceneFlags[origSceneId].switch0 |= bit;
                    if (sceneId != origSceneId) {
                        gSaveContext.cycleSceneFlags[sceneId].switch0 |= bit;
                    }
                } else if (wordIdx == 1) {
                    gSaveContext.cycleSceneFlags[origSceneId].switch1 |= bit;
                    if (sceneId != origSceneId) {
                        gSaveContext.cycleSceneFlags[sceneId].switch1 |= bit;
                    }
                }
                if (inCurrentScene && wordIdx < ARRAY_COUNT(gPlayState->actorCtx.sceneFlags.switches)) {
                    gPlayState->actorCtx.sceneFlags.switches[wordIdx] |= bit;
                }
                break;
            }
            case FLAG_CYCL_SCENE_CLEARED_ROOM:
                gSaveContext.cycleSceneFlags[origSceneId].clearedRoom |= bit;
                if (sceneId != origSceneId) {
                    gSaveContext.cycleSceneFlags[sceneId].clearedRoom |= bit;
                }
                if (inCurrentScene) {
                    gPlayState->actorCtx.sceneFlags.clearedRoom |= bit;
                }
                break;
            case FLAG_CYCL_SCENE_COLLECTIBLE: {
                gSaveContext.cycleSceneFlags[origSceneId].collectible |= bit;
                if (sceneId != origSceneId) {
                    gSaveContext.cycleSceneFlags[sceneId].collectible |= bit;
                }
                u32 wordIdx = (flag & ~0x1F) >> 5;
                if (inCurrentScene && wordIdx < ARRAY_COUNT(gPlayState->actorCtx.sceneFlags.collectible)) {
                    gPlayState->actorCtx.sceneFlags.collectible[wordIdx] |= bit;
                    ReconcileCurrentSceneFlagActors();
                }
                break;
            }
            default:
                break;
        }
    }

    isApplyingRemoteFlag = false;
}
