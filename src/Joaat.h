#pragma once

#include <cstdint>
#include <string_view>

constexpr uint32_t Joaat(std::string_view str) noexcept
{
    uint32_t hash = 0;
    for (unsigned char ch : str)
    {
        if (ch >= 'A' && ch <= 'Z')
        {
            ch = static_cast<unsigned char>(ch + ('a' - 'A'));
        }
        hash += ch;
        hash += (hash << 10);
        hash ^= (hash >> 6);
    }
    hash += (hash << 3);
    hash ^= (hash >> 11);
    hash += (hash << 15);
    return hash;
}

static_assert(Joaat("WEAPON_UNARMED") == 0xA2719263u, "Joaat hash sanity check failed");

inline bool IsPeacefulUtilityWeapon(uint32_t weaponHash) noexcept
{
    if (weaponHash == 0u)
    {
        return true;
    }

    switch (weaponHash)
    {
    case Joaat("WEAPON_UNARMED"):
    case Joaat("WEAPON_MELEE_LANTERN"):
    case Joaat("WEAPON_MELEE_DAVY_LANTERN"):
    case Joaat("WEAPON_MELEE_LANTERN_ELECTRIC"):
    case Joaat("WEAPON_MELEE_LANTERN_HALLOWEEN"):
    case Joaat("WEAPON_MELEE_TORCH"):
    case Joaat("WEAPON_KIT_BINOCULARS"):
    case Joaat("WEAPON_KIT_BINOCULARS_IMPROVED"):
    case Joaat("WEAPON_KIT_CAMERA"):
    case Joaat("WEAPON_KIT_CAMERA_ADVANCED"):
    case Joaat("WEAPON_KIT_POCKET_WATCH"):
    case Joaat("WEAPON_KIT_METAL_DETECTOR"):
    case Joaat("WEAPON_FISHINGROD"):
        return true;
    default:
        return false;
    }
}
