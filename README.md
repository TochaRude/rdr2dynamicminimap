# Dynamic Minimap for Red Dead Redemption 2

A lightweight **ScriptHookRDR2** (`.asi`) mod that makes the *Red Dead Redemption 2* minimap behave dynamically — just like RDR2's **Dynamic Cores** (Health, Stamina, Dead Eye, and Horse Cores). It hides automatically during calm exploration and reappears whenever combat, danger, exertion, or navigation requires it.

## Features

- **Automatic Hiding:** Fades away the minimap during peaceful exploration (walking, standing, calm riding) after a configurable linger timeout (`LingerDurationMs`, default `5000 ms`).
- **Independent From Cores:** Only controls the minimap/radar. Your Health, Stamina, Dead Eye, and Horse Cores continue following your in-game RDR2 HUD settings.
- **Manual HUD Peek & Weapon Wheel:** Pressing `Alt` (PC) / `D-Pad Down` (Controller) or holding the Weapon/Item Wheel (`Tab` / `LB`) immediately reveals the minimap.
- **Combat, Threats & Nearby Enemies:** Shows during active gunfights, melee combat, aiming/shooting, Wanted/law pursuit, Dead Eye, Eagle Eye (optional), drawn combat weapons (peaceful tools like lanterns, binoculars, cameras, fishing rods, pocket watches, and metal detectors are ignored by default), and whenever hostile enemies or red-dot predators are within radar range (`ShowOnNearbyEnemies`, whether unalerted or aggro).
- **White-Dot Random Encounters:** Automatically reveals the minimap during nearby chance encounters and ambient events (`ShowOnRandomEncounters`).
- **Core & Stamina Synchronization:** Reveals on health damage, ragdolling/being thrown, noticeable player or horse core drops (`CoreDropThreshold`), critically low cores (`CriticalCoreThreshold`), low stamina rings (`LowStaminaRatio`), sprinting on foot, and fast galloping/driving (`FastGallopSpeedMps`).
- **Navigation, Horse Whistle & Missions:**
  - Brief reveal on mounting/dismounting (`ShowBrieflyOnMountChange`) and when whistling for your horse (`ShowOnHorseWhistle`, `H` / `D-Pad Up`).
  - **Route Junction Mode (`ShowOnRouteJunctions`):** For both red map waypoints and yellow mission routes, briefly reveals the minimap at route start, automatically shows it when approaching road junctions or forks ahead (`RouteJunctionLookaheadM`, `RouteJunctionAngleDeg`), and flashes near arrival — hiding on straight stretches. Disable `ShowOnRouteJunctions` to keep the minimap permanently visible via `AlwaysShowWithWaypoint` / `ShowOnMissionRoute`.
  - Flashes briefly when a new mission objective appears (`ShowOnMissionObjective`).
- **Animal Killed / Roadkill Detection:** Reveals briefly whenever you hunt an animal or accidentally run over one nearby (`ShowOnAnimalKilled`).
- **Cutscene & Menu Safe:** Automatically yields during pause menus, cutscenes, cinematic cameras, screen fades, and sequences without player control.
- **In-Game Hotkeys:**
  - `F9`: Cycle mode (`Dynamic` -> `AlwaysOn` -> `AlwaysOff`)
  - `F10`: Hot-reload `DynamicMinimap.ini` live without restarting the game

## Requirements & Installation

1. Install **ScriptHookRDR2** (including `ScriptHookRDR2.dll` and `dinput8.dll` / ASI Loader) in your main *Red Dead Redemption 2* directory (next to `RDR2.exe`).
2. Copy `DynamicMinimap.asi` and `DynamicMinimap.ini` into your main *Red Dead Redemption 2* directory.
3. **Recommended In-Game Settings:** In *Settings -> Display -> HUD*, leave Radar on **Regular** and set your Cores to **Dynamic**.

*(Single-player only. Do not use ScriptHookRDR2 or `.asi` mods in Red Dead Online.)*

## Configuration (`DynamicMinimap.ini`)

All options are documented inside `config/DynamicMinimap.ini` and can be reloaded in-game with `F10`:

- `[General]`: `InitialMode`, `LingerDurationMs`, `EventFlashDurationMs`, `CombatRadarZoom`, `EnableLogging`
- `[Triggers]`: `ShowOnRevealHudKey`, `ShowOnWeaponWheel`, `ShowInCombat`, `ShowWhenWanted`, `ShowWhenAimingOrShooting`, `ShowWhenWeaponDrawn`, `IgnoreUtilityItems`, `ShowInDeadEye`, `ShowInEagleEye`, `ShowOnAnimalKilled`, `AnimalKillDurationMs`, `AnimalKillNearbyRadiusM`, `ShowOnNearbyEnemies`, `EnemyDetectionRadiusM`, `ShowOnRandomEncounters`, `RandomEncounterRadiusM`
- `[CoreSync]`: `ShowOnHealthDamage`, `ShowOnRagdoll`, `ShowOnCoreDrop`, `CoreDropThreshold`, `ShowOnLowCore`, `CriticalCoreThreshold`, `ShowOnLowStamina`, `LowStaminaRatio`, `ShowOnSprinting`, `ShowOnFastGallop`, `FastGallopSpeedMps`
- `[Navigation]`: `ShowBrieflyOnMountChange`, `AlwaysShowOnMount`, `ShowOnHorseWhistle`, `HorseWhistleDurationMs`, `ShowBrieflyOnWaypointSet`, `AlwaysShowWithWaypoint`, `ShowOnRouteJunctions`, `RouteJunctionLookaheadM`, `RouteJunctionAngleDeg`, `ShowOnMissionRoute`, `ShowOnMissionObjective`, `MissionObjectiveDurationMs`, `AlwaysShowInMission`
- `[Hotkeys]`: `ToggleModeKey`, `ReloadConfigKey`

## Building From Source

Requirements: Windows x64, CMake, Ninja, and MinGW-w64 (`g++` 20) or Visual Studio 2022 (MSVC C++20 + Windows 10 SDK).

```powershell
.\build.ps1
```

This builds `build/DynamicMinimap.asi`, runs the unit test suite (`dynamic_minimap_tests.exe`), and packages `dist/DynamicMinimap.zip`.
