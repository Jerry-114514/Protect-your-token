#pragma once
// 头文件保护：防止重复包含

#include "Animatronic.h"
// 引入玩偶基类

// DouBao：两阶段。
// 第一阶段待在远处慢慢解封（看监控会减缓解封速率，不可逆）；
// 第二阶段 3 秒内冲刺到左门口（盯着看也不会停），到门口若没关门则入侵。
class DouBao : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;                            // 保存本角色配置
        state_.id = static_cast<int>(AnimatronicType::DouBao); // 设角色 id
        state_.type = AnimatronicType::DouBao;                 // 设角色类型
        state_.route = Route::LeftDoor;                        // 走左门
        state_.room = kUnsealRoom;                       // 出生在远处解封房间
        state_.atDoor = false;                           // 尚未到门
        reachedPlayer_ = false;                          // 尚未入侵
        phase_ = Phase::Sealing;                         // 初始为解封阶段
        unseal_ = 0.f;                                   // 解封进度清零
        dashElapsed_ = 0.f;                              // 冲刺已用时清零
        startRoom_ = kUnsealRoom;                        // 冲刺起点为远处房间
    }

    void update(const AIContext& ctx) override {
        if (phase_ == Phase::Sealing) {
            // 解封阶段：进度按时间增长，被看减速。
            float rate = ctx.dt / unsealDuration();      // 本步解封速率
            if (ctx.watchedRoom == state_.room) rate *= kWatchedSlowFactor; // 看监控减缓解封
            unseal_ += rate;                             // 累加解封进度
            if (unseal_ >= 1.f) {
                // 解封完成，进入冲刺阶段。
                unseal_ = 1.f;                           // 进度封顶到 1
                phase_ = Phase::Dashing;                 // 切到冲刺阶段
                dashElapsed_ = 0.f;                      // 冲刺计时清零
                startRoom_ = state_.room;                // 记录冲刺起点
            }
            return; // 解封阶段结束本步
        }

        // Phase::Dashing：3 秒内冲过剩余房间到达门口
        dashElapsed_ += ctx.dt;                          // 冲刺计时累加
        const float progress = dashElapsed_ / kDashDuration; // 冲刺进度 0..1
        const int target = startRoom_ +
            static_cast<int>(progress * (kPathLength - 1 - startRoom_)); // 线性插值目标房间
        if (target > state_.room) {
            state_.room = target;                        // 前进到目标房间
            markMoved();                                 // 冲刺中发出声响
        }
        if (progress >= 1.f) {
            // 冲达门口，立即检查门。
            state_.room = kPathLength - 1;               // 固定到最末格
            state_.atDoor = true;                        // 已到门口
            if (!ctx.leftDoorClosed) {
                reachedPlayer_ = true;   // 没关门 → 入侵
            } else {
                // 被关上的门挡住：退回远处，解封进度清零，重新开始
                state_.room = kUnsealRoom;               // 退回远处
                state_.atDoor = false;                   // 离开门口
                phase_ = Phase::Sealing;                 // 回到解封阶段
                unseal_ = 0.f;                           // 解封进度清零
                dashElapsed_ = 0.f;                      // 冲刺计时清零
                markMoved();                             // 退回也算一次移动（触发声响）
                markRepelled();                          // 冲刺被门挡回算成功拦截
            }
        }
    }

    bool dashing() const { return phase_ == Phase::Dashing; } // 是否在冲刺（渲染层提示用）
    float unseal() const { return unseal_; }                 // 解封进度 0..1

    // 存档：公共字段 + 阶段/解封进度/冲刺计时/冲刺起点。
    void saveState(std::ostream& os) const override {
        saveCommon(os);                                     // 公共字段
        saveutil::writeFields(os, static_cast<int>(phase_), unseal_,
                              dashElapsed_, startRoom_);    // 私有字段
        os << ' ';                                          // 历史格式尾随空格
    }
    // 读档：公共字段 + 私有字段；非法抛 SaveFormatError。
    void loadState(std::istream& is) override {
        loadCommon(is);                                     // 公共字段（含校验）
        int phase = 0;                                      // 暂存阶段枚举值
        saveutil::readFields(is, phase, unseal_, dashElapsed_, startRoom_);
        if (phase < static_cast<int>(Phase::Sealing) || phase > static_cast<int>(Phase::Dashing) ||
            !std::isfinite(unseal_) || unseal_ < 0.f || unseal_ > 1.f ||
            !std::isfinite(dashElapsed_) || dashElapsed_ < 0.f || dashElapsed_ > kDashDuration ||
            startRoom_ < 0 || startRoom_ >= kPathLength - 1 ||
            // 解封阶段必须待在远处、未到门、进度未满（坏档拒绝）。
            (phase == static_cast<int>(Phase::Sealing) &&
             (state_.room != kUnsealRoom || state_.atDoor || unseal_ >= 1.f)) ||
            // 冲刺阶段若已到门，则必已入侵（到门即结算，不会停留）。
            (phase == static_cast<int>(Phase::Dashing) && state_.atDoor && !reachedPlayer_))
            throw SaveFormatError("DouBao 阶段字段非法");
        phase_ = static_cast<Phase>(phase);                 // 恢复阶段
    }

private:
    enum class Phase { Sealing, Dashing }; // 两阶段：解封 / 冲刺

    // 解封总时长 = 基础 30 秒 / 速度倍率 + 休息秒数。
    float unsealDuration() const {
        return kUnsealDuration / settings_.moveSpeed + settings_.restSeconds;
    }

    Phase phase_ = Phase::Sealing;   // 当前阶段
    float unseal_ = 0.f;             // 解封进度 0..1
    float dashElapsed_ = 0.f;        // 冲刺已用秒数
    int startRoom_ = kUnsealRoom;    // 冲刺起点房间

    static constexpr int kUnsealRoom = 0;            // 解封阶段待在远处（房间 0）
    static constexpr float kUnsealDuration = 30.f;   // 基础解封时长（moveSpeed=1）
    static constexpr float kWatchedSlowFactor = 0.5f; // 被看时解封速率降到 50%
    static constexpr float kDashDuration = 3.f;      // 冲刺到门口的最长用时
};
