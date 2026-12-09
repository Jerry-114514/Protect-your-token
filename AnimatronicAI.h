#pragma once
#include "GameRandom.h"
// 头文件保护：防止重复包含

#include "Types.h"
// 引入全局类型
#include "CustomMode.h"
// 引入自定义配置结构

#include <cstdint>
// 引入 std::uint32_t
#include <memory>
// 引入 std::unique_ptr
#include <random>
// 引入 GameRandom
#include <vector>
// 引入 std::vector
#include <iosfwd>
// 引入 std::ostream / std::istream 前置声明（saveState/loadState 用）

class Animatronic;
// 前置声明玩偶基类
class DeepSeek;
// 前置声明 DeepSeek（用于快捷指针）
class DouBao;
// 前置声明 DouBao（用于快捷指针）
class Gemini;
// 前置声明 Gemini（用于快捷指针，1.2 第二步）

// 玩偶 AI 调度器：持有每个玩偶的对象（见各 AI 的头文件），聚合状态、移动与
// 事件，对外保持原有接口。
class AnimatronicAI {
public:
    AnimatronicAI();
    // 构造函数
    ~AnimatronicAI();
    // 析构函数
    AnimatronicAI(const AnimatronicAI&) = delete;
    // 禁止拷贝构造（持有 unique_ptr，不可浅拷贝）
    AnimatronicAI& operator=(const AnimatronicAI&) = delete;
    AnimatronicAI& operator=(AnimatronicAI&& other) noexcept;
    // 禁止拷贝赋值

    void reset(int night);
    // 故事模式开局：第 N 夜上 N 个角色
    void reset(const CustomModeSettings& settings);
    // 自定义模式开局：按配置来
    void seed(std::uint32_t value) { rng_.seed(value); }
    // 固定随机种子（测试复现用）
    void setAggression(float value) { aggression_ = value; }
    // 覆盖前进成功率（无尽模式难度爬升用，1.2 第三步）
    void saveState(std::ostream& os) const;
    // 把配置和每个玩偶的状态写入流（存档，始终写当前全部角色）
    void loadState(std::istream& is, bool includesRandomState = true, int rosterCount = kAnimatronicCount);
    // 从流恢复配置和每个玩偶的状态（读档）；rosterCount 为存档时的角色数（旧档 6，新档 7）。
    // 内部异常契约：字段缺失/非法抛 SaveFormatError，由 GameWorld 公共边界统一捕获。
    void update(float dt, float nightElapsed, int watchedRoom,
                bool leftDoorClosed = false, bool rightDoorClosed = false);
    // 每逻辑步更新所有玩偶

    bool reachedPlayer() const { return reachedPlayer_; }
    // 本步是否有玩偶入侵
    int intruderId() const { return intruderId_; }
    // 入侵者 id（无则 -1）
    const std::vector<AnimatronicState>& states() const { return states_; }
    // 所有玩偶状态（快照用）
    const std::vector<int>& movedIds() const { return movedIds_; }
    // 本步移动者 id 列表
    const std::vector<int>& repelledIds() const { return repelledIds_; }
    // 本步被成功拦截者 id 列表（统计与事件用）

    bool isAtDoor(Route route) const;
    // 检测系统用：某扇门口是否有玩偶

    // DeepSeek 特殊机制
    bool isDeepSeekHumming() const;
    // 是否哼歌
    bool isDeepSeekCrawling() const;
    // 是否爬行（不可拦截）
    bool isDeepSeekNeutralized() const;
    // 是否已被扣盆
    int deepSeekRoom() const;
    // 当前房间
    float deepSeekHumTimer() const;
    // 哼歌窗口剩余秒数（未上场/非哼歌为 0）
    int deepSeekVentSteps() const;
    // 已爬管道段数（未上场为 0）
    bool applyBasin(int watchedRoom);
    // 尝试扣铁盆（摄像头需正对其房间）

    // DouBao 特殊机制
    bool douBaoDashing() const;
    // 是否冲刺
    float douBaoUnseal() const;
    // 解封进度 0..1

    // Gemini 特殊机制（1.2 第二步）
    bool geminiDecoyActive() const;
    // 假影是否激活
    int geminiDecoyRoom() const;
    // 假影所在监控房间（无则 -1）
    float geminiDecoyTimer() const;
    // 假影剩余秒数
    bool geminiDecoyStarted() const;
    // 本步是否刚投放假影（发事件用）

private:
    void rebuildStates();
    // 把玩偶对象的当前状态拷进 states_

    std::vector<std::unique_ptr<Animatronic>> animatronics_;
    // 上场的所有玩偶对象
    DeepSeek* deepSeek_ = nullptr;
    // DeepSeek 快捷指针（未上场则为 nullptr）
    DouBao* douBao_ = nullptr;
    // DouBao 快捷指针
    Gemini* gemini_ = nullptr;
    // Gemini 快捷指针（未上场则为 nullptr）

    std::vector<AnimatronicState> states_;
    // 聚合后的状态列表
    std::vector<int> movedIds_;
    // 本步移动的玩偶 id
    std::vector<int> repelledIds_;
    // 本步被成功拦截的玩偶 id
    bool reachedPlayer_ = false;
    // 本步是否有人入侵
    int intruderId_ = -1;
    // 本步入侵者 id
    float aggression_ = 0.3f;
    // 前进成功率（故事模式随夜数升高）
    CustomModeSettings settings_;
    // 当前配置副本
    GameRandom rng_{std::random_device{}()};
    // 共享随机源（可 seed 复现）

    static constexpr int kStoryAnimatronics = 6;      // 正常夜推进登场的角色数（GPT..Gemini，1.2 第二步）
    static constexpr float kFakeClaudeChance = 0.4f;  // 彩蛋每夜触发概率（Claude 登场后）
};
