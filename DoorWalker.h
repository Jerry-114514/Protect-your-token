#pragma once

#include "Animatronic.h"

// 走门类玩偶（GPT / Claude / Qwen / FakeClaude）的公共逻辑：
// 周期性尝试前进，到门口后停留 kDoorWait 秒，届时检查门是否关闭：
// 关闭则成功防御（退回），未关闭则入侵（分身始终不入侵，届时离开）。
class DoorWalker : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;
        state_.room = kInitialRoom;
        state_.atDoor = false;
        reachedPlayer_ = false;
        moveTimer_ = kMoveIntervalMin / settings_.moveSpeed;
        attackTimer_ = 0.f;
    }

    void update(const AIContext& ctx) override {
        const float dt = ctx.dt;

        if (state_.atDoor) {
            attackTimer_ -= dt;
            if (attackTimer_ <= 0.f) {
                const bool closed = doorClosed(ctx.leftDoorClosed, ctx.rightDoorClosed);
                if (realAI() && !closed) {
                    reachedPlayer_ = true;   // 停留时间到，门没关 → 入侵
                } else {
                    // 门关着防御成功；分身伪装后离开
                    state_.room = kInitialRoom;  // 成功防御后退回初始房间
                    state_.atDoor = false;
                    moveTimer_ = kMoveIntervalMin / settings_.moveSpeed + settings_.restSeconds;
                    markMoved();
                }
            }
            return;
        }

        if (freezesWhenWatched() && ctx.watchedRoom == state_.room) return;

        moveTimer_ -= dt;
        if (moveTimer_ > 0.f) return;

        std::uniform_real_distribution<float> interval(kMoveIntervalMin, kMoveIntervalMax);
        moveTimer_ += interval(*rng_) / settings_.moveSpeed;

        std::bernoulli_distribution roll(ctx.aggression);
        if (roll(*rng_)) {
            // Claude 系互斥：另一个已在门口时按住不前进，等门口空出再试
            const bool nextReachesDoor = (state_.room + 1 >= kPathLength - 1);
            if (claudeGroup() && nextReachesDoor && ctx.claudeGroupAtDoor) {
                return;   // moveTimer 已重排，下个间隔会自动重试
            }
            moveTimer_ += settings_.restSeconds;
            ++state_.room;
            markMoved();
            if (state_.room >= kPathLength - 1) {
                state_.room = kPathLength - 1;
                state_.atDoor = true;
                attackTimer_ = kDoorWait;
            }
        }
    }

protected:
    virtual bool freezesWhenWatched() const { return false; }
    virtual bool realAI() const { return true; }
    virtual bool claudeGroup() const { return false; }

private:
    float moveTimer_ = 0.f;
    float attackTimer_ = 0.f;

    static constexpr int kInitialRoom = 0;    // 初始/出生房间
    static constexpr float kMoveIntervalMin = 6.f;//最小移动间隔
    static constexpr float kMoveIntervalMax = 10.f;//最大移动间隔
    static constexpr float kDoorWait = 5.f;   // 到门口后停留多久，再检查门是否关闭
};
