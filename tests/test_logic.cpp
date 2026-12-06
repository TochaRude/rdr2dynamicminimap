#include "Config.h"
#include "DynamicLogic.h"
#include "Joaat.h"

#include <cmath>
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

    // AlwaysShowWithWaypoint == true (with ShowOnRouteJunctions == false) keeps radar visible while waypoint is active.
    assert(cfg.alwaysShowWithWaypoint == true);
    cfg.showOnRouteJunctions = false;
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

    // Dead Eye (even with a drawn combat weapon) and Eagle Eye trigger checks.
    assert(ctrl.Evaluate(MakeCalmSnapshot(18000), cfg).action == RadarDecisionAction::HideRadar);
    auto deadEyeSnap = MakeCalmSnapshot(18100);
    deadEyeSnap.inDeadEye = true;
    deadEyeSnap.isArmed = true;
    deadEyeSnap.mainHandWeapon = Joaat("WEAPON_REVOLVER_CATTLEMAN");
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

void TestAlwaysOffIgnoresPauseMenu()
{
    ModConfig cfg;
    DynamicMinimapController ctrl(ModMode::AlwaysOff);

    // AlwaysOff hides the radar during gameplay...
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);
    assert(ctrl.DidModHideRadar());

    // ...and must not be force-shown while the pause menu is open. The mod
    // yields to vanilla here (previously this returned ShowRadar, contradicting
    // AlwaysOff), and hides again once the pause menu closes.
    auto pauseSnap = MakeCalmSnapshot(2000);
    pauseSnap.pauseMenuActive = true;
    assert(ctrl.Evaluate(pauseSnap, cfg).action == RadarDecisionAction::NoOpYield);
    assert(ctrl.DidModHideRadar());

    // Closing the pause menu keeps the radar hidden.
    assert(ctrl.Evaluate(MakeCalmSnapshot(3000), cfg).action == RadarDecisionAction::HideRadar);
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

    // Corpse streaming: a known dead animal (102) that drops out of the sample list and
    // streams back in must NOT count as a new kill.
    assert(!tracker.Update({
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));
    assert(!tracker.Update({
        {101, true, true, 120.0f},
        {102, true, true, 8.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Handle recycling: handle 100 (killed long ago) reappears alive, then dies
    // nearby -> that fresh death MUST trigger.
    assert(!tracker.Update({
        {100, false, false, 5.0f},
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));
    assert(tracker.Update({
        {100, true, true, 5.0f},
        {101, true, true, 120.0f},
        {103, false, false, 45.0f}
    }, cfg.animalKillNearbyRadiusM));

    // Passive 1-HP core decay must NOT trigger HealthDamage, while real damage MUST trigger it.
    DynamicMinimapController hpCtrl(ModMode::Dynamic);
    auto hpBase = MakeCalmSnapshot(20000);
    hpBase.health = 556;
    hpBase.healthCore = 56;
    assert(hpCtrl.Evaluate(hpBase, cfg).action == RadarDecisionAction::HideRadar);

    auto coreDecay = MakeCalmSnapshot(21000);
    coreDecay.health = 555;
    coreDecay.healthCore = 55;
    assert(hpCtrl.Evaluate(coreDecay, cfg).action == RadarDecisionAction::HideRadar);

    auto realDmg = MakeCalmSnapshot(22000);
    realDmg.health = 545;
    realDmg.healthCore = 55;
    auto dmgEval = hpCtrl.Evaluate(realDmg, cfg);
    assert(dmgEval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(dmgEval.reason, "HealthDamage") == 0);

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

    // 1. Unalerted hostile human inside radius (relationship 5 or 4, even without blip) -> nearbyEnemy; neutral -> ignored
    NearbyPedSample hostileHuman;
    hostileHuman.handle = 201;
    hostileHuman.isHuman = true;
    hostileHuman.relationship = 5;
    hostileHuman.distanceM = 40.0f;
    auto res = EvaluateNearbyPeds({hostileHuman}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample dislikeHuman;
    dislikeHuman.handle = 213;
    dislikeHuman.isHuman = true;
    dislikeHuman.relationship = 4;
    dislikeHuman.hasBlip = false;
    dislikeHuman.inCombatWithPlayer = false;
    dislikeHuman.distanceM = 45.0f;
    res = EvaluateNearbyPeds({dislikeHuman}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    dislikeHuman.hasBlip = true;
    res = EvaluateNearbyPeds({dislikeHuman}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);
    assert(std::strcmp(res.enemyDebug.rule, "HostileBlip") == 0);

    NearbyPedSample neutralHuman;
    neutralHuman.handle = 214;
    neutralHuman.isHuman = true;
    neutralHuman.relationship = 3;
    neutralHuman.hasBlip = false;
    neutralHuman.inCombatWithPlayer = false;
    neutralHuman.distanceM = 15.0f;
    res = EvaluateNearbyPeds({neutralHuman}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    // 2. Unblipped animal not in combat -> ignored; animal in combat or with threat blip -> nearbyEnemy; horse/companion -> ignored
    NearbyPedSample unblippedPredator;
    unblippedPredator.handle = 202;
    unblippedPredator.isHuman = false;
    unblippedPredator.relationship = 5;
    unblippedPredator.hasBlip = false;
    unblippedPredator.inCombatWithPlayer = false;
    unblippedPredator.distanceM = 20.0f;
    res = EvaluateNearbyPeds({unblippedPredator}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample unblippedNeutralAnimal = unblippedPredator;
    unblippedNeutralAnimal.handle = 208;
    unblippedNeutralAnimal.relationship = 3;
    res = EvaluateNearbyPeds({unblippedNeutralAnimal}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample combatAnimal = unblippedPredator;
    combatAnimal.handle = 209;
    combatAnimal.inCombatWithPlayer = true;
    res = EvaluateNearbyPeds({combatAnimal}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample blippedPredator;
    blippedPredator.handle = 210;
    blippedPredator.isHuman = false;
    blippedPredator.predatorClass = PredatorClass::Large;
    blippedPredator.relationship = 3;
    blippedPredator.hasBlip = true;
    blippedPredator.distanceM = 35.0f;
    res = EvaluateNearbyPeds({blippedPredator}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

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
    assert(!res.nearbyEnemy && !res.randomEncounter);

    huntingDog.relationship = 2;
    res = EvaluateNearbyPeds({huntingDog}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    // Hostile bounty hunter dog with blip and relationship 5 -> nearbyEnemy
    huntingDog.relationship = 5;
    res = EvaluateNearbyPeds({huntingDog}, cfg);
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
    assert(!res.nearbyEnemy && !res.randomEncounter);

    unblippedBear.predatorAlerted = true;
    res = EvaluateNearbyPeds({unblippedBear}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    unblippedBear.distanceM = 40.0f;
    res = EvaluateNearbyPeds({unblippedBear}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    NearbyPedSample unblippedSnake;
    unblippedSnake.handle = 216;
    unblippedSnake.isHuman = false;
    unblippedSnake.predatorClass = PredatorClass::Small;
    unblippedSnake.predatorAlerted = false;
    unblippedSnake.hasBlip = false;
    unblippedSnake.inCombatWithPlayer = false;
    unblippedSnake.distanceM = 12.0f;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    unblippedSnake.predatorAlerted = true;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    assert(res.nearbyEnemy && !res.randomEncounter);

    unblippedSnake.distanceM = 20.0f;
    res = EvaluateNearbyPeds({unblippedSnake}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    assert(ClassifyPredatorModel(Joaat("A_C_Bear_01")) == PredatorClass::Large);
    assert(ClassifyPredatorModel(Joaat("A_C_BearBlack_01")) == PredatorClass::Large);
    assert(ClassifyPredatorModel(Joaat("A_C_BearGrizzly_01")) == PredatorClass::Large);
    assert(ClassifyPredatorModel(Joaat("A_C_LionMangy_01")) == PredatorClass::Large);
    assert(ClassifyPredatorModel(Joaat("A_C_Snake_01")) == PredatorClass::Small);
    assert(ClassifyPredatorModel(Joaat("A_C_Deer_01")) == PredatorClass::None);

    // 3. Dead or out-of-range enemies -> ignored
    NearbyPedSample deadEnemy = hostileHuman;
    deadEnemy.isDead = true;
    NearbyPedSample farEnemy = hostileHuman;
    farEnemy.handle = 203;
    farEnemy.distanceM = 80.0f;
    res = EvaluateNearbyPeds({deadEnemy, farEnemy}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

    // 4. Neutral human (alive or blipped dead encounter corpse) with white-dot blip inside radius -> randomEncounter; dead animal carcass -> ignored
    NearbyPedSample strangerEvent;
    strangerEvent.handle = 204;
    strangerEvent.isHuman = true;
    strangerEvent.hasBlip = true;
    strangerEvent.relationship = 3;
    strangerEvent.distanceM = 50.0f;
    res = EvaluateNearbyPeds({strangerEvent}, cfg);
    assert(!res.nearbyEnemy && res.randomEncounter);

    NearbyPedSample deadHumanEncounter;
    deadHumanEncounter.handle = 217;
    deadHumanEncounter.isDead = true;
    deadHumanEncounter.isHuman = true;
    deadHumanEncounter.hasBlip = true;
    deadHumanEncounter.relationship = 3;
    deadHumanEncounter.distanceM = 60.0f;
    res = EvaluateNearbyPeds({deadHumanEncounter}, cfg);
    assert(!res.nearbyEnemy && res.randomEncounter);

    NearbyPedSample deadAnimalCarcass;
    deadAnimalCarcass.handle = 218;
    deadAnimalCarcass.isDead = true;
    deadAnimalCarcass.isHuman = false;
    deadAnimalCarcass.hasBlip = true;
    deadAnimalCarcass.relationship = 3;
    deadAnimalCarcass.distanceM = 20.0f;
    res = EvaluateNearbyPeds({deadAnimalCarcass}, cfg);
    assert(!res.nearbyEnemy && !res.randomEncounter);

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
    cfg.showOnRouteJunctions = false;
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

void TestRouteJunctionsAndMissionFollow()
{
    // 1. RoadAxisAngleDiffDeg folds 180-deg opposite directions to 0 deg and perpendicular to 90 deg.
    assert(RoadAxisAngleDiffDeg(0.0f, 180.0f) < 0.01f);
    assert(std::fabs(RoadAxisAngleDiffDeg(0.0f, 90.0f) - 90.0f) < 0.01f);
    assert(std::fabs(RoadAxisAngleDiffDeg(350.0f, 35.0f) - 45.0f) < 0.01f);

    // 2. DetectRoadJunction: straight/gentle curving road -> false; T-junction / Y-fork -> true; distant -> false.
    assert(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 10.0f},
        {2.0f, 8.0f, 0.0f, 192.0f},
        {4.0f, 16.0f, 0.0f, 14.0f}
    }, 50.0f, 14.0f));

    // Gentle curving road bending 40 deg over 24m (12m between adjacent nodes) -> false
    assert(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {0.0f, 12.0f, 0.0f, 20.0f},
        {4.0f, 23.3f, 0.0f, 40.0f}
    }, 50.0f, 14.0f));

    assert(DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {8.0f, 0.0f, 0.0f, 90.0f}
    }, 50.0f, 14.0f));

    assert(DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 20.0f},
        {7.0f, 7.0f, 0.0f, 75.0f}
    }, 50.0f, 14.0f));

    assert(!DetectRoadJunction({
        {0.0f, 0.0f, 0.0f, 0.0f},
        {25.0f, 0.0f, 0.0f, 90.0f}
    }, 50.0f, 14.0f));

    // 3. Controller in ShowOnRouteJunctions mode: start -> hide on straight -> show at junction -> linger/hide -> arrival flash.
    ModConfig cfg;
    cfg.lingerDurationMs = 5000;
    cfg.eventFlashDurationMs = 4500;
    cfg.showOnRouteJunctions = true;

    DynamicMinimapController ctrl(ModMode::Dynamic);
    assert(ctrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    // Route starts (yellow mission route or red waypoint) -> brief flash
    auto routeStart = MakeCalmSnapshot(2000);
    routeStart.gpsRouteActive = true;
    routeStart.routeRemainingM = 250.0f;
    auto eval = ctrl.Evaluate(routeStart, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "RouteStart") == 0);

    // Straight stretch after flash -> hidden
    auto straight = MakeCalmSnapshot(7000);
    straight.gpsRouteActive = true;
    straight.routeRemainingM = 180.0f;
    assert(ctrl.Evaluate(straight, cfg).action == RadarDecisionAction::HideRadar);

    // Junction ahead -> shown
    auto junc = MakeCalmSnapshot(8000);
    junc.gpsRouteActive = true;
    junc.routeRemainingM = 120.0f;
    junc.routeJunctionAhead = true;
    eval = ctrl.Evaluate(junc, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "RouteJunction") == 0);

    // Past junction -> lingers then hides
    straight.timestampMs = 14000;
    straight.routeRemainingM = 95.0f;
    assert(ctrl.Evaluate(straight, cfg).action == RadarDecisionAction::HideRadar);

    // Approaching destination (<= 60m after being > 80m) -> RouteArrival flash
    auto arrival = MakeCalmSnapshot(15000);
    arrival.gpsRouteActive = true;
    arrival.routeRemainingM = 50.0f;
    eval = ctrl.Evaluate(arrival, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "RouteArrival") == 0);

    // 4. Mission follow scenario: following a yellow-dot NPC at constant 15m in mission stays hidden.
    DynamicMinimapController followCtrl(ModMode::Dynamic);
    auto followBase = MakeCalmSnapshot(1000);
    followBase.inMission = true;
    followBase.randomEncounterDetected = true;
    followBase.gpsRouteActive = true;
    followBase.routeRemainingM = 15.0f;
    assert(followCtrl.Evaluate(followBase, cfg).action == RadarDecisionAction::HideRadar);

    followBase.timestampMs = 10000;
    assert(followCtrl.Evaluate(followBase, cfg).action == RadarDecisionAction::HideRadar);

    // 5. Simultaneous RouteStart + MissionObjective must preserve MissionObjective and its longer duration.
    cfg.missionObjectiveDurationMs = 7000;
    DynamicMinimapController objRouteCtrl(ModMode::Dynamic);
    assert(objRouteCtrl.Evaluate(MakeCalmSnapshot(1000), cfg).action == RadarDecisionAction::HideRadar);

    auto objAndRouteSnap = MakeCalmSnapshot(2000);
    objAndRouteSnap.gpsRouteActive = true;
    objAndRouteSnap.routeRemainingM = 200.0f;
    objAndRouteSnap.missionObjectiveHash = Joaat("OBJ_NEW_STAGE");
    eval = objRouteCtrl.Evaluate(objAndRouteSnap, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "MissionObjective") == 0);

    auto afterFlash = MakeCalmSnapshot(8999);
    afterFlash.gpsRouteActive = true;
    afterFlash.routeRemainingM = 180.0f;
    afterFlash.missionObjectiveHash = Joaat("OBJ_NEW_STAGE");
    eval = objRouteCtrl.Evaluate(afterFlash, cfg);
    assert(eval.action == RadarDecisionAction::ShowRadar);
    assert(std::strcmp(eval.reason, "Linger") == 0);

    afterFlash.timestampMs = 9000;
    assert(objRouteCtrl.Evaluate(afterFlash, cfg).action == RadarDecisionAction::HideRadar);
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
    assert(cfg.showOnRouteJunctions == false);
    assert(cfg.routeJunctionLookaheadM > 42.4f && cfg.routeJunctionLookaheadM < 42.6f);
    assert(cfg.routeJunctionAngleDeg > 39.9f && cfg.routeJunctionAngleDeg < 40.1f);
    assert(cfg.showOnMissionObjective == false);
    assert(cfg.missionObjectiveDurationMs == 8500);
    assert(cfg.toggleModeKey == 0x77); // F8
    assert(cfg.reloadConfigKey == 0x7A); // F11
    assert(ParseVirtualKey("None", 0x78) == 0);
    assert(ParseVirtualKey("VK_F10", 0) == 0x79);
    // Degenerate F-key values must not crash and fall back gracefully.
    assert(ParseVirtualKey("f", 0x78) == 0x46); // single letter -> VK 'F'
    assert(ParseVirtualKey("f99999999999", 0x78) == 0x78); // stoi overflow -> fallback
    assert(ParseVirtualKey("f0", 0x78) == 0x78); // F0 is out of range -> fallback
    assert(ParseVirtualKey("-0", 0x78) == 0x78); // negative value -> fallback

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
    assert(edgeCfg.lingerDurationMs == 5000);
    assert(edgeCfg.coreDropThreshold == 8);
    assert(edgeCfg.enemyDetectionRadiusM == ModConfig{}.enemyDetectionRadiusM);
    assert(edgeCfg.lowStaminaRatio == ModConfig{}.lowStaminaRatio);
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

    std::cout << "All DynamicMinimap unit tests passed!" << std::endl;
    return 0;
}
