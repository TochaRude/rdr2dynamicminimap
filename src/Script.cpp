#include "Script.h"

#include "Config.h"
#include "DynamicLogic.h"
#include "Joaat.h"
#include "Natives.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <sstream>
#include <string>
#include <vector>

namespace
{
using WorldGetAllEntitiesFn = int(*)(int* arr, int arrSize);

std::atomic<HMODULE> g_moduleHandle{nullptr};
std::filesystem::path g_moduleDir;
std::atomic<bool> g_toggleModeRequested{false};
std::atomic<bool> g_reloadConfigRequested{false};
std::atomic<uint32_t> g_toggleVk{0x78}; // VK_F9
std::atomic<uint32_t> g_reloadVk{0x79}; // VK_F10

void LogMessage(const ModConfig& cfg, const std::string& msg)
{
    if (!cfg.enableLogging || g_moduleDir.empty())
    {
        return;
    }

    std::ofstream out(g_moduleDir / "DynamicMinimap.log", std::ios::app);
    if (out.is_open())
    {
        out << "[" << GetTickCount64() << "] " << msg << "\n";
    }
}

std::string FormatSnapshotSummary(const GameSnapshot& s)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(2)
        << "combat=" << s.inCombat
        << " melee=" << s.inMeleeCombat
        << " shoot=" << s.isShooting
        << " aim=" << s.isAiming
        << " wanted=" << s.wantedLevel
        << " reveal=" << s.revealHudPressed
        << " wheel=" << s.weaponWheelPressed
        << " deadEye=" << s.inDeadEye
        << " eagleEye=" << s.inEagleEye
        << " sprint=" << s.isSprinting
        << " speed=" << s.movementSpeedMps
        << " mount=" << s.isOnMount
        << " veh=" << s.isInVehicle
        << " armed=" << s.isArmed
        << " w0=0x" << std::hex << s.mainHandWeapon
        << " w1=0x" << s.offHandWeapon << std::dec
        << " hp=" << s.health
        << " cores=(" << s.healthCore << "," << s.staminaCore << "," << s.deadEyeCore << ")"
        << " stam=" << s.staminaRatio
        << " wp=" << s.waypointActive
        << " whistle=" << s.horseWhistlePressed
        << " animalKill=" << s.animalKilled
        << " enemy=" << s.nearbyEnemyDetected
        << " encounter=" << s.randomEncounterDetected
        << " gpsRoute=" << s.gpsRouteActive
        << " junc=" << s.routeJunctionAhead
        << " obj=0x" << std::hex << s.missionObjectiveHash << std::dec;
    return oss.str();
}

std::string FormatThreatDebug(const ThreatDebugInfo& d)
{
    std::ostringstream oss;
    oss << std::fixed << std::setprecision(1)
        << d.rule
        << "(human=" << d.isHuman
        << ",dead=" << d.isDead
        << ",blip=" << d.hasBlip
        << ",combat=" << d.inCombat
        << ",alert=" << d.predatorAlerted
        << ",rel=" << d.relationship
        << ",dist=" << d.distanceM << "m)";
    return oss.str();
}

WorldGetAllEntitiesFn ResolveWorldGetAllPeds() noexcept
{
    HMODULE shMod = GetModuleHandleA("ScriptHookRDR2.dll");
    if (shMod == nullptr)
    {
        return nullptr;
    }
    const FARPROC proc = GetProcAddress(shMod, "?worldGetAllPeds@@YAHPEAHH@Z");
    return reinterpret_cast<WorldGetAllEntitiesFn>(reinterpret_cast<void*>(proc));
}

WorldGetAllEntitiesFn ResolveWorldGetAllVehicles() noexcept
{
    HMODULE shMod = GetModuleHandleA("ScriptHookRDR2.dll");
    if (shMod == nullptr)
    {
        return nullptr;
    }
    const FARPROC proc = GetProcAddress(shMod, "?worldGetAllVehicles@@YAHPEAHH@Z");
    return reinterpret_cast<WorldGetAllEntitiesFn>(reinterpret_cast<void*>(proc));
}

float DistanceBetween(const ScrVector3& a, const ScrVector3& b) noexcept
{
    const float dx = a.x - b.x;
    const float dy = a.y - b.y;
    const float dz = a.z - b.z;
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

struct WorldScanState
{
    AnimalKillTracker animalTracker;
    uint64_t lastScanMs = 0;
    uint64_t lastJunctionScanMs = 0;
    bool cachedNearbyEnemy = false;
    bool cachedRandomEncounter = false;
    bool cachedRouteJunction = false;
    bool loggedPedPoolCap = false;
    ThreatDebugInfo cachedEnemyDebug;
    ThreatDebugInfo cachedEncounterDebug;

    void ClearCachedDetections() noexcept
    {
        lastScanMs = 0;
        lastJunctionScanMs = 0;
        cachedNearbyEnemy = false;
        cachedRandomEncounter = false;
        cachedRouteJunction = false;
        cachedEnemyDebug = ThreatDebugInfo{};
        cachedEncounterDebug = ThreatDebugInfo{};
    }

    void Reset() noexcept
    {
        animalTracker.Reset();
        ClearCachedDetections();
        loggedPedPoolCap = false;
    }
};

void ScanWorldPeds(
    Player player,
    Ped playerPed,
    bool isOnMount,
    bool isInVehicle,
    bool inMission,
    uint64_t nowMs,
    const ModConfig& config,
    WorldGetAllEntitiesFn worldGetAllPedsFn,
    WorldGetAllEntitiesFn worldGetAllVehiclesFn,
    WorldScanState& state,
    bool& outAnimalKilled)
{
    outAnimalKilled = false;

    const bool needAnimalScan = config.showOnAnimalKilled;
    const bool needNearbyScan = config.showOnNearbyEnemies || config.showOnRandomEncounters;

    if (!needNearbyScan)
    {
        state.cachedNearbyEnemy = false;
        state.cachedRandomEncounter = false;
        state.cachedEnemyDebug = ThreatDebugInfo{};
        state.cachedEncounterDebug = ThreatDebugInfo{};
    }

    if ((!needAnimalScan && !needNearbyScan) || (worldGetAllPedsFn == nullptr && worldGetAllVehiclesFn == nullptr))
    {
        return;
    }
    if (state.lastScanMs != 0 && (nowMs - state.lastScanMs) < 250)
    {
        return;
    }
    state.lastScanMs = nowMs;

    const ScrVector3 playerCoords = RdrNatives::ENTITY::GetEntityCoords(playerPed, true, true);
    const Ped playerMount = isOnMount ? RdrNatives::PED::GetMount(playerPed) : 0;
    const Ped ownedMount = RdrNatives::PLAYER::GetMountOwnedByPlayer(player);
    const Ped lastMount = RdrNatives::PED::GetLastMount(playerPed);
    const Vehicle playerVehicle = isInVehicle ? RdrNatives::PED::GetVehiclePedIsIn(playerPed, false) : 0;
    const float maxNearbyRadius = std::max(config.enemyDetectionRadiusM, config.randomEncounterRadiusM);

    constexpr int kMaxPeds = 256;
    std::array<int, kMaxPeds> pedPool{};
    const int count = (worldGetAllPedsFn != nullptr) ? worldGetAllPedsFn(pedPool.data(), kMaxPeds) : 0;
    if (count >= kMaxPeds && !state.loggedPedPoolCap)
    {
        state.loggedPedPoolCap = true;
        LogMessage(config, "Warning: worldGetAllPeds hit kMaxPeds (256); some distant peds may be omitted.");
    }
    if (count <= 0)
    {
        if (needAnimalScan)
        {
            outAnimalKilled = state.animalTracker.Update({}, config.animalKillNearbyRadiusM);
        }
        state.cachedNearbyEnemy = false;
        state.cachedRandomEncounter = false;
        state.cachedEnemyDebug = ThreatDebugInfo{};
        state.cachedEncounterDebug = ThreatDebugInfo{};
    }
    else
    {
        std::vector<AnimalSample> animalSamples;
        std::vector<NearbyPedSample> nearbySamples;
        if (needAnimalScan) animalSamples.reserve(static_cast<size_t>(count));
        if (needNearbyScan) nearbySamples.reserve(static_cast<size_t>(count));

        for (int i = 0; i < count && i < kMaxPeds; ++i)
        {
            const Ped other = pedPool[static_cast<size_t>(i)];
            if (other == 0 || other == playerPed || !RdrNatives::ENTITY::DoesEntityExist(other))
            {
                continue;
            }

            const bool isHuman = RdrNatives::PED::IsPedHuman(other);
            const bool isDead = RdrNatives::ENTITY::IsEntityDead(other);
            const ScrVector3 coords = RdrNatives::ENTITY::GetEntityCoords(other, !isDead, true);
            const float distanceM = DistanceBetween(playerCoords, coords);

            if (needAnimalScan && !isHuman && other != playerMount)
            {
                AnimalSample sample;
                sample.handle = other;
                sample.isDead = isDead;
                sample.distanceM = distanceM;
                if (isDead)
                {
                    const Entity killer = RdrNatives::PED::GetPedSourceOfDeath(other);
                    sample.killedByPlayer =
                        (killer == playerPed) ||
                        (playerMount != 0 && killer == playerMount) ||
                        (playerVehicle != 0 && killer == playerVehicle);
                }
                animalSamples.push_back(sample);
            }

            const bool deadHumanEncounterCandidate =
                config.showOnRandomEncounters && isDead && isHuman &&
                distanceM <= config.randomEncounterRadiusM;

            if (needNearbyScan && ((!isDead && distanceM <= maxNearbyRadius) || deadHumanEncounterCandidate))
            {
                const bool isPlayerMount =
                    (other == playerMount) ||
                    (ownedMount != 0 && other == ownedMount) ||
                    (lastMount != 0 && other == lastMount);
                const bool isPlayer = RdrNatives::PED::IsPedAPlayer(other);

                if (!isPlayer && !isPlayerMount)
                {
                    const Blip blip = RdrNatives::MAP::GetBlipFromEntity(other);
                    const bool hasBlip = (blip != 0) && RdrNatives::MAP::DoesBlipExist(blip);

                    if (!isDead || hasBlip)
                    {
                        NearbyPedSample sample;
                        sample.handle = other;
                        sample.isDead = isDead;
                        sample.isHuman = isHuman;
                        sample.isPlayer = false;
                        sample.isPlayerMount = false;
                        sample.hasBlip = hasBlip;
                        if (!isDead && !isHuman)
                        {
                            const Hash modelHash = RdrNatives::ENTITY::GetEntityModel(other);
                            sample.isHorse = RdrNatives::PED::IsThisModelAHorse(modelHash);
                            if (!sample.isHorse)
                            {
                                sample.predatorClass = ClassifyPredatorModel(modelHash);
                            }
                        }
                        int rel = RdrNatives::PED::GetRelationshipBetweenPeds(other, playerPed);
                        const int reverseRel = RdrNatives::PED::GetRelationshipBetweenPeds(playerPed, other);
                        if (reverseRel == 5 || (reverseRel == 4 && rel != 5))
                        {
                            rel = reverseRel;
                        }
                        bool inCombat = !isDead && RdrNatives::PED::IsPedInCombat(other, playerPed);
                        if (playerMount != 0 && !isDead)
                        {
                            const int mountRel = RdrNatives::PED::GetRelationshipBetweenPeds(other, playerMount);
                            if (mountRel == 5 || (mountRel == 4 && rel != 5))
                            {
                                rel = mountRel;
                            }
                            inCombat = inCombat || RdrNatives::PED::IsPedInCombat(other, playerMount);
                        }
                        sample.relationship = rel;
                        sample.inCombatWithPlayer = inCombat;
                        if (sample.predatorClass != PredatorClass::None)
                        {
                            sample.predatorAlerted =
                                inCombat ||
                                RdrNatives::PED::IsPedRespondingToThreat(other) ||
                                RdrNatives::PED::IsPedFleeing(other);
                        }
                        sample.distanceM = distanceM;
                        nearbySamples.push_back(sample);
                    }
                }
            }
        }

        if (needAnimalScan)
        {
            outAnimalKilled = state.animalTracker.Update(animalSamples, config.animalKillNearbyRadiusM);
        }

        if (needNearbyScan)
        {
            const WorldThreatResult threat = EvaluateNearbyPeds(nearbySamples, config);
            state.cachedNearbyEnemy = threat.nearbyEnemy;
            state.cachedRandomEncounter = threat.randomEncounter;
            state.cachedEnemyDebug = threat.enemyDebug;
            state.cachedEncounterDebug = threat.encounterDebug;
        }
    }

    if (config.showOnRandomEncounters && !inMission && !state.cachedRandomEncounter && worldGetAllVehiclesFn != nullptr)
    {
        constexpr int kMaxVehicles = 128;
        std::array<int, kMaxVehicles> vehPool{};
        const int vehCount = worldGetAllVehiclesFn(vehPool.data(), kMaxVehicles);
        for (int i = 0; i < vehCount && i < kMaxVehicles; ++i)
        {
            const Vehicle veh = vehPool[static_cast<size_t>(i)];
            if (veh == 0 || veh == playerVehicle || !RdrNatives::ENTITY::DoesEntityExist(veh))
            {
                continue;
            }
            const ScrVector3 coords = RdrNatives::ENTITY::GetEntityCoords(veh, false, true);
            const float vehDist = DistanceBetween(playerCoords, coords);
            if (vehDist > config.randomEncounterRadiusM)
            {
                continue;
            }
            const Blip blip = RdrNatives::MAP::GetBlipFromEntity(veh);
            if (blip != 0 && RdrNatives::MAP::DoesBlipExist(blip))
            {
                state.cachedRandomEncounter = true;
                state.cachedEncounterDebug = ThreatDebugInfo{
                    "VehicleBlip", false, false, true, false, false, 255, vehDist};
                break;
            }
        }
    }
}

bool IsControlDown(uint32_t controlHash)
{
    return RdrNatives::PAD::IsControlPressed(0, controlHash) ||
           RdrNatives::PAD::IsDisabledControlPressed(0, controlHash);
}

uint32_t ReadWeaponAtAttachPoint(Ped ped, int attachPoint)
{
    ScrOutValue<Hash> outHash;
    if (RdrNatives::WEAPON::GetCurrentPedWeapon(ped, outHash.Ptr(), false, attachPoint, true))
    {
        return outHash.Value();
    }
    return 0u;
}

float ComputeStaminaRatio(Ped ped)
{
    const float maxStamina = RdrNatives::PED::GetPedMaxStamina(ped);
    if (maxStamina <= 0.0f)
    {
        return 1.0f;
    }
    const float currentStamina = RdrNatives::PED::GetPedStamina(ped);
    if (currentStamina < 0.0f)
    {
        return 1.0f;
    }
    const float ratio = currentStamina / maxStamina;
    if (ratio > 1.0f) return 1.0f;
    return ratio;
}

GameSnapshot CaptureSnapshot(
    const ModConfig& config,
    WorldGetAllEntitiesFn worldGetAllPedsFn,
    WorldGetAllEntitiesFn worldGetAllVehiclesFn,
    WorldScanState& scanState)
{
    GameSnapshot snap;
    snap.timestampMs = GetTickCount64();

    const Player player = RdrNatives::PLAYER::PlayerId();
    const Ped ped = RdrNatives::PLAYER::PlayerPedId();

    snap.playerExists = RdrNatives::ENTITY::DoesEntityExist(ped);
    if (!snap.playerExists)
    {
        scanState.Reset();
        return snap;
    }

    snap.playerDead = RdrNatives::ENTITY::IsEntityDead(ped);
    snap.playerControlOn = RdrNatives::PLAYER::IsPlayerControlOn(player);
    snap.pauseMenuActive =
        RdrNatives::HUD::IsPauseMenuActive() ||
        RdrNatives::UIAPPS::IsUiappRunningByHash(Joaat("MAP"));
    snap.gameplayCamRendering = RdrNatives::CAM::IsGameplayCamRendering();
    snap.cinematicCamRendering = RdrNatives::CAM::IsCinematicCamRendering();
    snap.screenFadedOut = RdrNatives::CAM::IsScreenFadedOut();

    if (snap.playerDead || snap.screenFadedOut)
    {
        scanState.Reset();
        return snap;
    }

    if (snap.pauseMenuActive || snap.cinematicCamRendering ||
        !snap.gameplayCamRendering || !snap.playerControlOn)
    {
        scanState.ClearCachedDetections();
        return snap;
    }

    snap.revealHudPressed =
        IsControlDown(RdrNatives::INPUT_REVEAL_HUD) ||
        IsControlDown(RdrNatives::INPUT_SELECT_RADAR_MODE);
    snap.weaponWheelPressed = IsControlDown(RdrNatives::INPUT_OPEN_WHEEL_MENU);
    snap.horseWhistlePressed =
        IsControlDown(RdrNatives::INPUT_WHISTLE) ||
        IsControlDown(RdrNatives::INPUT_WHISTLE_HORSEBACK);

    snap.inCombat = RdrNatives::PED::IsPedInCombat(ped, 0);
    snap.inMeleeCombat = RdrNatives::PED::IsPedInMeleeCombat(ped);
    snap.isShooting = RdrNatives::PED::IsPedShooting(ped);
    snap.isAiming =
        RdrNatives::PLAYER::IsPlayerFreeAiming(player) ||
        RdrNatives::PLAYER::IsPlayerTargettingAnything(player);
    snap.wantedLevel = RdrNatives::PLAYER::GetPlayerWantedLevel(player);

    snap.isArmed = RdrNatives::WEAPON::IsPedArmed(ped, 7);
    if (snap.isArmed)
    {
        snap.mainHandWeapon = ReadWeaponAtAttachPoint(ped, 0);
        snap.offHandWeapon = ReadWeaponAtAttachPoint(ped, 1);
    }

    snap.inDeadEye = RdrNatives::PLAYER::IsSpecialAbilityActive(player);
    snap.inEagleEye = RdrNatives::PLAYER::IsSecondarySpecialAbilityActive(player);

    snap.health = RdrNatives::ENTITY::GetEntityHealth(ped);
    snap.healthCore = RdrNatives::ATTRIBUTE::GetAttributeCoreValue(ped, 0);
    snap.staminaCore = RdrNatives::ATTRIBUTE::GetAttributeCoreValue(ped, 1);
    snap.deadEyeCore = RdrNatives::ATTRIBUTE::GetAttributeCoreValue(ped, 2);
    snap.staminaRatio = ComputeStaminaRatio(ped);

    snap.isRagdoll = RdrNatives::PED::IsPedRagdoll(ped);
    snap.isBeingJacked = RdrNatives::PED::IsPedBeingJacked(ped);
    snap.isSprinting = RdrNatives::PED::IsPedSprinting(ped);

    snap.isOnMount = RdrNatives::PED::IsPedOnMount(ped);
    snap.isInVehicle = RdrNatives::PED::IsPedInAnyVehicle(ped, false);
    snap.movementSpeedMps = RdrNatives::ENTITY::GetEntitySpeed(ped);

    if (snap.isOnMount)
    {
        const Ped mount = RdrNatives::PED::GetMount(ped);
        if (mount != 0 && RdrNatives::ENTITY::DoesEntityExist(mount) && !RdrNatives::ENTITY::IsEntityDead(mount))
        {
            snap.mountHealthCore = RdrNatives::ATTRIBUTE::GetAttributeCoreValue(mount, 0);
            snap.mountStaminaCore = RdrNatives::ATTRIBUTE::GetAttributeCoreValue(mount, 1);
            snap.mountStaminaRatio = ComputeStaminaRatio(mount);
            const float mountSpeed = RdrNatives::ENTITY::GetEntitySpeed(mount);
            if (mountSpeed > snap.movementSpeedMps)
            {
                snap.movementSpeedMps = mountSpeed;
            }
        }
    }
    else if (snap.isInVehicle)
    {
        const Vehicle veh = RdrNatives::PED::GetVehiclePedIsIn(ped, false);
        if (veh != 0 && RdrNatives::ENTITY::DoesEntityExist(veh))
        {
            const float vehSpeed = RdrNatives::ENTITY::GetEntitySpeed(veh);
            if (vehSpeed > snap.movementSpeedMps)
            {
                snap.movementSpeedMps = vehSpeed;
            }
        }
    }

    snap.waypointActive = RdrNatives::MAP::IsWaypointActive();
    ScrVector3 wpCoords{};
    if (snap.waypointActive)
    {
        wpCoords = RdrNatives::MAP::GetWaypointCoords();
        snap.hasWaypointCoords = true;
        snap.waypointX = wpCoords.x;
        snap.waypointY = wpCoords.y;
    }
    const bool gpsRouteFound = RdrNatives::PATHFIND::GetGpsBlipRouteFound();
    const int gpsRouteLength = gpsRouteFound ? RdrNatives::PATHFIND::GetGpsBlipRouteLength() : 0;
    snap.gpsRouteActive = gpsRouteFound && (gpsRouteLength > 0);
    if (snap.gpsRouteActive)
    {
        snap.routeRemainingM = static_cast<float>(gpsRouteLength);
    }
    else if (snap.waypointActive)
    {
        const ScrVector3 playerCoords = RdrNatives::ENTITY::GetEntityCoords(ped, true, true);
        const float dx = playerCoords.x - wpCoords.x;
        const float dy = playerCoords.y - wpCoords.y;
        snap.routeRemainingM = std::sqrt(dx * dx + dy * dy);
    }

    if (config.showOnRouteJunctions && (snap.waypointActive || snap.gpsRouteActive) && snap.movementSpeedMps >= 1.5f)
    {
        if (scanState.lastJunctionScanMs == 0 || (snap.timestampMs - scanState.lastJunctionScanMs) >= 250)
        {
            scanState.lastJunctionScanMs = snap.timestampMs;

            Entity moveEntity = ped;
            if (snap.isOnMount)
            {
                const Ped mount = RdrNatives::PED::GetMount(ped);
                if (mount != 0 && RdrNatives::ENTITY::DoesEntityExist(mount))
                {
                    moveEntity = mount;
                }
            }
            else if (snap.isInVehicle)
            {
                const Vehicle veh = RdrNatives::PED::GetVehiclePedIsIn(ped, false);
                if (veh != 0 && RdrNatives::ENTITY::DoesEntityExist(veh))
                {
                    moveEntity = veh;
                }
            }

            const ScrVector3 pos = RdrNatives::ENTITY::GetEntityCoords(moveEntity, true, true);
            const ScrVector3 fwd = RdrNatives::ENTITY::GetEntityForwardVector(moveEntity);
            // Keep clamp bounds ordered: with a small configured lookahead the
            // 18 m floor would otherwise exceed the 1.35x ceiling (UB).
            const float baseLookahead = config.routeJunctionLookaheadM;
            const float minLookahead = std::min(18.0f, baseLookahead);
            const float maxLookahead = std::max(minLookahead, baseLookahead * 1.35f);
            const float lookaheadM = std::clamp(
                baseLookahead * (snap.movementSpeedMps / 7.0f),
                minLookahead,
                maxLookahead);
            const float lookX = pos.x + fwd.x * lookaheadM;
            const float lookY = pos.y + fwd.y * lookaheadM;
            const float lookZ = pos.z + fwd.z * lookaheadM;

            std::vector<RoadNodeSample> nodes;
            nodes.reserve(6);
            for (int nth = 1; nth <= 6; ++nth)
            {
                ScrOutVector3 nodePos;
                ScrOutValue<float> nodeHeading;
                ScrOutValue<int> numLanes;
                if (!RdrNatives::PATHFIND::GetNthClosestVehicleNodeWithHeading(
                        lookX, lookY, lookZ, nth,
                        &nodePos, nodeHeading.Ptr(), numLanes.Ptr(),
                        1, 3.0f, 0.0f))
                {
                    continue;
                }

                const ScrVector3 p = nodePos.ToVector3();
                const float dx = p.x - lookX;
                const float dy = p.y - lookY;
                if ((dx * dx + dy * dy) <= 324.0f)
                {
                    nodes.push_back(RoadNodeSample{p.x, p.y, p.z, nodeHeading.Value()});
                }
            }

            scanState.cachedRouteJunction = DetectRoadJunction(nodes, config.routeJunctionAngleDeg, 14.0f);
        }
    }
    else
    {
        scanState.cachedRouteJunction = false;
    }
    snap.routeJunctionAhead = scanState.cachedRouteJunction;

    if (config.showOnMissionObjective)
    {
        const char* rawObjective = RdrNatives::UILOG::GetCachedObjective();
        if (rawObjective != nullptr && rawObjective[0] != '\0')
        {
            size_t len = 0;
            while (len < 256 && rawObjective[len] != '\0')
            {
                ++len;
            }
            snap.missionObjectiveHash = Joaat(std::string_view(rawObjective, len));
        }
    }
    snap.inMission = RdrNatives::MISC::GetMissionFlag();
    ScanWorldPeds(
        player,
        ped,
        snap.isOnMount,
        snap.isInVehicle,
        snap.inMission,
        snap.timestampMs,
        config,
        worldGetAllPedsFn,
        worldGetAllVehiclesFn,
        scanState,
        snap.animalKilled);
    snap.nearbyEnemyDetected = scanState.cachedNearbyEnemy;
    snap.randomEncounterDetected = scanState.cachedRandomEncounter;

    return snap;
}
std::filesystem::path ResolveModuleDir(HMODULE module)
{
    if (module == nullptr)
    {
        return {};
    }

    std::wstring buffer(MAX_PATH, L'\0');
    while (buffer.size() <= 32768)
    {
        const DWORD len = GetModuleFileNameW(module, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (len == 0)
        {
            return {};
        }
        if (len < buffer.size())
        {
            buffer.resize(len);
            return std::filesystem::path(buffer).parent_path();
        }
        buffer.resize(buffer.size() * 2, L'\0');
    }
    return {};
}
} // namespace

void SetModModuleHandle(HMODULE module) noexcept
{
    g_moduleHandle.store(module, std::memory_order_relaxed);
}

void OnKeyboardMessage(DWORD key, WORD /*repeats*/, BYTE /*scanCode*/, BOOL /*isExtended*/, BOOL /*isWithAlt*/, BOOL wasDownBefore, BOOL isUpNow)
{
    if (wasDownBefore || isUpNow)
    {
        return;
    }

    const uint32_t toggleVk = g_toggleVk.load(std::memory_order_relaxed);
    uint32_t reloadVk = g_reloadVk.load(std::memory_order_relaxed);

    // Decouple the hotkeys: if both are bound to the same VK, only the mode
    // toggle fires, and a pending reload request suppresses re-arming.
    if (reloadVk == toggleVk || g_reloadConfigRequested.load(std::memory_order_relaxed))
    {
        reloadVk = 0u;
    }

    if (toggleVk != 0 && key == toggleVk)
    {
        g_toggleModeRequested.store(true, std::memory_order_release);
    }
    if (reloadVk != 0 && key == reloadVk)
    {
        g_reloadConfigRequested.store(true, std::memory_order_release);
    }
}

void ScriptMain()
{
    g_moduleDir = ResolveModuleDir(g_moduleHandle.load(std::memory_order_relaxed));
    const std::filesystem::path configPath = g_moduleDir / "DynamicMinimap.ini";
    ModConfig config = LoadConfigFromFile(configPath);
    g_toggleVk.store(config.toggleModeKey, std::memory_order_relaxed);
    g_reloadVk.store(config.reloadConfigKey, std::memory_order_relaxed);

    DynamicMinimapController controller(config.initialMode);
    const WorldGetAllEntitiesFn worldGetAllPedsFn = ResolveWorldGetAllPeds();
    const WorldGetAllEntitiesFn worldGetAllVehiclesFn = ResolveWorldGetAllVehicles();
    WorldScanState scanState;

    LogMessage(config, std::string("Initialized DynamicMinimap in mode: ") + ModeToString(controller.GetMode()));
    if (worldGetAllPedsFn == nullptr)
    {
        LogMessage(config, "Warning: worldGetAllPeds export not found in ScriptHookRDR2.dll; world ped triggers disabled.");
    }

    enum class AppliedRadarState
    {
        Unknown,
        Shown,
        Hidden
    };

    AppliedRadarState appliedState = AppliedRadarState::Unknown;
    uint64_t lastShownVerifyMs = 0;
    uint64_t lastHiddenVerifyMs = 0;
    int lastAppliedCombatZoom = 0;
    const char* lastLoggedReason = "";
    uint64_t lastTriggerLogMs = 0;

    while (true)
    {
        if (g_reloadConfigRequested.exchange(false, std::memory_order_acq_rel))
        {
            config = LoadConfigFromFile(configPath);
            g_toggleVk.store(config.toggleModeKey, std::memory_order_relaxed);
            g_reloadVk.store(config.reloadConfigKey, std::memory_order_relaxed);
            controller.ForceRevealFor(GetTickCount64(), 2000);
            scanState.Reset();
            appliedState = AppliedRadarState::Unknown;
            lastLoggedReason = "";
            LogMessage(config, "Reloaded DynamicMinimap.ini");
        }

        if (g_toggleModeRequested.exchange(false, std::memory_order_acq_rel))
        {
            const ModMode newMode = controller.CycleMode();
            if (newMode == ModMode::Dynamic || newMode == ModMode::AlwaysOn)
            {
                controller.ForceRevealFor(GetTickCount64(), 2000);
            }
            appliedState = AppliedRadarState::Unknown;
            lastLoggedReason = "";
            LogMessage(config, std::string("Switched mode to: ") + ModeToString(newMode));
        }

        const GameSnapshot snapshot = CaptureSnapshot(config, worldGetAllPedsFn, worldGetAllVehiclesFn, scanState);
        const RadarEvaluation eval = controller.Evaluate(snapshot, config);

        if (eval.action == RadarDecisionAction::ShowRadar)
        {
            const auto buildDebugSuffix = [&]() -> std::string
            {
                if (!config.enableLogging)
                {
                    return {};
                }
                if (std::strcmp(eval.reason, "NearbyEnemy") == 0)
                {
                    return " | enemySrc=" + FormatThreatDebug(scanState.cachedEnemyDebug);
                }
                if (std::strcmp(eval.reason, "RandomEncounter") == 0)
                {
                    return " | encounterSrc=" + FormatThreatDebug(scanState.cachedEncounterDebug);
                }
                return {};
            };

            if (appliedState != AppliedRadarState::Shown)
            {
                RdrNatives::MAP::DisplayRadar(true);
                appliedState = AppliedRadarState::Shown;
                lastShownVerifyMs = snapshot.timestampMs;
                LogMessage(config, std::string("State -> Shown (") + eval.reason + ") | " + FormatSnapshotSummary(snapshot) + buildDebugSuffix());
                lastLoggedReason = eval.reason;
                lastTriggerLogMs = snapshot.timestampMs;
            }
            else
            {
                if (snapshot.timestampMs - lastShownVerifyMs >= 250)
                {
                    lastShownVerifyMs = snapshot.timestampMs;
                    if (RdrNatives::MAP::IsRadarHidden())
                    {
                        RdrNatives::MAP::DisplayRadar(true);
                    }
                }
                if (config.enableLogging && std::strcmp(eval.reason, "Linger") != 0)
                {
                    const bool reasonChanged = std::strcmp(lastLoggedReason, eval.reason) != 0;
                    const bool periodicDue = (snapshot.timestampMs - lastTriggerLogMs >= 3000);
                    if (reasonChanged || periodicDue)
                    {
                        LogMessage(config, std::string("Active trigger: ") + eval.reason + " | " + FormatSnapshotSummary(snapshot) + buildDebugSuffix());
                        lastLoggedReason = eval.reason;
                        lastTriggerLogMs = snapshot.timestampMs;
                    }
                }
            }
        }
        else if (eval.action == RadarDecisionAction::HideRadar)
        {
            const bool wasDifferentState = (appliedState != AppliedRadarState::Hidden);
            bool shouldHide = wasDifferentState;
            if (!shouldHide && (snapshot.timestampMs - lastHiddenVerifyMs >= 1000))
            {
                lastHiddenVerifyMs = snapshot.timestampMs;
                shouldHide = !RdrNatives::MAP::IsRadarHidden();
            }

            if (shouldHide)
            {
                RdrNatives::MAP::DisplayRadar(false);
                appliedState = AppliedRadarState::Hidden;
                lastHiddenVerifyMs = snapshot.timestampMs;
                if (wasDifferentState)
                {
                    LogMessage(config, std::string("State -> Hidden (") + eval.reason + ")");
                    lastLoggedReason = eval.reason;
                }
            }
        }
        else
        {
            if (appliedState != AppliedRadarState::Unknown || std::strcmp(lastLoggedReason, eval.reason) != 0)
            {
                LogMessage(config, std::string("State -> Yield (") + eval.reason + ")");
                lastLoggedReason = eval.reason;
            }
            appliedState = AppliedRadarState::Unknown;
        }

        // Checked unconditionally so a config reload that sets CombatRadarZoom
        // back to 0 also resets a previously applied zoom.
        const int desiredCombatZoom =
            (eval.inCombatContext && eval.action == RadarDecisionAction::ShowRadar && config.combatRadarZoom > 0)
                ? config.combatRadarZoom
                : 0;
        if (desiredCombatZoom != lastAppliedCombatZoom)
        {
            RdrNatives::MAP::SetRadarZoom(desiredCombatZoom);
            lastAppliedCombatZoom = desiredCombatZoom;
        }

        WAIT(0);
    }
}
