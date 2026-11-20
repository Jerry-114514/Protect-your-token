#pragma once

#include "Types.h"
#include "PowerSystem.h"
#include "AnimatronicAI.h"
#include "CameraSystem.h"

#include <cstdint>
#include <vector>
#include <iosfwd>
#include <string_view>

// 游戏世界：串起各子系统，跑状态机 + 时间 + 事件
class GameWorld {
public:
    void startNight(int night);
    void startNight(int night, std::uint32_t seed);
    bool enterCheatCode(std::string_view code);
    bool customModeUnlocked() const { return customUnlocked_; }
    bool startCustomNight(const CustomModeSettings& settings);
    bool startCustomNight(const CustomModeSettings& settings, std::uint32_t seed);
    bool saveProgress(std::ostream& output) const;
    bool loadProgress(std::istream& input);
    void handleCommand(const Command& cmd);
    void update(float dt);

    GameSnapshot snapshot() const;        // 按值返回，安全拷给渲染层
    std::vector<GameEvent> drainEvents(); // 取走并清空事件

private:
    void emit(GameEventType type, int animatronicId = -1, int room = -1);
    void triggerJumpscare(int animatronicId);
    void advanceStep();
    void disableDefenses();

    GameState state_ = GameState::NightIntro;
    int night_ = 1;
    bool customMode_ = false;
    bool customUnlocked_ = false;
    float totalPower_ = 100.f;
    float nightElapsed_ = 0.f;
    double pendingTime_ = 0.0;
    int currentHour_ = 0;

    bool leftDoorClosed_ = false;
    bool rightDoorClosed_ = false;
    float leftArmTimer_ = 0.f;
    float rightArmTimer_ = 0.f;
    bool leftDetectOn_ = false;
    bool rightDetectOn_ = false;

    float jumpscareTimer_ = 0.f;

    // DeepSeek 在上一逻辑步的阶段（用于发事件）
    bool dsWasHumming_ = false;
    bool dsWasCrawling_ = false;

    PowerSystem power_;
    AnimatronicAI ai_;
    CameraSystem cameras_;

    std::vector<GameEvent> events_;

    static constexpr float kHourDuration = 60.f;      // 每小时秒数（demo 取短）
    static constexpr float kStep = 1.f / 32.f;        // 固定逻辑步长（秒）
    static constexpr float kJumpscareDuration = 3.f;
    static constexpr float kInterceptArmTime = 3.f;   // 拦截生效需要 3 秒
};
