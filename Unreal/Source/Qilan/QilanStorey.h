#pragma once

// Persisted and browser-facing floor codes are deliberately independent
// of height order. Keep this one table for car, controls and door sensors.
namespace QLift
{
    inline constexpr int32 Roof = 4;
    inline constexpr double Deck[] = {-338., 0., 365., -703., 742.};
    inline constexpr double ButtonZ[] = {108., 118.2, 128.4, 97.8, 138.6};
    inline constexpr int32 StopCount = UE_ARRAY_COUNT(Deck);
    static_assert(UE_ARRAY_COUNT(ButtonZ) == StopCount && Roof == StopCount-1);
}

