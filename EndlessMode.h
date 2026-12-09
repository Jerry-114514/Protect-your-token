#pragma once
// 头文件保护：防止重复包含

#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）
#include <cstdint>
// 引入 std::uint32_t（修饰器掩码/种子）
#include <cmath>
// 引入 std::isfinite（校验）
#include <istream>
// 引入 std::istream（读档）
#include <ostream>
// 引入 std::ostream（存档）
#include <limits>
// 引入 std::numeric_limits（存活时长上限校验）

// 挑战修饰器位标志（可组合，1.2 第三步）。
enum ChallengeModifier : std::uint32_t {
    ModifierNone        = 0,      // 无修饰器
    ModifierLowPower    = 1u << 0, // 低电量开局：初始电量减半
    ModifierNoDetect    = 1u << 1, // 禁用检测：检测命令被忽略
    ModifierDoubleDrain = 1u << 2, // 双倍耗电：全部设备耗电 ×2
    ModifierAll         = ModifierLowPower | ModifierNoDetect | ModifierDoubleDrain
};

// 无尽模式配置（复用自定义夜框架，1.2 第三步）。
struct EndlessSettings {
    float totalPower = 100.f;        // 基础电量（LowPower 修饰器会减半）
    std::uint32_t modifiers = ModifierNone; // 挑战修饰器掩码
    float resupplyAmount = 20.f;     // 每整点补充电量
    float rampSeconds = 90.f;        // 每多少秒难度等级 +1

    // 校验：非有限数/越界/未知修饰器位一律拒绝。
    bool isValid() const {
        if (!std::isfinite(totalPower) || totalPower < 0.f || totalPower > 1000000.f ||
            !std::isfinite(resupplyAmount) || resupplyAmount < 0.f || resupplyAmount > 1000.f ||
            !std::isfinite(rampSeconds) || rampSeconds < 10.f || rampSeconds > 600.f)
            return false;            // 任一非法拒绝
        if ((modifiers & ~ModifierAll) != 0) return false; // 未知修饰器位拒绝
        return true;                 // 全部合法
    }
};

// 无尽模式运行时状态：难度爬升、电量补给、计分。
// 由 GameWorld 持有并每步推进；随 SAVEGAME_V4 尾段持久化。
class EndlessState {
public:
    void reset(const EndlessSettings& settings) {
        settings_ = settings;        // 保存配置
        active_ = true;              // 激活
        elapsed_ = 0.f;              // 存活秒数清零
        level_ = 1;                  // 难度等级从 1 开始
        nextResupply_ = kResupplyInterval; // 首次补给在 60 秒
        score_ = 0.f;                // 分数清零
    }
    void deactivate() { active_ = false; } // 关闭（故事/自定义夜）
    bool active() const { return active_; }

    // 每逻辑步推进：返回本步是否触发电量补给。
    bool update(float dt) {
        if (!active_) return false;  // 未激活不推进
        elapsed_ += dt;              // 累计存活
        // 难度等级随时间爬升（每 rampSeconds 秒 +1，上限 20）。
        const int newLevel = std::min(20, 1 + static_cast<int>(elapsed_ / settings_.rampSeconds));
        if (newLevel > level_) level_ = newLevel; // 升级
        // 电量补给：每 60 秒一次。
        nextResupply_ -= dt;         // 补给倒计时
        if (nextResupply_ <= 0.f) {
            nextResupply_ += kResupplyInterval; // 重排（保留余数，帧率无关）
            return true;             // 本步补给
        }
        return false;                // 无补给
    }

    // 难度系数（计分用）：1 + (等级-1)×0.25，等级越高系数越大。
    float multiplier() const { return 1.f + (level_ - 1) * 0.25f; }
    // 当前分数 = 存活秒数 × 难度系数。
    float score() const { return elapsed_ * multiplier(); }
    // AI 前进概率加成（无尽难度爬升）：基础 0.5 + 每级 0.04，上限 0.95。
    float aggression() const { return std::min(0.95f, 0.5f + (level_ - 1) * 0.04f); }

    float elapsed() const { return elapsed_; }
    int level() const { return level_; }
    float resupplyAmount() const { return settings_.resupplyAmount; }
    std::uint32_t modifiers() const { return settings_.modifiers; }
    const EndlessSettings& settings() const { return settings_; }

    // 存档：激活标志 + 时长 + 等级 + 补给倒计时 + 配置。
    void saveState(std::ostream& os) const {
        saveutil::writeFields(os, active_, elapsed_, level_, nextResupply_);
        os << '\n';
        saveutil::writeFields(os, settings_.totalPower, settings_.modifiers,
                              settings_.resupplyAmount, settings_.rampSeconds);
        os << '\n';
    }
    // 读档：范围校验模板 + 事务提交；非法抛 SaveFormatError（公共边界捕获）。
    void loadState(std::istream& is) {
        const int active = saveutil::readChecked<int>(is, 0, 1); // 激活标志
        const float elapsed = saveutil::readChecked<float>(is, 0.f, std::numeric_limits<float>::max());
        const int level = saveutil::readChecked<int>(is, 1, 20); // 难度等级
        const float next = saveutil::readChecked<float>(is, 0.f, kResupplyInterval);
        EndlessSettings loaded;      // 临时配置
        saveutil::readFields(is, loaded.totalPower, loaded.modifiers,
                             loaded.resupplyAmount, loaded.rampSeconds);
        if (!loaded.isValid()) throw SaveFormatError("无尽配置非法");
        active_ = active != 0;       // 全部校验通过才提交（事务性）
        elapsed_ = elapsed;
        level_ = level;
        nextResupply_ = next;
        settings_ = loaded;
        score_ = score();            // 重算分数
    }

private:
    EndlessSettings settings_;       // 配置副本
    bool active_ = false;            // 是否激活
    float elapsed_ = 0.f;            // 存活秒数
    int level_ = 1;                  // 难度等级（1..20）
    float nextResupply_ = 0.f;       // 距下次补给秒数
    float score_ = 0.f;              // 缓存分数

    static constexpr float kResupplyInterval = 60.f; // 补给间隔（每整点）
};
