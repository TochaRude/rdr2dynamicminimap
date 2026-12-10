#pragma once

#include "../sdk/nativeCaller.h"
#include "../sdk/types.h"

namespace RdrNatives
{
constexpr uint32_t INPUT_REVEAL_HUD = 0xCF8A4ECAu;
constexpr uint32_t INPUT_SELECT_RADAR_MODE = 0x0F39B3D4u;
constexpr uint32_t INPUT_OPEN_WHEEL_MENU = 0xAC4BD4F1u;
constexpr uint32_t INPUT_WHISTLE = 0x24978A28u;
constexpr uint32_t INPUT_WHISTLE_HORSEBACK = 0xE7EB9185u;

namespace PLAYER
{
inline Player PlayerId() { return Invoke<Player>(0x217E9DC48139933DULL); }
inline Ped PlayerPedId() { return Invoke<Ped>(0x096275889B8E0EE0ULL); }
inline bool IsPlayerControlOn(Player player) { return Invoke<bool>(0x7964097FCE4C244BULL, player); }
inline bool IsPlayerFreeAiming(Player player) { return Invoke<bool>(0x936F967D4BE1CE9DULL, player); }
inline bool IsPlayerTargettingAnything(Player player) { return Invoke<bool>(0x4605C66E0F935F83ULL, player); }
inline int GetPlayerWantedLevel(Player player) { return Invoke<int>(0xABC532F9098BFD9DULL, player); }
inline bool IsSpecialAbilityActive(Player player) { return Invoke<bool>(0xB16223CB7DA965F0ULL, player); }
inline bool IsSecondarySpecialAbilityActive(Player player) { return Invoke<bool>(0x45AB66D02B601FA7ULL, player); }
inline Ped GetMountOwnedByPlayer(Player player) { return Invoke<Ped>(0xF49F14462F0AE27CULL, player); }
} // namespace PLAYER

namespace ENTITY
{
inline bool DoesEntityExist(Entity entity) { return Invoke<bool>(0xD42BD6EB2E0F1677ULL, entity); }
inline bool IsEntityDead(Entity entity) { return Invoke<bool>(0x7D5B1F88E7504BBAULL, entity); }
inline int GetEntityHealth(Entity entity) { return Invoke<int>(0x82368787EA73C0F7ULL, entity); }
inline float GetEntitySpeed(Entity entity) { return Invoke<float>(0xFB6BA510A533DF81ULL, entity); }
inline ScrVector3 GetEntityCoords(Entity entity, bool alive, bool realCoords)
{
    return Invoke<ScrVector3>(0xA86D5F069399F44DULL, entity, alive, realCoords);
}
inline ScrVector3 GetEntityForwardVector(Entity entity) { return Invoke<ScrVector3>(0x2412D9C05BB09B97ULL, entity); }
inline Hash GetEntityModel(Entity entity) { return Invoke<Hash>(0xDA76A9F39210D365ULL, entity); }
} // namespace ENTITY

namespace PED
{
inline bool IsPedHuman(Ped ped) { return Invoke<bool>(0xB980061DA992779DULL, ped); }
inline bool IsPedAPlayer(Ped ped) { return Invoke<bool>(0x12534C348C6CB68BULL, ped); }
inline bool IsThisModelAHorse(Hash modelHash) { return Invoke<bool>(0x772A1969F649E902ULL, modelHash); }
inline int GetRelationshipBetweenPeds(Ped ped1, Ped ped2) { return Invoke<int>(0xEBA5AD3A0EAF7121ULL, ped1, ped2); }
inline Ped GetLastMount(Ped ped) { return Invoke<Ped>(0x4C8B59171957BCF7ULL, ped); }
inline Entity GetPedSourceOfDeath(Ped ped) { return Invoke<Entity>(0x93C8B64DEB84728CULL, ped); }
inline Vehicle GetVehiclePedIsIn(Ped ped, bool includeLastVehicle) { return Invoke<Vehicle>(0x9A9112A0FE9A4713ULL, ped, includeLastVehicle); }
inline bool IsPedInCombat(Ped ped, Ped target) { return Invoke<bool>(0x4859F1FC66A6278EULL, ped, target); }
inline bool IsPedFleeing(Ped ped) { return Invoke<bool>(0xBBCCE00B381F8482ULL, ped); }
inline bool IsPedRespondingToThreat(Ped ped) { return Invoke<bool>(0x77525BBF433F2CD6ULL, ped); }
inline bool IsPedInMeleeCombat(Ped ped) { return Invoke<bool>(0x4E209B2C1EAD5159ULL, ped); }
inline bool IsPedShooting(Ped ped) { return Invoke<bool>(0x34616828CD07F1A1ULL, ped); }
inline bool IsPedSprinting(Ped ped) { return Invoke<bool>(0x57E457CD2C0FC168ULL, ped); }
inline bool IsPedRagdoll(Ped ped) { return Invoke<bool>(0x47E4E977581C5B55ULL, ped); }
inline bool IsPedBeingJacked(Ped ped) { return Invoke<bool>(0x9A497FE2DF198913ULL, ped); }
inline bool IsPedOnMount(Ped ped) { return Invoke<bool>(0x460BC76A0E10655EULL, ped); }
inline Ped GetMount(Ped ped) { return Invoke<Ped>(0xE7E11B8DCBED1058ULL, ped); }
inline bool IsPedInAnyVehicle(Ped ped, bool atGetIn) { return Invoke<bool>(0x997ABD671D25CA0BULL, ped, atGetIn); }
inline float GetPedStamina(Ped ped) { return Invoke<float>(0x775A1CA7893AA8B5ULL, ped); }
inline float GetPedMaxStamina(Ped ped) { return Invoke<float>(0xCB42AFE2B613EE55ULL, ped); }
} // namespace PED

namespace ATTRIBUTE
{
// coreIndex: 0 = Health, 1 = Stamina, 2 = Dead Eye
inline int GetAttributeCoreValue(Ped ped, int coreIndex) { return Invoke<int>(0x36731AC041289BB1ULL, ped, coreIndex); }
} // namespace ATTRIBUTE

namespace WEAPON
{
inline bool IsPedArmed(Ped ped, int flags)
{
    return Invoke<bool>(0xCB690F680A3EA971ULL, ped, flags);
}

inline bool GetCurrentPedWeapon(Ped ped, Hash* weaponHash, bool p2, int attachPoint, bool p4)
{
    return Invoke<bool>(0x3A87E44BB9A01D54ULL, ped, weaponHash, p2, attachPoint, p4);
}
} // namespace WEAPON

namespace MAP
{
inline void DisplayRadar(bool toggle) { Invoke<void>(0x1B3DA717B9AFF828ULL, toggle); }
inline bool IsRadarHidden() { return Invoke<bool>(0x1B82FD5FFA4D666EULL); }
inline void SetRadarZoom(int zoomLevel) { Invoke<void>(0xCAF6489DA2C8DD9EULL, zoomLevel); }
inline bool IsWaypointActive() { return Invoke<bool>(0x202B1BBFC6AB5EE4ULL); }
inline ScrVector3 GetWaypointCoords() { return Invoke<ScrVector3>(0x29B30D07C3F7873BULL); }
inline Blip GetBlipFromEntity(Entity entity) { return Invoke<Blip>(0x6D2C41A8BD6D6FD0ULL, entity); }
inline bool DoesBlipExist(Blip blip) { return Invoke<bool>(0xCD82FA174080B3B1ULL, blip); }
} // namespace MAP

namespace HUD
{
inline bool IsPauseMenuActive() { return Invoke<bool>(0x535384D6067BA42EULL); }
} // namespace HUD

namespace CAM
{
inline bool IsGameplayCamRendering() { return Invoke<bool>(0x8660EA714834E412ULL); }
inline bool IsCinematicCamRendering() { return Invoke<bool>(0xBF7C780731AADBF8ULL); }
inline bool IsScreenFadedOut() { return Invoke<bool>(0xF5472C80DF2FF847ULL); }
} // namespace CAM

namespace PAD
{
inline bool IsControlPressed(int inputGroup, uint32_t control) { return Invoke<bool>(0xF3A21BCD95725A4AULL, inputGroup, control); }
inline bool IsDisabledControlPressed(int inputGroup, uint32_t control) { return Invoke<bool>(0xE2587F8CBBD87B1DULL, inputGroup, control); }
} // namespace PAD

namespace MISC
{
inline bool GetMissionFlag() { return Invoke<bool>(0xB15CD1CF58771DE1ULL); }
} // namespace MISC

namespace PATHFIND
{
inline bool GetGpsBlipRouteFound() { return Invoke<bool>(0x869DAACBBE9FA006ULL); }
inline int GetGpsBlipRouteLength() { return Invoke<int>(0xBBB45C3CF5C8AA85ULL); }
inline bool GetNthClosestVehicleNodeWithHeading(
    float x, float y, float z, int nthClosest,
    ScrOutVector3* outPosition, float* outHeading, int* outNumLanes,
    int nodeFlags, float zMeasureMult, float zTolerance)
{
    return Invoke<bool>(
        0x591B40D4390DB54AULL,
        x, y, z, nthClosest, outPosition, outHeading, outNumLanes,
        nodeFlags, zMeasureMult, zTolerance);
}
} // namespace PATHFIND

namespace UILOG
{
inline const char* GetCachedObjective() { return Invoke<const char*>(0x15A4461BEB788096ULL); }
} // namespace UILOG

namespace UIAPPS
{
inline bool IsUiappRunningByHash(Hash appNameHash) { return Invoke<bool>(0x4E511D093A86AD49ULL, appNameHash); }
} // namespace UIAPPS
} // namespace RdrNatives
