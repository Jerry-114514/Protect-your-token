#pragma once
// 头文件保护：防止重复包含

#include "Animatronic.h"
// 引入玩偶基类

// 走门类玩偶（GPT / Claude / Qwen / FakeClaude）的公共逻辑：
// 周期性尝试前进，到门口后停留 kDoorWait 秒，届时检查门是否关闭：
// 关闭则成功防御（退回），未关闭则入侵（分身始终不入侵，届时离开）。
// 子类只需改三个虚函数（是否被看会停 / 是否真身 / 是否 Claude 系）。
class DoorWalker : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;                    // 保存本角色配置
        state_.room = kInitialRoom;              // 出生在初始房间
        state_.atDoor = false;                   // 尚未到门
        reachedPlayer_ = false;                  // 尚未入侵
        moveTimer_ = kMoveIntervalMin / settings_.moveSpeed; // 首次移动等待：最小间隔/速度
        attackTimer_ = 0.f;                      // 到门后的停留计时清零
    }

    void update(const AIContext& ctx) override {
        const float dt = ctx.dt;                 // 本步时长

        if (state_.atDoor) {
            // 已在门口：倒计时结束就检查门。
            attackTimer_ -= dt;                  // 停留计时递减
            if (attackTimer_ <= 0.f) {
                const bool closed = doorClosed(ctx.leftDoorClosed, ctx.rightDoorClosed); // 该路线门是否关
                if (realAI() && !closed) {
                    reachedPlayer_ = true;   // 真身 + 门开着 → 入侵
                } else {
                    // 门关着挡回去了；分身装完也自己走。
                    state_.room = kInitialRoom;  // 成功防御后退回初始房间
                    state_.atDoor = false;       // 离开门口
                    moveTimer_ = kMoveIntervalMin / settings_.moveSpeed + settings_.restSeconds; // 重新计时+休息
                    markMoved();                 // 退回也算一次移动，触发移动事件
                    if (realAI()) markRepelled(); // 真身被门挡回才算成功拦截（分身自行离开不计）
                }
            }
            return; // 门口阶段结束本步
        }

        // GPT 这类被摄像头盯着所在房间就不动（计时不推进）。
        if (freezesWhenWatched() && ctx.watchedRoom == state_.room) return;

        moveTimer_ -= dt;                 // 前进计时递减
        if (moveTimer_ > 0.f) return;     // 未到下次尝试时间

        // 本次尝试后重排下一次间隔（随机区间 / 速度）。
        moveTimer_ += rng_->uniform(kMoveIntervalMin,kMoveIntervalMax) / settings_.moveSpeed;

        if (rng_->chance(ctx.aggression)) {
            // Claude 系互斥：另一个已在门口时按住不前进，等门口空出再试。
            const bool nextReachesDoor = (state_.room + 1 >= kPathLength - 1);
            if (claudeGroup() && nextReachesDoor && ctx.claudeGroupAtDoor) {
                return;   // moveTimer 已重排，下个间隔会自动重试
            }
            moveTimer_ += settings_.restSeconds; // 成功移动后的额外休息
            ++state_.room;                       // 前进一格
            markMoved();                         // 标记本步移动
            if (state_.room >= kPathLength - 1) {
                // 到达门口：固定在最末格，进入「等待检查门」阶段。
                state_.room = kPathLength - 1;
                state_.atDoor = true;
                attackTimer_ = kDoorWait; // 开始门口停留计时
            }
        }
    }

    // 存档：先写公共字段，再写自己的两个计时器。
    void saveState(std::ostream& os) const override {
        saveCommon(os);                                     // 公共字段
        saveutil::writeFields(os, moveTimer_, attackTimer_); // 前进计时 + 门口停留计时
        os << ' ';                                          // 历史格式尾随空格
    }
    // 读档：先读公共字段，再读自己的两个计时器；非法抛 SaveFormatError。
    void loadState(std::istream& is) override {
        loadCommon(is);                                     // 公共字段（含校验）
        saveutil::readFields(is, moveTimer_, attackTimer_);
        // 校验：计时器有限、前进计时非负、停留计时不超过窗口；
        // 仍在门口等待（未入侵）时停留计时必须为正，避免坏档读档即入侵。
        if (!std::isfinite(moveTimer_) || !std::isfinite(attackTimer_) ||
            moveTimer_ < 0.f || attackTimer_ > kDoorWait ||
            (state_.atDoor && !reachedPlayer_ && attackTimer_ <= 0.f))
            throw SaveFormatError("走门玩偶计时器非法");
    }

protected:
    virtual bool freezesWhenWatched() const { return false; } // 被摄像头盯着是否暂停
    virtual bool realAI() const { return true; }              // 是否为真身（分身返回 false）
    virtual bool claudeGroup() const { return false; }        // 是否属于 Claude 系（互斥用）

private:
    float moveTimer_ = 0.f;  // 距下一次前进尝试还剩多少秒
    float attackTimer_ = 0.f;// 到门口后距「检查门」还剩多少秒

    static constexpr int kInitialRoom = 0;    // 初始/出生房间
    static constexpr float kMoveIntervalMin = 6.f;//最小移动间隔
    static constexpr float kMoveIntervalMax = 10.f;//最大移动间隔
    static constexpr float kDoorWait = 5.f;   // 到门口后停留多久，再检查门是否关闭
};
