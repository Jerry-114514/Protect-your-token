#include "StatsSystem.h"
// 引入本类声明

#include "Achievements.h"
// 引入成就定义表
#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）
#include <algorithm>
// 引入 std::max（档案合并取大）
#include <cmath>
// 引入 std::isfinite
#include <istream>
// 引入 std::istream
#include <ostream>
// 引入 std::ostream
#include <string>
// 引入 std::string（魔数）

// 夜末结算：先合并生涯统计，再评估夜末类成就。
// 合并顺序保证 FirstShift/FullWeek 等依赖生涯字段的谓词能看到本夜结果。
std::vector<AchievementId> StatsSystem::settleNight(const NightStats& night,
                                                    const GameSnapshot& snapshot) {
    ++lifetime_.nightsPlayed;                       // 完整开局夜数 +1
    lifetime_.totalRepels += night.repelCount;      // 拦截累计
    lifetime_.totalBasins += night.basinCount;      // 扣盆累计
    if (snapshot.state == GameState::Victory) {
        ++lifetime_.nightsWon;                      // 通关夜数 +1
        if (!snapshot.customMode && snapshot.night >= 1 && snapshot.night <= 5)
            lifetime_.storyClearedMask |= 1 << (snapshot.night - 1); // 剧情章节位
        if (snapshot.totalPower > 0.f) {
            const float pct = snapshot.power / snapshot.totalPower * 100.f; // 剩余百分比
            if (pct > lifetime_.bestPowerPct) lifetime_.bestPowerPct = pct; // 刷新最佳
        }
    }
    return evaluate(night, snapshot, false);        // 夜末类成就判定
}

// 即时判定：只评估 instant 成就（失败夜也可解锁）。
std::vector<AchievementId> StatsSystem::checkInstant(const NightStats& night,
                                                     const GameSnapshot& snapshot) {
    return evaluate(night, snapshot, true);         // 即时类成就判定
}

// 评估成就表：跳过已解锁项，按类别过滤，谓词通过则置位并收集。
std::vector<AchievementId> StatsSystem::evaluate(const NightStats& night,
                                                 const GameSnapshot& snapshot,
                                                 bool instantOnly) {
    std::vector<AchievementId> unlocked;            // 本次新解锁列表
    for (const auto& def : kAchievements) {         // 遍历定义表
        const std::uint32_t bit = 1u << static_cast<int>(def.id); // 该成就位
        if (unlockedMask_ & bit) continue;          // 已解锁跳过
        if (def.instant != instantOnly) continue;   // 类别不符跳过
        if (!def.predicate(night, lifetime_, snapshot)) continue; // 条件不满足跳过
        unlockedMask_ |= bit;                       // 置位
        unlocked.push_back(def.id);                 // 收集
    }
    return unlocked;                                // 返回新解锁
}

// 序列化：魔数 + 生涯六字段 + 解锁位图（十进制文本，与 TOKEN_PROGRESS_V1 风格一致）。
bool StatsSystem::save(std::ostream& output) const {
    output << "TOKEN_STATS_V1\n";                   // 版本魔数
    saveutil::writeFields(output, lifetime_.nightsPlayed, lifetime_.nightsWon,
                          lifetime_.storyClearedMask, lifetime_.totalRepels,
                          lifetime_.totalBasins, lifetime_.bestPowerPct); // 生涯字段
    output << '\n';
    saveutil::writeFields(output, unlockedMask_);   // 解锁位图
    output << '\n';
    return static_cast<bool>(output);               // 流是否仍可用
}

// 读档：先读到临时对象做校验，全部合法才合并（事务性，坏档不污染现档）。
// 解锁位图只增不减；生涯计数取两侧较大值（合并语义，与 loadProgress 一致）。
bool StatsSystem::load(std::istream& input) {
    try {
        std::string magic;                          // 版本魔数
        saveutil::readFields(input, magic);
        if (magic != "TOKEN_STATS_V1") throw SaveFormatError("生涯档案魔数不符");
        LifetimeStats loaded;                       // 临时档案
        std::uint32_t mask = 0;                     // 临时位图
        saveutil::readFields(input, loaded.nightsPlayed, loaded.nightsWon);
        loaded.storyClearedMask = saveutil::readChecked<int>(input, 0, 0x1F); // 章节位
        saveutil::readFields(input, loaded.totalRepels, loaded.totalBasins);
        loaded.bestPowerPct = saveutil::readChecked<float>(input, 0.f, 100.f); // 最佳百分比
        saveutil::readFields(input, mask);
        // 取值校验：计数非负、胜场不超开局、位图不含未知位。
        if (loaded.nightsPlayed < 0 || loaded.nightsWon < 0 || loaded.nightsWon > loaded.nightsPlayed ||
            loaded.totalRepels < 0 || loaded.totalBasins < 0 ||
            (mask & ~kAllAchievementsMask) != 0)
            throw SaveFormatError("生涯档案取值非法"); // 任一非法整档拒绝
        input >> std::ws;                           // 吃掉尾部空白
        if (input.bad() || !input.eof()) throw SaveFormatError("生涯档案含多余内容");
        // 合并：计数取大、位图按位或（只增不减）。
        lifetime_.nightsPlayed = std::max(lifetime_.nightsPlayed, loaded.nightsPlayed);
        lifetime_.nightsWon = std::max(lifetime_.nightsWon, loaded.nightsWon);
        lifetime_.storyClearedMask |= loaded.storyClearedMask;
        lifetime_.totalRepels = std::max(lifetime_.totalRepels, loaded.totalRepels);
        lifetime_.totalBasins = std::max(lifetime_.totalBasins, loaded.totalBasins);
        lifetime_.bestPowerPct = std::max(lifetime_.bestPowerPct, loaded.bestPowerPct);
        unlockedMask_ |= mask;
        return true;                                // 成功
    } catch (const GameError&) {
        return false;                               // 公共边界：异常转 bool，坏档不污染现档
    }
}
