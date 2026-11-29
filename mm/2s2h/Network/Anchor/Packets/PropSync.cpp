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
extern PlayState* gPlayState;
}

/**
 * BEEHIVE_SYNC
 *
 * Syncs beehive (ObjComb) drop and instant-break animations between co-op partners
 * in the same scene so fallen/broken beehives and any Gold Skulltula inside match.
 */

namespace {
static std::set<const Actor*> sCombTriggered;
} // namespace

void Anchor::ResetPropSyncState() {
    sCombTriggered.clear();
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

    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_PROP].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_OBJ_COMB) {
            f32 dx = actor->home.pos.x - homePos.x;
            f32 dy = actor->home.pos.y - homePos.y;
            f32 dz = actor->home.pos.z - homePos.z;
            f32 distSq = (dx * dx) + (dy * dy) + (dz * dz);
            if (distSq < (20.0f * 20.0f)) {
                ObjComb* comb = reinterpret_cast<ObjComb*>(actor);
                if (comb->remoteBreakMode == 0) {
                    comb->remoteBreakMode = mode;
                    sCombTriggered.insert(actor);
                }
                break;
            }
        }
        actor = actor->next;
    }
}
