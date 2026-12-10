#include "Config.h"
#include "DynamicLogic.h"
#include "Joaat.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <limits>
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
    CHECK(Joaat("WEAPON_UNARMED") == 0xA2719263u);
    CHECK(Joaat("weapon_unarmed") == Joaat("WEAPON_UNARMED"));
    CHECK(IsPeacefulUtilityWeapon(0u));
    CHECK(IsPeacefulUtilityWeapon(Joaat("WEAPON_UNARMED")));
    CHECK(IsPeacefulUtilityWeapon(Joaat("WEAPON_MELEE_LANTERN")));
    CHECK(IsPeacefulUtilityWeapon(Joaat("WEAPON_KIT_BINOCULARS")));
    CHECK(IsPeacefulUtilityWeapon(Joaat("WEAPON_FISHINGROD")));
    CHECK(!IsPeacefulUtilityWeapon(Joaat("WEAPON_REVOLVER_CATTLEMAN")));
    CHECK(!IsPeacefulUtilityWeapon(Joaat("WEAPON_REPEATER_CARBINE")));
}

void TestCalmAndLingerBehavior()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Initial calm state hides radar.
    auto eval = ctrl.Evaluate(MakeCalmSnapshot(1000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);
    CHECK(std::strcmp(eval.reason, "Hidden") == 0);
    CHECK(ctrl.DidModHideRadar());

    // Pressing Alt / D-pad Down reveals radar and holds it for lingerDurationMs.
    auto revealSnap = MakeCalmSnapshot(2000);
    revealSnap.revealHudPressed = true;
    eval = ctrl.Evaluate(revealSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "RevealHud") == 0);
    CHECK(!ctrl.DidModHideRadar());

    // Still visible at t = 6999 (2000 + 5000 - 1).
    eval = ctrl.Evaluate(MakeCalmSnapshot(6999), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    // Hidden again at t = 7000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(7000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);
    CHECK(std::strcmp(eval.reason, "Hidden") == 0);
    CHECK(ctrl.DidModHideRadar());

    // AlwaysShowWithWaypoint == true (with ShowOnRouteJunctions == false) keeps radar visible while waypoint is active.
    CHECK(cfg.alwaysShowWithWaypoint == true);
    cfg.showOnRouteJunctions = false;
    auto wpSnap = MakeCalmSnapshot(8000);
    wpSnap.waypointActive = true;
    eval = ctrl.Evaluate(wpSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "AlwaysWithWaypoint") == 0);

    wpSnap.timestampMs = 60000;
    eval = ctrl.Evaluate(wpSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "AlwaysWithWaypoint") == 0);

    // Once waypoint disappears, radar lingers for lingerDurationMs and then hides.
    eval = ctrl.Evaluate(MakeCalmSnapshot(61000), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(65000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);
    CHECK(std::strcmp(eval.reason, "Hidden") == 0);
}

void TestCombatAndWeapons()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline frame
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(100), cfg).action == RadarDecisionAction::HideRadar);

    // Holstered weapon hash (isArmed == false) should NOT trigger minimap.
    auto holsteredSnap = MakeCalmSnapshot(150);
    holsteredSnap.isArmed = false;
    holsteredSnap.mainHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
    CHECK(ctrl.Evaluate(holsteredSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Lantern should NOT trigger minimap when ignoreUtilityItems == true.
    auto lanternSnap = MakeCalmSnapshot(200);
    lanternSnap.isArmed = true;
    lanternSnap.mainHandWeapon = Joaat("WEAPON_MELEE_LANTERN");
    CHECK(ctrl.Evaluate(lanternSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Off-hand revolver MUST trigger minimap when armed.
    auto revolverSnap = MakeCalmSnapshot(300);
    revolverSnap.isArmed = true;
    revolverSnap.offHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
    auto eval = ctrl.Evaluate(revolverSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "WeaponDrawn") == 0);

    // Wait out linger.
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(6000), cfg).action == RadarDecisionAction::HideRadar);

    // Combat sets combatContext = true.
    auto combatSnap = MakeCalmSnapshot(6100);
    combatSnap.inCombat = true;
    eval = ctrl.Evaluate(combatSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "Combat") == 0);

    // Wanted level sets combatContext = true.
    auto wantedSnap = MakeCalmSnapshot(12000);
    wantedSnap.wantedLevel = 1;
    eval = ctrl.Evaluate(wantedSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "Wanted") == 0);

    // Dead Eye (even with a drawn combat weapon) and Eagle Eye trigger checks.
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(18000), cfg).action == RadarDecisionAction::HideRadar);
    auto deadEyeSnap = MakeCalmSnapshot(18100);
    deadEyeSnap.inDeadEye = true;
    deadEyeSnap.isArmed = true;
    deadEyeSnap.mainHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
    eval = ctrl.Evaluate(deadEyeSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "DeadEye") == 0);

    CHECK(ctrl.Evaluate(MakeCalmSnapshot(24000), cfg).action == RadarDecisionAction::HideRadar);
    cfg.showInEagleEye = true;
    auto eagleEyeSnap = MakeCalmSnapshot(24100);
    eagleEyeSnap.inEagleEye = true;
    eval = ctrl.Evaluate(eagleEyeSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(!eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "EagleEye") == 0);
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
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Health drop triggers eventFlashDurationMs.
    auto dmgSnap = MakeCalmSnapshot(2000);
    dmgSnap.health = 85;
    CHECK(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::ShowRadar);
    dmgSnap.timestampMs = 6499;
    CHECK(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::ShowRadar);
    dmgSnap.timestampMs = 6500;
    CHECK(ctrl.Evaluate(dmgSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Gradual core drop: 100 -> 97 (no trigger), then 97 -> 95 (cumulative drop = 5 -> trigger).
    auto smallDrop = MakeCalmSnapshot(7000);
    smallDrop.health = 85;
    smallDrop.staminaCore = 97;
    CHECK(ctrl.Evaluate(smallDrop, cfg).action == RadarDecisionAction::HideRadar);

    auto thresholdDrop = MakeCalmSnapshot(8000);
    thresholdDrop.health = 85;
    thresholdDrop.staminaCore = 95;
    CHECK(ctrl.Evaluate(thresholdDrop, cfg).action == RadarDecisionAction::ShowRadar);

    // Wait out flash.
    auto settled = MakeCalmSnapshot(13000);
    settled.health = 85;
    settled.staminaCore = 95;
    CHECK(ctrl.Evaluate(settled, cfg).action == RadarDecisionAction::HideRadar);

    // Low stamina ring (< 25%) keeps radar shown.
    auto lowStam = MakeCalmSnapshot(14000);
    lowStam.health = 85;
    lowStam.staminaCore = 95;
    lowStam.staminaRatio = 0.20f;
    CHECK(ctrl.Evaluate(lowStam, cfg).action == RadarDecisionAction::ShowRadar);

    // Calm trot on horse: mount change flashes briefly, then hides while trotting calmly.
    auto mountSnap = MakeCalmSnapshot(20000);
    mountSnap.health = 85;
    mountSnap.staminaCore = 95;
    mountSnap.isOnMount = true;
    mountSnap.movementSpeedMps = 4.0f;
    CHECK(ctrl.Evaluate(mountSnap, cfg).action == RadarDecisionAction::ShowRadar);

    auto calmRide = mountSnap;
    calmRide.timestampMs = 25000;
    CHECK(ctrl.Evaluate(calmRide, cfg).action == RadarDecisionAction::HideRadar);

    // Fast gallop >= 9.5 m/s shows radar.
    auto gallop = calmRide;
    gallop.timestampMs = 26000;
    gallop.movementSpeedMps = 11.2f;
    CHECK(ctrl.Evaluate(gallop, cfg).action == RadarDecisionAction::ShowRadar);
}

void TestYieldAndPauseMenuSafety()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Hide during gameplay.
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);
    CHECK(ctrl.DidModHideRadar());

    // Pause menu restores radar once and clears modHidRadar.
    auto pauseSnap = MakeCalmSnapshot(1500);
    pauseSnap.pauseMenuActive = true;
    CHECK(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::ShowRadar);
    CHECK(!ctrl.DidModHideRadar());

    // Subsequent pause frames yield.
    pauseSnap.timestampMs = 1600;
    CHECK(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::NoOpYield);

    // Cutscene / cinematic cam yields without overriding.
    auto cutscene = MakeCalmSnapshot(2000);
    cutscene.cinematicCamRendering = true;
    auto yieldEval = ctrl.Evaluate(cutscene, cfg);
    CHECK(yieldEval.action == RadarDecisionAction::NoOpYield);
    CHECK(std::strcmp(yieldEval.reason, "Yield:CinematicCam") == 0);

    // Mode cycling: Dynamic -> AlwaysOn -> AlwaysOff -> Dynamic (clears stale hold timer)
    CHECK(ctrl.CycleMode() == ModMode::AlwaysOn);
    CHECK(ctrl.CycleMode() == ModMode::AlwaysOff);
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(3000), cfg).action == RadarDecisionAction::HideRadar);
    CHECK(ctrl.CycleMode() == ModMode::Dynamic);
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(3100), cfg).action == RadarDecisionAction::HideRadar);
}

void TestAlwaysOffIgnoresPauseMenu()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::AlwaysOff);

    // AlwaysOff hides the radar during gameplay...
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);
    CHECK(ctrl.DidModHideRadar());

    // ...and must not be force-shown while the pause menu is open. The mod
    // yields to vanilla here (previously this returned ShowRadar, contradicting
    // AlwaysOff), and hides again once the pause menu closes.
    auto pauseSnap = MakeCalmSnapshot(2000);
    pauseSnap.pauseMenuActive = true;
    CHECK(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::NoOpYield);
    CHECK(ctrl.DidModHideRadar());

    // Closing the pause menu keeps the radar hidden.
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(3000), cfg).action == RadarDecisionAction::HideRadar);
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
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Pressing H / D-Pad Up to whistle for horse shows radar for horseWhistleDurationMs (8000 ms).
    auto whistleSnap = MakeCalmSnapshot(2000);
    whistleSnap.horseWhistlePressed = true;
    auto eval = ctrl.Evaluate(whistleSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "HorseWhistle") == 0);

    // Still lingering at t = 9999 (2000 + 8000 - 1), hidden at t = 10000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(9999), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(10000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);

    // AnimalKillTracker tests:
    AnimalKillTracker tracker;

    // Initial scan: pre-existing dead carcass (100) must NOT trigger. Alive animals: 101, 102, 103.
    CHECK(!tracker.Update({
        {100, true, true, 5.0f},
        {101, false, false, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Long-range hunting kill by player (101) triggers once.
    CHECK(tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Same dead corpse (101) does NOT re-trigger on subsequent ticks.
    CHECK(!tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {102, false, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Nearby accidental roadkill (102, killedByPlayer == false, distance == 8m <= 20m) triggers!
    CHECK(tracker.Update({
        {101, true, true, 120.0f},
        {102, true, false, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Far-away NPC animal death (103, killedByPlayer == false, distance == 45m > 20m) does NOT trigger.
    CHECK(!tracker.Update({
        {101, true, true, 120.0f},
        {102, true, false, 8.0f},
        {103, true, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Corpse streaming: a known dead animal (102) that drops out of the sample list and
    // streams back in must NOT count as a new kill.
    CHECK(!tracker.Update({
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));
    CHECK(!tracker.Update({
        {101, true, true, 120.0f},
        {102, true, true, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Handle recycling: handle 100 (killed long ago) reappears alive, then dies
    // nearby -> that fresh death MUST trigger.
    CHECK(!tracker.Update({
        {100, false, false, 5.0f},
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));
    CHECK(tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Passive 1-HP core decay must NOT trigger HealthDamage, while real damage MUST trigger it.
    DynamicMinimapController hpCtrl(ModMode::Dynamic);
    auto hpBase = MakeCalmSnapshot(20000);
    hpBase.health = 556;
    hpBase.healthCore = 56;
    CHECK(hpCtrl.Evaluate(hpBase, cfg).action == RadarDecisionAction::HideRadar);

    auto coreDecay = MakeCalmSnapshot(21000);
    coreDecay.health = 555;
    coreDecay.healthCore = 55;
    CHECK(hpCtrl.Evaluate(coreDecay, cfg).action == RadarDecisionAction::HideRadar);

    auto realDmg = MakeCalmSnapshot(22000);
    realDmg.health = 545;
    realDmg.healthCore = 55;
    auto dmgEval = hpCtrl.Evaluate(realDmg, cfg);
    CHECK(dmgEval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(dmgEval.reason, "HealthDamage") == 0);

    // Controller holds AnimalKilled for animalKillDurationMs (6000 ms).
    auto killSnap = MakeCalmSnapshot(11000);
    killSnap.animalKilled = true;
    eval = ctrl.Evaluate(killSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "AnimalKilled") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(16999), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    eval = ctrl.Evaluate(MakeCalmSnapshot(17000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);
}

void TestNearbyEnemiesAndRandomEncounters()
{
    ModConfig cfg;
    cfg.showOnNearbyEnemies = true;
    cfg.enemyDetectionRadiusM = 65.0f;
    cfg.showOnRandomEncounters = true;
    cfg.randomEncounterRadiusM = 75.0f;

    // 1. Unalerted hostile human inside radius (relationship 5 or 4, even without blip) -> nearbyEnemy; neutral -> ignored
    NearbyPedSample hostileHuman;
    hostileHuman.handle = 201;
    hostileHuman.isHuman = true;
    hostileHuman.relationship = 5;
    hostileHuman.distanceM = 40.0f;
    auto res = EvaluateNearbyPeds({hostileHuman}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample dislikeHuman;
    dislikeHuman.handle = 213;
    dislikeHuman.isHuman = true;
    dislikeHuman.relationship = 4;
    dislikeHuman.hasBlip = false;
    dislikeHuman.inCombatWithPlayer = false;
    dislikeHuman.distanceM = 45.0f;
    res = EvaluateNearbyPeds({dislikeHuman}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    dislikeHuman.hasBlip = true;
    res = EvaluateNearbyPeds({dislikeHuman}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);
    CHECK(std::strcmp(res.enemyDebug.rule, "HostileBlip") == 0);

    NearbyPedSample neutralHuman;
    neutralHuman.handle = 214;
    neutralHuman.isHuman = true;
    neutralHuman.relationship = 3;
    neutralHuman.hasBlip = false;
    neutralHuman.inCombatWithPlayer = false;
    neutralHuman.distanceM = 15.0f;
    res = EvaluateNearbyPeds({neutralHuman}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    // 2. Unblipped animal not in combat -> ignored; animal in combat or with threat blip -> nearbyEnemy; horse/companion -> ignored
    NearbyPedSample unblippedPredator;
    unblippedPredator.handle = 202;
    unblippedPredator.isHuman = false;
    unblippedPredator.relationship = 5;
    unblippedPredator.hasBlip = false;
    unblippedPredator.inCombatWithPlayer = false;
    unblippedPredator.distanceM = 20.0f;
    res = EvaluateNearbyPeds({unblippedPredator}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample unblippedNeutralAnimal = unblippedPredator;
    unblippedNeutralAnimal.handle = 208;
    unblippedNeutralAnimal.relationship = 3;
    res = EvaluateNearbyPeds({unblippedNeutralAnimal}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample combatAnimal = unblippedPredator;
    combatAnimal.handle = 209;
    combatAnimal.inCombatWithPlayer = true;
    res = EvaluateNearbyPeds({combatAnimal}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample blippedPredator;
    blippedPredator.handle = 210;
    blippedPredator.isHuman = false;
    blippedPredator.predatorClass = PredatorClass::Large;
    blippedPredator.relationship = 3;
    blippedPredator.hasBlip = true;
    blippedPredator.distanceM = 35.0f;
    res = EvaluateNearbyPeds({blippedPredator}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    // Modded / adopted companion dog with a blip (non-predator, relationship 3 or 2) -> ignored
    NearbyPedSample huntingDog;
    huntingDog.handle = 219;
    huntingDog.isHuman = false;
    huntingDog.isHorse = false;
    huntingDog.predatorClass = PredatorClass::None;
    huntingDog.relationship = 3;
    huntingDog.hasBlip = true;
    huntingDog.inCombatWithPlayer = false;
    huntingDog.distanceM = 5.0f;
    res = EvaluateNearbyPeds({huntingDog}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    huntingDog.relationship = 2;
    res = EvaluateNearbyPeds({huntingDog}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    // Hostile bounty hunter dog with blip and relationship 5 -> nearbyEnemy
    huntingDog.relationship = 5;
    res = EvaluateNearbyPeds({huntingDog}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample blippedHorse;
    blippedHorse.handle = 211;
    blippedHorse.isHuman = false;
    blippedHorse.isHorse = true;
    blippedHorse.relationship = 3;
    blippedHorse.hasBlip = true;
    blippedHorse.distanceM = 15.0f;
    res = EvaluateNearbyPeds({blippedHorse}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample companionAnimal;
    companionAnimal.handle = 212;
    companionAnimal.isHuman = false;
    companionAnimal.relationship = 0;
    companionAnimal.hasBlip = true;
    companionAnimal.distanceM = 10.0f;
    res = EvaluateNearbyPeds({companionAnimal}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    // Tiered unblipped predator detection: only when alerted (reacting to threat/fleeing/combat), never unaware
    NearbyPedSample unblippedBear;
    unblippedBear.handle = 215;
    unblippedBear.isHuman = false;
    unblippedBear.predatorClass = PredatorClass::Large;
    unblippedBear.predatorAlerted = false;
    unblippedBear.hasBlip = false;
    unblippedBear.inCombatWithPlayer = false;
    unblippedBear.distanceM = 25.0f;
    res = EvaluateNearbyPeds({unblippedBear}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    unblippedBear.predatorAlerted = true;
    res = EvaluateNearbyPeds({unblippedBear}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    unblippedBear.distanceM = 40.0f;
    res = EvaluateNearbyPeds({unblippedBear}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample unblippedSnake;
    unblippedSnake.handle = 216;
    unblippedSnake.isHuman = false;
    unblippedSnake.predatorClass = PredatorClass::Small;
    unblippedSnake.predatorAlerted = false;
    unblippedSnake.hasBlip = false;
    unblippedSnake.inCombatWithPlayer = false;
    unblippedSnake.distanceM = 12.0f;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    unblippedSnake.predatorAlerted = true;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    CHECK(res.nearbyEnemy && !res.randomEncounter);

    unblippedSnake.distanceM = 20.0f;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    CHECK(ClassifyPredatorModel(Joaat("A_C_Bear_01")) == PredatorClass::Large);
    CHECK(ClassifyPredatorModel(Joaat("A_C_BearBlack_01")) == PredatorClass::Large);
    CHECK(ClassifyPredatorModel(Joaat("A_C_BearGrizzly_01")) == PredatorClass::Large);
    CHECK(ClassifyPredatorModel(Joaat("A_C_LionMangy_01")) == PredatorClass::Large);
    CHECK(ClassifyPredatorModel(Joaat("A_C_Snake_01")) == PredatorClass::Small);
    CHECK(ClassifyPredatorModel(Joaat("A_C_Deer_01")) == PredatorClass::None);

    // 3. Dead or out-of-range enemies -> ignored
    NearbyPedSample deadEnemy = hostileHuman;
    deadEnemy.isDead = true;
    NearbyPedSample farEnemy = hostileHuman;
    farEnemy.handle = 203;
    farEnemy.distanceM = 80.0f;
    res = EvaluateNearbyPeds({deadEnemy, farEnemy}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    // 4. Neutral human (alive or blipped dead encounter corpse) with white-dot blip inside radius -> randomEncounter; dead animal carcass -> ignored
    NearbyPedSample strangerEvent;
    strangerEvent.handle = 204;
    strangerEvent.isHuman = true;
    strangerEvent.hasBlip = true;
    strangerEvent.relationship = 3;
    strangerEvent.distanceM = 50.0f;
    res = EvaluateNearbyPeds({strangerEvent}, cfg);
    CHECK(!res.nearbyEnemy && res.randomEncounter);

    NearbyPedSample deadHumanEncounter;
    deadHumanEncounter.handle = 217;
    deadHumanEncounter.isDead = true;
    deadHumanEncounter.isHuman = true;
    deadHumanEncounter.hasBlip = true;
    deadHumanEncounter.relationship = 3;
    deadHumanEncounter.distanceM = 60.0f;
    res = EvaluateNearbyPeds({deadHumanEncounter}, cfg);
    CHECK(!res.nearbyEnemy && res.randomEncounter);

    NearbyPedSample deadAnimalCarcass;
    deadAnimalCarcass.handle = 218;
    deadAnimalCarcass.isDead = true;
    deadAnimalCarcass.isHuman = false;
    deadAnimalCarcass.hasBlip = true;
    deadAnimalCarcass.relationship = 3;
    deadAnimalCarcass.distanceM = 20.0f;
    res = EvaluateNearbyPeds({deadAnimalCarcass}, cfg);
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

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
    CHECK(!res.nearbyEnemy && !res.randomEncounter);

    // 6. Controller evaluation for NearbyEnemy and RandomEncounter
    DynamicMinimapController ctrl(ModMode::Dynamic);
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    auto enemySnap = MakeCalmSnapshot(2000);
    enemySnap.nearbyEnemyDetected = true;
    auto eval = ctrl.Evaluate(enemySnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "NearbyEnemy") == 0);

    CHECK(ctrl.Evaluate(MakeCalmSnapshot(8000), cfg).action == RadarDecisionAction::HideRadar);

    auto encounterSnap = MakeCalmSnapshot(8100);
    encounterSnap.randomEncounterDetected = true;
    eval = ctrl.Evaluate(encounterSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(!eval.inCombatContext);
    CHECK(std::strcmp(eval.reason, "RandomEncounter") == 0);
}

void TestMissionRouteAndObjective()
{
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;
    cfg.missionObjectiveDurationMs = 7000;
    cfg.showOnRouteJunctions = false;
    cfg.showOnMissionRoute = true;
    cfg.showOnMissionObjective = true;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline frame with an already-cached objective must NOT trigger.
    auto baseSnap = MakeCalmSnapshot(1000);
    baseSnap.missionObjectiveHash = Joaat("OBJ_RIDE_TO_CAMP");
    CHECK(ctrl.Evaluate(baseSnap, cfg).action == RadarDecisionAction::HideRadar);

    // Changing to a new mission objective triggers MissionObjective for 7000 ms.
    auto newObjSnap = MakeCalmSnapshot(2000);
    newObjSnap.missionObjectiveHash = Joaat("OBJ_ROB_TRAIN");
    auto eval = ctrl.Evaluate(newObjSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "MissionObjective") == 0);

    // Still visible at t = 8999 (2000 + 7000 - 1), hidden at t = 9000.
    eval = ctrl.Evaluate(MakeCalmSnapshot(8999), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    // Clearing objective hash to 0 does NOT trigger.
    eval = ctrl.Evaluate(MakeCalmSnapshot(9000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);

    // Yellow mission GPS route (waypointActive == false) keeps radar visible as MissionRoute.
    auto routeSnap = MakeCalmSnapshot(10000);
    routeSnap.gpsRouteActive = true;
    eval = ctrl.Evaluate(routeSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "MissionRoute") == 0);

    routeSnap.timestampMs = 40000;
    eval = ctrl.Evaluate(routeSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "MissionRoute") == 0);

    // Route ends -> lingers then hides.
    eval = ctrl.Evaluate(MakeCalmSnapshot(41000), cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);
    eval = ctrl.Evaluate(MakeCalmSnapshot(45000), cfg);
    CHECK(eval.action == RadarDecisionAction::HideRadar);

    // When alwaysShowWithWaypoint == false, a player waypoint's own GPS route must not trigger MissionRoute.
    cfg.alwaysShowWithWaypoint = false;
    cfg.showBrieflyOnWaypointSet = false;
    auto playerWpSnap = MakeCalmSnapshot(46000);
    playerWpSnap.waypointActive = true;
    playerWpSnap.gpsRouteActive = true;
    CHECK(ctrl.Evaluate(playerWpSnap, cfg).action == RadarDecisionAction::HideRadar);
}

void TestRouteJunctionsAndMissionFollow()
{
    // 1. RoadAxisAngleDiffDeg folds 180-deg opposite directions to 0 deg and perpendicular to 90 deg.
    CHECK(RoadAxisAngleDiffDeg(0.0f, 180.0f) < 0.01f);
    CHECK(std::fabs(RoadAxisAngleDiffDeg(0.0f, 90.0f) - 90.0f) < 0.01f);
    CHECK(std::fabs(RoadAxisAngleDiffDeg(350.0f, 35.0f) - 45.0f) < 0.01f);

    // 2. DetectRoadJunction: straight/gentle curving road -> false; T-junction / Y-fork -> true; distant -> false.
    CHECK(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 10.0f},
        {2.0f, 8.0f, 0.0f, 192.0f},
        {4.0f, 16.0f, 0.0f, 14.0f}
    }, 50.0f, 14.0f));

    // Gentle curving road bending 40 deg over 24m (12m between adjacent nodes) -> false
    CHECK(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 12.0f, 0.0f, 20.0f},
        {4.0f, 23.3f, 0.0f, 40.0f}
    }, 50.0f, 14.0f));

    CHECK(DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {8.0f, 0.0f, 0.0f, 90.0f}
    }, 50.0f, 14.0f));

    CHECK(DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 20.0f},
        {7.0f, 7.0f, 0.0f, 75.0f}
    }, 50.0f, 14.0f));

    CHECK(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {25.0f, 0.0f, 0.0f, 90.0f}
    }, 50.0f, 14.0f));

    // 3. Controller in ShowOnRouteJunctions mode: start -> hide on straight -> show at junction -> linger/hide -> arrival flash.
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;
    cfg.showOnRouteJunctions = true;

    DynamicMinimapController ctrl(ModMode::Dynamic);
    CHECK(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Route starts (yellow mission route or red waypoint) -> brief flash
    auto routeStart = MakeCalmSnapshot(2000);
    routeStart.gpsRouteActive = true;
    routeStart.routeRemainingM = 250.0f;
    auto eval = ctrl.Evaluate(routeStart, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "RouteStart") == 0);

    // Straight stretch after flash -> hidden
    auto straight = MakeCalmSnapshot(7000);
    straight.gpsRouteActive = true;
    straight.routeRemainingM = 180.0f;
    CHECK(ctrl.Evaluate(straight, cfg).action == RadarDecisionAction::HideRadar);

    // Junction ahead -> shown
    auto junc = MakeCalmSnapshot(8000);
    junc.gpsRouteActive = true;
    junc.routeRemainingM = 120.0f;
    junc.routeJunctionAhead = true;
    eval = ctrl.Evaluate(junc, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "RouteJunction") == 0);

    // Past junction -> lingers then hides
    straight.timestampMs = 14000;
    straight.routeRemainingM = 95.0f;
    CHECK(ctrl.Evaluate(straight, cfg).action == RadarDecisionAction::HideRadar);

    // Approaching destination (<= 60m after being > 80m) -> RouteArrival flash
    auto arrival = MakeCalmSnapshot(15000);
    arrival.gpsRouteActive = true;
    arrival.routeRemainingM = 50.0f;
    eval = ctrl.Evaluate(arrival, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "RouteArrival") == 0);

    // 4. Mission follow scenario: following a yellow-dot NPC at constant 15m in mission stays hidden.
    DynamicMinimapController followCtrl(ModMode::Dynamic);
    auto followBase = MakeCalmSnapshot(1000);
    followBase.inMission = true;
    followBase.randomEncounterDetected = true;
    followBase.gpsRouteActive = true;
    followBase.routeRemainingM = 15.0f;
    CHECK(followCtrl.Evaluate(followBase, cfg).action == RadarDecisionAction::HideRadar);

    followBase.timestampMs = 10000;
    CHECK(followCtrl.Evaluate(followBase, cfg).action == RadarDecisionAction::HideRadar);

    // 5. Simultaneous RouteStart + MissionObjective must preserve MissionObjective and its longer duration.
    cfg.missionObjectiveDurationMs = 7000;
    DynamicMinimapController objRouteCtrl(ModMode::Dynamic);
    CHECK(objRouteCtrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    auto objAndRouteSnap = MakeCalmSnapshot(2000);
    objAndRouteSnap.gpsRouteActive = true;
    objAndRouteSnap.routeRemainingM = 200.0f;
    objAndRouteSnap.missionObjectiveHash = Joaat("OBJ_NEW_STAGE");
    eval = objRouteCtrl.Evaluate(objAndRouteSnap, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "MissionObjective") == 0);

    auto afterFlash = MakeCalmSnapshot(8999);
    afterFlash.gpsRouteActive = true;
    afterFlash.routeRemainingM = 180.0f;
    afterFlash.missionObjectiveHash = Joaat("OBJ_NEW_STAGE");
    eval = objRouteCtrl.Evaluate(afterFlash, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "Linger") == 0);

    afterFlash.timestampMs = 9000;
    CHECK(objRouteCtrl.Evaluate(afterFlash, cfg).action == RadarDecisionAction::HideRadar);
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
        "ShowOnRouteJunctions = false\n"
        "RouteJunctionLookaheadM = 42.5\n"
        "RouteJunctionAngleDeg = 40.0\n"
        "ShowOnMissionObjective = false\n"
        "MissionObjectiveDurationMs = 8500\n"
        "[Hotkeys]\n"
        "ToggleModeKey = F8\n"
        "ReloadConfigKey = 0x7A\n");

    const ModConfig cfg = LoadConfigFromStream(ini);
    CHECK(cfg.initialMode == ModMode::AlwaysOn);
    CHECK(cfg.lingerDurationMs == 7500);
    CHECK(cfg.eventFlashDurationMs == 3000);
    CHECK(cfg.combatRadarZoom == 120);
    CHECK(cfg.enableLogging == true);
    CHECK(cfg.ignoreUtilityItems == false);
    CHECK(cfg.showInEagleEye == true);
    CHECK(cfg.showOnAnimalKilled == false);
    CHECK(cfg.animalKillDurationMs == 4200);
    CHECK(cfg.animalKillNearbyRadiusM > 12.4f && cfg.animalKillNearbyRadiusM < 12.6f);
    CHECK(cfg.showOnNearbyEnemies == false);
    CHECK(cfg.enemyDetectionRadiusM > 54.9f && cfg.enemyDetectionRadiusM < 55.1f);
    CHECK(cfg.showOnRandomEncounters == false);
    CHECK(cfg.randomEncounterRadiusM > 89.9f && cfg.randomEncounterRadiusM < 90.1f);
    CHECK(cfg.coreDropThreshold == 10);
    CHECK(cfg.lowStaminaRatio > 0.34f && cfg.lowStaminaRatio < 0.36f);
    CHECK(cfg.fastGallopSpeedMps > 10.9f && cfg.fastGallopSpeedMps < 11.1f);
    CHECK(cfg.showOnHorseWhistle == false);
    CHECK(cfg.horseWhistleDurationMs == 9500);
    CHECK(cfg.alwaysShowWithWaypoint == false);
    CHECK(cfg.showOnMissionRoute == false);
    CHECK(cfg.showOnRouteJunctions == false);
    CHECK(cfg.routeJunctionLookaheadM > 42.4f && cfg.routeJunctionLookaheadM < 42.6f);
    CHECK(cfg.routeJunctionAngleDeg > 39.9f && cfg.routeJunctionAngleDeg < 40.1f);
    CHECK(cfg.showOnMissionObjective == false);
    CHECK(cfg.missionObjectiveDurationMs == 8500);
    CHECK(cfg.toggleModeKey == 0x77); // F8
    CHECK(cfg.reloadConfigKey == 0x7A); // F11
    CHECK(ParseVirtualKey("None", 0x78) == 0);
    CHECK(ParseVirtualKey("VK_F10", 0) == 0x79);
    // Degenerate F-key values must not crash and fall back gracefully.
    CHECK(ParseVirtualKey("f", 0x78) == 0x46); // single letter -> VK 'F'
    CHECK(ParseVirtualKey("f99999999999", 0x78) == 0x78); // stoi overflow -> fallback
    CHECK(ParseVirtualKey("f0", 0x78) == 0x78); // F0 is out of range -> fallback
    CHECK(ParseVirtualKey("-0", 0x78) == 0x78); // negative value -> fallback

    // Non-finite floats fall back and leading-zero ints parse as base-10.
    std::istringstream edgeIni(
        "[General]\n"
        "LingerDurationMs = 05000\n"
        "[Triggers]\n"
        "EnemyDetectionRadiusM = inf\n"
        "[CoreSync]\n"
        "CoreDropThreshold = 08\n"
        "LowStaminaRatio = NaN\n");
    const ModConfig edgeCfg = LoadConfigFromStream(edgeIni);
    CHECK(edgeCfg.lingerDurationMs == 5000);
    CHECK(edgeCfg.coreDropThreshold == 8);
    CHECK(edgeCfg.enemyDetectionRadiusM == ModConfig{}.enemyDetectionRadiusM);
    CHECK(edgeCfg.lowStaminaRatio == ModConfig{}.lowStaminaRatio);
}

void TestMovedWaypointAndHardening()
{
    ModConfig cfg;
    cfg.showOnRouteJunctions = true;
    cfg.showBrieflyOnWaypointSet = true;
    cfg.eventFlashDurationMs = 4500;
    cfg.lingerDurationMs = 5000;

    DynamicMinimapController ctrl(ModMode::Dynamic);

    // Baseline calm frame with an existing waypoint at (100, 100), far from destination.
    GameSnapshot base = MakeCalmSnapshot(1000);
    base.waypointActive = true;
    base.hasWaypointCoords = true;
    base.waypointX = 100.0f;
    base.waypointY = 100.0f;
    base.routeRemainingM = 200.0f;
    CHECK(ctrl.Evaluate(base, cfg).action == RadarDecisionAction::HideRadar);

    // Small jitter (<= 2 m) does not re-trigger WaypointSet.
    GameSnapshot jitter = base;
    jitter.timestampMs = 2000;
    jitter.waypointX = 101.0f;
    jitter.waypointY = 101.0f;
    CHECK(ctrl.Evaluate(jitter, cfg).action == RadarDecisionAction::HideRadar);

    // Moving the active waypoint > 2 m triggers WaypointSet, even if the new
    // destination is < 60 m away (must not spuriously trigger RouteArrival).
    GameSnapshot moved = base;
    moved.timestampMs = 3000;
    moved.waypointX = 500.0f;
    moved.waypointY = 500.0f;
    moved.routeRemainingM = 40.0f;
    RadarEvaluation eval = ctrl.Evaluate(moved, cfg);
    CHECK(eval.action == RadarDecisionAction::ShowRadar);
    CHECK(std::strcmp(eval.reason, "WaypointSet") == 0);

    // Negative health (-1) must not trigger HealthDamage, and normal health after
    // that continues working cleanly.
    GameSnapshot negHp = MakeCalmSnapshot(8000);
    CHECK(ctrl.Evaluate(negHp, cfg).action == RadarDecisionAction::HideRadar);
    negHp.timestampMs = 9000;
    negHp.health = -1;
    CHECK(ctrl.Evaluate(negHp, cfg).action == RadarDecisionAction::HideRadar);
    negHp.timestampMs = 10000;
    negHp.health = 100;
    CHECK(ctrl.Evaluate(negHp, cfg).action == RadarDecisionAction::HideRadar);

    // ForceRevealFor must saturate near UINT64_MAX instead of wrapping around.
    constexpr uint64_t kMaxU64 = std::numeric_limits<uint64_t>::max();
    DynamicMinimapController satCtrl(ModMode::Dynamic);
    GameSnapshot satBase = MakeCalmSnapshot(kMaxU64 - 100);
    satCtrl.Evaluate(satBase, cfg);
    satCtrl.ForceRevealFor(kMaxU64 - 100, 5000);
    GameSnapshot satCheck = MakeCalmSnapshot(kMaxU64 - 50);
    CHECK(satCtrl.Evaluate(satCheck, cfg).action == RadarDecisionAction::ShowRadar);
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
    TestRouteJunctionsAndMissionFollow();
    TestAlwaysOffIgnoresPauseMenu();
    TestIniParser();
    TestMovedWaypointAndHardening();

    std::cout << "All DynamicMinimap unit tests passed!" << std::endl;
    return 0;
}
