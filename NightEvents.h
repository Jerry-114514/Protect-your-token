#pragma once
// 头文件保护：防止重复包含

#include "GameRandom.h"
// 引入独立随机源（事件调度用自己的 RNG，不污染 AI 的随机流）
#include <cstdint>
// 引入 std::uint32_t（种子）
#include <istream>
// 引入 std::istream（读档）
#include <ostream>
// 引入 std::ostream（存档）
#include <cmath>
// 引入 std::isfinite（校验）

// 随机夜间事件系统（1.2 第二步）：
//   - 电涌（PowerSurge）：持续 6 秒，期间全部耗电翻倍；
//   - 监控干扰（CameraStatic）：持续 5 秒，监控画面雪花（纯表现，不影响扣盆判定）；
//   - 管道异响（VentNoise）：瞬时声响事件，无持续状态。
// 设计约束：
//   - 只在故事模式启用（自定义夜默认关闭，保持自定义模式纯净、可精确计费）；
//   - 电涌与干扰不重叠（同一时刻至多一个持续型事件）；
//   - 事件调度用独立 GameRandom（种子 = 对局种子 ^ 常量），不消耗 AI 随机流，
//     保证既有 AI 行为与存档 RNG 语义不受影响；
//   - 事件状态随 SAVEGAME_V4 尾段持久化，V3/V2/V1 旧档读入时事件状态为零。
class NightEvents {
public:
    // 本步事件输出（调度器据此发事件/乘耗电）。
    struct StepResult {
        bool surgeStarted = false;    // 本步刚开始电涌
        bool surgeEnded = false;      // 本步电涌结束（通知玩家耗电恢复）
        bool staticStarted = false;   // 本步刚开始监控干扰
        bool ventNoise = false;       // 本步触发管道异响
    };

    void reset(std::uint32_t seed, bool enabled, int night = 5) {
        rng_.seed(seed ^ kSeedSalt);  // 独立种子（与 AI 种子区分）
        enabled_ = enabled;           // 故事模式开、自定义关
        night_ = night;               // 记录夜数（第 1 夜教学夜禁用持续型事件）
        surgeTimer_ = 0.f;            // 电涌计时清零
        staticTimer_ = 0.f;           // 干扰计时清零
        nextEventIn_ = kFirstDelay;   // 首次事件等待
        ventCooldown_ = 0.f;          // 异响冷却清零
    }

    // 每逻辑步推进：返回本步触发的事件。dt 为固定步长。
    StepResult update(float dt) {
        StepResult result;            // 本步输出
        if (!enabled_) return result; // 未启用（自定义夜）直接返回

        // 持续型事件倒计时。
        if (surgeTimer_ > 0.f) {
            surgeTimer_ -= dt;        // 电涌递减
            if (surgeTimer_ <= 0.f) {
                surgeTimer_ = 0.f;    // 钳到 0
                result.surgeEnded = true; // 标记本步结束（发 PowerSurgeEnded 通知）
            }
        }
        if (staticTimer_ > 0.f) {
            staticTimer_ -= dt;       // 干扰递减
            if (staticTimer_ < 0.f) staticTimer_ = 0.f; // 钳到 0
        }
        if (ventCooldown_ > 0.f) ventCooldown_ -= dt; // 异响冷却递减

        // 管道异响：独立冷却，到点且冷却结束就触发（瞬时，不与持续型互斥）。
        if (ventCooldown_ <= 0.f && rng_.chance(kVentChancePerSecond * dt)) {
            result.ventNoise = true;  // 触发异响
            ventCooldown_ = kVentCooldown; // 进入冷却
        }

        // 持续型事件调度：无活跃事件时按间隔掷下一个。
        // 第 1 夜是教学夜（只有 GPT），不放电涌/干扰，保持原有低压力体验与既有平衡。
        if (night_ >= 2 && surgeTimer_ <= 0.f && staticTimer_ <= 0.f) {
            nextEventIn_ -= dt;       // 间隔递减
            if (nextEventIn_ <= 0.f) {
                if (rng_.chance(kSurgeShare)) {
                    surgeTimer_ = kSurgeDuration; // 电涌 6 秒
                    result.surgeStarted = true;   // 标记
                } else {
                    staticTimer_ = kStaticDuration; // 干扰 5 秒
                    result.staticStarted = true;    // 标记
                }
                nextEventIn_ = rng_.uniform(kIntervalMin, kIntervalMax); // 重排间隔
            }
        }
        return result;                // 返回本步事件
    }

    bool surgeActive() const { return surgeTimer_ > 0.f; }
    // 电涌是否活跃（耗电翻倍用）
    bool staticActive() const { return staticTimer_ > 0.f; }
    // 监控干扰是否活跃（画面雪花用）
    float surgeTimer() const { return surgeTimer_; }
    // 电涌剩余秒数
    float staticTimer() const { return staticTimer_; }
    // 干扰剩余秒数
    double drainMultiplier() const { return surgeTimer_ > 0.f ? kSurgeDrainFactor : 1.0; }
    // 当前耗电倍率（电涌 2 倍，否则 1 倍）

    // 存档：电涌/干扰计时 + 下次间隔 + 异响冷却 + 启用标志 + 独立 RNG。
    void saveState(std::ostream& os) const {
        os << surgeTimer_ << ' ' << staticTimer_ << ' ' << nextEventIn_ << ' '
           << ventCooldown_ << ' ' << enabled_ << '\n'; // 事件状态行
        os << rng_ << '\n';           // 独立 RNG（625 词）
    }
    // 读档：校验计时有限非负、不超上限；启用标志 0/1；RNG 完整。
    bool loadState(std::istream& is) {
        float surge = 0.f, staticT = 0.f, next = 0.f, vent = 0.f; // 临时计时
        int enabled = 0;          // 临时启用标志
        if (!(is >> surge >> staticT >> next >> vent >> enabled)) return false; // 读失败
        if (!std::isfinite(surge) || surge < 0.f || surge > kSurgeDuration ||
            !std::isfinite(staticT) || staticT < 0.f || staticT > kStaticDuration ||
            !std::isfinite(next) || next < 0.f || next > kIntervalMax ||
            !std::isfinite(vent) || vent < 0.f || vent > kVentCooldown ||
            (enabled != 0 && enabled != 1))
            return false;         // 任一非法拒绝
        if (surge > 0.f && staticT > 0.f) return false; // 电涌与干扰不得重叠
        GameRandom loaded{0};     // 临时 RNG
        if (!(is >> loaded)) return false; // RNG 读失败
        surgeTimer_ = surge;      // 提交
        staticTimer_ = staticT;
        nextEventIn_ = next;
        ventCooldown_ = vent;
        enabled_ = enabled != 0;
        rng_ = loaded;
        return true;              // 成功
    }

private:
    GameRandom rng_{0};           // 独立随机源
    bool enabled_ = false;        // 是否启用（故事模式 true）
    int night_ = 5;               // 当前夜数（第 1 夜禁用持续型事件）
    float surgeTimer_ = 0.f;      // 电涌剩余秒数
    float staticTimer_ = 0.f;     // 干扰剩余秒数
    float nextEventIn_ = 0.f;     // 距下次持续型事件的间隔
    float ventCooldown_ = 0.f;    // 管道异响冷却

    static constexpr std::uint32_t kSeedSalt = 0x9E3779B9u; // 种子盐（与 AI 区分）
    static constexpr float kFirstDelay = 35.f;       // 首次事件等待 35 秒
    static constexpr float kIntervalMin = 40.f;      // 事件间隔下限
    static constexpr float kIntervalMax = 75.f;      // 事件间隔上限
    static constexpr float kSurgeDuration = 6.f;     // 电涌持续 6 秒
    static constexpr float kStaticDuration = 5.f;    // 干扰持续 5 秒
    static constexpr float kSurgeShare = 0.5f;       // 电涌占比（另一半是干扰）
    static constexpr double kSurgeDrainFactor = 2.0; // 电涌耗电倍率
    static constexpr float kVentCooldown = 30.f;     // 异响冷却 30 秒
    static constexpr float kVentChancePerSecond = 0.08f; // 异响每秒触发概率（冷却外）
};
