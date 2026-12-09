#include "2s2h/Network/Anchor/Anchor.h"
#include "2s2h/Network/Anchor/JsonConversions.hpp"
#include <nlohmann/json.hpp>
#include <libultraship/libultraship.h>
#include <set>
#include <map>
#include <tuple>
#include <unordered_set>
#include <cmath>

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
#include "overlays/actors/ovl_Bg_F40_Switch/z_bg_f40_switch.h"
#include "overlays/actors/ovl_Bg_Ikana_Dharma/z_bg_ikana_dharma.h"
#include "overlays/actors/ovl_Bg_Ikana_Mirror/z_bg_ikana_mirror.h"
#include "overlays/actors/ovl_Boss_06/z_boss_06.h"
#include "overlays/actors/ovl_Boss_Hakugin/z_boss_hakugin.h"
#include "overlays/actors/ovl_Boss_03/z_boss_03.h"
#include "overlays/actors/ovl_TG_Sw/z_tg_sw.h"
#include "overlays/actors/ovl_Obj_Kibako2/z_obj_kibako2.h"
#include "overlays/actors/ovl_Obj_Taru/z_obj_taru.h"
#include "overlays/actors/ovl_Obj_Tsubo/z_obj_tsubo.h"
#include "overlays/actors/ovl_Bg_Kin2_Picture/z_bg_kin2_picture.h"
#include "overlays/actors/ovl_Bg_Kin2_Shelf/z_bg_kin2_shelf.h"
#include "overlays/actors/ovl_Bg_Kin2_Fence/z_bg_kin2_fence.h"
#include "overlays/actors/ovl_Obj_Spidertent/z_obj_spidertent.h"
#include "overlays/actors/ovl_Bg_Spdweb/z_bg_spdweb.h"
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
static std::map<const Actor*, bool> sF40SwitchLocalPressed;
using F40SwitchKey = std::tuple<s16, s32, s32, s32>;
static std::map<F40SwitchKey, std::unordered_set<uint32_t>> sF40SwitchRemotePressers;
static std::set<const Actor*> sIkanaDharmaTriggered;
struct IkanaMirrorSyncState {
    s16 lastCharge = 0;
    s8 lastEmitting = 0;
};
static std::map<const Actor*, IkanaMirrorSyncState> sIkanaMirrorState;
static std::set<const Actor*> sBoss06CurtainBurned;
static std::set<const Actor*> sBossHakuginUnfrozen;
static std::map<const Actor*, u8> sBoss03LastStunSeq;
static std::set<const Actor*> sContainerBreakSent;
static std::set<const Actor*> sKin2PictureTriggered;
static std::map<const Actor*, Vec3f> sKin2ShelfLastPos;
static std::map<const Actor*, u8> sKin2FenceLastHitSeq;
static std::set<uint32_t> sKin2FenceOrderSentToClients;
static std::set<const Actor*> sSpiderwebBurned;

static F40SwitchKey MakeF40SwitchKey(s16 sceneId, const Vec3f& homePos) {
    return std::make_tuple(sceneId, static_cast<s32>(std::lround(homePos.x)), static_cast<s32>(std::lround(homePos.y)),
                           static_cast<s32>(std::lround(homePos.z)));
}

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
    sF40SwitchLocalPressed.clear();
    sF40SwitchRemotePressers.clear();
    sIkanaDharmaTriggered.clear();
    sIkanaMirrorState.clear();
    sBoss06CurtainBurned.clear();
    sBossHakuginUnfrozen.clear();
    sBoss03LastStunSeq.clear();
    sContainerBreakSent.clear();
    sKin2PictureTriggered.clear();
    sKin2ShelfLastPos.clear();
    sKin2FenceLastHitSeq.clear();
    sKin2FenceOrderSentToClients.clear();
    sSpiderwebBurned.clear();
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

void Anchor::OnF40SwitchActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_F40_SWITCH) {
        return;
    }

    BgF40Switch* sw = reinterpret_cast<BgF40Switch*>(actor);
    bool localPressed = DynaPolyActor_IsSwitchPressed(&sw->dyna) != 0;

    auto it = sF40SwitchLocalPressed.find(actor);
    if (it == sF40SwitchLocalPressed.end()) {
        sF40SwitchLocalPressed[actor] = localPressed;
        if (localPressed) {
            SendPacket_F40SwitchSync(actor, true);
        }
    } else if (it->second != localPressed) {
        it->second = localPressed;
        SendPacket_F40SwitchSync(actor, localPressed);
    }

    F40SwitchKey key = MakeF40SwitchKey(gPlayState->sceneId, actor->home.pos);
    auto pressIt = sF40SwitchRemotePressers.find(key);
    if (pressIt != sF40SwitchRemotePressers.end()) {
        for (auto cidIt = pressIt->second.begin(); cidIt != pressIt->second.end();) {
            auto clientIt = clients.find(*cidIt);
            if (clientIt == clients.end() || !clientIt->second.online || !clientIt->second.isSaveLoaded ||
                clientIt->second.sceneId != gPlayState->sceneId) {
                cidIt = pressIt->second.erase(cidIt);
            } else {
                ++cidIt;
            }
        }
        sw->remotePressed = pressIt->second.empty() ? 0 : 1;
    } else {
        sw->remotePressed = 0;
    }
}

void Anchor::SendPacket_F40SwitchSync(Actor* actor, bool pressed) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = F40_SWITCH_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;
    payload["pressed"] = pressed;
    payload["clientId"] = ownClientId;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_F40SwitchSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    bool pressed = payload.value("pressed", false);
    uint32_t clientId = payload.value("clientId", static_cast<uint32_t>(0));
    if (clientId == 0 || clientId == ownClientId) {
        return;
    }

    F40SwitchKey key = MakeF40SwitchKey(sceneId, homePos);
    auto& pressers = sF40SwitchRemotePressers[key];
    if (pressed) {
        pressers.insert(clientId);
    } else {
        pressers.erase(clientId);
    }

    Actor* actor = FindPropByHomePos(ACTORCAT_SWITCH, ACTOR_BG_F40_SWITCH, homePos);
    if (actor != nullptr) {
        BgF40Switch* sw = reinterpret_cast<BgF40Switch*>(actor);
        sw->remotePressed = pressers.empty() ? 0 : 1;
    }
}

void Anchor::OnIkanaDharmaActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_IKANA_DHARMA) {
        return;
    }

    BgIkanaDharma* dharma = reinterpret_cast<BgIkanaDharma*>(actor);
    if (dharma->remoteBreak == 0 && (actor->speed > 0.0f || actor->scale.y < 0.099f) &&
        sIkanaDharmaTriggered.insert(actor).second) {
        SendPacket_IkanaDharmaSync(actor);
    }
}

void Anchor::SendPacket_IkanaDharmaSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = IKANA_DHARMA_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IkanaDharmaSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_BG_IKANA_DHARMA, homePos);
    if (actor != nullptr) {
        BgIkanaDharma* dharma = reinterpret_cast<BgIkanaDharma*>(actor);
        sIkanaDharmaTriggered.insert(actor);
        dharma->remoteBreak = 1;
    }
}

void Anchor::OnIkanaMirrorActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_IKANA_MIRROR) {
        return;
    }

    BgIkanaMirror* mirror = reinterpret_cast<BgIkanaMirror*>(actor);
    auto& prev = sIkanaMirrorState[actor];
    bool justStartedCharging = (prev.lastCharge == 0 && mirror->lightRayCharge > 0);
    bool justStartedEmitting = (prev.lastEmitting == 0 && mirror->isEmittingLight > 0);

    if (justStartedCharging || justStartedEmitting) {
        SendPacket_IkanaMirrorSync(actor, mirror->lightRayCharge, mirror->isEmittingLight > 0);
    }

    prev.lastCharge = mirror->lightRayCharge;
    prev.lastEmitting = mirror->isEmittingLight;
}

void Anchor::SendPacket_IkanaMirrorSync(Actor* actor, s16 charge, bool emitting) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = IKANA_MIRROR_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;
    payload["charge"] = charge;
    payload["emitting"] = emitting;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_IkanaMirrorSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    s16 charge = payload.value("charge", static_cast<s16>(0));
    bool emitting = payload.value("emitting", false);

    Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_BG_IKANA_MIRROR, homePos);
    if (actor != nullptr) {
        BgIkanaMirror* mirror = reinterpret_cast<BgIkanaMirror*>(actor);
        if (charge > mirror->lightRayCharge) {
            mirror->lightRayCharge = charge;
        }
        if (emitting && mirror->isEmittingLight == 0) {
            mirror->isEmittingLight = 1;
        }
        sIkanaMirrorState[actor].lastCharge = mirror->lightRayCharge;
        sIkanaMirrorState[actor].lastEmitting = mirror->isEmittingLight;
    }
}

void Anchor::OnBoss06ActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BOSS_06) {
        return;
    }

    Boss06* boss06 = reinterpret_cast<Boss06*>(actor);
    if (boss06->remoteBurn == 0 && (boss06->csState > 0 || (boss06->drawFlags == 2)) &&
        sBoss06CurtainBurned.insert(actor).second) {
        SendPacket_Boss06CurtainSync(actor);
    }
}

void Anchor::SendPacket_Boss06CurtainSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BOSS06_CURTAIN_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["pr"] = actor->params;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_Boss06CurtainSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s16 params = payload.value("pr", static_cast<s16>(0));
    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BOSS].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_BOSS_06 && actor->params == params) {
            Boss06* boss06 = reinterpret_cast<Boss06*>(actor);
            sBoss06CurtainBurned.insert(actor);
            if (boss06->csState == 0 && boss06->drawFlags != 2) {
                boss06->remoteBurn = 1;
            }
            break;
        }
        actor = actor->next;
    }
}

void Anchor::OnBossHakuginActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BOSS_HAKUGIN) {
        return;
    }

    BossHakugin* goht = reinterpret_cast<BossHakugin*>(actor);
    if (goht->remoteUnfreeze == 0 && goht->isUnfrozen != 0 && sBossHakuginUnfrozen.insert(actor).second) {
        SendPacket_BossHakuginUnfreezeSync(actor);
    }
}

void Anchor::SendPacket_BossHakuginUnfreezeSync(Actor* actor) {
    if (!IsSaveLoaded() || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BOSS_HAKUGIN_UNFREEZE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_BossHakuginUnfreezeSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BOSS].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_BOSS_HAKUGIN) {
            BossHakugin* goht = reinterpret_cast<BossHakugin*>(actor);
            sBossHakuginUnfrozen.insert(actor);
            if (goht->isUnfrozen == 0) {
                goht->remoteUnfreeze = 1;
            }
            break;
        }
        actor = actor->next;
    }
}

void Anchor::OnBoss03ActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || gPlayState == nullptr || actor == nullptr || actor->id != ACTOR_BOSS_03 ||
        actor->params == GYORG_PARAM_SEAWEED) {
        return;
    }

    Boss03* gyorg = reinterpret_cast<Boss03*>(actor);
    u8& lastSeq = sBoss03LastStunSeq[actor];
    if (gyorg->localStunSeq != lastSeq) {
        lastSeq = gyorg->localStunSeq;
        SendPacket_Boss03StunSync(actor);
    }
}

void Anchor::SendPacket_Boss03StunSync(Actor* actor) {
    if (!IsSaveLoaded() || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = BOSS03_STUN_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_Boss03StunSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_BOSS].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_BOSS_03 && actor->params != GYORG_PARAM_SEAWEED) {
            Boss03* gyorg = reinterpret_cast<Boss03*>(actor);
            gyorg->remoteStun = 1;
            break;
        }
        actor = actor->next;
    }
}

void Anchor::OnTgSwActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_TG_SW) {
        return;
    }

    TGSw* tgSw = reinterpret_cast<TGSw*>(actor);
    if (tgSw->remoteTrigger == 0) {
        SendPacket_TgSwSync(actor);
    }
}

void Anchor::SendPacket_TgSwSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = TG_SW_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;
    payload["pr"] = actor->params;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_TgSwSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    s16 params = payload.value("pr", static_cast<s16>(0));

    Actor* actor = gPlayState->actorCtx.actorLists[ACTORCAT_PROP].first;
    while (actor != nullptr) {
        if (actor->update != nullptr && actor->id == ACTOR_TG_SW && actor->params == params) {
            f32 dx = actor->home.pos.x - homePos.x;
            f32 dy = actor->home.pos.y - homePos.y;
            f32 dz = actor->home.pos.z - homePos.z;
            if (((dx * dx) + (dy * dy) + (dz * dz)) < (25.0f * 25.0f)) {
                reinterpret_cast<TGSw*>(actor)->remoteTrigger = 1;
                return;
            }
        }
        actor = actor->next;
    }
}

void Anchor::OnContainerActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    if (actor->id == ACTOR_OBJ_KIBAKO2) {
        ObjKibako2* crate = reinterpret_cast<ObjKibako2*>(actor);
        if (crate->remoteBreak == 0 && actor->draw == nullptr && sContainerBreakSent.insert(actor).second) {
            SendPacket_ContainerBreakSync(actor);
        }
    } else if (actor->id == ACTOR_OBJ_TARU) {
        ObjTaru* barrel = reinterpret_cast<ObjTaru*>(actor);
        if (!OBJ_TARU_GET_80(actor) && barrel->remoteBreak == 0 && actor->draw == nullptr &&
            sContainerBreakSent.insert(actor).second) {
            SendPacket_ContainerBreakSync(actor);
        }
    } else if (actor->id == ACTOR_OBJ_TSUBO) {
        ObjTsubo* pot = reinterpret_cast<ObjTsubo*>(actor);
        if (pot->remoteBreak == 0 && pot->specialTriggered != 0 && sContainerBreakSent.insert(actor).second) {
            SendPacket_ContainerBreakSync(actor);
        }
    }
}

void Anchor::OnContainerActorKill(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    if (actor->id != ACTOR_OBJ_KIBAKO2 && actor->id != ACTOR_OBJ_TARU && actor->id != ACTOR_OBJ_TSUBO) {
        return;
    }

    if (sContainerBreakSent.erase(actor) > 0) {
        return;
    }

    if (actor->id == ACTOR_OBJ_KIBAKO2) {
        if (reinterpret_cast<ObjKibako2*>(actor)->remoteBreak == 0) {
            SendPacket_ContainerBreakSync(actor);
        }
    } else if (actor->id == ACTOR_OBJ_TARU) {
        if (!OBJ_TARU_GET_80(actor) && reinterpret_cast<ObjTaru*>(actor)->remoteBreak == 0) {
            SendPacket_ContainerBreakSync(actor);
        }
    } else if (actor->id == ACTOR_OBJ_TSUBO) {
        ObjTsubo* pot = reinterpret_cast<ObjTsubo*>(actor);
        if (pot->remoteBreak == 0 && (pot->specialTriggered != 0 || OBJ_TSUBO_ZROT(actor) == 1 || OBJ_TSUBO_ZROT(actor) == 2)) {
            SendPacket_ContainerBreakSync(actor);
        }
    }
}

void Anchor::SendPacket_ContainerBreakSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = CONTAINER_BREAK_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["id"] = actor->id;
    payload["home"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_ContainerBreakSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s16 actorId = payload.value("id", static_cast<s16>(0));
    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });

    if (actorId == ACTOR_OBJ_KIBAKO2) {
        Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_OBJ_KIBAKO2, homePos);
        if (actor != nullptr) {
            ObjKibako2* crate = reinterpret_cast<ObjKibako2*>(actor);
            if (crate->remoteBreak == 0) {
                crate->remoteBreak = 1;
                sContainerBreakSent.insert(actor);
                actor->home.rot.z = 1;
            }
        }
    } else if (actorId == ACTOR_OBJ_TARU) {
        Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_OBJ_TARU, homePos);
        if (actor != nullptr) {
            ObjTaru* barrel = reinterpret_cast<ObjTaru*>(actor);
            if (barrel->remoteBreak == 0) {
                barrel->remoteBreak = 1;
                sContainerBreakSent.insert(actor);
                actor->home.rot.z = 1;
            }
        }
    } else if (actorId == ACTOR_OBJ_TSUBO) {
        Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_OBJ_TSUBO, homePos);
        if (actor != nullptr) {
            ObjTsubo* pot = reinterpret_cast<ObjTsubo*>(actor);
            if (pot->remoteBreak == 0) {
                pot->remoteBreak = 1;
                sContainerBreakSent.insert(actor);
                pot->unk_19B = 1;
            }
        }
    }
}

void Anchor::OnBgKin2PictureActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_KIN2_PICTURE) {
        return;
    }

    BgKin2Picture* pic = reinterpret_cast<BgKin2Picture*>(actor);
    if (pic->remoteFall == 0 && pic->fallTriggered != 0 && sKin2PictureTriggered.insert(actor).second) {
        SendPacket_Kin2PictureSync(actor);
    }
}

void Anchor::SendPacket_Kin2PictureSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = KIN2_PICTURE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_Kin2PictureSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    Actor* actor = FindPropByHomePos(ACTORCAT_PROP, ACTOR_BG_KIN2_PICTURE, homePos);
    if (actor != nullptr) {
        BgKin2Picture* pic = reinterpret_cast<BgKin2Picture*>(actor);
        if (pic->remoteFall == 0 && pic->fallTriggered == 0) {
            pic->remoteFall = 1;
            sKin2PictureTriggered.insert(actor);
        }
    }
}

void Anchor::OnBgKin2ShelfActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_KIN2_SHELF) {
        return;
    }

    auto it = sKin2ShelfLastPos.find(actor);
    if (it == sKin2ShelfLastPos.end()) {
        sKin2ShelfLastPos[actor] = actor->world.pos;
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
        SendPacket_Kin2ShelfSync(actor);
    }
}

void Anchor::SendPacket_Kin2ShelfSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    BgKin2Shelf* shelf = reinterpret_cast<BgKin2Shelf*>(actor);
    nlohmann::json payload;
    payload["type"] = KIN2_SHELF_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;
    payload["pos"] = actor->world.pos;
    payload["s6"] = shelf->unk_166;
    payload["s7"] = shelf->unk_167;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_Kin2ShelfSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    Vec3f worldPos = payload.value("pos", Vec3f{ 0.0f, 0.0f, 0.0f });
    s8 s6 = payload.value("s6", static_cast<s8>(0));
    s8 s7 = payload.value("s7", static_cast<s8>(0));

    Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_BG_KIN2_SHELF, homePos);
    if (actor != nullptr) {
        BgKin2Shelf* shelf = reinterpret_cast<BgKin2Shelf*>(actor);
        if (fabsf(shelf->dyna.pushForce) < 0.1f) {
            actor->world.pos = worldPos;
            shelf->unk_166 = s6;
            shelf->unk_167 = s7;
            sKin2ShelfLastPos[actor] = worldPos;
        }
    }
}

void Anchor::OnBgKin2FenceActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr ||
        actor->id != ACTOR_BG_KIN2_FENCE) {
        return;
    }

    BgKin2Fence* fence = reinterpret_cast<BgKin2Fence*>(actor);

    // Host proactively ensures every partner in the Spider House has the exact same spiderHouseMaskOrder
    if (IsHost()) {
        for (auto& [clientId, client] : clients) {
            if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
                if (sKin2FenceOrderSentToClients.insert(clientId).second) {
                    SendPacket_Kin2FenceSync(actor, 0, fence->masksHit, -1);
                }
            } else {
                sKin2FenceOrderSentToClients.erase(clientId);
            }
        }
    }

    u8& lastSeq = sKin2FenceLastHitSeq[actor];
    if (fence->hitSeq != lastSeq) {
        lastSeq = fence->hitSeq;
        SendPacket_Kin2FenceSync(actor, 1, fence->masksHit, fence->lastHitMask);
    }
}

void Anchor::SendPacket_Kin2FenceSync(Actor* actor, s8 mode, s8 masksHit, s8 hitMask) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = KIN2_FENCE_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["home"] = actor->home.pos;
    payload["mode"] = mode;
    payload["hits"] = masksHit;
    payload["mask"] = hitMask;
    if (IsHost()) {
        nlohmann::json order = nlohmann::json::array();
        for (int i = 0; i < 6; i++) {
            order.push_back(gSaveContext.save.saveInfo.spiderHouseMaskOrder[i]);
        }
        payload["order"] = std::move(order);
    }

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_Kin2FenceSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    if (!IsHost() && payload.contains("order") && payload["order"].is_array() && payload["order"].size() >= 6) {
        for (int i = 0; i < 6; i++) {
            gSaveContext.save.saveInfo.spiderHouseMaskOrder[i] = payload["order"][i].get<s8>();
        }
    }

    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });
    s8 mode = payload.value("mode", static_cast<s8>(0));
    s8 masksHit = payload.value("hits", static_cast<s8>(0));
    s8 hitMask = payload.value("mask", static_cast<s8>(-1));

    Actor* actor = FindPropByHomePos(ACTORCAT_BG, ACTOR_BG_KIN2_FENCE, homePos);
    if (actor == nullptr) {
        return;
    }

    BgKin2Fence* fence = reinterpret_cast<BgKin2Fence*>(actor);
    if (mode == 0) {
        if (masksHit > fence->masksHit) {
            fence->masksHit = masksHit;
        }
        if (masksHit > 5) {
            fence->remoteOpen = 1;
        }
    } else if (mode == 1) {
        fence->masksHit = masksHit;
        if (masksHit > 0) {
            Audio_PlaySfx(NA_SE_SY_TRE_BOX_APPEAR);
            if (hitMask >= 0 && hitMask < 4) {
                fence->remoteSparkleMask = hitMask;
            }
        } else {
            Audio_PlaySfx(NA_SE_SY_ERROR);
        }
        if (masksHit > 5) {
            fence->remoteOpen = 1;
        }
    }
}

void Anchor::OnSpiderwebActorUpdate(Actor* actor) {
    if (!isConnected || !IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    if (actor->id == ACTOR_OBJ_SPIDERTENT) {
        ObjSpidertent* tent = reinterpret_cast<ObjSpidertent*>(actor);
        if (tent->remoteBurn == 0 && tent->burnTriggered != 0 && sSpiderwebBurned.insert(actor).second) {
            SendPacket_SpiderwebSync(actor);
        }
    } else if (actor->id == ACTOR_BG_SPDWEB) {
        BgSpdweb* web = reinterpret_cast<BgSpdweb*>(actor);
        if (web->remoteBurn == 0 && web->burnTriggered != 0 && sSpiderwebBurned.insert(actor).second) {
            SendPacket_SpiderwebSync(actor);
        }
    }
}

void Anchor::SendPacket_SpiderwebSync(Actor* actor) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr || actor == nullptr) {
        return;
    }

    nlohmann::json payload;
    payload["type"] = SPIDERWEB_SYNC;
    payload["quiet"] = true;
    payload["sceneId"] = gPlayState->sceneId;
    payload["id"] = actor->id;
    payload["home"] =
        (actor->id == ACTOR_BG_SPDWEB) ? reinterpret_cast<BgSpdweb*>(actor)->origHomePos : actor->home.pos;

    for (auto& [clientId, client] : clients) {
        if (!client.self && client.online && client.isSaveLoaded && client.sceneId == gPlayState->sceneId) {
            payload["targetClientId"] = clientId;
            QueueOutgoingPacket(payload);
        }
    }
}

void Anchor::HandlePacket_SpiderwebSync(nlohmann::json payload) {
    if (!IsSaveLoaded() || !roomState.syncItemsAndFlags || gPlayState == nullptr) {
        return;
    }

    s16 sceneId = payload.value("sceneId", static_cast<s16>(SCENE_MAX));
    if (sceneId != gPlayState->sceneId) {
        return;
    }

    s16 actorId = payload.value("id", static_cast<s16>(0));
    Vec3f homePos = payload.value("home", Vec3f{ 0.0f, 0.0f, 0.0f });

    Actor* actor = FindPropByHomePos(ACTORCAT_BG, actorId, homePos);
    if (actor == nullptr) {
        return;
    }

    if (actorId == ACTOR_OBJ_SPIDERTENT) {
        ObjSpidertent* tent = reinterpret_cast<ObjSpidertent*>(actor);
        if (tent->remoteBurn == 0 && tent->burnTriggered == 0) {
            tent->remoteBurn = 1;
            sSpiderwebBurned.insert(actor);
        }
    } else if (actorId == ACTOR_BG_SPDWEB) {
        BgSpdweb* web = reinterpret_cast<BgSpdweb*>(actor);
        if (web->remoteBurn == 0 && web->burnTriggered == 0) {
            web->remoteBurn = 1;
            sSpiderwebBurned.insert(actor);
        }
    }
}
