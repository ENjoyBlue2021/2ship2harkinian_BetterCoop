#ifndef NETWORK_ANCHOR_H
#define NETWORK_ANCHOR_H
#ifdef __cplusplus

#include "2s2h/Network/Network.h"
#include <libultraship/libultraship.h>
#include "build.h"
#include "2s2h/Rando/Rando.h"
#include "LanHostServer.h"

#include <set>

extern "C" {
#include "variables.h"
#include "z64.h"
}

void DummyPlayer_Init(Actor* actor, PlayState* play);
void DummyPlayer_Update(Actor* actor, PlayState* play);
void DummyPlayer_Draw(Actor* actor, PlayState* play);
void DummyPlayer_Destroy(Actor* actor, PlayState* play);

typedef struct {
    uint32_t clientId;
    std::string name;
    Color_RGB8 color;
    std::string clientVersion;
    std::string teamId;
    bool online;
    bool self;
    uint32_t seed;
    bool isSaveLoaded;
    bool isGameComplete;
    s16 sceneId;
    s32 entrance;

    // Only available in PLAYER_UPDATE packets
    uint8_t transformation;
    PosRot posRot;
    u8 jointTable[159];
    u8 upperJointTable[159];
    uint8_t currentMask;
    uint8_t rightHandType;
    uint8_t leftHandType;
    int8_t currentShield;
    uint8_t sheathType;
    int8_t heldItemAction;
    uint8_t heldItemId;
    int8_t itemAction;
    uint32_t stateFlags1;
    uint32_t stateFlags2;
    uint32_t stateFlags3;
    float unk_B0C;
    int16_t unk_B28;
    int16_t unk_ACC;
    int8_t invincibilityTimer;
    uint8_t meleeWeaponState;
    uint8_t meleeWeaponAnimation;
    float unk_B08;
    int16_t unk_B86_0;
    int16_t unk_B86_1;
    int8_t actionVar1;
    float unk_ABC;
    int16_t unk_B62;
    int16_t unk_AAA;
    int16_t unk_B8E;
    int16_t health;
    int16_t healthCapacity;
    int8_t magic;
    int8_t magicLevel;
    uint8_t doubleDefense;
    uint8_t chateauActive;

    // Ptr to the dummy player
    Player* player;
} AnchorClient;

typedef struct {
    uint32_t ownerClientId;
    u8 pvpMode;           // 0 = off, 1 = on, 2 = on with friendly fire
    u8 showLocationsMode; // 0 = none, 1 = team, 2 = all
    u8 teleportMode;      // 0 = off, 1 = team, 2 = all
    u8 syncItemsAndFlags; // 0 = off, 1 = on
} RoomState;

class Anchor : public Network {
  private:
    bool refreshingActors = false;
    bool shouldRefreshActors = false;
    std::queue<nlohmann::json> incomingPacketQueue;
    std::mutex incomingPacketQueueMutex;
    std::queue<nlohmann::json> outgoingPacketQueue;
    std::mutex outgoingPacketQueueMutex;
    std::queue<nlohmann::json> queuedPacketsFromTeamState;

    nlohmann::json PrepClientState();
    nlohmann::json PrepRoomState();
    void RegisterHooks();
    void RefreshClientActors();
    void HandlePacket_AllClientState(nlohmann::json payload);
    void HandlePacket_DamagePlayer(nlohmann::json payload);
    void HandlePacket_DisableAnchor(nlohmann::json payload);
    void HandlePacket_EnemyDamage(nlohmann::json payload);
    void HandlePacket_EnemyKill(nlohmann::json payload);
    void HandlePacket_EnemyUpdate(nlohmann::json payload);
    void HandlePacket_GameComplete(nlohmann::json payload);
    void HandlePacket_GiveItem(nlohmann::json payload);
    void HandlePacket_HealPlayer(nlohmann::json payload);
    void HandlePacket_PlayerSfx(nlohmann::json payload);
    void HandlePacket_PlayerUpdate(nlohmann::json payload);
    void HandlePacket_RequestTeamState(nlohmann::json payload);
    void HandlePacket_RequestTeleport(nlohmann::json payload);
    void HandlePacket_ServerMessage(nlohmann::json payload);
    void HandlePacket_SetCheckStatus(nlohmann::json payload);
    void HandlePacket_SetFlag(nlohmann::json payload);
    void HandlePacket_SyncProgress(nlohmann::json payload);
    void HandlePacket_SyncTime(nlohmann::json payload);
    void HandlePacket_SyncVanillaItem(nlohmann::json payload);
    void HandlePacket_TeleportTo(nlohmann::json payload);
    void HandlePacket_TorchLit(nlohmann::json payload);
    void HandlePacket_BeehiveSync(nlohmann::json payload);
    void HandlePacket_IcePolySync(nlohmann::json payload);
    void HandlePacket_BigicicleSync(nlohmann::json payload);
    void HandlePacket_DblueSwitchSync(nlohmann::json payload);
    void HandlePacket_BgIcicleSync(nlohmann::json payload);
    void HandlePacket_IceFreezeSync(nlohmann::json payload);
    void HandlePacket_IceBlockSync(nlohmann::json payload);
    void HandlePacket_IcefloeSync(nlohmann::json payload);
    void HandlePacket_F40SwitchSync(nlohmann::json payload);
    void HandlePacket_IkanaDharmaSync(nlohmann::json payload);
    void HandlePacket_IkanaMirrorSync(nlohmann::json payload);
    void HandlePacket_Boss06CurtainSync(nlohmann::json payload);
    void HandlePacket_BossHakuginUnfreezeSync(nlohmann::json payload);
    void HandlePacket_Boss03StunSync(nlohmann::json payload);
    void HandlePacket_TgSwSync(nlohmann::json payload);
    void HandlePacket_ContainerBreakSync(nlohmann::json payload);
    void HandlePacket_Kin2PictureSync(nlohmann::json payload);
    void HandlePacket_Kin2ShelfSync(nlohmann::json payload);
    void HandlePacket_Kin2FenceSync(nlohmann::json payload);
    void HandlePacket_SpiderwebSync(nlohmann::json payload);
    void HandlePacket_BossRushWarp(nlohmann::json payload);
    void HandlePacket_UnsetFlag(nlohmann::json payload);
    void HandlePacket_UpdateClientState(nlohmann::json payload);
    void HandlePacket_UpdateDungeonItems(nlohmann::json payload);
    void HandlePacket_UpdateRoomState(nlohmann::json payload);
    void HandlePacket_UpdateTeamState(nlohmann::json payload);

  public:
    uint32_t ownClientId;
    LanHostServer lanServer;
    bool isApplyingRemoteFlag = false;
    bool isApplyingRemoteItem = false;
    bool awaitingHostState = false;
    bool pendingHostStatePush = false;
    u32 hostStateRequestTimer = 0;
    inline static const std::string clientVersion =
        std::string((char*)gBuildVersion) + " | " + (char*)gGitBranch + " | " + (char*)gGitCommitHash;

    // Packet types //
    inline static const std::string ALL_CLIENT_STATE = "ALL_CLIENT_STATE";
    inline static const std::string DAMAGE_PLAYER = "DAMAGE_PLAYER";
    inline static const std::string DISABLE_ANCHOR = "DISABLE_ANCHOR";
    inline static const std::string ENEMY_DAMAGE = "ENEMY_DAMAGE";
    inline static const std::string ENEMY_KILL = "ENEMY_KILL";
    inline static const std::string ENEMY_UPDATE = "ENEMY_UPDATE";
    inline static const std::string GAME_COMPLETE = "GAME_COMPLETE";
    inline static const std::string GIVE_ITEM = "GIVE_ITEM";
    inline static const std::string HANDSHAKE = "HANDSHAKE";
    inline static const std::string HEAL_PLAYER = "HEAL_PLAYER";
    inline static const std::string PLAYER_SFX = "PLAYER_SFX";
    inline static const std::string PLAYER_UPDATE = "PLAYER_UPDATE";
    inline static const std::string REQUEST_TEAM_STATE = "REQUEST_TEAM_STATE";
    inline static const std::string REQUEST_TELEPORT = "REQUEST_TELEPORT";
    inline static const std::string SERVER_MESSAGE = "SERVER_MESSAGE";
    inline static const std::string SET_CHECK_STATUS = "SET_CHECK_STATUS";
    inline static const std::string SET_FLAG = "SET_FLAG";
    inline static const std::string SYNC_PROGRESS = "SYNC_PROGRESS";
    inline static const std::string SYNC_TIME = "SYNC_TIME";
    inline static const std::string SYNC_VANILLA_ITEM = "SYNC_VANILLA_ITEM";
    inline static const std::string TELEPORT_TO = "TELEPORT_TO";
    inline static const std::string TORCH_LIT = "TORCH_LIT";
    inline static const std::string BEEHIVE_SYNC = "BEEHIVE_SYNC";
    inline static const std::string ICE_POLY_SYNC = "ICE_POLY_SYNC";
    inline static const std::string BIGICICLE_SYNC = "BIGICICLE_SYNC";
    inline static const std::string DBLUE_SWITCH_SYNC = "DBLUE_SWITCH_SYNC";
    inline static const std::string BG_ICICLE_SYNC = "BG_ICICLE_SYNC";
    inline static const std::string ICE_FREEZE_SYNC = "ICE_FREEZE_SYNC";
    inline static const std::string ICE_BLOCK_SYNC = "ICE_BLOCK_SYNC";
    inline static const std::string ICEFLOE_SYNC = "ICEFLOE_SYNC";
    inline static const std::string F40_SWITCH_SYNC = "F40_SWITCH_SYNC";
    inline static const std::string IKANA_DHARMA_SYNC = "IKANA_DHARMA_SYNC";
    inline static const std::string IKANA_MIRROR_SYNC = "IKANA_MIRROR_SYNC";
    inline static const std::string BOSS06_CURTAIN_SYNC = "BOSS06_CURTAIN_SYNC";
    inline static const std::string BOSS_HAKUGIN_UNFREEZE_SYNC = "BOSS_HAKUGIN_UNFREEZE_SYNC";
    inline static const std::string BOSS03_STUN_SYNC = "BOSS03_STUN_SYNC";
    inline static const std::string TG_SW_SYNC = "TG_SW_SYNC";
    inline static const std::string CONTAINER_BREAK_SYNC = "CONTAINER_BREAK_SYNC";
    inline static const std::string KIN2_PICTURE_SYNC = "KIN2_PICTURE_SYNC";
    inline static const std::string KIN2_SHELF_SYNC = "KIN2_SHELF_SYNC";
    inline static const std::string KIN2_FENCE_SYNC = "KIN2_FENCE_SYNC";
    inline static const std::string SPIDERWEB_SYNC = "SPIDERWEB_SYNC";
    inline static const std::string BOSS_RUSH_WARP = "BOSS_RUSH_WARP";
    inline static const std::string UNSET_FLAG = "UNSET_FLAG";
    inline static const std::string UPDATE_CLIENT_STATE = "UPDATE_CLIENT_STATE";
    inline static const std::string UPDATE_DUNGEON_ITEMS = "UPDATE_DUNGEON_ITEMS";
    inline static const std::string UPDATE_ROOM_STATE = "UPDATE_ROOM_STATE";
    inline static const std::string UPDATE_TEAM_STATE = "UPDATE_TEAM_STATE";

    static Anchor* Instance;
    std::map<uint32_t, AnchorClient> clients;
    std::vector<uint32_t> actorIndexToClientId;
    RoomState roomState;

    void Enable();
    void Disable();
    void OnConnected();
    void OnDisconnected();
    void ProcessIncomingPacket(nlohmann::json payload);
    void QueueOutgoingPacket(nlohmann::json payload);
    bool IsSaveLoaded();
    bool CanTeleportTo(uint32_t clientId);
    bool IsHost() const;
    void ResetHostTimeSyncTracker();
    void TickHostTimeSync();
    void ResetEnemySyncState();
    void TickEnemySync();
    void OnEnemyActorUpdate(Actor* actor);
    void OnEnemyActorKill(Actor* actor);
    void ResetDungeonItemSyncTracker();
    void SnapshotDungeonItems();
    void TickDungeonItemSync();
    void ResetProgressSyncTracker();
    void SnapshotProgressState();
    void TickProgressSync();
    void ResetTorchSyncState();
    void OnTorchActorUpdate(Actor* actor);
    void ResetPropSyncState();
    void OnBeehiveActorUpdate(Actor* actor);
    void OnBeehiveActorKill(Actor* actor);
    void OnIcePolyActorUpdate(Actor* actor);
    void OnIcePolyActorKill(Actor* actor);
    void OnBigicicleActorUpdate(Actor* actor);
    void OnBigicicleActorKill(Actor* actor);
    void OnDblueSwitchActorUpdate(Actor* actor);
    void OnBgIcicleActorUpdate(Actor* actor);
    void OnBgIcicleActorKill(Actor* actor);
    void OnIceFreezeEnemyUpdate(Actor* actor);
    void OnIceBlockActorUpdate(Actor* actor);
    void OnIceBlockActorKill(Actor* actor);
    void OnIcefloeActorUpdate(Actor* actor);
    void OnF40SwitchActorUpdate(Actor* actor);
    void OnIkanaDharmaActorUpdate(Actor* actor);
    void OnIkanaMirrorActorUpdate(Actor* actor);
    void OnBoss06ActorUpdate(Actor* actor);
    void OnBossHakuginActorUpdate(Actor* actor);
    void OnBoss03ActorUpdate(Actor* actor);
    void OnTgSwActorKill(Actor* actor);
    void OnContainerActorUpdate(Actor* actor);
    void OnContainerActorKill(Actor* actor);
    void OnBgKin2PictureActorUpdate(Actor* actor);
    void OnBgKin2ShelfActorUpdate(Actor* actor);
    void OnBgKin2FenceActorUpdate(Actor* actor);
    void OnSpiderwebActorUpdate(Actor* actor);
    void ReconcileCurrentSceneFlagActors();

    void SendPacket_ClearTeamState(std::string teamId);
    void SendPacket_DamagePlayer(u32 clientId, u8 damageEffect, u8 damage);
    void SendPacket_EnemyDamage(Actor* actor, u8 newHealth, u8 damage, u8 damageEffect, u16 colorFilterParams,
                                u8 colorFilterTimer);
    void SendPacket_EnemyKill(Actor* actor);
    void SendPacket_EnemyUpdate();
    void SendPacket_GameComplete();
    void SendPacket_GiveItem(u16 modId, s16 getItemId, std::string targetTeamId = "");
    void SendPacket_Handshake();
    void SendPacket_HealPlayer(uint32_t targetClientId);
    void SendPacket_PlayerSfx(u16 sfxId);
    void SendPacket_PlayerUpdate();
    void SendPacket_RequestTeamState();
    void SendPacket_RequestTeleport(u32 clientId);
    void SendPacket_SetCheckStatus(RandoCheckId randoCheckId);
    void SendPacket_SetFlag(s16 sceneId, s16 flagType, s16 flag);
    void SendPacket_SummonPlayer(uint32_t targetClientId);
    void SendPacket_SyncTime();
    void SendPacket_SyncVanillaItem(u8 item);
    void SendPacket_SyncFairyHeal();
    void SendPacket_TeleportTo(u32 clientId);
    void SendPacket_TorchLit(Actor* actor);
    void SendPacket_BeehiveSync(Actor* actor, s8 mode);
    void SendPacket_IcePolySync(Actor* actor);
    void SendPacket_BigicicleSync(Actor* actor, s8 mode);
    void SendPacket_DblueSwitchSync(Actor* actor, s8 dir);
    void SendPacket_BgIcicleSync(Actor* actor, s8 mode);
    void SendPacket_IceFreezeSync(Actor* actor);
    void SendPacket_IceBlockSync(Actor* actor, bool kill);
    void SendPacket_IcefloeSync(Actor* actor);
    void SendPacket_F40SwitchSync(Actor* actor, bool pressed);
    void SendPacket_IkanaDharmaSync(Actor* actor);
    void SendPacket_IkanaMirrorSync(Actor* actor, s16 charge, bool emitting);
    void SendPacket_Boss06CurtainSync(Actor* actor);
    void SendPacket_BossHakuginUnfreezeSync(Actor* actor);
    void SendPacket_Boss03StunSync(Actor* actor);
    void SendPacket_TgSwSync(Actor* actor);
    void SendPacket_ContainerBreakSync(Actor* actor);
    void SendPacket_Kin2PictureSync(Actor* actor);
    void SendPacket_Kin2ShelfSync(Actor* actor);
    void SendPacket_Kin2FenceSync(Actor* actor, s8 mode, s8 masksHit, s8 hitMask);
    void SendPacket_SpiderwebSync(Actor* actor);
    void SendPacket_BossRushWarp(const std::string& action, int encounterId, s16 fromSceneId);
    void SendPacket_UnsetFlag(s16 sceneId, s16 flagType, s16 flag);
    void SendPacket_UpdateClientState();
    void SendPacket_UpdateDungeonItems(u16 mapIndex);
    void SendPacket_UpdateDungeonItemsDelta(u16 mapIndex, u8 itemsAdd, u8 itemsRemove, s8 keysDelta, s8 fairiesDelta);
    void SendPacket_UpdateDungeonItems();
    void SendPacket_UpdateRoomState();
    void SendPacket_UpdateTeamState(std::string targetTeamId = "");
};

typedef enum {
    /* 0 */ DUMMY_PLAYER_HIT_RESPONSE_NONE,
    /* 1 */ DUMMY_PLAYER_HIT_RESPONSE_KNOCKBACK_LARGE,
    /* 2 */ DUMMY_PLAYER_HIT_RESPONSE_KNOCKBACK_SMALL,
    /* 3 */ DUMMY_PLAYER_HIT_RESPONSE_ICE_TRAP,
    /* 4 */ DUMMY_PLAYER_HIT_RESPONSE_ELECTRIC_SHOCK,
    /* 5 */ DUMMY_PLAYER_HIT_RESPONSE_STUN,
    /* 6 */ DUMMY_PLAYER_HIT_RESPONSE_FIRE,
    /* 7 */ DUMMY_PLAYER_HIT_RESPONSE_NORMAL,
} PlayerDamageResponseType;

class AnchorRoomWindow : public Ship::GuiWindow {
  public:
    using GuiWindow::GuiWindow;

    void InitElement() override{};
    void DrawElement() override;
    void Draw() override;
    void UpdateElement() override{};
};

#endif // __cplusplus
#endif // NETWORK_ANCHOR_H
