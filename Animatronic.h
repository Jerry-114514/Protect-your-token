#pragma once

#include "Types.h"
#include "CustomMode.h"

#include <random>

// 每个玩偶的逻辑分散在各自的头文件里（GPT.h / Claude.h / Qwen.h / DouBao.h /
// DeepSeek.h / FakeClaude.h）。本文件定义公共基类与每步更新所需的上下文。

// 一次逻辑步更新所需的上下文，由 AnimatronicAI 调度器统一填充。
struct AIContext {
    float dt = 0.f;               // 固定逻辑步长（秒）
    float nightElapsed = 0.f;     // 本夜累计秒数
    int watchedRoom = -1;         // 摄像头正对房间，-1 表示没在看
    bool leftDoorArmed = false;   // 左门拦截已生效（关闭 >= 3 秒）
    bool rightDoorArmed = false;  // 右门拦截已生效
    bool leftDoorClosed = false;  // 左门处于关闭状态（DouBao 冲刺判定用）
    bool rightDoorClosed = false; // 右门处于关闭状态
    bool claudeGroupAtDoor = false; // 已有 Claude/FakeClaude 守在门口
    float aggression = 0.3f;      // 每次尝试前进成功的概率
};

// 单个玩偶的公共接口：每个玩偶一个类，各自实现自己的行为。
class Animatronic {
public:
    virtual ~Animatronic() = default;

    virtual void reset(const CustomAISettings& settings) = 0;
    virtual void update(const AIContext& ctx) = 0;

    void bindRandom(std::mt19937& rng) { rng_ = &rng; }
    void beginStep() { moved_ = false; }

    const AnimatronicState& state() const { return state_; }
    bool reachedPlayer() const { return reachedPlayer_; }
    bool movedThisStep() const { return moved_; }

protected:
    void markMoved() { moved_ = true; }
    bool blockedByDoor(bool leftArmed, bool rightArmed) const {
        return state_.route == Route::LeftDoor ? leftArmed : rightArmed;
    }

    AnimatronicState state_;
    CustomAISettings settings_;
    std::mt19937* rng_ = nullptr;
    bool reachedPlayer_ = false;
    bool moved_ = false;
};
