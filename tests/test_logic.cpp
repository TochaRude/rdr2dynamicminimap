#include "Config.h"
#include "DynamicLogic.h"
#include "Joaat.h"

#include <cstdlib>
#include <cstring>
#include <iostream>
#include <sstream>
#include <string>

#define CHECK(cond)                                                              \
    do                                                                           \
    {                                                                            \
        if (!(cond))                                                             \
        {                                                                        \
            std::cerr << "Test assertion failed (" << __FILE__ << ":" << __LINE__ \
                      << "): " << #cond << std::endl;                            \
            std::exit(1);                                                        \
        }                                                                        \
    } while (false)

#ifdef assert
#undef assert
#endif
#define assert(cond) CHECK(cond)

namespace
{
GameSnapshot MakeCalmSnapshot(uint64_t t)
{
    GameSnapshot s;
    s.timestampMs = t;
    s.playerExists = true;
    s.playerDead = false;
    s.playerControlOn = true;
    s.pauseMenuActive = false;
    s.gameplayCamRendering = true;
    s.cinematicCamRendering = false;
    s.screenFadedOut = false;
    s.health = 100;
    s.healthCore = 100;
    s.staminaCore = 100;
    s.deadEyeCore = 100;
    s.staminaRatio = 1.0f;
    s.mainHandWeapon = Joaat("WEAPON_UNARMED");
    s.offHandWeapon = Joaat("WEAPON_UNARMED");
    return s;
}

void TestJoaatAndUtilityFilter()
{
    assert(Joaat("WEAPON_UNARMED") == 0xA2719263u);
    assert(Joaat("weapon_unarmed") == Joaat("WEAPON_UNARMED"));
    assert(IsPeacefulUtilityWeapon(0u));
    assert(IsPeacefulUtilityWeapon(Joaat("WEAPON_UNARMED")));
    assert(IsPeacefulUtilityWeapon(Joaat("WEAPON_MELEE_LANTERN")));
    assert(IsPeacefulUtilityWeapon(Joaat("WEAPON_KIT_BINOCULARS")));
    assert(IsPeacefulUtilityWeapon(Joaat("WEAPON_FISHINGROD")));
    assert(!IsPeacefulUtilityWeapon(Joaat("WEAPON_REVOLVER_CATTLEMAN")));
    assert(!IsPeacefulUtilityWeapon(Joaat("WEAPON_REPEATER_CARBINE")));
}

void TestCalmAndLingerBehavior()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Initial calm state hides radar.
    auto eval = ctrl.Evaluate(MakeCalmSnapshot(1000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);
    assert(std::strcmp(eval.reason, "Hidden") == 0);
    assert(ctrl.DidModHideRadar());

    // Pressing Alt / D-pad Down reveals radar and holds it for lingerDurationMs.
    auto revealSnap = MakeCalmSnapshot(2000);
    revealSnap.revealHudPressed = true;
    eval = ctrl.Evaluate(revealSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "RevealHud") == 0);
    assert(!ctrl.DidModHideRadar());

    // Still visible at t = 6999 (2000 + 5000 - 1).
    eval = ctrl.Evaluate(MakeCalmSnapshot(6999), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    // Hidden again at t = 7000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(7000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);
    assert(std::strcmp(eval.reason, "Hidden") == 0);
    assert(ctrl.DidModHideRadar());

    // Default AlwaysShowWithWaypoint == true keeps radar visible while waypoint is active.
    assert(cfg.alwaysShowWithWaypoint == true);
    auto wpSnap = MakeCalmSnapshot(8000);
    wpSnap.waypointActive = true;
    eval = ctrl.Evaluate(wpSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "AlwaysWithWaypoint") == 0);

    wpSnap.timestampMs = 60000;
    eval = ctrl.Evaluate(wpSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "AlwaysWithWaypoint") == 0);

    // Once waypoint disappears, radar lingers for lingerDurationMs and then hides.
    eval = ctrl.Evaluate(MakeCalmSnapshot(61000), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(65000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);
    assert(std::strcmp(eval.reason, "Hidden") == 0);
}

void TestCombatAndWeapons()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline frame
    assert(ctrl.Evaluate(MakeCalmSnapshot(100), cfg).action == RadarDecisionAction::HideRadar);

    // Holstered weapon hash (isArmed == false) should NOT trigger minimap.
    auto holsteredSnap = MakeCalmSnapshot(150);
    holsteredSnap.isArmed = false;
    holsteredSnap.mainHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
    assert(ctrl.Evaluate(holsteredSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Lantern should NOT trigger minimap when ignoreUtilityItems == true.
    auto lanternSnap = MakeCalmSnapshot(200);
    lanternSnap.isArmed = true;
    lanternSnap.mainHandWeapon = Joaat("WEAPON_MELEE_LANTERN");
    assert(ctrl.Evaluate(lanternSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Off-hand revolver MUST trigger minimap when armed.
    auto revolverSnap = MakeCalmSnapshot(300);
    revolverSnap.isArmed = true;
    revolverSnap.offHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
    auto eval = ctrl.Evaluate(revolverSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "WeaponDrawn") == 0);

    // Wait out linger.
    assert(ctrl.Evaluate(MakeCalmSnapshot(6000), cfg).action == RadarDecisionAction::HideRadar);

    // Combat sets combatContext = true.
    auto combatSnap = MakeCalmSnapshot(6100);
    combatSnap.inCombat = true;
    eval = ctrl.Evaluate(combatSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(eval.inCombatContext);
    assert(std::strcmp(eval.reason, "Combat") == 0);

    // Wanted level sets combatContext = true.
    auto wantedSnap = MakeCalmSnapshot(12000);
    wantedSnap.wantedLevel = 1;
    eval = ctrl.Evaluate(wantedSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(eval.inCombatContext);
    assert(std::strcmp(eval.reason, "Wanted") == 0);

    // Dead Eye and Eagle Eye trigger checks.
    assert(ctrl.Evaluate(MakeCalmSnapshot(18000), cfg).action == RadarDecisionAction::HideRadar);
    auto deadEyeSnap = MakeCalmSnapshot(18100);
    deadEyeSnap.inDeadEye = true;
    eval = ctrl.Evaluate(deadEyeSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(eval.inCombatContext);
    assert(std::strcmp(eval.reason, "DeadEye") == 0);

    assert(ctrl.Evaluate(MakeCalmSnapshot(24000), cfg).action == RadarDecisionAction::HideRadar);
    cfg.showInEagleEye = true;
    auto eagleEyeSnap = MakeCalmSnapshot(24100);
    eagleEyeSnap.inEagleEye = true;
    eval = ctrl.Evaluate(eagleEyeSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(!eval.inCombatContext);
    assert(std::strcmp(eval.reason, "EagleEye") == 0);
}

void TestCoreSyncAndDamage()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;
    cfg.coreDropThreshold = 5;
    cfg.criticalCoreThreshold = 15;
    cfg.lowStaminaRatio = 0.25f;
    cfg.fastGallopSpeedMps = 9.5f;

    DynamicMinimapController ctrl(ModMode::Dynamic);
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Health drop triggers eventFlashDurationMs.
    auto dmgSnap = MakeCalmSnapshot(2000);
    dmgSnap.health = 85;
    assert(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::ShowRadar);
    dmgSnap.timestampMs = 6499;
    assert(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::ShowRadar);
    dmgSnap.timestampMs = 6500;
    assert(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Gradual core drop: 100 -> 97 (no trigger), then 97 -> 95 (cumulative drop = 5 -> trigger).
    auto smallDrop = MakeCalmSnapshot(7000);
    smallDrop.health = 85;
    smallDrop.staminaCore = 97;
    assert(ctrl.Evaluate(smallDrop, cfg).action == RadarDecisionAction::HideRadar);

    auto thresholdDrop = MakeCalmSnapshot(8000);
    thresholdDrop.health = 85;
    thresholdDrop.staminaCore = 95;
    assert(ctrl.Evaluate(thresholdDrop, cfg).action == RadarDecisionAction::ShowRadar);

    // Wait out flash.
    auto settled = MakeCalmSnapshot(13000);
    settled.health = 85;
    settled.staminaCore = 95;
    assert(ctrl.Evaluate(settled, cfg).action == RadarDecisionAction::HideRadar);

    // Low stamina ring (< 25%) keeps radar shown.
    auto lowStam = MakeCalmSnapshot(14000);
    lowStam.health = 85;
    lowStam.staminaCore = 95;
    lowStam.staminaRatio = 0.20f;
    assert(ctrl.Evaluate(lowStam, cfg).action == RadarDecisionAction::ShowRadar);

    // Calm trot on horse: mount change flashes briefly, then hides while trotting calmly.
    auto mountSnap = MakeCalmSnapshot(20000);
    mountSnap.health = 85;
    mountSnap.staminaCore = 95;
    mountSnap.isOnMount = true;
    mountSnap.movementSpeedMps = 4.0f;
    assert(ctrl.Evaluate(mountSnap, cfg).action == RadarDecisionAction::ShowRadar);

    auto calmRide = mountSnap;
    calmRide.timestampMs = 25000;
    assert(ctrl.Evaluate(calmRide, cfg).action == RadarDecisionAction::HideRadar);

    // Fast gallop >= 9.5 m/s shows radar.
    auto gallop = calmRide;
    gallop.timestampMs = 26000;
    gallop.movementSpeedMps = 11.2f;
    assert(ctrl.Evaluate(gallop, cfg).action == RadarDecisionAction::ShowRadar);
}

void TestYieldAndPauseMenuSafety()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Hide during gameplay.
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);
    assert(ctrl.DidModHideRadar());

    // Pause menu restores radar once and clears modHidRadar.
    auto pauseSnap = MakeCalmSnapshot(1500);
    pauseSnap.pauseMenuActive = true;
    assert(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::ShowRadar);
    assert(!ctrl.DidModHideRadar());

    // Subsequent pause frames yield.
    pauseSnap.timestampMs = 1600;
    assert(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::NoOpYield);

    // Cutscene / cinematic cam yields without overriding.
    auto cutscene = MakeCalmSnapshot(2000);
    cutscene.cinematicCamRendering = true;
    auto yieldEval = ctrl.Evaluate(cutscene, cfg);
    assert(yieldEval.action == RadarDecisionAction::NoOpYield);
    assert(std::strcmp(yieldEval.reason, "Yield:CinematicCam") == 0);

    // Mode cycling: Dynamic -> AlwaysOn -> AlwaysOff -> Dynamic (clears stale hold timer)
    assert(ctrl.CycleMode() == ModMode::AlwaysOn);
    assert(ctrl.CycleMode() == ModMode::AlwaysOff);
    assert(ctrl.Evaluate(MakeCalmSnapshot(3000), cfg).action == RadarDecisionAction::HideRadar);
    assert(ctrl.CycleMode() == ModMode::Dynamic);
    assert(ctrl.Evaluate(MakeCalmSnapshot(3100), cfg).action == RadarDecisionAction::HideRadar);
}

void TestHorseWhistleAndAnimalKill()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.horseWhistleDurationMs = 8000;
    cfg.animalKillDurationMs = 6000;
    cfg.animalKillNearbyRadiusM = 20.0f;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline calm state hides radar.
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Pressing H / D-Pad Up to whistle for horse shows radar for horseWhistleDurationMs (8000 ms).
    auto whistleSnap = MakeCalmSnapshot(2000);
    whistleSnap.horseWhistlePressed = true;
    auto eval = ctrl.Evaluate(whistleSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "HorseWhistle") == 0);

    // Still lingering at t = 9999 (2000 + 8000 - 1), hidden at t = 10000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(9999), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(10000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);

    // AnimalKillTracker tests:
    AnimalKillTracker tracker;

    // Initial scan: pre-existing dead carcass (100) must NOT trigger. Alive animals: 101, 102, 103.
    assert(!tracker.Update({
        {100, true, true, 5.0f},
        {101, false, false, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Long-range hunting kill by player (101) triggers once.
    assert(tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Same dead corpse (101) does NOT re-trigger on subsequent ticks.
    assert(!tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Nearby accidental roadkill (102, killedByPlayer == false, distance == 8m <= 20m) triggers!
    assert(tracker.Update({
        {101, true, true, 120.0f},
        {102, true, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Far-away NPC animal death (103, killedByPlayer == false, distance == 45m > 20m) does NOT trigger.
    assert(!tracker.Update({
        {101, true, true, 120.0f},
        {102, true, false, 8.0f},
        {103, true, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Controller holds AnimalKilled for animalKillDurationMs (6000 ms).
    auto killSnap = MakeCalmSnapshot(11000);
    killSnap.animalKilled = true;
    eval = ctrl.Evaluate(killSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "AnimalKilled") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(16999), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(17000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);
}

void TestNearbyEnemiesAndRandomEncounters()
{
    ModConfig cfg;
    cfg.showOnNearbyEnemies = true;
    cfg.enemyDetectionRadiusM = 65.0f;
    cfg.showOnRandomEncounters = true;
    cfg.randomEncounterRadiusM = 75.0f;

    // 1. Unalerted hostile human inside radius (even without blip) -> nearbyEnemy
    NearbyPedSample hostileHuman;
    hostileHuman.handle = 201;
    hostileHuman.isHuman = true;
    hostileHuman.relationship = 5;
    hostileHuman.distanceM = 40.0f;
    auto res = EvaluateNearbyPeds({hostileHuman}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    // 2. Hostile predator, unblipped snake within 30m, blipped threat animal, and horse/companion filtering
    NearbyPedSample hostileWolf;
    hostileWolf.handle = 202;
    hostileWolf.isHuman = false;
    hostileWolf.relationship = 5;
    hostileWolf.hasBlip = false;
    hostileWolf.distanceM = 25.0f;
    res = EvaluateNearbyPeds({hostileWolf}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample closeSnake;
    closeSnake.handle = 208;
    closeSnake.isHuman = false;
    closeSnake.isPredatorModel = true;
    closeSnake.relationship = 3;
    closeSnake.hasBlip = false;
    closeSnake.distanceM = 20.0f;
    res = EvaluateNearbyPeds({closeSnake}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample farSnake = closeSnake;
    farSnake.handle = 209;
    farSnake.distanceM = 45.0f;
    res = EvaluateNearbyPeds({farSnake}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample blippedPredator;
    blippedPredator.handle = 210;
    blippedPredator.isHuman = false;
    blippedPredator.relationship = 3;
    blippedPredator.hasBlip = true;
    blippedPredator.distanceM = 35.0f;
    res = EvaluateNearbyPeds({blippedPredator}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample blippedHorse;
    blippedHorse.handle = 211;
    blippedHorse.isHuman = false;
    blippedHorse.isHorse = true;
    blippedHorse.relationship = 3;
    blippedHorse.hasBlip = true;
    blippedHorse.distanceM = 15.0f;
    res = EvaluateNearbyPeds({blippedHorse}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample companionAnimal;
    companionAnimal.handle = 212;
    companionAnimal.isHuman = false;
    companionAnimal.relationship = 0;
    companionAnimal.hasBlip = true;
    companionAnimal.distanceM = 10.0f;
    res = EvaluateNearbyPeds({companionAnimal}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    assert(IsKnownPredatorModel(Joaat("A_C_Snake_01")));
    assert(IsKnownPredatorModel(Joaat("A_C_SnakeBlackTailRattle_01")));
    assert(!IsKnownPredatorModel(Joaat("A_C_Deer_01")));

    // 3. Dead or out-of-range enemies -> ignored
    NearbyPedSample deadEnemy = hostileHuman;
    deadEnemy.isDead = true;
    NearbyPedSample farEnemy = hostileHuman;
    farEnemy.handle = 203;
    farEnemy.distanceM = 80.0f;
    res = EvaluateNearbyPeds({deadEnemy, farEnemy}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    // 4. Neutral human with white-dot blip inside radius -> randomEncounter
    NearbyPedSample strangerEvent;
    strangerEvent.handle = 204;
    strangerEvent.isHuman = true;
    strangerEvent.hasBlip = true;
    strangerEvent.relationship = 3;
    strangerEvent.distanceM = 50.0f;
    res = EvaluateNearbyPeds({strangerEvent}, cfg);
    assert(!res.nearbyEnemy && res.randomEncounter);

    // 5. Camp companion (0/1) with blip & player mount with blip -> ignored
    NearbyPedSample companion = strangerEvent;
    companion.handle = 205;
    companion.relationship = 0;
    NearbyPedSample respectCompanion = strangerEvent;
    respectCompanion.handle = 206;
    respectCompanion.relationship = 1;
    NearbyPedSample playerHorse = strangerEvent;
    playerHorse.handle = 207;
    playerHorse.isHuman = false;
    playerHorse.isPlayerMount = true;
    res = EvaluateNearbyPeds({companion, respectCompanion, playerHorse}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    // 6. Controller evaluation for NearbyEnemy and RandomEncounter
    DynamicMinimapController ctrl(ModMode::Dynamic);
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    auto enemySnap = MakeCalmSnapshot(2000);
    enemySnap.nearbyEnemyDetected = true;
    auto eval = ctrl.Evaluate(enemySnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(eval.inCombatContext);
    assert(std::strcmp(eval.reason, "NearbyEnemy") == 0);

    assert(ctrl.Evaluate(MakeCalmSnapshot(8000), cfg).action == RadarDecisionAction::HideRadar);

    auto encounterSnap = MakeCalmSnapshot(8100);
    encounterSnap.randomEncounterDetected = true;
    eval = ctrl.Evaluate(encounterSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(!eval.inCombatContext);
    assert(std::strcmp(eval.reason, "RandomEncounter") == 0);
}

void TestMissionRouteAndObjective()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;
    cfg.missionObjectiveDurationMs = 7000;
    cfg.showOnMissionRoute = true;
    cfg.showOnMissionObjective = true;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline frame with an already-cached objective must NOT trigger.
    auto baseSnap = MakeCalmSnapshot(1000);
    baseSnap.missionObjectiveHash = Joaat("OBJ_RIDE_TO_CAMP");
    assert(ctrl.Evaluate(baseSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Changing to a new mission objective triggers MissionObjective for 7000 ms.
    auto newObjSnap = MakeCalmSnapshot(2000);
    newObjSnap.missionObjectiveHash = Joaat("OBJ_ROB_TRAIN");
    auto eval = ctrl.Evaluate(newObjSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "MissionObjective") == 0);

    // Still visible at t = 8999 (2000 + 7000 - 1), hidden at t = 9000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(8999), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    // Clearing objective hash to 0 does NOT trigger.
    eval = ctrl.Evaluate(MakeCalmSnapshot(9000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);

    // Yellow mission GPS route (waypointActive == false) keeps radar visible as MissionRoute.
    auto routeSnap = MakeCalmSnapshot(10000);
    routeSnap.gpsRouteActive = true;
    eval = ctrl.Evaluate(routeSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "MissionRoute") == 0);

    routeSnap.timestampMs = 40000;
    eval = ctrl.Evaluate(routeSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "MissionRoute") == 0);

    // Route ends -> lingers then hides.
    eval = ctrl.Evaluate(MakeCalmSnapshot(41000), cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);
    eval = ctrl.Evaluate(MakeCalmSnapshot(45000), cfg);
    assert(eval.action == RadarDecisionAction::HideRadar);

    // When alwaysShowWithWaypoint == false, a player waypoint's own GPS route must not trigger MissionRoute.
    cfg.alwaysShowWithWaypoint = false;
    cfg.showBrieflyOnWaypointSet = false;
    auto playerWpSnap = MakeCalmSnapshot(46000);
    playerWpSnap.waypointActive = true;
    playerWpSnap.gpsRouteActive = true;
    assert(ctrl.Evaluate(playerWpSnap, cfg).action == RadarDecisionAction::HideRadar);
}

void TestIniParser()
{
    std::istringstream ini(
        "\xEF\xBB\xBF; header comment\n"
        "[General]\n"
        "InitialMode = AlwaysOn # inline comment\n"
        "LingerDurationMs = 7500\n"
        "EventFlashDurationMs = 3000\n"
        "CombatRadarZoom = 120\n"
        "EnableLogging = true\n"
        "[Triggers]\n"
        "IgnoreUtilityItems = no\n"
        "ShowInEagleEye = 1\n"
        "ShowOnAnimalKilled = false\n"
        "AnimalKillDurationMs = 4200\n"
        "AnimalKillNearbyRadiusM = 12.5\n"
        "ShowOnNearbyEnemies = false\n"
        "EnemyDetectionRadiusM = 55.0\n"
        "ShowOnRandomEncounters = false\n"
        "RandomEncounterRadiusM = 90.0\n"
        "[CoreSync]\n"
        "CoreDropThreshold = 10\n"
        "LowStaminaRatio = 0.35\n"
        "FastGallopSpeedMps = 11.0\n"
        "[Navigation]\n"
        "ShowOnHorseWhistle = false\n"
        "HorseWhistleDurationMs = 9500\n"
        "AlwaysShowWithWaypoint = false\n"
        "ShowOnMissionRoute = false\n"
        "ShowOnMissionObjective = false\n"
        "MissionObjectiveDurationMs = 8500\n"
        "[Hotkeys]\n"
        "ToggleModeKey = F8\n"
        "ReloadConfigKey = 0x7A\n");

    const ModConfig cfg = LoadConfigFromStream(ini);
    assert(cfg.initialMode == ModMode::AlwaysOn);
    assert(cfg.lingerDurationMs == 7500);
    assert(cfg.eventFlashDurationMs == 3000);
    assert(cfg.combatRadarZoom == 120);
    assert(cfg.enableLogging == true);
    assert(cfg.ignoreUtilityItems == false);
    assert(cfg.showInEagleEye == true);
    assert(cfg.showOnAnimalKilled == false);
    assert(cfg.animalKillDurationMs == 4200);
    assert(cfg.animalKillNearbyRadiusM > 12.4f && cfg.animalKillNearbyRadiusM < 12.6f);
    assert(cfg.showOnNearbyEnemies == false);
    assert(cfg.enemyDetectionRadiusM > 54.9f && cfg.enemyDetectionRadiusM < 55.1f);
    assert(cfg.showOnRandomEncounters == false);
    assert(cfg.randomEncounterRadiusM > 89.9f && cfg.randomEncounterRadiusM < 90.1f);
    assert(cfg.coreDropThreshold == 10);
    assert(cfg.lowStaminaRatio > 0.34f && cfg.lowStaminaRatio < 0.36f);
    assert(cfg.fastGallopSpeedMps > 10.9f && cfg.fastGallopSpeedMps < 11.1f);
    assert(cfg.showOnHorseWhistle == false);
    assert(cfg.horseWhistleDurationMs == 9500);
    assert(cfg.alwaysShowWithWaypoint == false);
    assert(cfg.showOnMissionRoute == false);
    assert(cfg.showOnMissionObjective == false);
    assert(cfg.missionObjectiveDurationMs == 8500);
    assert(cfg.toggleModeKey == 0x77); // F8
    assert(cfg.reloadConfigKey == 0x7A); // F11
    assert(ParseVirtualKey("None", 0x78) == 0);
    assert(ParseVirtualKey("VK_F10", 0) == 0x79);
}
} // namespace

int main()
{
    TestJoaatAndUtilityFilter();
    TestCalmAndLingerBehavior();
    TestCombatAndWeapons();
    TestCoreSyncAndDamage();
    TestYieldAndPauseMenuSafety();
    TestHorseWhistleAndAnimalKill();
    TestNearbyEnemiesAndRandomEncounters();
    TestMissionRouteAndObjective();
    TestIniParser();

    std::cout << "All DynamicMinimap unit tests passed!" << std::endl;
    return 0;
}
