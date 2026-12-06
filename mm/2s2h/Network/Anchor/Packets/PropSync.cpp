#include "2s2h/Network/Anchor/Anchor.h"
#include "2s2h/Network/Anchor/JsonConversions.hpp"
#include <nlohmann/json.hpp>
#include <libultraship/libultraship.h>
#include <set>
#include <map>

extern "C" {
#include "macros.h"
#include "variables.h"
#include "functions.h"
#include "overlays/actors/ovl_Obj_Comb/z_obj_comb.h"
#include "overlays/actors/ovl_Obj_Ice_Poly/z_obj_ice_poly.h"
#include "overlays/actors/ovl_Obj_Bigicicle/z_obj_bigicicle.h"
#include "overlays/actors/ovl_Bg_Dblue_Movebg/z_bg_dblue_movebg.h"
#include "overlays/actors/ovl_Bg_Icicle/z_bg_icicle.h"
#include "overlays/actors/ovl_En_Okuta/z_en_okuta.h"
#include "overlays/actors/ovl_En_Slime/z_en_slime.h"
extern PlayState* gPlayState;
}

/**
 * BEEHIVE_SYNC / ICE_POLY_SYNC / BIGICICLE_SYNC
 *
 * Syncs beehive (ObjComb), meltable ice (ObjIcePoly), and ceiling icicle (ObjBigicicle)
 * animations/destruction between co-op partners in the same scene.
 */

namespace {
static std::set<const Actor*> sCombTriggered;
static std::set<const Actor*> sIcePolyTriggered;
static std::set<const Actor*> sBigicicleTriggered;
static std::set<const Actor*> sDblueSwitchTurning;
static std::map<const Actor*, u8> sBgIcicleSentState;
static std::set<const Actor*> sFrozenEnemies;
static std::map<const Actor*, Vec3f> sIceblockLastPos;
static std::set<const Actor*> sSyncedIcefloes;

static Actor* FindPropByHomePos(s32 category, s16 actorId, const Vec3f& homePos) {
    if (gPlayState == nullptr) {
        return nullptr;
    }
    Actor* actor = gPlayState->actorCtx.actorLists[category].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == actorId) {
            f32 dx = actor->home.pos.x - homePos.x;
            f32 dy = actor->home.pos.y - homePos.y;
            f32 dz = actor->home.pos.z - homePos.z;
            if (((dx * dx) + (dy * dy) + (dz * dz)) < (20.0f * 20.0f)) {
                return actor;
            }
        }
        actor = actor->next;
    }
    return nullptr;
}
} // namespace

void Anchor::ResetPropSyncState() {
    sCombTriggered.clear();
    sIcePolyTriggered.clear();
    sBigicicleTriggered.clear();
    sDblueSwitchTurning.clear();
    sBgIcicleSentState.clear();
    sFrozenEnemies.clear();
    sIceblockLastPos.clear();
    sSyncedIcefloes.clear();
}

void Anchor::OnBeehiveActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_COMB) {
        return;
    }

    ObjComb* comb = reinterpret_cast<ObjComb*>(actor);
    if (comb->remoteBreakMode == 0 && comb->unk_1B2 > 0 && sCombTriggered.insert(actor).second) {
        SendPacket_BeehiveSync(actor, 1);
    }
}

void Anchor::OnBeehiveActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_COMB) {
        return;
    }

    if (sCombTriggered.erase(actor) > 0) {
        return;
    }

    ObjComb* comb = reinterpret_cast<ObjComb*>(actor);
    if (comb->remoteBreakMode == 0) {
        SendPacket_BeehiveSync(actor, 2);
    }
}

void Anchor::SendPacket_BeehiveSync(Actor* actor, s8 mode) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BEEHIVE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["rm"] = actor->room;
    payload["mode"] = mode;
    payload["pos"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_BeehiveSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s8 mode = payload.value("mode", static_cast<s8>(1));
    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });

    Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_OBJ_COMB, homePos);
    if (actor != nullptr) {
        ObjComb* comb = reinterpret_cast<ObjComb*>(actor);
        if (comb->remoteBreakMode == 0) {
            comb->remoteBreakMode = mode;
            sCombTriggered.insert(actor);
        }
    }
}

void Anchor::OnIcePolyActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_ICE_POLY) {
        return;
    }

    ObjIcePoly* icePoly = reinterpret_cast<ObjIcePoly*>(actor);
    if (icePoly->remoteMelt == 0 && icePoly->unk_148 < 255 && sIcePolyTriggered.insert(actor).second) {
        SendPacket_IcePolySync(actor);
    }
}

void Anchor::OnIcePolyActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_ICE_POLY) {
        return;
    }

    if (sIcePolyTriggered.erase(actor) > 0) {
        return;
    }

    ObjIcePoly* icePoly = reinterpret_cast<ObjIcePoly*>(actor);
    if (icePoly->remoteMelt == 0) {
        SendPacket_IcePolySync(actor);
    }
}

void Anchor::SendPacket_IcePolySync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = ICE_POLY_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["pos"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IcePolySync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_ITEMACTION, ACTOR_OBJ_ICE_POLY, homePos);
    if (actor != nullptr) {
        ObjIcePoly* icePoly = reinterpret_cast<ObjIcePoly*>(actor);
        if (icePoly->remoteMelt == 0) {
            icePoly->remoteMelt = 1;
            sIcePolyTriggered.insert(actor);
        }
    }
}

void Anchor::OnBigicicleActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_BIGICICLE) {
        return;
    }

    ObjBigicicle* icicle = reinterpret_cast<ObjBigicicle*>(actor);
    if (icicle->remoteBreak == 0 && icicle->unk_149 >= 2 && sBigicicleTriggered.insert(actor).second) {
        SendPacket_BigicicleSync(actor, 1);
    }
}

void Anchor::OnBigicicleActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_BIGICICLE) {
        return;
    }

    if (sBigicicleTriggered.erase(actor) > 0) {
        return;
    }

    ObjBigicicle* icicle = reinterpret_cast<ObjBigicicle*>(actor);
    if (icicle->remoteBreak == 0) {
        SendPacket_BigicicleSync(actor, 2);
    }
}

void Anchor::SendPacket_BigicicleSync(Actor* actor, s8 mode) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BIGICICLE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["mode"] = mode;
    payload["pos"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_BigicicleSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s8 mode = payload.value("mode", static_cast<s8>(1));
    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_OBJ_BIGICICLE, homePos);
    if (actor != nullptr) {
        ObjBigicicle* icicle = reinterpret_cast<ObjBigicicle*>(actor);
        if (icicle->remoteBreak == 0) {
            icicle->remoteBreak = mode;
            sBigicicleTriggered.insert(actor);
        }
    }
}

void Anchor::OnDblueSwitchActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_DBLUE_MOVEBG) {
        return;
    }

    BgDblueMovebg* movebg = reinterpret_cast<BgDblueMovebg*>(actor);
    if (movebg->unk_160 != 1 && movebg->unk_160 != 7) {
        return;
    }

    if (movebg->unk_17E == 0 && movebg->remotePushDir == 0) {
        sDblueSwitchTurning.erase(actor);
        return;
    }

    if (movebg->remotePushDir == 0 && movebg->unk_17E != 0 && sDblueSwitchTurning.insert(actor).second) {
        SendPacket_DblueSwitchSync(actor, static_cast<s8>(movebg->unk_17E));
    }
}

void Anchor::SendPacket_DblueSwitchSync(Actor* actor, s8 dir) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = DBLUE_SWITCH_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["pos"] = actor->home.pos;
    payload["dir"] = dir;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_DblueSwitchSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s8 dir = payload.value("dir", static_cast<s8>(1));
    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_BG_DBLUE_MOVEBG, homePos);
    if (actor != nullptr) {
        BgDblueMovebg* movebg = reinterpret_cast<BgDblueMovebg*>(actor);
        if ((movebg->unk_160 == 1 || movebg->unk_160 == 7) && movebg->unk_17E == 0 && movebg->remotePushDir == 0) {
            movebg->remotePushDir = (dir >= 0) ? 1 : -1;
            sDblueSwitchTurning.insert(actor);
        }
    }
}

void Anchor::OnBgIcicleActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_ICICLE) {
        return;
    }

    BgIcicle* icicle = reinterpret_cast<BgIcicle*>(actor);
    if (icicle->syncState == 0) {
        sBgIcicleSentState.erase(actor);
        return;
    }

    if (icicle->remoteBreak == 0) {
        u8& sent = sBgIcicleSentState[actor];
        if (icicle->syncState > sent) {
            sent = icicle->syncState;
            SendPacket_BgIcicleSync(actor, static_cast<s8>(icicle->syncState));
        }
    }
}

void Anchor::OnBgIcicleActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_ICICLE) {
        return;
    }

    auto it = sBgIcicleSentState.find(actor);
    u8 prevSent = (it != sBgIcicleSentState.end()) ? it->second : 0;
    sBgIcicleSentState.erase(actor);

    BgIcicle* icicle = reinterpret_cast<BgIcicle*>(actor);
    if (icicle->remoteBreak == 0 && prevSent < 2) {
        SendPacket_BgIcicleSync(actor, 2);
    }
}

void Anchor::SendPacket_BgIcicleSync(Actor* actor, s8 mode) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BG_ICICLE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["mode"] = mode;
    payload["pos"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_BgIcicleSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s8 mode = payload.value("mode", static_cast<s8>(1));
    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_BG_ICICLE, homePos);
    if (actor != nullptr) {
        BgIcicle* icicle = reinterpret_cast<BgIcicle*>(actor);
        if (icicle->remoteBreak < mode) {
            icicle->remoteBreak = mode;
            sBgIcicleSentState[actor] = static_cast<u8>(mode);
        }
    }
}

void Anchor::OnIceFreezeEnemyUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        (actor->id != ACTOR_EN_OKUTA && actor->id != ACTOR_EN_SLIME)) {
        return;
    }

    if (actor->child != nullptr && actor->child->update != nullptr && actor->child->id == ACTOR_OBJ_ICEBLOCK) {
        if (sFrozenEnemies.insert(actor).second) {
            SendPacket_IceFreezeSync(actor);
        }
    } else {
        sFrozenEnemies.erase(actor);
    }
}

void Anchor::SendPacket_IceFreezeSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = ICE_FREEZE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["id"] = actor->id;
    payload["home"] = actor->home.pos;
    payload["pos"] = actor->world.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IceFreezeSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s16 actorId = payload.value("id", static_cast<s16>(0));
    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    Vec3f worldPos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });

    Actor* actor = FindPropByHomePos(ACTORCAT_ENEMY, actorId, homePos);
    if (actor != nullptr) {
        actor->world.pos = worldPos;
        sFrozenEnemies.insert(actor);
        if (actorId == ACTOR_EN_OKUTA) {
            reinterpret_cast<EnOkuta*>(actor)->remoteFreeze = 1;
        } else if (actorId == ACTOR_EN_SLIME) {
            reinterpret_cast<EnSlime*>(actor)->remoteFreeze = 1;
        }
    }
}

void Anchor::OnIceBlockActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_ICEBLOCK || actor->parent == nullptr) {
        return;
    }

    auto it = sIceblockLastPos.find(actor);
    if (it == sIceblockLastPos.end()) {
        sIceblockLastPos[actor] = actor->world.pos;
        return;
    }

    if ((gPlayState->gameplayFrames & 1) != 0) {
        return;
    }

    f32 dx = actor->world.pos.x - it->second.x;
    f32 dy = actor->world.pos.y - it->second.y;
    f32 dz = actor->world.pos.z - it->second.z;
    if (((dx * dx) + (dy * dy) + (dz * dz)) > (2.0f * 2.0f)) {
        it->second = actor->world.pos;
        SendPacket_IceBlockSync(actor, false);
    }
}

void Anchor::OnIceBlockActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_OBJ_ICEBLOCK) {
        return;
    }

    sIceblockLastPos.erase(actor);
    if (actor->parent != nullptr) {
        SendPacket_IceBlockSync(actor, true);
    }
}

void Anchor::SendPacket_IceBlockSync(Actor* actor, bool kill) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->parent == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = ICE_BLOCK_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["parentHome"] = actor->parent->home.pos;
    payload["pos"] = actor->world.pos;
    payload["kill"] = kill;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IceBlockSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f parentHome = payload.value("parentHome", Vec3f{ 0.0f, 0.0f, 0.0f });
    Vec3f worldPos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    bool kill = payload.value("kill", false);

    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BG].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_OBJ_ICEBLOCK && actor->parent != nullptr) {
            f32 dx = actor->parent->home.pos.x - parentHome.x;
            f32 dy = actor->parent->home.pos.y - parentHome.y;
            f32 dz = actor->parent->home.pos.z - parentHome.z;
            if (((dx * dx) + (dy * dy) + (dz * dz)) < (20.0f * 20.0f)) {
                if (kill) {
                    sIceblockLastPos.erase(actor);
                    Actor_Kill(actor);
                } else {
                    DynaPolyActor* dyna = reinterpret_cast<DynaPolyActor*>(actor);
                    if (fabsf(dyna->pushForce) < 0.1f) {
                        actor->world.pos = worldPos;
                        sIceblockLastPos[actor] = worldPos;
                    }
                }
                return;
            }
        }
        actor = actor->next;
    }
}

void Anchor::OnIcefloeActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_ICEFLOE) {
        return;
    }

    if (sSyncedIcefloes.insert(actor).second) {
        SendPacket_IcefloeSync(actor);
    }
}

void Anchor::SendPacket_IcefloeSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = ICEFLOE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["pos"] = actor->home.pos;
    payload["pr"] = actor->params;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IcefloeSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    s16 params = payload.value("pr", static_cast<s16>(300));

    if (FindPropByHomePos(ACTORCAT_BG, ACTOR_BG_ICEFLOE, homePos) != nullptr) {
        return;
    }

    if (Object_GetSlot(&gPlayState->objectCtx, OBJECT_ICEFLOE) >= 0) {
        Actor* spawned = Actor_Spawn(&gPlayState->actorCtx, gPlayState, ACTOR_BG_ICEFLOE, homePos.x, homePos.y,
                                     homePos.z, 0, 0, 0, params);
        if (spawned != nullptr) {
            sSyncedIcefloes.insert(spawned);
        }
    }
}
