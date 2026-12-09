#pragma once
// 头文件保护：防止重复包含

#include "Types.h"
// 引入全局类型
#include "PowerSystem.h"
// 引入电力子系统
#include "AnimatronicAI.h"
// 引入 AI 调度器
#include "CameraSystem.h"
// 引入摄像头子系统
#include "StatsSystem.h"
// 引入生涯统计与成就系统（1.2）
#include "NightEvents.h"
// 引入随机夜间事件系统（1.2 第二步）
#include "EndlessMode.h"
// 引入无尽模式与挑战修饰器（1.2 第三步）
#include "ScoreBoard.h"
// 引入本地最高分榜（1.2 第三步）
#include "Tutorial.h"
// 引入教学夜引导状态机（1.2 第四步）

#include <cstdint>
// 引入 std::uint32_t
#include <vector>
// 引入 std::vector
#include <iosfwd>
// 引入 std::istream / std::ostream 前置声明
#include <string_view>
// 引入 std::string_view

// 游戏世界：串起各子系统，跑状态机 + 时间 + 事件
class GameWorld {
public:
    void startNight(int night);
    // 故事模式开局（第 1..5 夜）
    void startNight(int night, std::uint32_t seed);
    // 带固定随机种子开局（测试复现用）
    bool enterCheatCode(std::string_view code);
    // 输入作弊码解锁自定义模式
    bool customModeUnlocked() const { return customUnlocked_; }
    // 自定义模式是否已解锁
    bool startCustomNight(const CustomModeSettings& settings);
    // 自定义开局
    bool startCustomNight(const CustomModeSettings& settings, std::uint32_t seed);
    // 自定义开局（带种子）
    bool startEndlessNight(const EndlessSettings& settings, std::uint32_t seed);
    // 无尽模式开局（1.2 第三步，需自定义解锁）
    bool saveScores(std::ostream& output) const;
    // 序列化最高分榜（TOKEN_SCORES_V1，独立文件）
    bool loadScores(std::istream& input);
    // 从流恢复最高分榜（坏档拒绝，合并保留两侧最高）
    const ScoreBoard& scores() const { return scores_; }
    // 最高分榜（只读）
    bool saveProgress(std::ostream& output) const;
    // 序列化解锁状态到流
    bool loadProgress(std::istream& input);
    // 从流恢复解锁状态
    bool saveStats(std::ostream& output) const;
    // 序列化生涯统计与成就档案到流（TOKEN_STATS_V1，独立于对局存档）
    bool loadStats(std::istream& input);
    // 从流恢复生涯档案（坏档拒绝；解锁位图只增不减）
    bool saveGame(std::ostream& output) const;
    // 存档：把完整游戏进度写入流（含电力/摄像头/AI 状态）
    bool loadGame(std::istream& input, LegacyBalance legacy = LegacyBalance::V100);
    // 读档：从流恢复完整游戏进度
    void pause();
    // 暂停：冻结推进
    void resume();
    // 恢复：继续推进
    bool isPaused() const;
    // 是否处于暂停
    void handleCommand(const Command& cmd);
    // 处理玩家命令
    void update(float dt);
    // 按秒推进（内部用固定步长细分）

    GameSnapshot snapshot() const;        // 按值返回，安全拷给渲染层
    std::vector<GameEvent> drainEvents(); // 取走并清空事件

private:
    void readGame(std::istream& input, LegacyBalance legacy);
    // 内部读档：字段缺失/非法抛 SaveFormatError，由 loadGame 公共边界捕获转 bool
    void beginNight();
    // 开局公共复位（时钟/防御/摄像头/事件/状态），电力与 AI 由调用方按模式设置
    void emit(GameEventType type, int animatronicId = -1, int room = -1);
    // 写入一条事件
    void triggerJumpscare(int animatronicId);
    // 进入 Jumpscare 状态并发事件
    void advanceStep();
    // 推进一个固定逻辑步
    void disableDefenses();
    // 停电后关闭所有防御设备
    void accumulateStats(float dt);
    // 统计埋点：按逻辑步累加设备使用时长与分系统耗电
    void settleNightStats();
    // 夜末结算：合并生涯档案并判定夜末成就（读档恢复的夜跳过）
    void announceInstantAchievements();
    // 即时成就判定：扣盆/拦截计数变化时调用，新解锁发事件
    void applyModifiers(std::uint32_t mask);
    // 应用挑战修饰器（低电量减半/双倍耗电；禁检测在命令层拦截）

    GameState state_ = GameState::NightIntro; // 当前顶层状态
    int night_ = 1;                           // 当前夜数
    bool customMode_ = false;                 // 是否自定义模式
    bool customUnlocked_ = false;             // 自定义模式是否已解锁
    float totalPower_ = 100.f;                // 本夜总电量（快照展示用）
    float nightElapsed_ = 0.f;                // 本夜累计秒数
    double pendingTime_ = 0.0;                // 未消化的小于一步的时间（帧率无关）
    int currentHour_ = 0;                     // 当前小时 0..6

    bool leftDoorClosed_ = false;             // 左门是否关闭
    bool rightDoorClosed_ = false;            // 右门是否关闭
    bool leftDetectOn_ = false;               // 左检测是否开启
    bool rightDetectOn_ = false;              // 右检测是否开启

    float jumpscareTimer_ = 0.f;              // Jumpscare 剩余过渡时间

    bool paused_ = false;                     // 是否暂停（暂停时不推进、不响应命令）

    // DeepSeek 在上一逻辑步的阶段（用于发事件）
    bool dsWasHumming_ = false;               // 上一步是否在哼歌
    bool dsWasCrawling_ = false;              // 上一步是否在爬行

    PowerSystem power_;   // 电力子系统
    AnimatronicAI ai_;    // 玩偶 AI 调度器
    CameraSystem cameras_;// 摄像头子系统
    StatsSystem stats_;   // 生涯统计与成就系统（1.2）
    NightStats nightStats_; // 本夜统计累计器（读档恢复的夜 statsValid=false）
    NightEvents eventsNight_; // 随机夜间事件调度（1.2 第二步，故事模式启用）
    std::uint32_t nightSeed_ = 0; // 本夜种子（事件 RNG 派生用）
    EndlessState endless_;    // 无尽模式运行时状态（1.2 第三步）
    ScoreBoard scores_;       // 本地最高分榜（1.2 第三步）
    std::uint32_t modifiers_ = 0; // 本局挑战修饰器掩码（自定义/无尽共用）
    TutorialState tutorial_;  // 教学夜引导状态（1.2 第四步）

    std::vector<GameEvent> events_;           // 本帧待取走的事件队列

    static constexpr float kHourDuration = 60.f;      // 每小时秒数（demo 取短）
    static constexpr float kStep = 1.f / 32.f;        // 固定逻辑步长（秒）
    static constexpr float kJumpscareDuration = 3.f;  // Jumpscare 过渡时长
};
