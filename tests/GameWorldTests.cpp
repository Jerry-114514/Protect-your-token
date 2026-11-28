#include "GameWorld.h"
#include <sstream>

#include <cmath>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <vector>

namespace {
void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

bool hasEvent(const std::vector<GameEvent>& events, GameEventType type, int id = -1) {
    for (const auto& event : events) {
        if (event.type == type && (id < 0 || event.animatronicId == id)) return true;
    }
    return false;
}

void testClockAndFrameSize() {
    GameWorld whole;
    GameWorld frames;
    for (GameWorld* world : {&whole, &frames}) {
        world->startNight(1, 42);
        world->handleCommand({CommandType::OpenCamera});
        world->handleCommand({CommandType::SelectCamera, 0});
        world->update(-1.f);
        world->update(std::numeric_limits<float>::infinity());
        world->update(std::numeric_limits<float>::quiet_NaN());
        require(world->snapshot().power == 100.f, "Invalid time changed the world");
    }
    whole.update(360.f);
    for (int frame = 0; frame < 360 * 64; ++frame) frames.update(1.f / 64.f);
    for (GameWorld* world : {&whole, &frames}) {
        const auto snapshot = world->snapshot();
        require(snapshot.state == GameState::Victory && snapshot.hour == 6, "Missing dawn victory");
        require(snapshot.animatronics.front().room == 0, "Watched GPT moved");
        int nextHour = 1;
        int victories = 0;
        for (const auto& event : world->drainEvents()) {
            if (event.type == GameEventType::HourChanged)
                require(event.room == nextHour++, "Lost or reordered hour event");
            if (event.type == GameEventType::Victory) ++victories;
        }
        require(nextHour == 7 && victories == 1, "Incomplete dawn events");
    }
}

void testDoorAndOutage() {
    GameWorld world;
    world.startNight(1, 42);
    world.handleCommand({CommandType::ToggleRightDetect});
    for (int tick = 0; tick < 150 * 32 && !world.snapshot().rightDoorAI; ++tick)
        world.update(1.f / 32.f);
    require(world.snapshot().rightDoorAI, "Detector never saw GPT");
    world.handleCommand({CommandType::ToggleRightDoor});
    world.update(5.f + 1.f / 32.f);
    require(world.snapshot().state == GameState::Playing && !world.snapshot().rightDoorAI,
            "Closed door failed to repel GPT after the wait");

    // 门开着时，停留时间到应触发入侵
    world.startNight(1, 42);
    world.handleCommand({CommandType::ToggleRightDetect});
    for (int tick = 0; tick < 150 * 32 && !world.snapshot().rightDoorAI; ++tick)
        world.update(1.f / 32.f);
    require(world.snapshot().rightDoorAI, "Detector never saw GPT (open-door case)");
    world.update(5.f + 1.f / 32.f);
    require(world.snapshot().state == GameState::Jumpscare ||
            world.snapshot().state == GameState::GameOver,
            "Open door did not let GPT in after the wait");
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 0),
            "Missing GPT attack on the open door");

    world.startNight(1, 42);
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.handleCommand({CommandType::ToggleRightDoor});
    world.handleCommand({CommandType::ToggleLeftDetect});
    world.handleCommand({CommandType::ToggleRightDetect});
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    world.update(280.f);
    const auto outage = world.snapshot();
    require(outage.state == GameState::PowerOutage, "Expected outage");
    require(!outage.leftDoorClosed && !outage.rightDoorClosed &&
            !outage.leftDetectOn && !outage.rightDetectOn &&
            !outage.cameraOpen, "Outage left defenses active");
    require(hasEvent(world.drainEvents(), GameEventType::PowerOut), "Missing outage event");
    world.handleCommand({CommandType::OpenCamera});
    require(!world.snapshot().cameraOpen, "Unpowered camera reopened");
    world.update(8.f);
    require(world.snapshot().state == GameState::PowerOutage, "Outage caused automatic defeat");
    world.update(180.f);
    require(world.snapshot().state == GameState::GameOver, "GPT did not attack after outage");
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 0), "Missing GPT attack");

    world.startNight(1, 42);
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    world.update(118.f);
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.handleCommand({CommandType::ToggleRightDoor});
    world.handleCommand({CommandType::ToggleLeftDetect});
    world.handleCommand({CommandType::ToggleRightDetect});
    world.update(242.f);
    require(hasEvent(world.drainEvents(), GameEventType::PowerOut), "Expected an outage just before dawn");
    require(world.snapshot().state == GameState::Victory,
            "Outage near dawn prevented victory without an intrusion");
}

void testDeepSeek() {
    GameWorld world;
    world.startNight(5, 42);
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.handleCommand({CommandType::ToggleRightDoor});
    world.update(15.f);
    require(world.snapshot().deepSeekHumming, "DeepSeek did not start humming at 15 seconds");
    const auto events = world.drainEvents();
    require(hasEvent(events, GameEventType::DeepSeekHumming, 4), "Missing humming event");
    for (const auto& event : events) {
        if (event.type == GameEventType::DeepSeekHumming)
            require(event.room == -1, "Humming revealed the hiding room");
    }
    const int room = world.snapshot().animatronics.back().room;
    world.handleCommand({CommandType::SelectCamera, room});
    world.handleCommand({CommandType::ApplyBasin});
    require(world.snapshot().deepSeekHumming, "Basin applied with the camera closed");
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    world.handleCommand({CommandType::ApplyBasin});
    require(world.snapshot().deepSeekHumming, "Basin applied from the wrong camera");
    world.handleCommand({CommandType::SelectCamera, room});
    world.handleCommand({CommandType::ApplyBasin});
    require(world.snapshot().deepSeekNeutralized, "Basin failed on the correct camera");
    require(hasEvent(world.drainEvents(), GameEventType::DeepSeekNeutralized, 4),
            "Basin event was not available immediately");

    for (const auto seed : {42u, 99u}) {
        world.startNight(5, seed);
        world.handleCommand({CommandType::ToggleLeftDoor});
        world.handleCommand({CommandType::ToggleRightDoor});
        world.update(27.f);
        require(world.snapshot().deepSeekCrawling, "DeepSeek missed the humming deadline");
        world.update(10.46875f);
        require(world.snapshot().state == GameState::Playing, "Vent attack arrived early");
        world.update(0.03125f);
        require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
                "DeepSeek was blocked by a door or did not arrive on time");
    }
}

void testNightFiveDefense() {
    GameWorld world;
    world.startNight(5, 42);
    world.handleCommand({CommandType::ToggleLeftDetect});
    world.handleCommand({CommandType::ToggleRightDetect});

    for (int second = 0; second < 360; ++second) {
        const auto snapshot = world.snapshot();
        const bool wantLeftClosed = snapshot.leftDoorAI || snapshot.douBaoDashing;
        if (wantLeftClosed != snapshot.leftDoorClosed)
            world.handleCommand({CommandType::ToggleLeftDoor});
        if (snapshot.rightDoorAI != snapshot.rightDoorClosed)
            world.handleCommand({CommandType::ToggleRightDoor});
        if (snapshot.deepSeekHumming) {
            world.handleCommand({CommandType::OpenCamera});
            for (int room = 1; room < CameraSystem::kCameraCount - 1; ++room) {
                world.handleCommand({CommandType::SelectCamera, room});
                world.handleCommand({CommandType::ApplyBasin});
                if (world.snapshot().deepSeekNeutralized) break;
            }
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f);
    }
    const auto snapshot = world.snapshot();
    std::cout << "Night 5 seed 42: hour " << snapshot.hour << ", state "
              << static_cast<int>(snapshot.state) << ", " << snapshot.power << " token remaining\n";
    require(snapshot.state == GameState::Victory && snapshot.power > 0.f,
            "Timed use of both doors did not reach dawn with power");
    require(world.customModeUnlocked(), "Night five victory did not unlock custom mode");
    require(hasEvent(world.drainEvents(), GameEventType::Noise, 3), "DouBao never emitted a sound");
}
void testCustomMode() {
    GameWorld world;
    CustomModeSettings settings;
    require(!world.startCustomNight(settings, 42), "Locked custom mode started");
    require(!world.enterCheatCode("114514x"), "Wrong code unlocked custom mode");
    require(world.enterCheatCode("114514"), "Cheat code failed");
    for (auto& ai : settings.ai) ai.enabled = false;
    settings.totalPower = 200.f;
    settings.drainMultiplier = 2.f;
    settings.cameraDrain = 0.25f;
    require(world.startCustomNight(settings, 42), "Valid custom mode rejected");
    world.update(10.f);
    require(world.snapshot().animatronics.empty(), "Disabled AI spawned");
    require(world.snapshot().customMode && world.snapshot().totalPower == 200.f,
            "Custom mode snapshot missing settings");
    require(world.snapshot().power == 200.f, "Idle devices consumed power");
    world.handleCommand({CommandType::OpenCamera});
    world.update(10.f);
    require(std::abs(world.snapshot().power - 195.f) < 0.001f,
            "Custom camera drain did not use the configured rate and multiplier");

    const auto before = world.snapshot();
    settings.cameraDrain = -1.f;
    require(!world.startCustomNight(settings, 0), "Negative camera drain accepted");
    require(world.snapshot().power == before.power, "Invalid camera drain reset the active game");
    settings.cameraDrain = 0.25f;
    settings.ai[0].moveSpeed = std::numeric_limits<float>::quiet_NaN();
    require(!world.startCustomNight(settings, 0), "NaN speed accepted");
    require(world.snapshot().power == before.power, "Invalid start reset the active game");
    settings.ai[0].moveSpeed = 1.f;
    settings.totalPower = -1.f;
    require(!world.startCustomNight(settings), "Negative power accepted");
    settings.totalPower = 100.f;
    settings.drainMultiplier = std::numeric_limits<float>::infinity();
    require(!world.startCustomNight(settings), "Infinite drain accepted");
    settings.drainMultiplier = 0.f;
    settings.ai[0].restSeconds = -1.f;
    require(!world.startCustomNight(settings), "Negative rest accepted");
    settings.ai[0].restSeconds = 0.f;
    require(world.startCustomNight(settings), "Zero drain rejected");
    world.update(360.f);
    require(world.snapshot().state == GameState::Victory && world.snapshot().power == 100.f,
            "Zero drain or empty roster failed");
    settings.totalPower = 0.f;
    require(world.startCustomNight(settings), "Zero initial power rejected");
    world.update(1.f);
    require(world.snapshot().state == GameState::PowerOutage, "Zero power did not disable defenses");

    std::stringstream progress;
    require(world.saveProgress(progress), "Progress save failed");
    GameWorld restored;
    require(restored.loadProgress(progress) && restored.customModeUnlocked(), "Unlock did not persist");
    std::istringstream corrupt("TOKEN_PROGRESS_V1 2");
    require(!restored.loadProgress(corrupt) && restored.customModeUnlocked(), "Bad save changed progress");
    restored.startNight(1);
    require(!restored.snapshot().customMode && restored.snapshot().totalPower == 100.f &&
            restored.snapshot().animatronics.size() == 1, "Normal night inherited custom settings");

    // Sparse roster must preserve stable character IDs in movement and intrusion events.
    settings.totalPower = 1000.f;
    settings.ai[4].enabled = true;
    settings.ai[4].moveSpeed = 2.f;
    require(world.startCustomNight(settings, 42), "DeepSeek-only mode rejected");
    world.update(32.25f); // 15 + 12 + 3 * (3.5 / 2)
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
            "Custom vent speed or sparse ID routing failed");
    settings.ai[4].restSeconds = 10.f;
    require(world.startCustomNight(settings, 42), "DeepSeek rest rejected");
    world.update(15.f);
    require(!world.snapshot().deepSeekHumming, "DeepSeek rest did not delay activation");
    world.update(10.f);
    require(world.snapshot().deepSeekHumming, "DeepSeek failed after resting");
    world.update(12.f + 35.f);
    require(world.snapshot().state == GameState::Playing, "Vent rest ignored");
    world.update(0.25f);
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
            "Vent rest timing failed");

    settings.ai[4].enabled = false;
    settings.ai[3].enabled = true;
    settings.ai[3].moveSpeed = 10.f;
    require(world.startCustomNight(settings, 42), "DouBao-only mode rejected");
    world.update(4.f); // moveSpeed=10 → 解封 3 秒后开始冲刺，冲刺中发出声响
    require(hasEvent(world.drainEvents(), GameEventType::Noise, 3), "Sparse DouBao sound event failed");

    AnimatronicAI fast;
    AnimatronicAI slow;
    AnimatronicAI resting;
    settings.ai[3].enabled = false;
    settings.ai[1].enabled = true;
    settings.ai[1].moveSpeed = 10.f;
    fast.seed(42);
    fast.reset(settings);
    settings.ai[1].moveSpeed = 0.1f;
    slow.seed(42);
    slow.reset(settings);
    settings.ai[1].moveSpeed = 10.f;
    settings.ai[1].restSeconds = 100.f;
    resting.seed(42);
    resting.reset(settings);
    for (int tick = 0; tick < 4 * 32; ++tick) {
        fast.update(1.f / 32.f, 0.f, -1, false, false);
        slow.update(1.f / 32.f, 0.f, -1, false, false);
        resting.update(1.f / 32.f, 0.f, -1, false, false);
    }
    require(fast.states().front().room > resting.states().front().room &&
            resting.states().front().room == 1 && slow.states().front().room == 0,
            "Per-AI speed or rest ignored");
}
} // namespace

int main() {
    try {
        testClockAndFrameSize();
        testDoorAndOutage();
        testDeepSeek();
        testNightFiveDefense();
        testCustomMode();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
