#pragma once

#include "Animatronic.h"

// 走门类玩偶（GPT / Claude / Qwen / FakeClaude）的公共逻辑：
// 周期性尝试前进，到门口后等待，门未拦截则入侵。
class DoorWalker : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;
        state_.room = 0;
        state_.atDoor = false;
        reachedPlayer_ = false;
        moveTimer_ = kMoveIntervalMin / settings_.moveSpeed;
        retreatTimer_ = 0.f;
        attackTimer_ = 0.f;
    }

    void update(const AIContext& ctx) override {
        const float dt = ctx.dt;
        const bool blocked = blockedByDoor(ctx.leftDoorArmed, ctx.rightDoorArmed);

        if (state_.atDoor) {
            attackTimer_ -= dt;
            if (!blocked) {
                retreatTimer_ = kRetreatDelay;
                if (attackTimer_ <= 0.f && realAI()) {
                    reachedPlayer_ = true;   // 门没拦住，入侵
                } else if (attackTimer_ <= 0.f && !realAI()) {
                    // 分身：不入侵，退回远处
                    state_.room = kPathLength - 3;
                    state_.atDoor = false;
                    attackTimer_ = kAttackDelay;
                    retreatTimer_ = kRetreatDelay;
                    moveTimer_ = kMoveIntervalMin / settings_.moveSpeed;
                    markMoved();
                }
                return;
            }
            retreatTimer_ -= dt;
            if (retreatTimer_ <= 0.f) {
                // 连续拦截 3 秒，退回
                state_.room = kPathLength - 3;
                state_.atDoor = false;
                moveTimer_ = kMoveIntervalMin / settings_.moveSpeed + settings_.restSeconds;
                markMoved();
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
                retreatTimer_ = kRetreatDelay;
                attackTimer_ = kAttackDelay;
            }
        }
    }

protected:
    virtual bool freezesWhenWatched() const { return false; }
    virtual bool realAI() const { return true; }
    virtual bool claudeGroup() const { return false; }

private:
    float moveTimer_ = 0.f;
    float retreatTimer_ = 0.f;
    float attackTimer_ = 0.f;

    static constexpr float kMoveIntervalMin = 4.f;
    static constexpr float kMoveIntervalMax = 6.f;
    static constexpr float kRetreatDelay = 3.f;  // 被门挡住后多久退回
    static constexpr float kAttackDelay = 5.f;   // 到门口后多久能够入侵
};
