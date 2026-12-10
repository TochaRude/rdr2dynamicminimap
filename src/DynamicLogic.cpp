#include "DynamicLogic.h"
#include "Joaat.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>

namespace
{
bool UpdateCoreAnchor(int currentValue, int& anchorValue, int dropThreshold) noexcept
{
    if (currentValue < 0)
    {
        return false;
    }

    if (currentValue > anchorValue)
    {
        anchorValue = currentValue;
        return false;
    }

    if (dropThreshold > 0 && (anchorValue - currentValue) >= dropThreshold)
    {
        anchorValue = currentValue;
        return true;
    }

    return false;
}
} // namespace

float RoadAxisAngleDiffDeg(float h1, float h2) noexcept
{
    float diff = std::fmod(std::fabs(h1 - h2), 180.0f);
    if (diff < 0.0f)
    {
        diff += 180.0f;
    }
    if (diff > 90.0f)
    {
        diff = 180.0f - diff;
    }
    return diff;
}

bool DetectRoadJunction(
    const std::vector<RoadNodeSample>& nodes,
    float minAngleDiffDeg,
    float maxClusterRadiusM) noexcept
{
    if (nodes.size() < 2)
    {
        return false;
    }

    const float maxDistSq = maxClusterRadiusM * maxClusterRadiusM;
    for (size_t i = 0; i < nodes.size(); ++i)
    {
        for (size_t j = i + 1; j < nodes.size(); ++j)
        {
            const float dx = nodes[i].x - nodes[j].x;
            const float dy = nodes[i].y - nodes[j].y;
            if ((dx * dx + dy * dy) <= maxDistSq &&
                RoadAxisAngleDiffDeg(nodes[i].headingDeg, nodes[j].headingDeg) >= minAngleDiffDeg)
            {
                return true;
            }
        }
    }
    return false;
}

WorldThreatResult EvaluateNearbyPeds(const std::vector<NearbyPedSample>& peds, const ModConfig& config) noexcept
{
    WorldThreatResult result;

    for (const NearbyPedSample& p : peds)
    {
        if (p.handle == 0 || p.isPlayer || p.isPlayerMount)
        {
            continue;
        }

        if (p.isDead)
        {
            if (config.showOnRandomEncounters &&
                p.isHuman && p.hasBlip &&
                p.relationship != 0 && p.relationship != 1 && p.relationship != 5 &&
                p.distanceM <= config.randomEncounterRadiusM)
            {
                if (!result.randomEncounter)
                {
                    result.randomEncounter = true;
                    result.encounterDebug = ThreatDebugInfo{
                        "DeadHumanBlip", p.isHuman, p.isDead, p.hasBlip,
                        p.inCombatWithPlayer, p.predatorAlerted, p.relationship, p.distanceM};
                }
            }
            continue;
        }

        constexpr float kSmallPredatorRadiusM = 14.0f;
        constexpr float kLargePredatorRadiusM = 30.0f;

        const bool hostileWithBlip =
            p.hasBlip && (p.relationship == 5 || p.relationship == 4 || p.inCombatWithPlayer);
        const bool blippedThreatAnimal =
            !p.isHuman && !p.isHorse && p.hasBlip &&
            p.predatorClass != PredatorClass::None &&
            p.relationship != 0 && p.relationship != 1 && p.relationship != 2;
        const bool hostileHuman =
            p.isHuman && (p.relationship == 5 || p.inCombatWithPlayer);
        const bool animalInCombat =
            !p.isHuman && !p.isHorse && p.inCombatWithPlayer;
        const bool nearbySmallPredator =
            !p.isHuman && !p.isHorse && p.predatorClass == PredatorClass::Small &&
            p.predatorAlerted &&
            p.distanceM <= std::min(config.enemyDetectionRadiusM, kSmallPredatorRadiusM);
        const bool nearbyLargePredator =
            !p.isHuman && !p.isHorse && p.predatorClass == PredatorClass::Large &&
            p.predatorAlerted &&
            p.distanceM <= std::min(config.enemyDetectionRadiusM, kLargePredatorRadiusM);
        const bool isEnemy =
            hostileWithBlip || blippedThreatAnimal || hostileHuman ||
            animalInCombat || nearbySmallPredator || nearbyLargePredator;

        if (config.showOnNearbyEnemies && isEnemy && p.distanceM <= config.enemyDetectionRadiusM)
        {
            if (!result.nearbyEnemy)
            {
                const char* rule =
                    hostileWithBlip ? "HostileBlip" :
                    blippedThreatAnimal ? "BlippedAnimal" :
                    hostileHuman ? "HostileHuman" :
                    animalInCombat ? "AnimalCombat" :
                    nearbySmallPredator ? "SmallPredator" : "LargePredator";
                result.nearbyEnemy = true;
                result.enemyDebug = ThreatDebugInfo{
                    rule, p.isHuman, p.isDead, p.hasBlip,
                    p.inCombatWithPlayer, p.predatorAlerted, p.relationship, p.distanceM};
            }
        }

        if (config.showOnRandomEncounters && !isEnemy &&
            p.isHuman && p.hasBlip &&
            p.relationship != 0 && p.relationship != 1 && p.relationship != 5 &&
            !p.inCombatWithPlayer &&
            p.distanceM <= config.randomEncounterRadiusM)
        {
            if (!result.randomEncounter)
            {
                result.randomEncounter = true;
                result.encounterDebug = ThreatDebugInfo{
                    "HumanBlip", p.isHuman, p.isDead, p.hasBlip,
                    p.inCombatWithPlayer, p.predatorAlerted, p.relationship, p.distanceM};
            }
        }

        if ((!config.showOnNearbyEnemies || result.nearbyEnemy) &&
            (!config.showOnRandomEncounters || result.randomEncounter))
        {
            break;
        }
    }

    return result;
}

void AnimalKillTracker::Reset() noexcept
{
    initialized_ = false;
    knownDead_.clear();
    knownAlive_.clear();
}

bool AnimalKillTracker::Update(const std::vector<AnimalSample>& samples, float nearbyRadiusM)
{
    if (!initialized_)
    {
        for (const AnimalSample& sample : samples)
        {
            if (sample.handle == 0)
            {
                continue;
            }
            if (sample.isDead)
            {
                knownDead_.insert(sample.handle);
            }
            else
            {
                knownAlive_.insert(sample.handle);
            }
        }
        initialized_ = true;
        return false;
    }

    bool detectedNewKill = false;
    std::unordered_set<int> observedAlive;
    observedAlive.reserve(samples.size());

    // knownDead_ accumulates across ticks instead of being replaced, so a corpse
    // that streams out of range and back in does not look like a new kill. The
    // entry is cleared again as soon as the handle is observed alive, which keeps
    // handle recycling (a reused handle dying later) detectable.
    for (const AnimalSample& sample : samples)
    {
        if (sample.handle == 0)
        {
            continue;
        }

        if (sample.isDead)
        {
            if (!knownDead_.contains(sample.handle))
            {
                const bool wasAliveRecently = knownAlive_.contains(sample.handle);
                const bool nearbyKill = wasAliveRecently && (nearbyRadiusM > 0.0f) && (sample.distanceM <= nearbyRadiusM);
                if (sample.killedByPlayer || nearbyKill)
                {
                    detectedNewKill = true;
                }
            }
            knownDead_.insert(sample.handle);
        }
        else
        {
            observedAlive.insert(sample.handle);
            knownDead_.erase(sample.handle);
        }
    }

    knownAlive_ = std::move(observedAlive);
    if (knownDead_.size() > 1024)
    {
        std::unordered_set<int> prunedDead;
        prunedDead.reserve(samples.size());
        for (const AnimalSample& sample : samples)
        {
            if (sample.handle != 0 && sample.isDead)
            {
                prunedDead.insert(sample.handle);
            }
        }
        knownDead_ = std::move(prunedDead);
    }
    return detectedNewKill;
}

DynamicMinimapController::DynamicMinimapController(ModMode initialMode) noexcept
    : mode_(initialMode)
{
}

ModMode DynamicMinimapController::CycleMode() noexcept
{
    switch (mode_)
    {
    case ModMode::Dynamic:
        mode_ = ModMode::AlwaysOn;
        break;
    case ModMode::AlwaysOn:
        mode_ = ModMode::AlwaysOff;
        break;
    case ModMode::AlwaysOff:
    default:
        mode_ = ModMode::Dynamic;
        holdVisibleUntilMs_ = 0;
        break;
    }
    return mode_;
}

void DynamicMinimapController::ForceRevealFor(uint64_t nowMs, uint64_t durationMs) noexcept
{
    constexpr uint64_t kMaxU64 = std::numeric_limits<uint64_t>::max();
    const uint64_t target = (durationMs > kMaxU64 - nowMs) ? kMaxU64 : (nowMs + durationMs);
    holdVisibleUntilMs_ = std::max(holdVisibleUntilMs_, target);
}

void DynamicMinimapController::ResetBaselines() noexcept
{
    initializedBaseline_ = false;
    wasOnMount_ = false;
    wasMountedOrInVehicle_ = false;
    wasWaypointActive_ = false;
    hasPrevWaypointCoords_ = false;
    prevWaypointX_ = 0.0f;
    prevWaypointY_ = 0.0f;
    wasGpsRouteActive_ = false;
    wasFarFromRouteDest_ = false;
    prevObjectiveHash_ = 0;
}

bool DynamicMinimapController::HasDrawnCombatWeapon(const GameSnapshot& snapshot, const ModConfig& config) const noexcept
{
    if (!snapshot.isArmed)
    {
        return false;
    }

    const auto isCombatSlot = [&](uint32_t hash) noexcept
    {
        if (hash == 0u || hash == Joaat("WEAPON_UNARMED"))
        {
            return false;
        }
        if (config.ignoreUtilityItems && IsPeacefulUtilityWeapon(hash))
        {
            return false;
        }
        return true;
    };

    return isCombatSlot(snapshot.mainHandWeapon) || isCombatSlot(snapshot.offHandWeapon);
}

bool DynamicMinimapController::HasActiveContinuousTrigger(
    const GameSnapshot& snapshot,
    const ModConfig& config,
    bool& outCombatContext,
    const char*& outReason) const noexcept
{
    outCombatContext = false;
    outReason = "None";

    if (config.showInCombat && snapshot.inCombat)
    {
        outCombatContext = true;
        outReason = "Combat";
        return true;
    }
    if (config.showInCombat && snapshot.inMeleeCombat)
    {
        outCombatContext = true;
        outReason = "MeleeCombat";
        return true;
    }
    if (config.showWhenAimingOrShooting && snapshot.isShooting)
    {
        outCombatContext = true;
        outReason = "Shooting";
        return true;
    }
    if (config.showWhenAimingOrShooting && snapshot.isAiming)
    {
        outCombatContext = true;
        outReason = "Aiming";
        return true;
    }
    if (config.showWhenWanted && snapshot.wantedLevel > 0)
    {
        outCombatContext = true;
        outReason = "Wanted";
        return true;
    }
    if (config.showOnNearbyEnemies && snapshot.nearbyEnemyDetected)
    {
        outCombatContext = true;
        outReason = "NearbyEnemy";
        return true;
    }
    if (config.showInDeadEye && snapshot.inDeadEye)
    {
        outCombatContext = true;
        outReason = "DeadEye";
        return true;
    }
    if (config.showOnRandomEncounters && !snapshot.inMission && snapshot.randomEncounterDetected)
    {
        outReason = "RandomEncounter";
        return true;
    }
    if (config.showOnRevealHudKey && snapshot.revealHudPressed)
    {
        outReason = "RevealHud";
        return true;
    }
    if (config.showOnWeaponWheel && snapshot.weaponWheelPressed)
    {
        outReason = "WeaponWheel";
        return true;
    }
    if (config.showOnHorseWhistle && snapshot.horseWhistlePressed)
    {
        outReason = "HorseWhistle";
        return true;
    }
    if (config.showWhenWeaponDrawn && HasDrawnCombatWeapon(snapshot, config))
    {
        outReason = "WeaponDrawn";
        return true;
    }
    if (config.showInEagleEye && snapshot.inEagleEye)
    {
        outReason = "EagleEye";
        return true;
    }
    if (config.showOnRagdoll && snapshot.isRagdoll)
    {
        outReason = "Ragdoll";
        return true;
    }
    if (config.showOnRagdoll && snapshot.isBeingJacked)
    {
        outReason = "BeingJacked";
        return true;
    }
    if (config.showOnSprinting && snapshot.isSprinting)
    {
        outReason = "Sprinting";
        return true;
    }
    if (config.showOnFastGallop && (snapshot.isOnMount || snapshot.isInVehicle) &&
        snapshot.movementSpeedMps >= config.fastGallopSpeedMps)
    {
        outReason = "FastGallop";
        return true;
    }
    if (config.showOnLowStamina)
    {
        if (snapshot.staminaRatio >= 0.0f && snapshot.staminaRatio <= config.lowStaminaRatio)
        {
            outReason = "LowStamina";
            return true;
        }
        if (snapshot.isOnMount && snapshot.mountStaminaRatio >= 0.0f &&
            snapshot.mountStaminaRatio <= config.lowStaminaRatio)
        {
            outReason = "LowMountStamina";
            return true;
        }
    }
    if (config.showOnLowCore)
    {
        if ((snapshot.healthCore >= 0 && snapshot.healthCore <= config.criticalCoreThreshold) ||
            (snapshot.staminaCore >= 0 && snapshot.staminaCore <= config.criticalCoreThreshold) ||
            (snapshot.deadEyeCore >= 0 && snapshot.deadEyeCore <= config.criticalCoreThreshold))
        {
            outReason = "LowCore";
            return true;
        }
        if (snapshot.isOnMount &&
            ((snapshot.mountHealthCore >= 0 && snapshot.mountHealthCore <= config.criticalCoreThreshold) ||
             (snapshot.mountStaminaCore >= 0 && snapshot.mountStaminaCore <= config.criticalCoreThreshold)))
        {
            outReason = "LowMountCore";
            return true;
        }
    }
    if (config.alwaysShowOnMount && (snapshot.isOnMount || snapshot.isInVehicle))
    {
        outReason = "AlwaysOnMount";
        return true;
    }
    if (config.showOnRouteJunctions)
    {
        if ((snapshot.waypointActive || snapshot.gpsRouteActive) && snapshot.routeJunctionAhead)
        {
            outReason = "RouteJunction";
            return true;
        }
    }
    else
    {
        if (config.alwaysShowWithWaypoint && snapshot.waypointActive)
        {
            outReason = "AlwaysWithWaypoint";
            return true;
        }
        if (config.showOnMissionRoute && snapshot.gpsRouteActive && !snapshot.waypointActive)
        {
            outReason = "MissionRoute";
            return true;
        }
    }
    if (config.alwaysShowInMission && snapshot.inMission)
    {
        outReason = "AlwaysInMission";
        return true;
    }

    return false;
}

const char* DynamicMinimapController::UpdateAndCheckEdgeTriggers(
    const GameSnapshot& snapshot,
    const ModConfig& config) noexcept
{
    const bool mountedOrInVehicle = snapshot.isOnMount || snapshot.isInVehicle;

    if (!initializedBaseline_)
    {
        initializedBaseline_ = true;
        prevHealth_ = snapshot.health;
        prevHealthCore_ = snapshot.healthCore;
        playerCoreAnchors_ = {snapshot.healthCore, snapshot.staminaCore, snapshot.deadEyeCore};
        wasOnMount_ = snapshot.isOnMount;
        mountCoreAnchors_ = {snapshot.mountHealthCore, snapshot.mountStaminaCore};
        wasMountedOrInVehicle_ = mountedOrInVehicle;
        wasWaypointActive_ = snapshot.waypointActive;
        hasPrevWaypointCoords_ = snapshot.waypointActive && snapshot.hasWaypointCoords;
        prevWaypointX_ = snapshot.waypointX;
        prevWaypointY_ = snapshot.waypointY;
        wasGpsRouteActive_ = snapshot.gpsRouteActive;
        const bool routeActiveInit = snapshot.waypointActive || snapshot.gpsRouteActive;
        wasFarFromRouteDest_ = routeActiveInit && (snapshot.routeRemainingM > 80.0f);
        prevObjectiveHash_ = snapshot.missionObjectiveHash;
        return nullptr;
    }

    const char* reason = nullptr;

    if (config.showOnMissionObjective &&
        snapshot.missionObjectiveHash != 0 &&
        snapshot.missionObjectiveHash != prevObjectiveHash_)
    {
        reason = "MissionObjective";
    }
    prevObjectiveHash_ = snapshot.missionObjectiveHash;

    const int healthDrop = (prevHealth_ >= 0 && snapshot.health >= 0) ? (prevHealth_ - snapshot.health) : 0;
    const int coreDrop = (prevHealthCore_ >= 0 && snapshot.healthCore >= 0)
                             ? std::max(0, prevHealthCore_ - snapshot.healthCore)
                             : 0;
    if (config.showOnHealthDamage && healthDrop > 0 &&
        (healthDrop >= 5 || healthDrop > coreDrop) && !reason)
    {
        reason = "HealthDamage";
    }
    if (snapshot.health >= 0)
    {
        prevHealth_ = snapshot.health;
    }
    if (snapshot.healthCore >= 0)
    {
        prevHealthCore_ = snapshot.healthCore;
    }

    if (config.showOnCoreDrop)
    {
        if (UpdateCoreAnchor(snapshot.healthCore, playerCoreAnchors_[0], config.coreDropThreshold) && !reason) reason = "CoreDrop";
        if (UpdateCoreAnchor(snapshot.staminaCore, playerCoreAnchors_[1], config.coreDropThreshold) && !reason) reason = "CoreDrop";
        if (UpdateCoreAnchor(snapshot.deadEyeCore, playerCoreAnchors_[2], config.coreDropThreshold) && !reason) reason = "CoreDrop";
    }
    else
    {
        playerCoreAnchors_ = {snapshot.healthCore, snapshot.staminaCore, snapshot.deadEyeCore};
    }

    if (snapshot.isOnMount)
    {
        if (!wasOnMount_)
        {
            mountCoreAnchors_ = {snapshot.mountHealthCore, snapshot.mountStaminaCore};
        }
        else if (config.showOnCoreDrop)
        {
            if (UpdateCoreAnchor(snapshot.mountHealthCore, mountCoreAnchors_[0], config.coreDropThreshold) && !reason) reason = "MountCoreDrop";
            if (UpdateCoreAnchor(snapshot.mountStaminaCore, mountCoreAnchors_[1], config.coreDropThreshold) && !reason) reason = "MountCoreDrop";
        }
        else
        {
            mountCoreAnchors_ = {snapshot.mountHealthCore, snapshot.mountStaminaCore};
        }
    }
    wasOnMount_ = snapshot.isOnMount;

    if (config.showBrieflyOnMountChange && mountedOrInVehicle != wasMountedOrInVehicle_ && !reason)
    {
        reason = "MountChange";
    }
    wasMountedOrInVehicle_ = mountedOrInVehicle;

    bool waypointMoved = false;
    if (snapshot.waypointActive && wasWaypointActive_ &&
        snapshot.hasWaypointCoords && hasPrevWaypointCoords_)
    {
        const float wdx = snapshot.waypointX - prevWaypointX_;
        const float wdy = snapshot.waypointY - prevWaypointY_;
        waypointMoved = (wdx * wdx + wdy * wdy) > 4.0f;
    }
    if ((config.showBrieflyOnWaypointSet || config.showOnRouteJunctions) &&
        snapshot.waypointActive && (!wasWaypointActive_ || waypointMoved) && !reason)
    {
        reason = "WaypointSet";
    }
    wasWaypointActive_ = snapshot.waypointActive;
    if (snapshot.waypointActive && snapshot.hasWaypointCoords)
    {
        hasPrevWaypointCoords_ = true;
        prevWaypointX_ = snapshot.waypointX;
        prevWaypointY_ = snapshot.waypointY;
    }
    else
    {
        hasPrevWaypointCoords_ = false;
        prevWaypointX_ = 0.0f;
        prevWaypointY_ = 0.0f;
    }
    if (waypointMoved)
    {
        wasFarFromRouteDest_ = false;
    }

    if (config.showOnRouteJunctions && snapshot.gpsRouteActive && !wasGpsRouteActive_ && !reason)
    {
        reason = "RouteStart";
    }
    wasGpsRouteActive_ = snapshot.gpsRouteActive;

    const bool routeActive = snapshot.waypointActive || snapshot.gpsRouteActive;
    if (!routeActive)
    {
        wasFarFromRouteDest_ = false;
    }
    else if (snapshot.routeRemainingM > 80.0f)
    {
        wasFarFromRouteDest_ = true;
    }
    else if (config.showOnRouteJunctions && wasFarFromRouteDest_ &&
             snapshot.routeRemainingM >= 0.0f && snapshot.routeRemainingM <= 60.0f && !reason)
    {
        reason = "RouteArrival";
        wasFarFromRouteDest_ = false;
    }

    return reason;
}

RadarEvaluation DynamicMinimapController::Evaluate(const GameSnapshot& snapshot, const ModConfig& config) noexcept
{
    RadarEvaluation result;

    const char* yieldReason = nullptr;
    if (!snapshot.playerExists) yieldReason = "Yield:NoPlayer";
    else if (snapshot.playerDead) yieldReason = "Yield:Dead";
    else if (snapshot.pauseMenuActive) yieldReason = "Yield:PauseMenu";
    else if (snapshot.screenFadedOut) yieldReason = "Yield:FadeOut";
    else if (snapshot.cinematicCamRendering) yieldReason = "Yield:CinematicCam";
    else if (!snapshot.gameplayCamRendering) yieldReason = "Yield:NoGameplayCam";
    else if (!snapshot.playerControlOn) yieldReason = "Yield:NoControl";

    if (yieldReason != nullptr)
    {
        if (!snapshot.playerExists || snapshot.playerDead || snapshot.screenFadedOut)
        {
            ResetBaselines();
        }

        // Only Dynamic mode restores the radar in the pause menu; AlwaysOff
        // must keep it hidden even while the pause menu is open.
        if (mode_ == ModMode::Dynamic && snapshot.pauseMenuActive && modHidRadar_)
        {
            modHidRadar_ = false;
            result.action = RadarDecisionAction::ShowRadar;
            result.reason = "Yield:PauseMenuRestore";
            return result;
        }

        result.action = RadarDecisionAction::NoOpYield;
        result.reason = yieldReason;
        return result;
    }

    if (mode_ == ModMode::AlwaysOn)
    {
        UpdateAndCheckEdgeTriggers(snapshot, config);
        if (modHidRadar_)
        {
            modHidRadar_ = false;
            result.action = RadarDecisionAction::ShowRadar;
            result.reason = "AlwaysOnRestore";
        }
        else
        {
            result.action = RadarDecisionAction::NoOpYield;
            result.reason = "AlwaysOnYield";
        }
        return result;
    }

    if (mode_ == ModMode::AlwaysOff)
    {
        UpdateAndCheckEdgeTriggers(snapshot, config);
        modHidRadar_ = true;
        result.action = RadarDecisionAction::HideRadar;
        result.reason = "AlwaysOff";
        return result;
    }

    // Dynamic mode
    bool combatContext = false;
    const char* continuousReason = "None";
    const bool continuousActive = HasActiveContinuousTrigger(snapshot, config, combatContext, continuousReason);
    const char* edgeReason = UpdateAndCheckEdgeTriggers(snapshot, config);

    if (continuousActive)
    {
        const uint64_t duration =
            (std::strcmp(continuousReason, "HorseWhistle") == 0 && config.horseWhistleDurationMs > 0)
                ? config.horseWhistleDurationMs
                : config.lingerDurationMs;
        ForceRevealFor(snapshot.timestampMs, duration);
    }
    if (edgeReason != nullptr)
    {
        const uint64_t edgeDuration =
            (std::strcmp(edgeReason, "MissionObjective") == 0 && config.missionObjectiveDurationMs > 0)
                ? config.missionObjectiveDurationMs
                : config.eventFlashDurationMs;
        ForceRevealFor(snapshot.timestampMs, edgeDuration);
    }

    const bool animalKilledEvent = config.showOnAnimalKilled && snapshot.animalKilled;
    if (animalKilledEvent)
    {
        const uint64_t animalDuration =
            (config.animalKillDurationMs > 0) ? config.animalKillDurationMs : config.eventFlashDurationMs;
        ForceRevealFor(snapshot.timestampMs, animalDuration);
    }

    const bool shouldShow = continuousActive || animalKilledEvent || (snapshot.timestampMs < holdVisibleUntilMs_);
    result.inCombatContext = combatContext;

    if (shouldShow)
    {
        modHidRadar_ = false;
        result.action = RadarDecisionAction::ShowRadar;
        if (continuousActive)
        {
            result.reason = continuousReason;
        }
        else if (animalKilledEvent)
        {
            result.reason = "AnimalKilled";
        }
        else if (edgeReason != nullptr)
        {
            result.reason = edgeReason;
        }
        else
        {
            result.reason = "Linger";
        }
    }
    else
    {
        modHidRadar_ = true;
        result.action = RadarDecisionAction::HideRadar;
        result.reason = "Hidden";
    }

    return result;
}
