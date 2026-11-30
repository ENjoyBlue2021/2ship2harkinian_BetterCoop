#include "2s2h/Network/Anchor/Anchor.h"
#include "2s2h/Network/Anchor/JsonConversions.hpp"
#include <nlohmann/json.hpp>
#include <libultraship/libultraship.h>
#include <set>

extern "C" {
#include "macros.h"
#include "variables.h"
#include "functions.h"
#include "overlays/actors/ovl_Obj_Comb/z_obj_comb.h"
#include "overlays/actors/ovl_Obj_Ice_Poly/z_obj_ice_poly.h"
#include "overlays/actors/ovl_Obj_Bigicicle/z_obj_bigicicle.h"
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
