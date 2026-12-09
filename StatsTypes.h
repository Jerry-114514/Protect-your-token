#pragma once
// 头文件保护：防止重复包含

#include <array>
// 引入 std::array（左右两侧累计器，替代裸 C 数组）
#include <cstdint>
// 引入 std::uint32_t（成就位图）

// 成就与统计系统的纯数据类型：每夜累计器、生涯档案、成就 id。
// 契约：纯数据 struct 的 public 成员不加下划线；枚举值大驼峰、不加 k 前缀。

// 每夜统计累计器：由 GameWorld 在每个逻辑步累加，随快照拷给表现层。
struct NightStats {
    std::array<float, 2> doorClosedSeconds{}; // 左/右门关闭累计秒数（std::array 替代裸数组）
    std::array<float, 2> detectOnSeconds{};   // 左/右检测开启累计秒数
    float cameraOpenSeconds    = 0.f;        // 监控开启累计秒数
    float powerByDoor          = 0.f;        // 门消耗 token（含总倍率）
    float powerByDetect        = 0.f;        // 检测消耗 token（含总倍率）
    float powerByCamera        = 0.f;        // 监控消耗 token（含总倍率）
    float detectAlertSeconds   = 0.f;        // 检测报警（门口有 AI）累计秒数
    int repelCount             = 0;          // 成功拦截次数（门挡回真身 + DouBao 挡回）
    int basinCount             = 0;          // 扣盆成功次数
    bool statsValid            = true;       // 本夜统计是否有效（读档恢复的夜为 false）
};

// 生涯档案：跨夜累计，独立持久化为 TOKEN_STATS_V1（不并入 SAVEGAME_V3）。
struct LifetimeStats {
    int nightsPlayed = 0;        // 完整开局的夜数（读档恢复不计）
    int nightsWon    = 0;        // 完整通关的夜数
    int storyClearedMask = 0;    // bit i = 剧情第 i+1 夜已通关
    int totalRepels  = 0;        // 生涯累计拦截次数
    int totalBasins  = 0;        // 生涯累计扣盆次数
    float bestPowerPct = 0.f;    // 通关时最高剩余电量百分比（0..100）
};

// 成就 id：枚举值即解锁位图的位序号（总数不得超过 32）。
enum class AchievementId {
    FirstShift,   // 初次值班：通关任意剧情夜
    FullWeek,     // 全勤值守：通关剧情第 5 夜
    NoDoorNight,  // 无门之夜：全程双门关闭时长为 0 并通关
    PowerSaver,   // 精打细算：通关时剩余电量 ≥ 50%
    IronChef,     // 铁盆大师：单夜扣盆成功 ≥ 3 次（即时判定）
    WallOfDoors,  // 铜墙铁壁：单夜成功拦截 ≥ 8 次（即时判定）
    EagleEye,     // 明察秋毫：单夜检测开启 ≥ 180 秒并通关
    GhostNight,   // 幽灵之夜：第 3/4 夜监控开启 ≤ 30 秒并通关
    CustomDebut,  // 自定义首秀：通关任意自定义夜
    Collector,    // 收藏家：解锁其余全部成就
    Count         // 成就总数（不是真实成就）
};

// 成就总数（位图容量校验用）。
constexpr int kAchievementCount = static_cast<int>(AchievementId::Count);

// 全部成就的位图（Collector 判定用：除自身外全解锁）。
constexpr std::uint32_t kAllAchievementsMask = (1u << kAchievementCount) - 1u;
