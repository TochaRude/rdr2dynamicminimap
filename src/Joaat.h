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

enum class PredatorClass
{
    None,
    Small,
    Large
};

inline PredatorClass ClassifyPredatorModel(uint32_t modelHash) noexcept
{
    switch (modelHash)
    {
    case Joaat("A_C_Snake_01"):
    case Joaat("A_C_SnakeBlackTailRattle_01"):
    case Joaat("A_C_SnakeFerDeLance_01"):
    case Joaat("A_C_SnakeRedBoa_01"):
    case Joaat("A_C_SnakeRedBoa10ft_01"):
    case Joaat("A_C_SnakeWater_01"):
        return PredatorClass::Small;
    case Joaat("A_C_Bear_01"):
    case Joaat("A_C_BearBlack_01"):
    case Joaat("A_C_BearGrizzly_01"):
    case Joaat("MP_A_C_Bear_01"):
    case Joaat("A_C_Wolf"):
    case Joaat("A_C_Wolf_01"):
    case Joaat("A_C_Wolf_Medium"):
    case Joaat("A_C_Wolf_Small"):
    case Joaat("MP_A_C_Wolf_01"):
    case Joaat("A_C_Cougar_01"):
    case Joaat("MP_A_C_Cougar_01"):
    case Joaat("A_C_Panther_01"):
    case Joaat("A_C_PantherShadow_01"):
    case Joaat("MP_A_C_Panther_01"):
    case Joaat("A_C_Lion_01"):
    case Joaat("A_C_LionMangy_01"):
    case Joaat("A_C_Alligator_01"):
    case Joaat("A_C_Alligator_02"):
    case Joaat("A_C_Alligator_03"):
    case Joaat("MP_A_C_Alligator_01"):
    case Joaat("A_C_BoarLegendary_01"):
        return PredatorClass::Large;
    default:
        return PredatorClass::None;
    }
}
