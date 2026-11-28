#pragma once
// 头文件保护：防止重复包含

#include "Types.h"
// 引入全局类型（Route、AnimatronicState、AnimatronicType 等）
#include "CustomMode.h"
// 引入自定义配置（CustomAISettings）
#include <random>
// 引入随机数引擎 std::mt19937

// 每个玩偶的逻辑分散在各自的头文件里（GPT.h / Claude.h / Qwen.h / DouBao.h /
// DeepSeek.h / FakeClaude.h）。本文件抽出它们的公共基类和每步更新所需的上下文，
// 这样调度器就能统一驱动任意玩偶，不用关心具体是谁。

// 一次逻辑步更新所需的上下文，由 AnimatronicAI 调度器统一填充。
struct AIContext {
    float dt = 0.f;               // 固定逻辑步长（秒）
    float nightElapsed = 0.f;     // 本夜累计秒数（用于「到点触发」类机制）
    int watchedRoom = -1;         // 摄像头正对房间，-1 表示没在看
    bool leftDoorClosed = false;  // 左门处于关闭状态
    bool rightDoorClosed = false; // 右门处于关闭状态
    bool claudeGroupAtDoor = false; // 已有 Claude/FakeClaude 守在门口（互斥用）
    float aggression = 0.3f;      // 每次尝试前进成功的概率（初始化为0.3）
};

// 单个玩偶的公共接口：每个玩偶一个类，各自实现自己的行为。
class Animatronic {
public:
    virtual ~Animatronic() = default;
    // 虚析构：保证通过基类指针删除子类对象时正确析构

    virtual void reset(const CustomAISettings& settings) = 0;
    // 纯虚：初始化 / 重置（子类必须实现）
    virtual void update(const AIContext& ctx) = 0;
    // 纯虚：每逻辑步推进（子类必须实现）

    void bindRandom(std::mt19937& rng) { rng_ = &rng; }
    // 绑定共享随机数生成器（调度器统一注入，保证可固定种子复现）
    void beginStep() { moved_ = false; }
    // 每步开始清掉「本步是否移动过」标记

    const AnimatronicState& state() const { return state_; }
    // 返回只读状态（位置/路线/是否到门）
    bool reachedPlayer() const { return reachedPlayer_; }
    // 是否已入侵成功（到达玩家）
    bool movedThisStep() const { return moved_; }
    // 本步是否发生移动（用于发「移动」事件）

protected:
    void markMoved() { moved_ = true; }
    // 标记本步发生了移动
    bool doorClosed(bool leftClosed, bool rightClosed) const {
        return state_.route == Route::LeftDoor ? leftClosed : rightClosed;
    }
    // 该玩偶路线上对应的门是否关闭（左门路线看左门，右门看右门）

    AnimatronicState state_;      // 位置/路线/是否到门，渲染层直接读
    CustomAISettings settings_;   // 本角色配置（速度、休息时长）
    std::mt19937* rng_ = nullptr; // 共享随机数生成器（由 bindRandom 注入）
    bool reachedPlayer_ = false;  // 是否已入侵成功
    bool moved_ = false;          // 本步是否移动过（beginStep 清零，markMoved 置位）
};
