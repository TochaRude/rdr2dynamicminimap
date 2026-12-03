#pragma once

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <cstring>

using Any = uint32_t;
using uint = uint32_t;
using Hash = uint32_t;
using Entity = int;
using Player = int;
using Ped = int;
using Vehicle = int;
using Cam = int;
using Blip = int;

struct ScrVector3
{
    float x = 0.0f;
    float y = 0.0f;
    float z = 0.0f;
};

// RAGE script VM writes 64-bit ScrValue slots when populating pointer out-params.
// Always pass an 8-byte aligned 64-bit slot to avoid stack corruption on x64.
template <typename T>
struct ScrOutValue
{
    alignas(8) uint64_t raw = 0;

    T* Ptr() noexcept
    {
        return reinterpret_cast<T*>(&raw);
    }

    T Value() const noexcept
    {
        T out{};
        std::memcpy(&out, &raw, sizeof(T));
        return out;
    }
};

struct ScrOutVector3
{
    alignas(8) float x = 0.0f;
    uint32_t _padX = 0;
    alignas(8) float y = 0.0f;
    uint32_t _padY = 0;
    alignas(8) float z = 0.0f;
    uint32_t _padZ = 0;

    ScrVector3 ToVector3() const noexcept
    {
        return ScrVector3{x, y, z};
    }
};
