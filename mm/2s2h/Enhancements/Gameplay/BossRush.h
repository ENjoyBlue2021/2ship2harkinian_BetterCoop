#ifndef BOSS_RUSH_H
#define BOSS_RUSH_H

#include <string>

extern "C" {
#include "variables.h"
}

namespace BossRush {

enum class Mode {
    NONE,
    HUB,
    ARENA_BATTLE,
    TEMPLE_BOSS,
};

Mode GetMode();
bool IsInHub();
bool IsInArenaBattle();
bool IsActive();
void SetUnlockAllOverride(bool unlockAll);
void SetReturnLocation(s16 sceneId, Vec3f pos, s16 yaw);

void EnterHub(bool broadcastCoop = true);
void ReturnToTermina(bool broadcastCoop = true);
void StartEncounter(int encounterId, bool broadcastCoop = true);
void HandleCoopWarp(const std::string& action, int encounterId, s16 fromSceneId);

} // namespace BossRush

#endif // BOSS_RUSH_H
