#pragma once

#include "Types.h"
#include "CustomMode.h"

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

class Animatronic;
class DeepSeek;
class DouBao;

// 玩偶 AI 调度器：持有每个玩偶的对象（见各 AI 的头文件），聚合状态、移动与
// 事件，对外保持原有接口。
class AnimatronicAI {
public:
    AnimatronicAI();
    ~AnimatronicAI();
    AnimatronicAI(const AnimatronicAI&) = delete;
    AnimatronicAI& operator=(const AnimatronicAI&) = delete;

    void reset(int night);
    void reset(const CustomModeSettings& settings);
    void seed(std::uint32_t value) { rng_.seed(value); }
    void update(float dt, float nightElapsed, int watchedRoom,
                bool leftDoorArmed, bool rightDoorArmed,
                bool leftDoorClosed = false, bool rightDoorClosed = false);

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
    bool applyBasin(int watchedRoom);

    // DouBao 特殊机制
    bool douBaoDashing() const;
    float douBaoUnseal() const;

private:
    void rebuildStates();

    std::vector<std::unique_ptr<Animatronic>> animatronics_;
    DeepSeek* deepSeek_ = nullptr;
    DouBao* douBao_ = nullptr;

    std::vector<AnimatronicState> states_;
    std::vector<int> movedIds_;
    bool reachedPlayer_ = false;
    int intruderId_ = -1;
    float aggression_ = 0.3f;
    CustomModeSettings settings_;
    std::mt19937 rng_{std::random_device{}()};

    static constexpr int kStoryAnimatronics = 5;      // 正常夜推进登场的角色数（GPT..DeepSeek）
    static constexpr float kFakeClaudeChance = 0.4f;  // 彩蛋每夜触发概率（Claude 登场后）
};
