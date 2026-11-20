#pragma once

#include "Types.h"
#include "CustomMode.h"

#include <cstdint>
#include <random>
#include <vector>

// 玩偶 AI：4 个普通玩偶走门（各自不同行为）+ DeepSeek 特殊机制
class AnimatronicAI {
public:
    void reset(int night);
    void reset(const CustomModeSettings& settings);
    void seed(std::uint32_t value) { rng_.seed(value); }
    void update(float dt, float nightElapsed, int watchedRoom,
                bool leftDoorArmed, bool rightDoorArmed);

    bool reachedPlayer() const { return reachedPlayer_; }
    int intruderId() const { return intruderId_; }
    const std::vector<AnimatronicState>& states() const { return states_; }
    const std::vector<int>& movedIds() const { return movedIds_; }

    // 检测系统用：某扇门口是否有玩偶
    bool isAtDoor(Route route) const;

    // DeepSeek 特殊机制
    bool isDeepSeekHumming() const;
    bool isDeepSeekCrawling() const;
    bool isDeepSeekNeutralized() const;
    int deepSeekRoom() const;
    bool applyBasin(int watchedRoom); // 摄像头正对 DeepSeek 时带铁盆成功返回 true（暂缓后仍会再次行动）

    static constexpr int kPathLength = 5;      // 房间 0..4，4 = 到入口
    static constexpr int kMaxAnimatronics=kAnimatronicCount;

private:
    enum class DeepSeekPhase { Dormant, Humming, Neutralized, Crawling };

    void updateDeepSeek(float dt, float nightElapsed);
    void startHumming(AnimatronicState& ds);
    bool claudeGroupAtDoor() const;

    std::vector<AnimatronicState> states_;
    std::vector<float> moveTimers_;    // 每个玩偶自己的移动计时
    std::vector<float> retreatTimers_; // 每个玩偶自己的僵持计时
    std::vector<float> attackTimers_;  // 到门口后留给玩家的应对时间
    std::mt19937 rng_{std::random_device{}()};
    CustomModeSettings settings_;

    float aggression_ = 0.3f; // 每次尝试成功前进的概率，随 night 上升

    bool reachedPlayer_ = false;
    int intruderId_ = -1;
    std::vector<int> movedIds_;

    DeepSeekPhase deepSeekPhase_ = DeepSeekPhase::Dormant;
    float deepSeekHumTimer_ = 0.f;
    float deepSeekCrawlTimer_ = 0.f;
    float deepSeekNeutralizedTimer_ = 0.f; // 带铁盆后距下次哼歌的剩余时间
    int deepSeekVentSteps_ = 0;

    static constexpr float kRetreatDelay = 3.f;          // 被门挡住后多久退回
    static constexpr float kAttackDelay = 5.f;           // 到门口后多久能够入侵
    static constexpr float kHummingDelay = 15.f;         // 开局多久后开始哼歌
    static constexpr float kHummingDuration = 12.f;      // 哼歌窗口（限时）
    static constexpr float kNeutralizedDelayMax = 60.f;  // 带铁盆后最多多久再次行动（随机，<=1min）
    static constexpr float kDeepSeekCrawlInterval = 3.5f;
    static constexpr int kDeepSeekVentSteps = 3;
    static constexpr int kStoryAnimatronics = 5;      // 正常夜推进登场的角色数（GPT..DeepSeek）
    static constexpr float kFakeClaudeChance = 0.4f;  // 彩蛋每夜触发概率（Claude 登场后）
};
