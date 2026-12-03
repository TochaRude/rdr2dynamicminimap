#pragma once

#include <cstdint>
#include <filesystem>
#include <istream>
#include <string>

enum class ModMode
{
    Dynamic = 0,
    AlwaysOn = 1,
    AlwaysOff = 2
};

struct ModConfig
{
    // [General]
    ModMode initialMode = ModMode::Dynamic;
    uint64_t lingerDurationMs = 5000;
    uint64_t eventFlashDurationMs = 4500;
    int combatRadarZoom = 0;
    bool enableLogging = false;

    // [Triggers]
    bool showOnRevealHudKey = true;
    bool showOnWeaponWheel = true;
    bool showInCombat = true;
    bool showWhenWanted = true;
    bool showWhenAimingOrShooting = true;
    bool showWhenWeaponDrawn = true;
    bool ignoreUtilityItems = true;
    bool showInDeadEye = true;
    bool showInEagleEye = false;
    bool showOnAnimalKilled = true;
    uint64_t animalKillDurationMs = 6000;
    float animalKillNearbyRadiusM = 20.0f;
    bool showOnNearbyEnemies = true;
    float enemyDetectionRadiusM = 65.0f;
    bool showOnRandomEncounters = true;
    float randomEncounterRadiusM = 110.0f;

    // [CoreSync]
    bool showOnHealthDamage = true;
    bool showOnRagdoll = true;
    bool showOnCoreDrop = true;
    int coreDropThreshold = 5;
    bool showOnLowCore = true;
    int criticalCoreThreshold = 15;
    bool showOnLowStamina = true;
    float lowStaminaRatio = 0.25f;
    bool showOnSprinting = true;
    bool showOnFastGallop = true;
    float fastGallopSpeedMps = 9.5f;

    // [Navigation]
    bool showBrieflyOnMountChange = true;
    bool alwaysShowOnMount = false;
    bool showOnHorseWhistle = true;
    uint64_t horseWhistleDurationMs = 8000;
    bool showBrieflyOnWaypointSet = true;
    bool alwaysShowWithWaypoint = true;
    bool showOnMissionRoute = true;
    bool showOnRouteJunctions = true;
    float routeJunctionLookaheadM = 35.0f;
    float routeJunctionAngleDeg = 50.0f;
    bool showOnMissionObjective = true;
    uint64_t missionObjectiveDurationMs = 7000;
    bool alwaysShowInMission = false;

    // [Hotkeys]
    uint32_t toggleModeKey = 0x78;   // VK_F9
    uint32_t reloadConfigKey = 0x79; // VK_F10
};

ModConfig LoadConfigFromStream(std::istream& input);
ModConfig LoadConfigFromFile(const std::filesystem::path& path);
const char* ModeToString(ModMode mode) noexcept;
uint32_t ParseVirtualKey(const std::string& value, uint32_t fallback);
