#include "Config.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>

namespace
{
std::string Trim(std::string_view view)
{
    size_t start = 0;
    while (start < view.size() && std::isspace(static_cast<unsigned char>(view[start])))
    {
        ++start;
    }

    size_t end = view.size();
    while (end > start && std::isspace(static_cast<unsigned char>(view[end - 1])))
    {
        --end;
    }

    return std::string(view.substr(start, end - start));
}

std::string StripInlineComment(std::string_view line)
{
    const size_t semi = line.find(';');
    const size_t hash = line.find('#');
    const size_t cut = std::min(semi, hash);
    return Trim(cut == std::string_view::npos ? line : line.substr(0, cut));
}

std::string ToLowerAscii(std::string_view text)
{
    std::string out;
    out.reserve(text.size());
    for (unsigned char ch : text)
    {
        out.push_back(static_cast<char>(std::tolower(ch)));
    }
    return out;
}

bool ParseBool(const std::string& raw, bool fallback)
{
    const std::string low = ToLowerAscii(Trim(raw));
    if (low == "1" || low == "true" || low == "yes" || low == "on")
    {
        return true;
    }
    if (low == "0" || low == "false" || low == "no" || low == "off")
    {
        return false;
    }
    return fallback;
}

int ParseInt(const std::string& raw, int fallback, int minVal, int maxVal)
{
    try
    {
        size_t idx = 0;
        const std::string trimmed = Trim(raw);
        if (trimmed.empty())
        {
            return fallback;
        }
        const int val = std::stoi(trimmed, &idx, 10);
        if (idx != trimmed.size())
        {
            return fallback;
        }
        return std::clamp(val, minVal, maxVal);
    }
    catch (...)
    {
        return fallback;
    }
}

uint64_t ParseUint64(const std::string& raw, uint64_t fallback, uint64_t minVal, uint64_t maxVal)
{
    try
    {
        size_t idx = 0;
        const std::string trimmed = Trim(raw);
        if (trimmed.empty() || trimmed[0] == '-')
        {
            return fallback;
        }
        const unsigned long long val = std::stoull(trimmed, &idx, 10);
        if (idx != trimmed.size())
        {
            return fallback;
        }
        return std::clamp<uint64_t>(val, minVal, maxVal);
    }
    catch (...)
    {
        return fallback;
    }
}

float ParseFloat(const std::string& raw, float fallback, float minVal, float maxVal)
{
    try
    {
        size_t idx = 0;
        const std::string trimmed = Trim(raw);
        if (trimmed.empty())
        {
            return fallback;
        }
        const float val = std::stof(trimmed, &idx);
        if (idx != trimmed.size() || !std::isfinite(val))
        {
            return fallback;
        }
        return std::clamp(val, minVal, maxVal);
    }
    catch (...)
    {
        return fallback;
    }
}

ModMode ParseMode(const std::string& raw, ModMode fallback)
{
    const std::string low = ToLowerAscii(Trim(raw));
    if (low == "dynamic")
    {
        return ModMode::Dynamic;
    }
    if (low == "alwayson" || low == "always_on" || low == "on")
    {
        return ModMode::AlwaysOn;
    }
    if (low == "alwaysoff" || low == "always_off" || low == "off")
    {
        return ModMode::AlwaysOff;
    }
    return fallback;
}
} // namespace

const char* ModeToString(ModMode mode) noexcept
{
    switch (mode)
    {
    case ModMode::Dynamic:
        return "Dynamic";
    case ModMode::AlwaysOn:
        return "AlwaysOn";
    case ModMode::AlwaysOff:
        return "AlwaysOff";
    default:
        return "Dynamic";
    }
}

uint32_t ParseVirtualKey(const std::string& value, uint32_t fallback)
{
    std::string key = ToLowerAscii(Trim(value));
    if (key.empty())
    {
        return fallback;
    }
    if (key == "none" || key == "disabled" || key == "off" || key == "0")
    {
        return 0;
    }
    if (key.rfind("vk_", 0) == 0)
    {
        key = key.substr(3);
    }

    if (key.size() >= 2 && key[0] == 'f')
    {
        bool allDigits = true;
        for (size_t i = 1; i < key.size(); ++i)
        {
            if (!std::isdigit(static_cast<unsigned char>(key[i])))
            {
                allDigits = false;
                break;
            }
        }
        if (allDigits)
        {
            // std::stoi throws on an empty remainder (e.g. "f") or out-of-range
            // values (e.g. "f99999999999"); fall through to the other parsers.
            int fn = 0;
            bool parsed = true;
            try
            {
                fn = std::stoi(key.substr(1));
            }
            catch (...)
            {
                parsed = false;
            }
            if (parsed && fn >= 1 && fn <= 24)
            {
                return static_cast<uint32_t>(0x70 + (fn - 1));
            }
        }
    }

    if (key.size() == 1)
    {
        const unsigned char c = static_cast<unsigned char>(key[0]);
        if (c >= 'a' && c <= 'z')
        {
            return static_cast<uint32_t>('A' + (c - 'a'));
        }
        if (c >= '0' && c <= '9')
        {
            return static_cast<uint32_t>(c);
        }
    }

    if (key == "insert" || key == "ins") return 0x2D;
    if (key == "delete" || key == "del") return 0x2E;
    if (key == "home") return 0x24;
    if (key == "end") return 0x23;
    if (key == "pageup" || key == "pgup") return 0x21;
    if (key == "pagedown" || key == "pgdn") return 0x22;
    if (key == "pause") return 0x13;
    if (key == "scrolllock") return 0x91;

    if (key[0] == '-')
    {
        return fallback;
    }

    try
    {
        size_t idx = 0;
        const unsigned long parsed = std::stoul(key, &idx, 0);
        if (idx == key.size() && parsed <= 0xFEul)
        {
            return static_cast<uint32_t>(parsed);
        }
    }
    catch (...)
    {
    }

    return fallback;
}

ModConfig LoadConfigFromStream(std::istream& input)
{
    ModConfig cfg;
    std::string section;
    std::string line;

    while (std::getline(input, line))
    {
        // Strip UTF-8 BOM if present on the first line.
        if (line.size() >= 3 &&
            static_cast<unsigned char>(line[0]) == 0xEF &&
            static_cast<unsigned char>(line[1]) == 0xBB &&
            static_cast<unsigned char>(line[2]) == 0xBF)
        {
            line.erase(0, 3);
        }

        const std::string clean = StripInlineComment(line);
        if (clean.empty())
        {
            continue;
        }

        if (clean.front() == '[' && clean.back() == ']')
        {
            section = ToLowerAscii(Trim(std::string_view(clean).substr(1, clean.size() - 2)));
            continue;
        }

        const size_t eq = clean.find('=');
        if (eq == std::string::npos)
        {
            continue;
        }

        const std::string key = ToLowerAscii(Trim(std::string_view(clean).substr(0, eq)));
        const std::string val = Trim(std::string_view(clean).substr(eq + 1));

        if (section == "general")
        {
            if (key == "initialmode") cfg.initialMode = ParseMode(val, cfg.initialMode);
            else if (key == "lingerdurationms") cfg.lingerDurationMs = ParseUint64(val, cfg.lingerDurationMs, 0, 600000);
            else if (key == "eventflashdurationms") cfg.eventFlashDurationMs = ParseUint64(val, cfg.eventFlashDurationMs, 0, 600000);
            else if (key == "combatradarzoom") cfg.combatRadarZoom = ParseInt(val, cfg.combatRadarZoom, 0, 500);
            else if (key == "enablelogging") cfg.enableLogging = ParseBool(val, cfg.enableLogging);
        }
        else if (section == "triggers")
        {
            if (key == "showonrevealhudkey") cfg.showOnRevealHudKey = ParseBool(val, cfg.showOnRevealHudKey);
            else if (key == "showonweaponwheel") cfg.showOnWeaponWheel = ParseBool(val, cfg.showOnWeaponWheel);
            else if (key == "showincombat") cfg.showInCombat = ParseBool(val, cfg.showInCombat);
            else if (key == "showwhenwanted") cfg.showWhenWanted = ParseBool(val, cfg.showWhenWanted);
            else if (key == "showwhenaimingorshooting") cfg.showWhenAimingOrShooting = ParseBool(val, cfg.showWhenAimingOrShooting);
            else if (key == "showwhenweapondrawn") cfg.showWhenWeaponDrawn = ParseBool(val, cfg.showWhenWeaponDrawn);
            else if (key == "ignoreutilityitems") cfg.ignoreUtilityItems = ParseBool(val, cfg.ignoreUtilityItems);
            else if (key == "showindeadeye") cfg.showInDeadEye = ParseBool(val, cfg.showInDeadEye);
            else if (key == "showineagleeye") cfg.showInEagleEye = ParseBool(val, cfg.showInEagleEye);
            else if (key == "showonanimalkilled") cfg.showOnAnimalKilled = ParseBool(val, cfg.showOnAnimalKilled);
            else if (key == "animalkilldurationms") cfg.animalKillDurationMs = ParseUint64(val, cfg.animalKillDurationMs, 0, 600000);
            else if (key == "animalkillnearbyradiusm") cfg.animalKillNearbyRadiusM = ParseFloat(val, cfg.animalKillNearbyRadiusM, 0.0f, 150.0f);
            else if (key == "showonnearbyenemies") cfg.showOnNearbyEnemies = ParseBool(val, cfg.showOnNearbyEnemies);
            else if (key == "enemydetectionradiusm") cfg.enemyDetectionRadiusM = ParseFloat(val, cfg.enemyDetectionRadiusM, 5.0f, 250.0f);
            else if (key == "showonrandomencounters") cfg.showOnRandomEncounters = ParseBool(val, cfg.showOnRandomEncounters);
            else if (key == "randomencounterradiusm") cfg.randomEncounterRadiusM = ParseFloat(val, cfg.randomEncounterRadiusM, 5.0f, 250.0f);
        }
        else if (section == "coresync")
        {
            if (key == "showonhealthdamage") cfg.showOnHealthDamage = ParseBool(val, cfg.showOnHealthDamage);
            else if (key == "showonragdoll") cfg.showOnRagdoll = ParseBool(val, cfg.showOnRagdoll);
            else if (key == "showoncoredrop") cfg.showOnCoreDrop = ParseBool(val, cfg.showOnCoreDrop);
            else if (key == "coredropthreshold") cfg.coreDropThreshold = ParseInt(val, cfg.coreDropThreshold, 1, 100);
            else if (key == "showonlowcore") cfg.showOnLowCore = ParseBool(val, cfg.showOnLowCore);
            else if (key == "criticalcorethreshold") cfg.criticalCoreThreshold = ParseInt(val, cfg.criticalCoreThreshold, 0, 100);
            else if (key == "showonlowstamina") cfg.showOnLowStamina = ParseBool(val, cfg.showOnLowStamina);
            else if (key == "lowstaminaratio") cfg.lowStaminaRatio = ParseFloat(val, cfg.lowStaminaRatio, 0.0f, 1.0f);
            else if (key == "showonsprinting") cfg.showOnSprinting = ParseBool(val, cfg.showOnSprinting);
            else if (key == "showonfastgallop") cfg.showOnFastGallop = ParseBool(val, cfg.showOnFastGallop);
            else if (key == "fastgallopspeedmps") cfg.fastGallopSpeedMps = ParseFloat(val, cfg.fastGallopSpeedMps, 1.0f, 50.0f);
        }
        else if (section == "navigation")
        {
            if (key == "showbrieflyonmountchange") cfg.showBrieflyOnMountChange = ParseBool(val, cfg.showBrieflyOnMountChange);
            else if (key == "alwaysshowonmount") cfg.alwaysShowOnMount = ParseBool(val, cfg.alwaysShowOnMount);
            else if (key == "showonhorsewhistle") cfg.showOnHorseWhistle = ParseBool(val, cfg.showOnHorseWhistle);
            else if (key == "horsewhistledurationms") cfg.horseWhistleDurationMs = ParseUint64(val, cfg.horseWhistleDurationMs, 0, 600000);
            else if (key == "showbrieflyonwaypointset") cfg.showBrieflyOnWaypointSet = ParseBool(val, cfg.showBrieflyOnWaypointSet);
            else if (key == "alwaysshowwithwaypoint") cfg.alwaysShowWithWaypoint = ParseBool(val, cfg.alwaysShowWithWaypoint);
            else if (key == "showonmissionroute") cfg.showOnMissionRoute = ParseBool(val, cfg.showOnMissionRoute);
            else if (key == "showonroutejunctions") cfg.showOnRouteJunctions = ParseBool(val, cfg.showOnRouteJunctions);
            else if (key == "routejunctionlookaheadm") cfg.routeJunctionLookaheadM = ParseFloat(val, cfg.routeJunctionLookaheadM, 10.0f, 100.0f);
            else if (key == "routejunctionangledeg") cfg.routeJunctionAngleDeg = ParseFloat(val, cfg.routeJunctionAngleDeg, 15.0f, 85.0f);
            else if (key == "showonmissionobjective") cfg.showOnMissionObjective = ParseBool(val, cfg.showOnMissionObjective);
            else if (key == "missionobjectivedurationms") cfg.missionObjectiveDurationMs = ParseUint64(val, cfg.missionObjectiveDurationMs, 0, 600000);
            else if (key == "alwaysshowinmission") cfg.alwaysShowInMission = ParseBool(val, cfg.alwaysShowInMission);
        }
        else if (section == "hotkeys")
        {
            if (key == "togglemodekey") cfg.toggleModeKey = ParseVirtualKey(val, cfg.toggleModeKey);
            else if (key == "reloadconfigkey") cfg.reloadConfigKey = ParseVirtualKey(val, cfg.reloadConfigKey);
        }
    }

    return cfg;
}

ModConfig LoadConfigFromFile(const std::filesystem::path& path)
{
    std::ifstream file(path);
    if (!file.is_open())
    {
        return ModConfig{};
    }
    return LoadConfigFromStream(file);
}
