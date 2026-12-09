#include "GameWorld.h"
// 引入游戏世界（唯一对外的后端门面）
#include "SaveUtil.h"
// 引入统一文件流工具与异常体系（1.5 重构）

#include <cstdlib>
// 引入 std::atoi（命令行参数转整数）
#include <iostream>
// 引入 std::cout / std::cin / std::cerr
#include <fstream>
// 引入文件流（读写存档）
#include <string>
// 引入 std::string
#include <filesystem>
#include <limits>
#include <random>
#include <sstream>

// 命令行演示入口：用最简的文本界面驱动 GameWorld，展示后端怎么被调用。
// 真实前端可以用同样的 snapshot / drainEvents 接口。

namespace {
// 匿名命名空间：下面的辅助函数只在本文可见

const char* stateName(GameState s) {
    switch (s) {
    case GameState::NightIntro:  return "NightIntro";   // 开始界面
    case GameState::Playing:     return "Playing";      // 游玩
    case GameState::PowerOutage: return "PowerOutage";  // 停电
    case GameState::Jumpscare:   return "Jumpscare";    // 入侵过渡
    case GameState::GameOver:    return "GameOver";     // 失败
    case GameState::Victory:     return "Victory";      // 胜利
    }
    return "?"; // 兜底
}

const char* eventName(GameEventType t) {
    switch (t) {
    case GameEventType::HourChanged:        return "HourChanged";         // 换小时
    case GameEventType::PowerOut:           return "PowerOut";            // 停电
    case GameEventType::JumpscareTriggered: return "JumpscareTriggered";  // 入侵
    case GameEventType::Victory:            return "Victory";             // 胜利
    case GameEventType::AnimatronicMoved:   return "AnimatronicMoved";    // 移动
    case GameEventType::DoorSound:          return "DoorSound";           // 开关门
    case GameEventType::CameraNoise:        return "CameraNoise";         // 开摄像头
    case GameEventType::Noise:              return "Noise";               // DouBao 声响
    case GameEventType::DeepSeekHumming:    return "DeepSeekHumming";     // DeepSeek 哼歌
    case GameEventType::DeepSeekCrawling:   return "DeepSeekCrawling";    // DeepSeek 爬行
    case GameEventType::DeepSeekNeutralized:return "DeepSeekNeutralized"; // DeepSeek 扣盆
    case GameEventType::AnimatronicRepelled:return "AnimatronicRepelled"; // 成功拦截（1.2）
    case GameEventType::AchievementUnlocked:return "AchievementUnlocked"; // 成就解锁（1.2）
    case GameEventType::GeminiDecoy:        return "GeminiDecoy";         // Gemini 假影（1.2 第二步）
    case GameEventType::PowerSurge:         return "PowerSurge";          // 电涌
    case GameEventType::CameraStatic:       return "CameraStatic";        // 监控干扰
    case GameEventType::VentNoise:          return "VentNoise";           // 管道异响
    case GameEventType::PowerSurgeEnded:    return "PowerSurgeEnded";     // 电涌结束（1.2 第三步）
    case GameEventType::PowerResupply:      return "PowerResupply";       // 无尽电量补给
    case GameEventType::EndlessLevelUp:     return "EndlessLevelUp";      // 无尽难度升级
    case GameEventType::TutorialStep:       return "TutorialStep";        // 教学阶段推进（1.2 第四步）
    }
    return "?"; // 兜底
}

const char* routeTag(Route r) {
    switch (r) {
    case Route::LeftDoor:  return "L"; // 左门
    case Route::RightDoor: return "R"; // 右门
    case Route::Vent:      return "V"; // 管道
    }
    return "?"; // 兜底
}

const char* doorState(bool closed) {
    return closed ? "closed" : "open"; // 关/开
}

constexpr auto kSavePath = "token-save.txt";

bool saveNight(const GameWorld& world) {
    // 1.5 重构：统一走 saveutil::storeText（临时文件+原子替换+RAII 清理），
    // 替代手写临时目录方案；失败保留旧档的事务语义不变。
    return saveutil::storeText(kSavePath, [&](std::ostream& out) { return world.saveGame(out); });
}

bool loadNight(GameWorld& world, LegacyBalance legacy) {
    // 文件缺失/读失败抛 SaveFormatError，在此边界捕获转 bool（坏档拒绝语义不变）。
    try {
        std::istringstream input(saveutil::readText(kSavePath));
        if (!world.loadGame(input, legacy)) return false;
    } catch (const GameError&) {
        return false;
    }
    world.pause();
    return true;
}

void printStatus(const GameWorld& world) {
    const GameSnapshot snap = world.snapshot();
    std::cout << "Night " << snap.night << (snap.customMode ? " (custom)" : "")
              << "  " << stateName(snap.state) << (snap.paused ? " [PAUSED]" : "")
              << "  hour=" << snap.hour << "  power=" << snap.power << '/' << snap.totalPower
              << "  L=" << doorState(snap.leftDoorClosed)
              << (snap.leftDoorAI ? " [AI]" : "")
              << "  R=" << doorState(snap.rightDoorClosed)
              << (snap.rightDoorAI ? " [AI]" : "")
              << "  det=" << (snap.leftDetectOn ? "L" : "") << (snap.rightDetectOn ? "R" : "")
              << "  cam=" << (snap.cameraOpen ? std::to_string(snap.currentCamera) : "off");
    if (snap.deepSeekHumming) std::cout << "  [DeepSeek HUMMING]";
    if (snap.deepSeekCrawling) std::cout << "  [DeepSeek CRAWLING]";
    if (snap.douBaoDashing) std::cout << "  [DouBao DASHING]";
    for (const auto& actor : snap.animatronics) {
        if (snap.cameraOpen && actor.room == snap.currentCamera)
            std::cout << "  " << animatronicName(actor.type);
    }
    std::cout << '\n';
}

void playNight(GameWorld& world) {
    const char* help = "step [1-60] | pause | resume | save | load | load09 | status | quit\n"
                       "left | right | detect-left | detect-right | cam <0-4> | cam-off | basin\n";
    std::cout << help;
    printStatus(world);
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        std::istringstream input(line);
        std::string command;
        if (!(input >> command)) continue;
        if (command == "quit") break;
        if (command == "pause") world.pause();
        else if (command == "resume") world.resume();
        else if (command == "save") {
            std::cout << (saveNight(world) ? "Saved token-save.txt.\n" : "Unable to save the night.\n");
        } else if (command == "load" || command == "load09") {
            std::cout << (loadNight(world,command == "load09" ? LegacyBalance::V09 : LegacyBalance::V100) ? "Loaded. Enter resume to continue.\n" : "Unable to load the night.\n");
        } else if (command == "step") {
            int seconds = 1;
            input >> std::ws;
            if (!input.eof() && (!(input >> seconds) || seconds < 1 || seconds > 60)) {
                std::cout << "Enter between 1 and 60 seconds.\n";
                continue;
            }
            world.update(static_cast<float>(seconds));
        } else if (command == "left") world.handleCommand({CommandType::ToggleLeftDoor});
        else if (command == "right") world.handleCommand({CommandType::ToggleRightDoor});
        else if (command == "detect-left") world.handleCommand({CommandType::ToggleLeftDetect});
        else if (command == "detect-right") world.handleCommand({CommandType::ToggleRightDetect});
        else if (command == "cam") {
            int room = -1;
            if (!(input >> room) || room < 0 || room >= CameraSystem::kCameraCount) {
                std::cout << "Enter a camera number from 0 to 4.\n";
                continue;
            }
            if (!world.snapshot().cameraOpen) world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, room});
        } else if (command == "cam-off") world.handleCommand({CommandType::CloseCamera});
        else if (command == "basin") world.handleCommand({CommandType::ApplyBasin});
        else if (command != "status") {
            std::cout << help;
            continue;
        }
        for (const auto& event : world.drainEvents()) {
            std::cout << "  [event] " << eventName(event.type);
            if (event.type != GameEventType::AnimatronicMoved && event.animatronicId >= 0)
                std::cout << ' ' << animatronicName(static_cast<AnimatronicType>(event.animatronicId));
            std::cout << '\n';
        }
        printStatus(world);
    }
}

} // namespace

int main(int argc, char** argv) {
    const std::string first = argc > 1 ? argv[1] : "";
    const bool loading = first == "--load" || first == "--load-v09";
    const bool interactive = first == "--play" || loading;
    const int argument = first == "--play" ? 2 : 1;
    const bool custom = argc > argument && std::string(argv[argument]) == "--custom";
    int night = 5;                                     // 默认第 5 夜
    if (argc > argument && !custom && !loading) night = std::atoi(argv[argument]);
    if (night < 1) night = 1;                          // 下界
    if (night > 5) night = 5;                          // 上界

    GameWorld world;                                   // 游戏世界对象
    {
        // 读档恢复解锁状态（若存在 token-progress.txt）；缺失/坏档静默兜底。
        try {
            std::istringstream progress(saveutil::readText("token-progress.txt"));
            world.loadProgress(progress);              // 恢复解锁状态
        } catch (const GameError&) {}                  // 无档案：保持未解锁
    }
    if (loading) {
        if (!loadNight(world, first == "--load-v09" ? LegacyBalance::V09 : LegacyBalance::V100)) {
            std::cerr << "Unable to load token-save.txt.\n";
            return 1;
        }
        std::cout << "Loaded. Enter resume to continue.\n";
    } else if (custom) {
        // 自定义模式：未解锁时先要作弊码，解锁后写档。
        if (!world.customModeUnlocked()) {
            std::cout << "Custom mode locked. Enter cheat code: "; // 提示输入
            std::string code;                          // 作弊码
            if (!(std::cin >> code) || !world.enterCheatCode(code)) {
                std::cerr << "Custom mode remains locked.\n"; // 输入错误
                return 1;                              // 退出
            }
            // 1.5 重构：原子写统一走 storeText（失败保留旧档）。
            if (!saveutil::storeText("token-progress.txt",
                                     [&](std::ostream& out) { return world.saveProgress(out); })) {
                std::cerr << "Unable to save unlock progress.\n"; // 写档失败
                return 1;                              // 退出
            }
        }
        // 依次输入每个 AI 的上场/速度/休息。
        CustomModeSettings settings;                   // 自定义配置
        for (int id = 0; id < kAnimatronicCount; ++id) {
            int enabled = 0;                           // 上场标记
            auto& ai = settings.ai[id];                // 该角色配置引用
            std::cout << setupName(static_cast<AnimatronicType>(id))
                      << " enabled(0/1), speed(0.1..10), rest seconds(0..300): ";
            if (!(std::cin >> enabled >> ai.moveSpeed >> ai.restSeconds) ||
                (enabled != 0 && enabled != 1)) {
                std::cerr << "Invalid AI settings.\n"; // 输入非法
                return 1;                              // 退出
            }
            ai.enabled = enabled == 1;                 // 存上场开关
        }
        // 再输入总电量、耗电倍率、摄像头每秒耗电。
        std::cout << "Total power(0..1000000), drain multiplier(0..100), "
                  << "camera drain per second(0..100): ";
        if (!(std::cin >> settings.totalPower >> settings.drainMultiplier >> settings.cameraDrain) ||
            !world.startCustomNight(settings)) {
            std::cerr << "Invalid custom settings.\n"; // 配置非法
            return 1;                                  // 退出
        }
    } else {
        world.startNight(night);                       // 普通模式开局
    }
    if (interactive) {
        if (custom) std::cin.ignore(std::numeric_limits<std::streamsize>::max(), '\n');
        playNight(world);
    } else {
        std::cout << "=== Night " << night << " ("
                  << world.snapshot().animatronics.size() << " animatronics) ===\n"; // 打印开局信息

        // 演示：每 1 秒推进一帧
        for (int second = 0; second < 400; ++second) {
            if (second == 2) { world.handleCommand({CommandType::ToggleLeftDoor});
                          world.handleCommand({CommandType::ToggleRightDoor}); } // 第 2 秒关两门
            if (second == 4) { world.handleCommand({CommandType::ToggleLeftDetect});
                          world.handleCommand({CommandType::ToggleRightDetect}); } // 第 4 秒开两侧检测
            if (second == 8) world.handleCommand({CommandType::OpenCamera}); // 第 8 秒开摄像头

            world.update(1.0f);                            // 推进 1 秒（内部按 1/32 步细分）

            GameSnapshot snap = world.snapshot();          // 取快照

            // DeepSeek 开始哼歌 -> 在监控里找到它，带上铁盆
            if (snap.deepSeekHumming) {
                int dsRoom = -1;                           // DeepSeek 藏身房间
                for (const AnimatronicState& a : snap.animatronics)
                    if (a.type == AnimatronicType::DeepSeek) dsRoom = a.room; // 找到 DeepSeek 的房间
                if (dsRoom >= 0) {
                    world.handleCommand({CommandType::SelectCamera, dsRoom}); // 切到该房间
                    world.handleCommand({CommandType::ApplyBasin});           // 扣铁盆
                }
            }

            if (second % 10 == 0) {
                // 每 10 秒打印一次状态摘要。
                std::cout << stateName(snap.state)
                          << "  hour=" << snap.hour
                          << "  power=" << static_cast<int>(snap.power)
                          << "  L=" << doorState(snap.leftDoorClosed)
                          << "  R=" << doorState(snap.rightDoorClosed)
                          << "  det=" << (snap.leftDetectOn ? "L" : "") << (snap.rightDetectOn ? "R" : "")
                          << "  cam=" << snap.currentCamera;
                if (snap.leftDoorAI)  std::cout << "  [LEFT DOOR AI!]";   // 左门检测提示
                if (snap.rightDoorAI) std::cout << "  [RIGHT DOOR AI!]";  // 右门检测提示
                if (snap.deepSeekHumming) std::cout << "  [DeepSeek HUMMING]";   // DeepSeek 哼歌
                if (snap.deepSeekCrawling) std::cout << "  [DeepSeek CRAWLING]"; // DeepSeek 爬行
                std::cout << "  anims:";
                for (const AnimatronicState& a : snap.animatronics) {
                    std::cout << " " << animatronicName(a.type) << "@" << routeTag(a.route)
                              << a.room << (a.atDoor ? "!" : ""); // 名字@路线房间，到门加 !
                }
                std::cout << "\n";
            }

            for (const GameEvent& e : world.drainEvents()) {
                // 打印并清空本帧事件。
                std::cout << "  [event] " << eventName(e.type); // 事件名
                if (e.animatronicId >= 0)
                    std::cout << " " << animatronicName(static_cast<AnimatronicType>(e.animatronicId)); // 相关角色
                if (e.type == GameEventType::HourChanged) {
                    std::cout << " hour=" << e.room; // HourChanged 的 room 复用为小时数
                } else if (e.room >= 0) {
                    std::cout << " room=" << e.room; // 相关房间
                }
                std::cout << "\n";
            }

            if (snap.state == GameState::GameOver || snap.state == GameState::Victory)
                break; // 终局就停
        }
    }

    GameSnapshot snap = world.snapshot();              // 最终快照
    if (world.customModeUnlocked()) {
        // 1.5 重构：原子写统一走 storeText（失败保留旧档）。
        if (!saveutil::storeText("token-progress.txt",
                                 [&](std::ostream& out) { return world.saveProgress(out); }))
            std::cerr << "Unable to save unlock progress.\n"; // 写档失败
    }
    std::cout << "\nEnd: " << stateName(snap.state)
              << "  hour=" << snap.hour
              << "  power=" << static_cast<int>(snap.power) << "\n"; // 打印最终结果
    return 0;                                          // 正常退出
}
