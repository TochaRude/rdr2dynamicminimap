#pragma once

#include "main.h"
#include "types.h"

#include <cstdint>
#include <cstring>
#include <type_traits>

namespace detail
{
inline void NativePush(bool value)
{
    nativePush64(value ? 1ULL : 0ULL);
}

inline void NativePush(float value)
{
    uint32_t bits = 0;
    std::memcpy(&bits, &value, sizeof(float));
    nativePush64(static_cast<UINT64>(bits));
}

template <typename T>
inline void NativePush(T* ptr)
{
    nativePush64(reinterpret_cast<UINT64>(ptr));
}

template <typename T>
inline std::enable_if_t<std::is_integral_v<T> || std::is_enum_v<T>, void>
NativePush(T value)
{
    if constexpr (sizeof(T) <= 4)
    {
        nativePush64(static_cast<UINT64>(static_cast<uint32_t>(value)));
    }
    else
    {
        nativePush64(static_cast<UINT64>(value));
    }
}

template <typename R>
struct NativeResultConverter
{
    static R Read(const UINT64* raw)
    {
        R out{};
        std::memcpy(&out, raw, sizeof(R));
        return out;
    }
};

template <>
struct NativeResultConverter<bool>
{
    static bool Read(const UINT64* raw)
    {
        int32_t val = 0;
        std::memcpy(&val, raw, sizeof(int32_t));
        return val != 0;
    }
};

template <>
struct NativeResultConverter<float>
{
    static float Read(const UINT64* raw)
    {
        float val = 0.0f;
        std::memcpy(&val, raw, sizeof(float));
        return val;
    }
};

template <>
struct NativeResultConverter<ScrVector3>
{
    static ScrVector3 Read(const UINT64* raw)
    {
        ScrVector3 vec{};
        std::memcpy(&vec.x, raw + 0, sizeof(float));
        std::memcpy(&vec.y, raw + 1, sizeof(float));
        std::memcpy(&vec.z, raw + 2, sizeof(float));
        return vec;
    }
};
} // namespace detail

template <typename R, typename... Args>
inline R Invoke(UINT64 hash, Args... args)
{
    nativeInit(hash);
    (detail::NativePush(args), ...);

    if constexpr (std::is_void_v<R>)
    {
        nativeCall();
    }
    else
    {
        const PUINT64 result = nativeCall();
        return detail::NativeResultConverter<R>::Read(result);
    }
}
