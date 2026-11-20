#pragma once
#include "CustomMode.h"

// 电力（预留 token）：基础消耗 + 每种系统额外消耗，归零则停电
class PowerSystem {
public:
    void reset();
    void reset(const CustomModeSettings& settings);
    void update(float dt,
                bool leftDoorClosed, bool rightDoorClosed,
                bool leftDetectOn, bool rightDetectOn,
                bool cameraOpen);
    float level() const { return static_cast<float>(power_); }
    bool isOut() const { return power_ <= 0.f; }

private:
    double power_ = 100.0;
    double drainMultiplier_ = 1.0;

    // 每秒消耗（可调平衡）
    static constexpr double kBaseDrain   = 0.15; // 基础
    static constexpr double kDoorDrain   = 0.07; // 每扇拦截中的门
    static constexpr double kDetectDrain = 0.02; // 每侧检测系统
    static constexpr double kCameraDrain = 0.10; // 开着摄像头时
};
