#pragma once

#include <array>
#include <cmath>
#include "Types.h"

struct CustomAISettings {
    bool enabled = true;
    float moveSpeed = 1.f;      // 0.1..10 倍，影响移动尝试间隔和管道爬行
    float restSeconds = 0.f;    // 0..300 秒，每次移动后额外休息
};

struct CustomModeSettings {
    // 顺序与 AnimatronicType 一致
    std::array<CustomAISettings, kAnimatronicCount> ai{};
    float totalPower = 100.f;   // 0..1000000 token
    float drainMultiplier = 1.f; // 0..100 倍，0 为不耗电
    float cameraDrain = 0.1f;   //每秒消耗0.1token

    bool isValid() const {
        if (!std::isfinite(totalPower) || totalPower < 0.f || totalPower > 1000000.f ||
            !std::isfinite(drainMultiplier) || drainMultiplier < 0.f || drainMultiplier > 100.f ||
            !std::isfinite(cameraDrain) || cameraDrain <0.f || cameraDrain > 100.f)
            return false;
        for (const auto& character : ai) {
            if (!std::isfinite(character.moveSpeed) || character.moveSpeed < 0.1f ||
                character.moveSpeed > 10.f || !std::isfinite(character.restSeconds) ||
                character.restSeconds < 0.f || character.restSeconds > 300.f)
                return false;
        }
        return true;
    }
};
