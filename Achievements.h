#pragma once
// 头文件保护：防止重复包含

#include "StatsTypes.h"
// 引入成就 id 与统计结构
#include "Types.h"
// 引入 GameSnapshot（判定谓词需要顶层状态/夜数/电量）

// 成就定义表：数据驱动，一行一个成就（id/中文名/描述/判定谓词）。
// 判定谓词只读统计与快照，不产生副作用；夜末类在 Victory 结算时统一评估，
// 即时类（IronChef/WallOfDoors）在对应计数达到阈值的那一步评估。

// 单个成就的定义。
struct AchievementDef {
    AchievementId id;              // 成就 id（位图位序号）
    const char* name;              // 中文名（表现层展示用）
    const char* description;       // 解锁条件描述
    bool instant;                  // true=即时判定；false=夜末（Victory）判定
    bool (*predicate)(const NightStats&, const LifetimeStats&, const GameSnapshot&);
    // 判定谓词：返回 true 表示满足解锁条件
};

namespace achievementDetail {
// 匿名命名空间外的内联谓词集合（头文件内联，避免多重定义）。

// 初次值班：通关任意剧情夜。
inline bool firstShift(const NightStats&, const LifetimeStats& life, const GameSnapshot& s) {
    return s.state == GameState::Victory && !s.customMode && life.nightsWon >= 1;
}

// 全勤值守：通关剧情第 5 夜。
inline bool fullWeek(const NightStats&, const LifetimeStats& life, const GameSnapshot& s) {
    return s.state == GameState::Victory && !s.customMode &&
           (life.storyClearedMask & (1 << 4)) != 0; // bit4 = 第 5 夜
}

// 无门之夜：全程双门关闭时长为 0 并通关。
inline bool noDoorNight(const NightStats& night, const LifetimeStats&, const GameSnapshot& s) {
    return s.state == GameState::Victory &&
           night.doorClosedSeconds[0] == 0.f && night.doorClosedSeconds[1] == 0.f;
}

// 精打细算：通关时剩余电量 ≥ 50%。
inline bool powerSaver(const NightStats&, const LifetimeStats&, const GameSnapshot& s) {
    return s.state == GameState::Victory && s.totalPower > 0.f &&
           s.power >= s.totalPower * 0.5f;
}

// 铁盆大师：单夜扣盆成功 ≥ 3 次（即时，失败夜也可解锁）。
inline bool ironChef(const NightStats& night, const LifetimeStats&, const GameSnapshot&) {
    return night.basinCount >= 3;
}

// 铜墙铁壁：单夜成功拦截 ≥ 8 次（即时，失败夜也可解锁）。
inline bool wallOfDoors(const NightStats& night, const LifetimeStats&, const GameSnapshot&) {
    return night.repelCount >= 8;
}

// 明察秋毫：单夜检测开启 ≥ 180 秒并通关。
inline bool eagleEye(const NightStats& night, const LifetimeStats&, const GameSnapshot& s) {
    return s.state == GameState::Victory &&
           night.detectOnSeconds[0] + night.detectOnSeconds[1] >= 180.f;
}

// 幽灵之夜：剧情第 3/4 夜监控开启 ≤ 30 秒并通关。
inline bool ghostNight(const NightStats& night, const LifetimeStats&, const GameSnapshot& s) {
    return s.state == GameState::Victory && !s.customMode &&
           (s.night == 3 || s.night == 4) && night.cameraOpenSeconds <= 30.f;
}

// 自定义首秀：通关任意自定义夜。
inline bool customDebut(const NightStats&, const LifetimeStats&, const GameSnapshot& s) {
    return s.state == GameState::Victory && s.customMode;
}

// 收藏家：除自身外全部成就已解锁（排除自身避免递归）。
inline bool collector(const NightStats&, const LifetimeStats&, const GameSnapshot& s) {
    const std::uint32_t others = kAllAchievementsMask &
        ~(1u << static_cast<int>(AchievementId::Collector)); // 除自身外的全部位
    return (s.unlockedMask & others) == others;              // 全部已解锁
}

} // namespace achievementDetail

// 成就定义表（std::array，顺序与枚举一致，便于按 id 索引；size() 即总数）。
inline constexpr std::array<AchievementDef, kAchievementCount> kAchievements = {{
    {AchievementId::FirstShift,  "初次值班", "通关任意剧情夜",                 false, achievementDetail::firstShift},
    {AchievementId::FullWeek,    "全勤值守", "通关剧情第 5 夜",                false, achievementDetail::fullWeek},
    {AchievementId::NoDoorNight, "无门之夜", "全程不关任何门并通关",           false, achievementDetail::noDoorNight},
    {AchievementId::PowerSaver,  "精打细算", "通关时剩余电量不低于 50%",       false, achievementDetail::powerSaver},
    {AchievementId::IronChef,    "铁盆大师", "单夜扣盆成功 3 次",              true,  achievementDetail::ironChef},
    {AchievementId::WallOfDoors, "铜墙铁壁", "单夜成功拦截 8 次",              true,  achievementDetail::wallOfDoors},
    {AchievementId::EagleEye,    "明察秋毫", "单夜检测开启累计 180 秒并通关",  false, achievementDetail::eagleEye},
    {AchievementId::GhostNight,  "幽灵之夜", "第 3/4 夜监控开启不超过 30 秒并通关", false, achievementDetail::ghostNight},
    {AchievementId::CustomDebut, "自定义首秀", "通关任意自定义夜",             false, achievementDetail::customDebut},
    {AchievementId::Collector,   "收藏家",   "解锁其余全部成就",               false, achievementDetail::collector},
}};

// 按 id 取成就名（越界返回 "?"）。
inline const char* achievementName(AchievementId id) {
    const int index = static_cast<int>(id);
    return index >= 0 && index < kAchievementCount ? kAchievements[index].name : "?";
}
