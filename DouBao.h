#pragma once

#include "Animatronic.h"

// DouBao：两阶段。
// 第一阶段待在远处慢慢解封（看监控会减缓解封速率，不可逆）；
// 第二阶段 3 秒内冲刺到左门口（盯着看也不会停），到门口若没关门则入侵。
class DouBao : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;
        state_.id = static_cast<int>(AnimatronicType::DouBao);
        state_.type = AnimatronicType::DouBao;
        state_.route = Route::LeftDoor;
        state_.room = kUnsealRoom;
        state_.atDoor = false;
        reachedPlayer_ = false;
        phase_ = Phase::Sealing;
        unseal_ = 0.f;
        dashElapsed_ = 0.f;
        startRoom_ = kUnsealRoom;
    }

    void update(const AIContext& ctx) override {
        if (phase_ == Phase::Sealing) {
            float rate = ctx.dt / unsealDuration();
            if (ctx.watchedRoom == state_.room) rate *= kWatchedSlowFactor; // 看监控减缓解封
            unseal_ += rate;
            if (unseal_ >= 1.f) {
                unseal_ = 1.f;
                phase_ = Phase::Dashing;
                dashElapsed_ = 0.f;
                startRoom_ = state_.room;
            }
            return;
        }

        // Phase::Dashing：3 秒内冲过剩余房间到达门口
        dashElapsed_ += ctx.dt;
        const float progress = dashElapsed_ / kDashDuration;
        const int target = startRoom_ +
            static_cast<int>(progress * (kPathLength - 1 - startRoom_));
        if (target > state_.room) {
            state_.room = target;
            markMoved();                 // 冲刺中发出声响
        }
        if (progress >= 1.f) {
            state_.room = kPathLength - 1;
            state_.atDoor = true;
            if (!ctx.leftDoorClosed) {
                reachedPlayer_ = true;   // 没关门 → 入侵
            } else {
                // 被关上的门挡住：退回远处，解封进度清零，重新开始
                state_.room = kUnsealRoom;
                state_.atDoor = false;
                phase_ = Phase::Sealing;
                unseal_ = 0.f;
                dashElapsed_ = 0.f;
                markMoved();
            }
        }
    }

    bool dashing() const { return phase_ == Phase::Dashing; }
    float unseal() const { return unseal_; }

private:
    enum class Phase { Sealing, Dashing };

    float unsealDuration() const {
        return kUnsealDuration / settings_.moveSpeed + settings_.restSeconds;
    }

    Phase phase_ = Phase::Sealing;
    float unseal_ = 0.f;
    float dashElapsed_ = 0.f;
    int startRoom_ = kUnsealRoom;

    static constexpr int kUnsealRoom = 0;            // 解封阶段待在远处（房间 0）
    static constexpr float kUnsealDuration = 30.f;   // 基础解封时长（moveSpeed=1）
    static constexpr float kWatchedSlowFactor = 0.5f; // 被看时解封速率降到 50%
    static constexpr float kDashDuration = 3.f;      // 冲刺到门口的最长用时
};
