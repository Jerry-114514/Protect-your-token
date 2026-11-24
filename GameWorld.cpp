#include "GameWorld.h"

#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

void GameWorld::startNight(int night) {
    customMode_ = false;
    totalPower_ = 100.f;
    night_ = std::max(1, std::min(night, 5));
    state_ = GameState::Playing;
    nightElapsed_ = 0.f;
    pendingTime_ = 0.0;
    currentHour_ = 0;
    leftDoorClosed_ = false;
    rightDoorClosed_ = false;
    leftArmTimer_ = 0.f;
    rightArmTimer_ = 0.f;
    leftDetectOn_ = false;
    rightDetectOn_ = false;
    jumpscareTimer_ = 0.f;
    dsWasHumming_ = false;
    dsWasCrawling_ = false;
    power_.reset();
    ai_.reset(night_);
    cameras_.reset();
    events_.clear();
}

bool GameWorld::enterCheatCode(std::string_view code) {
    if (code != "114514") return false;
    customUnlocked_ = true;
    return true;
}

bool GameWorld::startCustomNight(const CustomModeSettings& settings) {
    if (!customUnlocked_ || !settings.isValid()) return false;
    startNight(5);
    customMode_ = true;
    totalPower_ = settings.totalPower;
    power_.reset(settings);
    ai_.reset(settings);
    return true;
}

bool GameWorld::startCustomNight(const CustomModeSettings& settings, std::uint32_t seed) {
    if (!customUnlocked_ || !settings.isValid()) return false;
    ai_.seed(seed);
    return startCustomNight(settings);
}

bool GameWorld::saveProgress(std::ostream& output) const {
    output << "TOKEN_PROGRESS_V1 " << customUnlocked_ << '\n';
    return static_cast<bool>(output);
}

bool GameWorld::loadProgress(std::istream& input) {
    std::string version;
    int unlocked = -1;
    if (!(input >> version >> unlocked) || version != "TOKEN_PROGRESS_V1" ||
        (unlocked != 0 && unlocked != 1)) return false;
    customUnlocked_ = customUnlocked_ || unlocked == 1;
    return true;
}

void GameWorld::startNight(int night, std::uint32_t seed) {
    ai_.seed(seed);
    startNight(night);
}

void GameWorld::emit(GameEventType type, int animatronicId, int room) {
    GameEvent e;
    e.type = type;
    e.animatronicId = animatronicId;
    e.room = room;
    events_.push_back(e);
}

void GameWorld::triggerJumpscare(int animatronicId) {
    state_ = GameState::Jumpscare;
    jumpscareTimer_ = kJumpscareDuration;
    emit(GameEventType::JumpscareTriggered, animatronicId);
}

void GameWorld::handleCommand(const Command& cmd) {
    // 只有 Playing 状态响应玩家操作
    if (state_ != GameState::Playing) return;

    switch (cmd.type) {
    case CommandType::ToggleLeftDoor:
        leftDoorClosed_ = !leftDoorClosed_;
        if (!leftDoorClosed_) leftArmTimer_ = 0.f; // 重开要重新等 3 秒
        emit(GameEventType::DoorSound);
        break;
    case CommandType::ToggleRightDoor:
        rightDoorClosed_ = !rightDoorClosed_;
        if (!rightDoorClosed_) rightArmTimer_ = 0.f;
        emit(GameEventType::DoorSound);
        break;
    case CommandType::ToggleLeftDetect:
        leftDetectOn_ = !leftDetectOn_;
        break;
    case CommandType::ToggleRightDetect:
        rightDetectOn_ = !rightDetectOn_;
        break;
    case CommandType::OpenCamera:
        cameras_.open();
        emit(GameEventType::CameraNoise);
        break;
    case CommandType::CloseCamera:
        cameras_.close();
        break;
    case CommandType::SelectCamera:
        cameras_.select(cmd.cameraId);
        break;
    case CommandType::ApplyBasin:
        if (ai_.applyBasin(cameras_.isOpen() ? cameras_.current() : -1))
            emit(GameEventType::DeepSeekNeutralized, static_cast<int>(AnimatronicType::DeepSeek));
        break;
    }
}

void GameWorld::disableDefenses() {
    leftDoorClosed_ = false;
    rightDoorClosed_ = false;
    leftArmTimer_ = 0.f;
    rightArmTimer_ = 0.f;
    leftDetectOn_ = false;
    rightDetectOn_ = false;
    cameras_.close();
}

void GameWorld::update(float dt) {
    if (!std::isfinite(dt) || dt <= 0.f) return;

    pendingTime_ += dt;
    while (pendingTime_ >= kStep) {
        if (state_ == GameState::NightIntro || state_ == GameState::GameOver ||
            state_ == GameState::Victory) {
            pendingTime_ = 0.0;
            return;
        }
        pendingTime_ -= kStep;
        advanceStep();
    }
}

void GameWorld::advanceStep() {
    constexpr float dt = kStep;
    if (state_ == GameState::Playing || state_ == GameState::PowerOutage) {
        nightElapsed_ += dt;

        if (state_ == GameState::Playing) {
            if (leftDoorClosed_) leftArmTimer_ += dt;
            if (rightDoorClosed_) rightArmTimer_ += dt;
            power_.update(dt, leftDoorClosed_, rightDoorClosed_,
                          leftDetectOn_, rightDetectOn_, cameras_.isOpen());
            if (power_.isOut()) {
                disableDefenses();
                state_ = GameState::PowerOutage;
                emit(GameEventType::PowerOut);
            }
        }

        const int newHour = static_cast<int>(nightElapsed_ / kHourDuration);
        if (newHour > currentHour_) {
            currentHour_ = newHour;
            emit(GameEventType::HourChanged, -1, currentHour_);
        }
        if (currentHour_ == 6) {
            state_ = GameState::Victory;
            if (!customMode_ && night_ == 5) customUnlocked_ = true;
            emit(GameEventType::Victory);
            return;
        }

        const int watchedRoom = cameras_.isOpen() ? cameras_.current() : -1;
        ai_.update(dt, nightElapsed_, watchedRoom,
                   leftArmTimer_ >= kInterceptArmTime, rightArmTimer_ >= kInterceptArmTime,
                   leftDoorClosed_, rightDoorClosed_);

        // 移动事件（DouBao 移动附带声响）
        for (int id : ai_.movedIds()) {
            const auto found = std::find_if(ai_.states().begin(), ai_.states().end(),
                [id](const AnimatronicState& actor) { return actor.id == id; });
            if (found == ai_.states().end()) continue;
            const AnimatronicState& actor = *found;
            emit(GameEventType::AnimatronicMoved, id, actor.room);
            if (actor.type == AnimatronicType::DouBao) emit(GameEventType::Noise, id);
        }

        // DeepSeek 阶段变化事件
        int dsId = static_cast<int>(AnimatronicType::DeepSeek);
        if (ai_.isDeepSeekHumming() && !dsWasHumming_)
            emit(GameEventType::DeepSeekHumming, dsId);
        if (ai_.isDeepSeekCrawling() && !dsWasCrawling_)
            emit(GameEventType::DeepSeekCrawling, dsId);
        dsWasHumming_ = ai_.isDeepSeekHumming();
        dsWasCrawling_ = ai_.isDeepSeekCrawling();

        // 有玩偶冲进来了
        if (ai_.reachedPlayer()) {
            triggerJumpscare(ai_.intruderId());
        }
    } else if (state_ == GameState::Jumpscare) {
        jumpscareTimer_ -= dt;
        if (jumpscareTimer_ <= 0.f) {
            state_ = GameState::GameOver;
        }
    }
    // GameOver / Victory / NightIntro：终态，不做任何推进
}

GameSnapshot GameWorld::snapshot() const {
    GameSnapshot s;
    s.state = state_;
    s.night = night_;
    s.hour = currentHour_;
    s.power = power_.level();
    s.totalPower = totalPower_;
    s.customMode = customMode_;
    s.customModeUnlocked = customUnlocked_;
    s.leftDoorClosed = leftDoorClosed_;
    s.rightDoorClosed = rightDoorClosed_;
    s.leftDoorArmed = leftArmTimer_ >= kInterceptArmTime;
    s.rightDoorArmed = rightArmTimer_ >= kInterceptArmTime;
    s.leftDetectOn = leftDetectOn_;
    s.rightDetectOn = rightDetectOn_;
    s.leftDoorAI = leftDetectOn_ && ai_.isAtDoor(Route::LeftDoor);
    s.rightDoorAI = rightDetectOn_ && ai_.isAtDoor(Route::RightDoor);
    s.cameraOpen = cameras_.isOpen();
    s.currentCamera = cameras_.current();
    s.deepSeekHumming = ai_.isDeepSeekHumming();
    s.deepSeekCrawling = ai_.isDeepSeekCrawling();
    s.deepSeekNeutralized = ai_.isDeepSeekNeutralized();
    s.douBaoDashing = ai_.douBaoDashing();
    s.douBaoUnseal = ai_.douBaoUnseal();
    s.animatronics = ai_.states();
    return s;
}

std::vector<GameEvent> GameWorld::drainEvents() {
    std::vector<GameEvent> out;
    out.swap(events_);
    return out;
}
