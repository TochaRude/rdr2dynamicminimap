#pragma once

#include "Config.h"
#include "Joaat.h"

#include <array>
#include <cstdint>
#include <unordered_set>
#include <vector>

struct GameSnapshot
{
    uint64_t timestampMs = 0;

    bool playerExists = false;
    bool playerDead = false;
    bool playerControlOn = true;

    bool pauseMenuActive = false;
    bool gameplayCamRendering = true;
    bool cinematicCamRendering = false;
    bool screenFadedOut = false;

    bool revealHudPressed = false;
    bool weaponWheelPressed = false;
    bool horseWhistlePressed = false;
    bool animalKilled = false;
    bool nearbyEnemyDetected = false;
    bool randomEncounterDetected = false;

    bool inCombat = false;
    bool inMeleeCombat = false;
    bool isShooting = false;
    bool isAiming = false;
    int wantedLevel = 0;

    bool isArmed = false;
    uint32_t mainHandWeapon = 0;
    uint32_t offHandWeapon = 0;

    bool inDeadEye = false;
    bool inEagleEye = false;

    int health = 0;
    int healthCore = 100;
    int staminaCore = 100;
    int deadEyeCore = 100;
    float staminaRatio = 1.0f;

    bool isRagdoll = false;
    bool isBeingJacked = false;
    bool isSprinting = false;

    bool isOnMount = false;
    bool isInVehicle = false;
    float movementSpeedMps = 0.0f;

    int mountHealthCore = 100;
    int mountStaminaCore = 100;
    float mountStaminaRatio = 1.0f;

    bool waypointActive = false;
    bool hasWaypointCoords = false;
    float waypointX = 0.0f;
    float waypointY = 0.0f;
    bool gpsRouteActive = false;
    bool routeJunctionAhead = false;
    float routeRemainingM = -1.0f;
    uint32_t missionObjectiveHash = 0;
    bool inMission = false;
};

enum class RadarDecisionAction
{
    NoOpYield,
    ShowRadar,
    HideRadar
};

struct RadarEvaluation
{
    RadarDecisionAction action = RadarDecisionAction::NoOpYield;
    bool inCombatContext = false;
    const char* reason = "None";
};

struct AnimalSample
{
    int handle = 0;
    bool isDead = false;
    bool killedByPlayer = false;
    float distanceM = 0.0f;
};

struct NearbyPedSample
{
    int handle = 0;
    bool isDead = false;
    bool isHuman = false;
    bool isHorse = false;
    PredatorClass predatorClass = PredatorClass::None;
    bool predatorAlerted = false;
    bool isPlayer = false;
    bool isPlayerMount = false;
    bool hasBlip = false;
    bool inCombatWithPlayer = false;
    int relationship = 255; // 0=Companion, 1=Respect, 2=Like, 3=Neutral, 4=Dislike, 5=Hate
    float distanceM = 0.0f;
};

struct ThreatDebugInfo
{
    const char* rule = "None";
    bool isHuman = false;
    bool isDead = false;
    bool hasBlip = false;
    bool inCombat = false;
    bool predatorAlerted = false;
    int relationship = 255;
    float distanceM = 0.0f;
};

struct WorldThreatResult
{
    bool nearbyEnemy = false;
    bool randomEncounter = false;
    ThreatDebugInfo enemyDebug;
    ThreatDebugInfo encounterDebug;
};

struct RoadNodeSample
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
    float headingDeg = 0.0f;
};

float RoadAxisAngleDiffDeg(float h1, float h2) noexcept;
bool DetectRoadJunction(
    const std::vector<RoadNodeSample>& nodes,
    float minAngleDiffDeg,
    float maxClusterRadiusM = 14.0f) noexcept;

WorldThreatResult EvaluateNearbyPeds(const std::vector<NearbyPedSample>& peds, const ModConfig& config) noexcept;

class AnimalKillTracker
{
public:
    void Reset() noexcept;
    bool Update(const std::vector<AnimalSample>& samples, float nearbyRadiusM);

private:
    bool initialized_ = false;
    std::unordered_set<int> knownDead_;
    std::unordered_set<int> knownAlive_;
};

class DynamicMinimapController
{
public:
    explicit DynamicMinimapController(ModMode initialMode = ModMode::Dynamic) noexcept;

    ModMode GetMode() const noexcept { return mode_; }
    void SetMode(ModMode mode) noexcept { mode_ = mode; }
    ModMode CycleMode() noexcept;

    void ForceRevealFor(uint64_t nowMs, uint64_t durationMs) noexcept;
    void ResetBaselines() noexcept;

    bool DidModHideRadar() const noexcept { return modHidRadar_; }
    void ClearModHidRadar() noexcept { modHidRadar_ = false; }

    RadarEvaluation Evaluate(const GameSnapshot& snapshot, const ModConfig& config) noexcept;

private:
    bool HasDrawnCombatWeapon(const GameSnapshot& snapshot, const ModConfig& config) const noexcept;
    bool HasActiveContinuousTrigger(const GameSnapshot& snapshot, const ModConfig& config, bool& outCombatContext, const char*& outReason) const noexcept;
    const char* UpdateAndCheckEdgeTriggers(const GameSnapshot& snapshot, const ModConfig& config) noexcept;

    ModMode mode_ = ModMode::Dynamic;
    uint64_t holdVisibleUntilMs_ = 0;
    bool modHidRadar_ = false;

    bool initializedBaseline_ = false;
    int prevHealth_ = 0;
    int prevHealthCore_ = 100;
    std::array<int, 3> playerCoreAnchors_{100, 100, 100};
    bool wasOnMount_ = false;
    std::array<int, 2> mountCoreAnchors_{100, 100};
    bool wasMountedOrInVehicle_ = false;
    bool wasWaypointActive_ = false;
    bool hasPrevWaypointCoords_ = false;
    float prevWaypointX_ = 0.0f;
    float prevWaypointY_ = 0.0f;
    bool wasGpsRouteActive_ = false;
    bool wasFarFromRouteDest_ = false;
    uint32_t prevObjectiveHash_ = 0;
};
