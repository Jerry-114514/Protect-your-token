#pragma once
// 头文件保护：防止重复包含

#include <array>
// 引入 std::array（固定长度数组，存每个角色的配置）
#include <cstdint>
// 引入 std::uint32_t（挑战修饰器掩码）
#include <cmath>
// 引入 std::isfinite（校验参数是不是有限数）
#include "Types.h"
// 引入 kAnimatronicCount 等常量
#include "EndlessMode.h"
// 引入挑战修饰器位标志（1.2 第三步）

// 自定义模式的配置：逐个 AI 设上场 / 速度 / 休息，再加电量参数。

// 单个 AI 的自定义配置
struct CustomAISettings {
    bool enabled = true;       // 是否上场
    float moveSpeed = 1.f;     // 0.1..10 倍，影响移动尝试间隔和管道爬行
    float restSeconds = 0.f;   // 0..300 秒，每次移动后额外休息
};

// 整个自定义夜晚的配置
struct CustomModeSettings {
    std::array<CustomAISettings, kAnimatronicCount> ai{}; // 每个角色一份配置（下标即角色 id）
    float totalPower = 100.f;   // 0..1000000 token，开局总电量
    float drainMultiplier = 1.f; // 0..100 倍，统一乘到门/检测/监控消耗，0 为不耗电
    float cameraDrain = 0.1f;   // 每秒消耗0.1token
    std::uint32_t modifiers = 0; // 挑战修饰器掩码（1.2 第三步：低电量/禁检测/双倍耗电，可组合）

    // 校验参数：非有限数或越界一律拒绝开局，避免 NaN 之类污染逻辑。
    bool isValid() const {
        if (!std::isfinite(totalPower) || totalPower < 0.f || totalPower > 1000000.f ||
            !std::isfinite(drainMultiplier) || drainMultiplier < 0.f || drainMultiplier > 100.f ||
            !std::isfinite(cameraDrain) || cameraDrain <0.f || cameraDrain > 100.f)
            return false; // 电量/倍率/监控耗电任一非法就拒绝
        if ((modifiers & ~ModifierAll) != 0) return false; // 未知修饰器位拒绝
        for (const auto& character : ai) {
            if (!std::isfinite(character.moveSpeed) || character.moveSpeed < 0.1f ||
                character.moveSpeed > 10.f || !std::isfinite(character.restSeconds) ||
                character.restSeconds < 0.f || character.restSeconds > 300.f)
                return false; // 任一角色的速度或休息非法就拒绝
        }
        return true; // 全部合法
    }
};
