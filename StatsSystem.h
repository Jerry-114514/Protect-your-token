#pragma once
// 头文件保护：防止重复包含

#include "StatsTypes.h"
// 引入每夜统计与生涯档案结构
#include "Types.h"
// 引入 GameSnapshot（成就判定需要）
#include <cstdint>
// 引入 std::uint32_t（解锁位图）
#include <iosfwd>
// 引入 std::istream / std::ostream 前置声明
#include <vector>
// 引入 std::vector（新解锁成就列表）

// 生涯统计与成就系统：持有生涯档案和解锁位图，负责夜末合并、成就判定、
// TOKEN_STATS_V1 独立持久化。不触碰 SAVEGAME_V3，与解锁进度文件相互独立。
class StatsSystem {
public:
    // 夜末结算（Victory 时调用）：合并本夜统计进生涯档案，再评估全部未解锁成就。
    // 返回本次新解锁的成就 id 列表（调用方据此发 AchievementUnlocked 事件）。
    std::vector<AchievementId> settleNight(const NightStats& night, const GameSnapshot& snapshot);

    // 即时判定（扣盆/拦截计数变化时调用）：只评估 instant 成就。
    // 返回本次新解锁的成就 id 列表。
    std::vector<AchievementId> checkInstant(const NightStats& night, const GameSnapshot& snapshot);

    const LifetimeStats& lifetime() const { return lifetime_; }
    // 生涯档案（只读）
    std::uint32_t unlockedMask() const { return unlockedMask_; }
    // 成就解锁位图（只读）

    bool save(std::ostream& output) const;
    // 序列化生涯档案到流（格式 TOKEN_STATS_V1）
    bool load(std::istream& input);
    // 从流恢复生涯档案：校验失败拒绝且不改动现档；解锁位图合并只增不减。

private:
    // 评估成就表：instantOnly=true 只查即时类，false 只查夜末类。
    // 新解锁的成就置位并收进返回列表。
    std::vector<AchievementId> evaluate(const NightStats& night, const GameSnapshot& snapshot,
                                        bool instantOnly);

    LifetimeStats lifetime_;          // 生涯累计档案
    std::uint32_t unlockedMask_ = 0;  // 成就解锁位图（位序号 = AchievementId）
};
