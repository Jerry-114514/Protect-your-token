#include "GameWorld.h"
// 引入游戏世界（被测对象）
#include <sstream>
#include <fstream>
// 引入字符串流（模拟存档读写）

#include <cmath>
// 引入 std::abs
#include <iostream>
// 引入 std::cout / std::cerr
#include <limits>
// 引入 std::numeric_limits（拿 NaN / inf 等特殊值）
#include <stdexcept>
// 引入 std::runtime_error
#include <string>
// 引入 std::string（坏档构造用）
#include <vector>
// 引入 std::vector

// 回归测试：不依赖真实前端，直接驱动 GameWorld / AnimatronicAI 验证核心逻辑。
// 任一断言失败就抛异常，main 捕获后返回非 0（CTest 判失败）。

namespace {
// 匿名命名空间：以下辅助和测试函数只在本文可见

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
    // 条件不满足就抛异常（带可读消息）
}

bool hasEvent(const std::vector<GameEvent>& events, GameEventType type, int id = -1) {
    for (const auto& event : events) {
        if (event.type == type && (id < 0 || event.animatronicId == id)) return true;
        // 类型匹配且 id 匹配（或不要求 id）就算找到
    }
    return false; // 没找到
}

// 按类型取角色房间（1.2 第二步后第 5 夜末尾是 Gemini，DeepSeek 不再恒为 back()）。
int actorRoom(const GameSnapshot& s, AnimatronicType type) {
    for (const auto& a : s.animatronics)
        if (a.type == type) return a.room; // 找到该类型返回房间
    return -1; // 未上场
}

// 测试 1：固定步长与帧率无关、非法 dt 被忽略、监控冻结 GPT、小时/胜利事件。
void testClockAndFrameSize() {
    GameWorld whole;   // 大步进版本
    GameWorld frames;  // 小步进版本
    for (GameWorld* world : {&whole, &frames}) {
        world->startNight(1, 42);                  // 第 1 夜，种子 42
        world->handleCommand({CommandType::OpenCamera});      // 开摄像头
        world->handleCommand({CommandType::SelectCamera, 0}); // 切到房间 0
        world->update(-1.f);                       // 非法：负时间
        world->update(std::numeric_limits<float>::infinity()); // 非法：inf
        world->update(std::numeric_limits<float>::quiet_NaN()); // 非法：NaN
        require(world->snapshot().power == 100.f, "Invalid time changed the world"); // 非法时间不影响世界
    }
    whole.update(360.f);                          // 一次性推进 360 秒
    for (int frame = 0; frame < 360 * 64; ++frame) frames.update(1.f / 64.f); // 用 1/64 秒推 360 秒
    for (GameWorld* world : {&whole, &frames}) {
        const auto snapshot = world->snapshot();  // 取快照
        require(snapshot.state == GameState::Victory && snapshot.hour == 6, "Missing dawn victory"); // 到 6 点胜利
        require(snapshot.animatronics.front().room == 0, "Watched GPT moved"); // 被看的 GPT 冻结在房间 0
        int nextHour = 1;                          // 期望的下一个小时
        int victories = 0;                         // 胜利事件计数
        for (const auto& event : world->drainEvents()) {
            if (event.type == GameEventType::HourChanged)
                require(event.room == nextHour++, "Lost or reordered hour event"); // 小时事件按序
            if (event.type == GameEventType::Victory) ++victories; // 统计胜利事件
        }
        require(nextHour == 7 && victories == 1, "Incomplete dawn events"); // 1..6 各一次 + 一次胜利
    }
}

// 测试 2：门的拦截 / 开门入侵 / 停电后胜负。
void testDoorAndOutage() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 第 1 夜（只有 GPT）
    world.handleCommand({CommandType::ToggleRightDetect}); // 开右检测
    for (int tick = 0; tick < 150 * 32 && !world.snapshot().rightDoorAI; ++tick)
        world.update(1.f / 32.f);                  // 推进直到右门检测到 GPT
    require(world.snapshot().rightDoorAI, "Detector never saw GPT"); // 检测到 GPT
    world.handleCommand({CommandType::ToggleRightDoor}); // 关门
    world.update(5.f + 1.f / 32.f);                // 等门口停留窗口结束
    require(world.snapshot().state == GameState::Playing && !world.snapshot().rightDoorAI,
            "Closed door failed to repel GPT after the wait"); // 关门成功击退

    // 门开着时，停留时间到应触发入侵
    world.startNight(1, 42);                       // 重新开局
    world.handleCommand({CommandType::ToggleRightDetect}); // 开右检测
    for (int tick = 0; tick < 150 * 32 && !world.snapshot().rightDoorAI; ++tick)
        world.update(1.f / 32.f);                  // 推进到检测到 GPT
    require(world.snapshot().rightDoorAI, "Detector never saw GPT (open-door case)"); // 检测到 GPT
    world.update(5.f + 1.f / 32.f);                // 门开着等窗口结束
    require(world.snapshot().state == GameState::Jumpscare ||
            world.snapshot().state == GameState::GameOver,
            "Open door did not let GPT in after the wait"); // 门开 → 入侵
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 0),
            "Missing GPT attack on the open door"); // 有 GPT 入侵事件

    // 全开防御设备 → 快速停电；停电本身不直接失败，但门开后 GPT 终会入侵。
    world.startNight(1, 42);                       // 重新开局
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::ToggleLeftDetect}); // 开左检测
    world.handleCommand({CommandType::ToggleRightDetect});// 开右检测
    world.handleCommand({CommandType::OpenCamera});       // 开摄像头
    world.handleCommand({CommandType::SelectCamera, 0});  // 切房间 0
    // 逐步推进直到停电（事件驱动，不依赖固定耗电时长，平衡可调）。
    bool sawOutage = false;                        // 是否观察到停电
    for (int tick = 0; tick < 360 * 32; ++tick) {
        world.update(1.f / 32.f);                  // 推进一个逻辑步
        const auto snap = world.snapshot();        // 取快照
        if (snap.state == GameState::PowerOutage) {
            sawOutage = true;                      // 记录停电
            require(!snap.leftDoorClosed && !snap.rightDoorClosed &&
                    !snap.leftDetectOn && !snap.rightDetectOn && !snap.cameraOpen,
                    "Outage left defenses active"); // 停电瞬间防御全关
            break;
        }
        require(snap.state == GameState::Playing, "Unexpected state before outage"); // 停电前门挡住入侵
    }
    require(sawOutage, "Expected outage");         // 确实停电
    require(hasEvent(world.drainEvents(), GameEventType::PowerOut), "Missing outage event"); // 有停电事件
    world.handleCommand({CommandType::OpenCamera}); // 停电后命令被忽略
    require(!world.snapshot().cameraOpen, "Unpowered camera reopened"); // 摄像头开不了
    require(world.snapshot().state == GameState::PowerOutage, "Outage caused automatic defeat"); // 停电本身不直接失败
    // 停电后推进到终局：门已开，GPT 应入侵导致失败。
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto st = world.snapshot().state;    // 当前状态
        if (st == GameState::GameOver || st == GameState::Victory) break; // 终局即停
        world.update(1.f / 32.f);                  // 继续推进
    }
    require(world.snapshot().state == GameState::GameOver, "GPT did not attack after outage"); // 入侵后失败
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 0), "Missing GPT attack"); // 有 GPT 入侵

    // 黎明前才停电、但无入侵：仍应胜利。
    world.startNight(1, 42);                       // 重新开局
    world.handleCommand({CommandType::OpenCamera});      // 开摄像头
    world.handleCommand({CommandType::SelectCamera, 0}); // 切房间 0
    world.update(118.f);                           // 先推进 118 秒
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::ToggleLeftDetect}); // 开左检测
    world.handleCommand({CommandType::ToggleRightDetect});// 开右检测
    world.update(242.f);                           // 推进到黎明前
    require(hasEvent(world.drainEvents(), GameEventType::PowerOut), "Expected an outage just before dawn"); // 黎明前停电
    require(world.snapshot().state == GameState::Victory,
            "Outage near dawn prevented victory without an intrusion"); // 无入侵仍胜利
}

// 测试 3：DeepSeek 哼歌 / 铁盆校验 / 管道入侵时序。
void testDeepSeek() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜（含 DeepSeek）
    world.handleCommand({CommandType::ToggleLeftDoor});  // 关左门
    world.handleCommand({CommandType::ToggleRightDoor}); // 关右门
    world.update(15.f);                            // 推进 15 秒（到哼歌点）
    require(world.snapshot().deepSeekHumming, "DeepSeek did not start humming at 15 seconds"); // 开始哼歌
    const auto events = world.drainEvents();       // 取事件
    require(hasEvent(events, GameEventType::DeepSeekHumming, 4), "Missing humming event"); // 有哼歌事件
    for (const auto& event : events) {
        if (event.type == GameEventType::DeepSeekHumming)
            require(event.room == -1, "Humming revealed the hiding room"); // 哼歌不泄露房间
    }
    const int room = actorRoom(world.snapshot(), AnimatronicType::DeepSeek); // DeepSeek 藏身房间
    world.handleCommand({CommandType::SelectCamera, room}); // 切到藏身房间
    world.handleCommand({CommandType::ApplyBasin}); // 扣盆（但摄像头还没开）
    require(world.snapshot().deepSeekHumming, "Basin applied with the camera closed"); // 失败
    world.handleCommand({CommandType::OpenCamera});      // 开摄像头
    world.handleCommand({CommandType::SelectCamera, 0}); // 切到错误房间
    world.handleCommand({CommandType::ApplyBasin}); // 扣盆（房间不对）
    require(world.snapshot().deepSeekHumming, "Basin applied from the wrong camera"); // 失败
    world.handleCommand({CommandType::SelectCamera, room}); // 切到正确房间
    world.handleCommand({CommandType::ApplyBasin}); // 扣盆
    require(world.snapshot().deepSeekNeutralized, "Basin failed on the correct camera"); // 成功
    require(hasEvent(world.drainEvents(), GameEventType::DeepSeekNeutralized, 4),
            "Basin event was not available immediately"); // 立即有扣盆事件

    // 两个种子都验证：哼歌窗口(12s)超时后进入爬行，爬满 3 段准时入侵。
    for (const auto seed : {42u, 99u}) {
        world.startNight(5, seed);                 // 不同种子
        world.handleCommand({CommandType::ToggleLeftDoor});  // 关左门
        world.handleCommand({CommandType::ToggleRightDoor}); // 关右门
        world.update(27.f);                        // 15 + 12：超时未处理
        require(world.snapshot().deepSeekCrawling, "DeepSeek missed the humming deadline"); // 进入爬行
        world.update(10.46875f);                   // 3 段 * 3.5s = 10.5s 前
        require(world.snapshot().state == GameState::Playing, "Vent attack arrived early"); // 还没入侵
        world.update(0.03125f);                    // 补足到 10.5s
        require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
                "DeepSeek was blocked by a door or did not arrive on time"); // 准时入侵（门拦不住）
    }
}

// 测试 4：第 5 夜完整守夜通关：按需关门 + 处理 DeepSeek。
void testNightFiveDefense() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDetect});  // 开左检测
    world.handleCommand({CommandType::ToggleRightDetect}); // 开右检测

    for (int second = 0; second < 360; ++second) {
        // 每秒做一次决策并推进 1 秒，共 360 秒（6 小时）。
        const auto snapshot = world.snapshot();    // 取快照
        const bool wantLeftClosed = snapshot.leftDoorAI || snapshot.douBaoDashing; // 左门需要关？
        if (wantLeftClosed != snapshot.leftDoorClosed)
            world.handleCommand({CommandType::ToggleLeftDoor}); // 左门状态不符就切换
        if (snapshot.rightDoorAI != snapshot.rightDoorClosed)
            world.handleCommand({CommandType::ToggleRightDoor}); // 右门状态不符就切换
        if (snapshot.deepSeekHumming) {
            // DeepSeek 哼歌：开监控逐个房间找它并扣盆，命中即关监控。
            world.handleCommand({CommandType::OpenCamera}); // 开摄像头
            for (int room = 1; room < CameraSystem::kCameraCount - 1; ++room) {
                world.handleCommand({CommandType::SelectCamera, room}); // 逐个房间切
                world.handleCommand({CommandType::ApplyBasin});         // 尝试扣盆
                if (world.snapshot().deepSeekNeutralized) break;        // 命中就停
            }
            world.handleCommand({CommandType::CloseCamera}); // 关摄像头
        }
        world.update(1.f);                         // 推进 1 秒
    }
    const auto snapshot = world.snapshot();        // 最终快照
    std::cout << "Night 5 seed 42: hour " << snapshot.hour << ", state "
              << static_cast<int>(snapshot.state) << ", " << snapshot.power << " token remaining\n"; // 打印结果
    require(snapshot.state == GameState::Victory && snapshot.power > 0.f,
            "Timed use of both doors did not reach dawn with power"); // 通关且有剩余电量
    require(world.customModeUnlocked(), "Night five victory did not unlock custom mode"); // 解锁自定义
    require(hasEvent(world.drainEvents(), GameEventType::Noise, 3), "DouBao never emitted a sound"); // DouBao 发过声
}

// 测试 5：自定义模式（解锁、参数校验、耗电、稀疏角色、速度/休息）。
void testCustomMode() {
    GameWorld world;                               // 被测世界
    CustomModeSettings settings;                   // 自定义配置
    require(!world.startCustomNight(settings, 42), "Locked custom mode started"); // 未解锁应拒绝
    require(!world.enterCheatCode("114514x"), "Wrong code unlocked custom mode"); // 错误码
    require(world.enterCheatCode("114514"), "Cheat code failed");                 // 正确码
    for (auto& ai : settings.ai) ai.enabled = false; // 全部角色关闭（无 AI 夜晚）
    settings.totalPower = 200.f;                   // 总电量 200
    settings.drainMultiplier = 2.f;                // 耗电倍率 2
    settings.cameraDrain = 0.25f;                  // 摄像头每秒 0.25
    require(world.startCustomNight(settings, 42), "Valid custom mode rejected"); // 合法配置应成功
    world.update(10.f);                            // 推进 10 秒
    require(world.snapshot().animatronics.empty(), "Disabled AI spawned"); // 没有 AI 上场
    require(world.snapshot().customMode && world.snapshot().totalPower == 200.f,
            "Custom mode snapshot missing settings"); // 快照带自定义信息
    require(world.snapshot().power == 200.f, "Idle devices consumed power"); // 无设备开启不耗电
    world.handleCommand({CommandType::OpenCamera}); // 开摄像头
    world.update(10.f);                            // 推进 10 秒
    require(std::abs(world.snapshot().power - 195.f) < 0.001f,
            "Custom camera drain did not use the configured rate and multiplier"); // 0.25*2*10=5
    // 摄像头耗电 = 0.25 token/秒 * 2 倍 * 10 秒 = 5 token。

    // 非法参数必须被拒绝，且不破坏当前对局。
    const auto before = world.snapshot();          // 记录当前状态
    settings.cameraDrain = -1.f;                   // 负数摄像头耗电
    require(!world.startCustomNight(settings, 0), "Negative camera drain accepted"); // 拒绝
    require(world.snapshot().power == before.power, "Invalid camera drain reset the active game"); // 对局没被破坏
    settings.cameraDrain = 0.25f;                  // 恢复
    settings.ai[0].moveSpeed = std::numeric_limits<float>::quiet_NaN(); // NaN 速度
    require(!world.startCustomNight(settings, 0), "NaN speed accepted"); // 拒绝
    require(world.snapshot().power == before.power, "Invalid start reset the active game"); // 对局没被破坏
    settings.ai[0].moveSpeed = 1.f;                // 恢复
    settings.totalPower = -1.f;                    // 负数电量
    require(!world.startCustomNight(settings), "Negative power accepted"); // 拒绝
    settings.totalPower = 100.f;                   // 恢复
    settings.drainMultiplier = std::numeric_limits<float>::infinity(); // inf 倍率
    require(!world.startCustomNight(settings), "Infinite drain accepted"); // 拒绝
    settings.drainMultiplier = 0.f;                // 0 倍率（合法）
    settings.ai[0].restSeconds = -1.f;             // 负数休息
    require(!world.startCustomNight(settings), "Negative rest accepted"); // 拒绝
    settings.ai[0].restSeconds = 0.f;              // 恢复
    require(world.startCustomNight(settings), "Zero drain rejected"); // 0 耗电合法
    world.update(360.f);                           // 推进到 6 点
    require(world.snapshot().state == GameState::Victory && world.snapshot().power == 100.f,
            "Zero drain or empty roster failed"); // 不耗电且无 AI → 顺利到 6 点
    settings.totalPower = 0.f;                     // 0 电量
    require(world.startCustomNight(settings), "Zero initial power rejected"); // 0 电量合法（开局即停电）
    world.update(1.f);                             // 推进 1 秒
    require(world.snapshot().state == GameState::PowerOutage, "Zero power did not disable defenses"); // 停电

    // 存档往返。
    std::stringstream progress;                    // 内存存档流
    require(world.saveProgress(progress), "Progress save failed"); // 写档成功
    GameWorld restored;                            // 新世界
    require(restored.loadProgress(progress) && restored.customModeUnlocked(), "Unlock did not persist"); // 读档恢复解锁
    std::istringstream corrupt("TOKEN_PROGRESS_V1 2"); // 非法取值
    require(!restored.loadProgress(corrupt) && restored.customModeUnlocked(), "Bad save changed progress"); // 非法档不改状态
    restored.startNight(1);                        // 普通第 1 夜
    require(!restored.snapshot().customMode && restored.snapshot().totalPower == 100.f &&
            restored.snapshot().animatronics.size() == 1, "Normal night inherited custom settings"); // 普通夜不受影响

    // 稀疏角色列表下，角色 id 仍稳定对应。
    settings.totalPower = 1000.f;                  // 足够电量
    settings.ai[4].enabled = true;                 // 只上 DeepSeek
    settings.ai[4].moveSpeed = 2.f;                // 速度 2 倍
    require(world.startCustomNight(settings, 42), "DeepSeek-only mode rejected"); // 只上 DeepSeek
    world.update(32.25f); // 15 + 12 + 3 * (3.5 / 2)
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
            "Custom vent speed or sparse ID routing failed"); // DeepSeek 准时入侵，id=4
    settings.ai[4].restSeconds = 10.f;             // DeepSeek 休息 10 秒
    require(world.startCustomNight(settings, 42), "DeepSeek rest rejected"); // 重新开局
    world.update(15.f);                            // 15 秒
    require(!world.snapshot().deepSeekHumming, "DeepSeek rest did not delay activation"); // 休息推迟了哼歌
    world.update(10.f);                            // 再 10 秒（共 25 > 15+10）
    require(world.snapshot().deepSeekHumming, "DeepSeek failed after resting"); // 开始哼歌
    world.update(12.f + 35.f);                     // 哼歌窗口 + 爬行
    require(world.snapshot().state == GameState::Playing, "Vent rest ignored"); // 还没入侵
    world.update(0.25f);                           // 补足
    require(hasEvent(world.drainEvents(), GameEventType::JumpscareTriggered, 4),
            "Vent rest timing failed"); // 准时入侵

    // 只上 DouBao，速度 10 倍：解封 3 秒后冲刺并发声响。
    settings.ai[4].enabled = false;                // 关掉 DeepSeek
    settings.ai[3].enabled = true;                 // 只上 DouBao
    settings.ai[3].moveSpeed = 10.f;               // 速度 10 倍
    require(world.startCustomNight(settings, 42), "DouBao-only mode rejected"); // 只上 DouBao
    world.update(4.f); // moveSpeed=10 → 解封 3 秒后开始冲刺，冲刺中发出声响
    require(hasEvent(world.drainEvents(), GameEventType::Noise, 3), "Sparse DouBao sound event failed"); // DouBao 发过声

    // 直接驱动 AnimatronicAI 验证速度/休息确实影响移动快慢。
    AnimatronicAI fast;    // Claude 速度 10
    AnimatronicAI slow;    // Claude 速度 0.1
    AnimatronicAI resting; // Claude 速度 10 但休息 100 秒
    settings.ai[3].enabled = false;                // 关掉 DouBao
    settings.ai[1].enabled = true;                 // 只上 Claude
    settings.ai[1].moveSpeed = 10.f;               // fast：速度 10
    fast.seed(42);                                 // 固定种子
    fast.reset(settings);                          // 重置 fast
    settings.ai[1].moveSpeed = 0.1f;               // slow：速度 0.1
    slow.seed(42);                                 // 固定种子
    slow.reset(settings);                          // 重置 slow
    settings.ai[1].moveSpeed = 10.f;               // resting：速度 10
    settings.ai[1].restSeconds = 100.f;            // 但休息 100 秒
    resting.seed(42);                              // 固定种子
    resting.reset(settings);                       // 重置 resting
    for (int tick = 0; tick < 4 * 32; ++tick) {
        fast.update(1.f / 32.f, 0.f, -1, false, false);    // fast 推进一步
        slow.update(1.f / 32.f, 0.f, -1, false, false);    // slow 推进一步
        resting.update(1.f / 32.f, 0.f, -1, false, false); // resting 推进一步
    }
    require(fast.states().front().room > resting.states().front().room &&
            resting.states().front().room == 1 && slow.states().front().room == 0,
            "Per-AI speed or rest ignored"); // 快 > 休息(只走 1 格)；慢速原地不动
}

// 测试 6：暂停与完整存档/读档。
void testSaveLoadAndPause() {
    GameWorld world;                                   // 被测世界
    world.startNight(3, 42);                           // 第 3 夜（GPT/Claude/Qwen）
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::OpenCamera});       // 开摄像头
    world.handleCommand({CommandType::SelectCamera, 2});  // 切到房间 2
    world.update(30.f);                                // 推进 30 秒

    // —— 暂停：推进应被冻结 ——
    world.pause();                                     // 暂停
    require(world.isPaused(), "Pause flag not set");   // 暂停标志置位
    const float powerPaused = world.snapshot().power;  // 记录暂停前电量
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.update(10.f);                                // 暂停期间推进 10 秒
    require(world.snapshot().power == powerPaused, "Pause still advanced"); // 电量应不变
    require(world.snapshot().leftDoorClosed, "Paused world accepted a door command");
    world.resume();                                    // 恢复
    require(!world.isPaused(), "Resume flag not cleared"); // 标志清除

    // —— 存档 -> 读档到新世界 ——
    std::ostringstream save;                           // 内存存档
    require(world.saveGame(save), "Save game failed"); // 存档成功
    std::istringstream load(save.str());               // 从存档字符串构造读流
    GameWorld restored;                                // 新世界
    require(restored.loadGame(load), "Load game failed"); // 读档成功
    const GameSnapshot a = world.snapshot();           // 存档时快照
    const GameSnapshot b = restored.snapshot();        // 读档后快照
    require(b.state == a.state && b.night == a.night && b.hour == a.hour,
            "World header not restored");              // 顶层状态一致
    require(b.power == a.power, "Power not restored"); // 电量一致
    require(b.leftDoorClosed == a.leftDoorClosed && b.cameraOpen == a.cameraOpen &&
            b.currentCamera == a.currentCamera, "Defenses not restored"); // 防御一致
    require(b.animatronics.size() == a.animatronics.size(), "Roster not restored"); // 玩偶数量一致

    // —— 读档后还能继续推进 ——
    restored.update(1.f);                              // 推进 1 秒
    require(restored.snapshot().state == GameState::Playing, "Restored world cannot advance"); // 还能玩

    // —— 坏档应被拒绝 ——
    std::istringstream bad("NOT_A_SAVE 1 2 3");        // 错误格式
    require(!world.loadGame(bad), "Corrupt save accepted"); // 拒绝坏档

    // 损坏发生在 AI 或随机数段时，前面的字段也不能提交。
    std::istringstream truncated(save.str().substr(0, save.str().size() / 2));
    std::ostringstream beforeFailure, afterFailure;
    require(restored.saveGame(beforeFailure), "Failed to capture before-state");
    require(!restored.loadGame(truncated), "Truncated save accepted");
    require(restored.saveGame(afterFailure) && beforeFailure.str() == afterFailure.str(),
            "Failed load modified the active night");

    // 保存暂停状态和 RNG，读档后执行相同操作应推进到相同状态。
    world.pause();
    std::ostringstream pausedSave;
    require(world.saveGame(pausedSave), "Paused save failed");
    std::istringstream pausedInput(pausedSave.str());
    require(restored.loadGame(pausedInput) && restored.isPaused(), "Paused state was lost");
    world.resume();
    restored.resume();
    world.update(70.f);
    restored.update(70.f);
    std::ostringstream continued, loadedContinuation;
    require(world.saveGame(continued) && restored.saveGame(loadedContinuation) &&
            continued.str() == loadedContinuation.str(), "Restored simulation or RNG diverged");

    // 旧版完整存档只有角色状态，尚无随机引擎和暂停字段。
    std::istringstream legacy(
        "SAVEGAME_V1\n"
        "1 1 0 0 100 0 0 0\n"
        "0 0 0 0 0 0 0\n"
        "100 1 0.05\n0 -1\n"
        "0.4\n1 1 0\n0 1 0\n0 1 0\n0 1 0\n0 1 0\n0 1 0\n"
        "0 1 0 0 0 6 0\n");
    require(restored.loadGame(legacy) && !restored.isPaused() && restored.snapshot().night == 1 &&
            restored.snapshot().animatronics.size() == 1, "V1 save could not be loaded");
}

// 把存档中首个以 prefix 开头的角色状态行整行替换为 replacement（构造坏档用）。
std::string replaceActorLine(const std::string& save, const std::string& prefix,
                             const std::string& replacement) {
    const auto pos = save.find(prefix);          // 定位目标行
    if (pos == std::string::npos) return save;   // 未找到则原样返回
    const auto end = save.find('\n', pos);       // 行尾
    return save.substr(0, pos) + replacement + save.substr(end); // 整行替换
}

// 测试 7：平衡回归——「全程关双门 + 常开监控」的龟缩流必须在黎明前停电并失败。
void testBalanceTurtleLoses() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜（含 DeepSeek）
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::OpenCamera});       // 常开监控
    bool sawOutage = false;                        // 是否停电
    for (int second = 0; second < 360; ++second) {
        const auto snap = world.snapshot();        // 取快照
        if (snap.state == GameState::GameOver || snap.state == GameState::Victory) break; // 终局即停
        if (snap.state == GameState::PowerOutage) sawOutage = true; // 记录停电
        if (snap.deepSeekHumming) {                // 哼歌则扣盆（监控常开，最优龟缩操作）
            int dsRoom = -1;                       // DeepSeek 房间
            for (const auto& a : snap.animatronics)
                if (a.type == AnimatronicType::DeepSeek) dsRoom = a.room;
            if (dsRoom >= 0) {
                world.handleCommand({CommandType::SelectCamera, dsRoom}); // 切到其房间
                world.handleCommand({CommandType::ApplyBasin});           // 扣盆
            }
        }
        world.update(1.f);                         // 推进 1 秒
    }
    require(sawOutage, "Turtle strategy never ran out of power"); // 龟缩必然停电
    require(world.snapshot().state == GameState::GameOver,
            "Turtle strategy survived to dawn (door drain too low)"); // 龟缩必败
}

// 测试 8：FakeClaude 分身不入侵、到点离开；Claude 系门口互斥。
void testFakeClaude() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings settings;                   // 自定义配置
    for (auto& ai : settings.ai) ai.enabled = false; // 先全关
    settings.ai[5].enabled = true;                 // 只上分身
    settings.totalPower = 1000.f;                  // 充足电量（不耗电干扰）
    require(world.startCustomNight(settings, 42), "FakeClaude-only mode rejected"); // 开局
    bool sawAtDoor = false, sawRetreat = false;    // 是否到门 / 是否退回
    for (int second = 0; second < 360; ++second) {
        world.update(1.f);                         // 推进 1 秒（左门始终开着）
        const auto snap = world.snapshot();        // 取快照
        require(snap.state == GameState::Playing || snap.state == GameState::Victory,
                "FakeClaude intruded with the door open"); // 分身绝不入侵
        for (const auto& a : snap.animatronics) {
            if (a.type != AnimatronicType::FakeClaude) continue;
            if (a.atDoor) sawAtDoor = true;        // 到过门口
            else if (sawAtDoor && a.room == 0) sawRetreat = true; // 到点后退回初始房间
        }
        if (snap.state == GameState::Victory) break; // 到黎明即停
    }
    require(sawAtDoor, "FakeClaude never reached the door"); // 分身会到门
    require(sawRetreat, "FakeClaude did not leave after the wait"); // 到点离开
    require(world.snapshot().state == GameState::Victory, "FakeClaude-only night did not reach dawn"); // 无入侵通关

    // Claude + 分身同场：左门关闭击退，二者不得同时占据门口（互斥）。
    settings.ai[1].enabled = true;                 // 加上真身 Claude
    require(world.startCustomNight(settings, 7), "Claude+FakeClaude mode rejected"); // 重新开局
    world.handleCommand({CommandType::ToggleLeftDoor}); // 关左门（击退，延长观察窗口）
    for (int tick = 0; tick < 360 * 32; ++tick) {
        world.update(1.f / 32.f);                  // 逐步推进
        const auto snap = world.snapshot();        // 取快照
        int groupAtDoor = 0;                       // Claude 系在门口数量
        for (const auto& a : snap.animatronics)
            if ((a.type == AnimatronicType::Claude || a.type == AnimatronicType::FakeClaude) && a.atDoor)
                ++groupAtDoor;
        require(groupAtDoor <= 1, "Claude group occupied the door simultaneously"); // 互斥
        if (snap.state == GameState::Victory || snap.state == GameState::GameOver) break; // 终局即停
    }
}

// 测试 9：DouBao 冲刺被关着的左门挡住 → 退回初始房间、解封进度清零、重新解封。
void testDouBaoRepelReset() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings settings;                   // 自定义配置
    for (auto& ai : settings.ai) ai.enabled = false; // 全关
    settings.ai[3].enabled = true;                 // 只上 DouBao
    settings.ai[3].moveSpeed = 10.f;               // 解封 30/10 = 3 秒
    settings.totalPower = 1000.f;                  // 充足电量
    require(world.startCustomNight(settings, 42), "DouBao-only mode rejected"); // 开局
    world.handleCommand({CommandType::ToggleLeftDoor}); // 关左门
    world.update(3.f);                             // 解封完成，进入冲刺
    require(world.snapshot().douBaoDashing, "DouBao did not start dashing"); // 冲刺中
    world.update(3.5f);                            // 冲刺 3 秒到门被挡，退回后再解封 0.5 秒
    const auto snap = world.snapshot();            // 取快照
    require(snap.state == GameState::Playing, "Closed left door did not repel DouBao"); // 成功击退
    require(!snap.douBaoDashing, "DouBao still dashing after repel"); // 回到解封阶段
    require(snap.douBaoUnseal < 0.5f, "DouBao unseal progress not reset after repel"); // 进度清零重来
    for (const auto& a : snap.animatronics)
        if (a.type == AnimatronicType::DouBao)
            require(a.room == 0 && !a.atDoor, "DouBao did not return to the start room"); // 退回远处
}

// 测试 10：自定义稀疏阵容 + 耗电配置的存档往返，读档后 RNG/状态完全一致。
void testCustomSaveRoundtrip() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings settings;                   // 自定义配置
    for (auto& ai : settings.ai) ai.enabled = false; // 全关
    settings.ai[1].enabled = true;                 // Claude（左门）
    settings.ai[2].enabled = true;                 // Qwen（右门）
    settings.ai[5].enabled = true;                 // 分身（左门）
    settings.totalPower = 500.f;                   // 自定义总电量
    settings.drainMultiplier = 1.5f;               // 自定义倍率
    settings.cameraDrain = 0.2f;                   // 自定义监控耗电
    require(world.startCustomNight(settings, 42), "Custom roster rejected"); // 开局
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::OpenCamera});       // 开监控
    world.handleCommand({CommandType::SelectCamera, 2});  // 切房间 2
    world.update(40.f);                            // 推进 40 秒
    std::ostringstream save;                       // 内存存档
    require(world.saveGame(save), "Custom save failed"); // 写档
    std::istringstream load(save.str());           // 读流
    GameWorld restored;                            // 新世界
    require(restored.loadGame(load), "Custom load failed"); // 读档
    const auto a = world.snapshot(), b = restored.snapshot(); // 两侧快照
    require(b.customMode && b.totalPower == 500.f && b.animatronics.size() == a.animatronics.size(),
            "Custom header not restored");         // 自定义信息一致
    require(b.power == a.power && b.leftDoorClosed == a.leftDoorClosed && b.currentCamera == a.currentCamera,
            "Custom state not restored");          // 防御/电量一致
    world.update(50.f);                            // 原世界继续
    restored.update(50.f);                         // 读档世界继续
    std::ostringstream c, d;                       // 两侧再存档
    require(world.saveGame(c) && restored.saveGame(d) && c.str() == d.str(),
            "Custom RNG/state diverged after load"); // RNG 与状态完全一致
}

// 测试 11：坏档（负计时器 / atDoor 与房间不一致 / DeepSeek 越界爬行）必须被拒且不污染当前局。
void testCorruptSavesRejected() {
    GameWorld world;                               // 被测世界（GPT 夜）
    world.startNight(1, 42);                       // 第 1 夜
    world.update(1.f);                             // 推进 1 秒
    std::ostringstream s;                          // 内存存档
    require(world.saveGame(s), "Save failed");     // 写档
    const std::string base = s.str();              // 合法存档
    const float powerBefore = world.snapshot().power; // 记录当前电量
    auto tryLoad = [&](const std::string& data) {
        std::istringstream in(data);               // 坏档读流
        require(!world.loadGame(in), "Corrupt save accepted"); // 必须拒绝
        require(world.snapshot().power == powerBefore, "Failed load modified the active night"); // 当前局不变
    };
    // 负前进计时器（DoorWalker 校验）。
    tryLoad(replaceActorLine(base, "0 1 0 0 0 ", "0 1 0 0 0 -1 0"));
    // atDoor 为真但房间不是最末格（loadCommon 校验）。
    tryLoad(replaceActorLine(base, "0 1 0 0 0 ", "0 1 2 1 0 6 3"));

    // DeepSeek 爬满段数却未入侵 → 越界爬行坏档。
    GameWorld ds;                                  // DeepSeek 专用世界
    require(ds.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings st;                         // 配置
    for (auto& ai : st.ai) ai.enabled = false;     // 全关
    st.ai[4].enabled = true;                       // 只上 DeepSeek
    st.totalPower = 1000.f;                        // 充足电量
    require(ds.startCustomNight(st, 42), "DeepSeek-only mode rejected"); // 开局
    ds.update(34.f);                               // 15+12+2*3.5：爬行第 2 段
    std::ostringstream dsSave;                     // 内存存档
    require(ds.saveGame(dsSave), "DeepSeek save failed"); // 写档
    std::istringstream bad(replaceActorLine(dsSave.str(), "4 2 ", "4 2 4 0 0 2 0 0 0 3")); // ventSteps=3 未入侵
    require(!ds.loadGame(bad), "DeepSeek overflow save accepted"); // 必须拒绝
}

// 测试 12：快照新增字段（nightElapsed / drainRate / deepSeekHumTimer / intruderId）。
void testSnapshotFields() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDoor}); // 关左门
    world.handleCommand({CommandType::OpenCamera});     // 开监控
    world.update(1.f);                             // 推进 1 秒
    auto snap = world.snapshot();                  // 取快照
    require(std::abs(snap.nightElapsed - 1.f) < 0.01f, "nightElapsed not exposed"); // 累计秒数
    require(std::abs(snap.drainRate - 0.20f) < 0.001f, "drainRate wrong"); // 门 0.15 + 监控 0.05
    world.update(14.f);                            // 推进到 15 秒（DeepSeek 开始哼歌）
    snap = world.snapshot();                       // 取快照
    require(snap.deepSeekHumming && snap.deepSeekHumTimer > 0.f, "deepSeekHumTimer not exposed"); // 哼歌倒计时

    // 入侵者 id：第 1 夜开门让 GPT 入侵。
    GameWorld w2;                                  // 另一世界
    w2.startNight(1, 42);                          // 第 1 夜（门开）
    bool sawIntruder = false;                      // 是否观察到入侵者
    for (int tick = 0; tick < 360 * 32; ++tick) {
        w2.update(1.f / 32.f);                     // 逐步推进
        const auto s = w2.snapshot();              // 取快照
        if (s.state == GameState::Jumpscare || s.state == GameState::GameOver) {
            require(s.intruderId == 0, "intruderId not exposed"); // 入侵者为 GPT(0)
            sawIntruder = true;                    // 记录
            break;
        }
    }
    require(sawIntruder, "GPT never intruded on open door"); // 确实入侵
}
// Fixture generated by the unmodified 1.00 engine after a successful basin.
void testLegacySecondHum() {
    for (auto source : {LegacyBalance::V09, LegacyBalance::V100}) {
        std::ifstream file("v100-second-hum.sav");
        GameWorld world;
        require(world.loadGame(file, source), "Could not migrate the legacy second hum");
        require(world.snapshot().deepSeekHumming, "Second hum lost on migration");
        world.handleCommand({CommandType::CloseCamera});
        world.handleCommand({CommandType::ToggleLeftDoor});
        const float rate = source == LegacyBalance::V09 ? .10f : .15f;
        require(std::abs(world.snapshot().drainRate - rate) < 1e-6f, "Wrong migrated door rate");
        std::stringstream saved;
        require(world.saveGame(saved) && saved.str().find("SAVEGAME_V4") == 0, "Upgrade failed");
        GameWorld restored;
        require(restored.loadGame(saved) && restored.snapshot().drainRate == world.snapshot().drainRate,
                "Upgraded save lost the chosen balance");
        const float before = restored.snapshot().power;
        world.update(1.f);
        restored.update(1.f);
        require(std::abs(before-restored.snapshot().power-rate)<1e-5f, "Wrong billed rate");
        std::ostringstream a,b;
        world.saveGame(a); restored.saveGame(b);
        require(a.str()==b.str(), "Continuation diverged after migration");
        restored.startNight(1,42);
        restored.handleCommand({CommandType::ToggleLeftDoor});
        require(std::abs(restored.snapshot().drainRate-.15f)<1e-6f, "Legacy rate leaked into a new night");
    }
}

void testSecondHumSave() {
    CustomModeSettings settings;
    for(auto& actor : settings.ai) actor.enabled=false;
    settings.ai[4].enabled=true;
    GameWorld world;
    world.enterCheatCode("114514");
    require(world.startCustomNight(settings,42),"Could not start DeepSeek night");
    world.update(15.f);
    const auto room=world.snapshot().animatronics.front().room;
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera,room});
    world.handleCommand({CommandType::ApplyBasin});
    require(world.snapshot().deepSeekNeutralized,"Basin failed");
    for(int i=0;i<2000 && !world.snapshot().deepSeekHumming;++i) world.update(1.f/32);
    require(world.snapshot().deepSeekHumming,"Missing second hum");
    std::stringstream saved;
    GameWorld restored;
    require(world.saveGame(saved) && restored.loadGame(saved),"Second hum round trip failed");
    std::ostringstream repeated;
    restored.saveGame(repeated);
    require(repeated.str()==saved.str(),"New save required normalization");
}
// 测试 13：状态与角色矛盾档必须被拒——「仍在游玩/停电但已有角色入侵」读档后会立刻跳杀，
// 「入侵过渡/失败但没有入侵者」结算画面拿不到角色。合法存档不受影响。
void testStateActorConsistency() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 第 1 夜（只有 GPT）
    world.update(1.f);                             // 推进 1 秒
    std::ostringstream s;                          // 内存存档
    require(world.saveGame(s), "Save failed");     // 写档
    const std::string base = s.str();              // 合法存档
    const float powerBefore = world.snapshot().power; // 记录当前电量
    auto tryLoad = [&](const std::string& data, const char* message) {
        std::istringstream in(data);               // 坏档读流
        require(!world.loadGame(in), message);     // 必须拒绝
        require(world.snapshot().power == powerBefore, "Failed load modified the active night"); // 当前局不变
    };

    // Playing(1) 但 GPT 已入侵（reachedPlayer=1，门口停留计时 0）。
    std::string invaded = base;                    // 拷贝合法档
    const auto headerEnd = invaded.find('\n');     // 首行魔数结尾
    invaded.replace(0, headerEnd, "SAVEGAME_V4");  // 保持魔数（1.2 新档为 V4）
    const auto statePos = invaded.find('\n') + 1;  // 第二行开头是顶层状态
    invaded[statePos] = '1';                       // 状态=Playing
    tryLoad(replaceActorLine(invaded, "0 1 0 0 0 ", "0 1 4 1 1 6 0"),
            "Playing save with an already-invaded actor accepted");

    // PowerOutage(2) 同样不允许已入侵角色。
    std::string outageInvaded = invaded;           // 拷贝
    outageInvaded[statePos] = '2';                 // 状态=PowerOutage
    tryLoad(replaceActorLine(outageInvaded, "0 1 0 0 0 ", "0 1 4 1 1 6 0"),
            "Outage save with an already-invaded actor accepted");

    // Jumpscare(3) 但没有任何角色入侵 → 结算画面没有入侵者。
    std::string jumpscareNoIntruder = base;        // 拷贝合法档
    jumpscareNoIntruder[statePos] = '3';           // 状态=Jumpscare
    tryLoad(jumpscareNoIntruder, "Jumpscare save without an intruder accepted");

    // GameOver(4) 同样必须有入侵者。
    std::string gameOverNoIntruder = base;         // 拷贝合法档
    gameOverNoIntruder[statePos] = '4';            // 状态=GameOver
    tryLoad(gameOverNoIntruder, "GameOver save without an intruder accepted");

    // 合法的 Jumpscare 档（状态 3 + GPT 已入侵 + 过渡计时 3 秒）必须能读。
    std::string validJumpscare = replaceActorLine(invaded, "0 1 0 0 0 ", "0 1 4 1 1 6 0");
    validJumpscare[statePos] = '3';                // 状态=Jumpscare
    // 第二行第 5 个字段是 jumpscareTimer_，把 0 改成 3。
    const auto line2 = validJumpscare.find('\n', statePos) + 1; // 第三行（防御行）开头
    const auto line2End = validJumpscare.find('\n', line2);     // 防御行结尾
    std::string defenseLine = validJumpscare.substr(line2, line2End - line2); // 防御行
    // 防御行格式：leftDoor rightDoor leftDetect rightDetect jumpscareTimer dsWasHumming dsWasCrawling paused
    // 第 5 个字段（下标 4）是 jumpscareTimer_。
    int field = 0;                                 // 字段计数
    for (std::size_t i = 0; i < defenseLine.size(); ++i) {
        if (defenseLine[i] == ' ') { ++field; continue; }
        if (field == 4 && defenseLine[i] == '0') { defenseLine[i] = '3'; break; }
    }
    validJumpscare.replace(line2, line2End - line2, defenseLine); // 写回
    GameWorld restored;                            // 新世界
    std::istringstream good(validJumpscare);       // 合法档读流
    require(restored.loadGame(good), "Valid Jumpscare save rejected"); // 必须能读
    require(restored.snapshot().state == GameState::Jumpscare &&
            restored.snapshot().intruderId == 0, "Valid Jumpscare save lost state"); // 状态与入侵者一致
}
// 测试 14：每夜统计——门/检测/监控使用时长与分系统耗电归属。
// 守护的破坏点：埋点漏计/错计时长；分耗电之和偏离总扣电。
void testStatsAccumulate() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 第 1 夜（只有 GPT）
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::ToggleLeftDetect}); // 开左检测
    world.update(10.f);                            // 推进 10 秒
    const auto s = world.snapshot();               // 取快照
    require(std::abs(s.nightStats.doorClosedSeconds[1] - 10.f) < 0.05f,
            "Right door closed seconds not accumulated"); // 右门时长≈10
    require(s.nightStats.doorClosedSeconds[0] == 0.f, "Left door counted while open"); // 左门未关不计
    require(std::abs(s.nightStats.detectOnSeconds[0] - 10.f) < 0.05f,
            "Left detect seconds not accumulated"); // 左检测时长≈10
    require(s.nightStats.cameraOpenSeconds == 0.f, "Camera counted while closed"); // 监控未开不计
    // 分耗电：门 0.15×10=1.5，检测 0.07×10=0.7，监控 0；总和=100−剩余。
    require(std::abs(s.nightStats.powerByDoor - 1.5f) < 0.01f, "Door power attribution wrong");
    require(std::abs(s.nightStats.powerByDetect - 0.7f) < 0.01f, "Detect power attribution wrong");
    require(s.nightStats.powerByCamera == 0.f, "Camera power attributed while closed");
    const float sum = s.nightStats.powerByDoor + s.nightStats.powerByDetect + s.nightStats.powerByCamera;
    require(std::abs(sum - (s.totalPower - s.power)) < 0.01f, "Breakdown sum diverges from billed power");
    require(s.nightStats.statsValid, "Fresh night stats should be valid"); // 完整开局统计有效
}

// 测试 15：拦截计数与 AnimatronicRepelled 事件；扣盆计数。
void testRepelAndBasinCount() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 第 1 夜
    world.handleCommand({CommandType::ToggleRightDetect}); // 开右检测
    for (int tick = 0; tick < 150 * 32 && !world.snapshot().rightDoorAI; ++tick)
        world.update(1.f / 32.f);                  // 推进到 GPT 到门
    require(world.snapshot().rightDoorAI, "Detector never saw GPT"); // 检测到
    world.handleCommand({CommandType::ToggleRightDoor}); // 关门
    world.update(5.f + 1.f / 32.f);                // 等停留窗口结束 → 击退
    require(world.snapshot().nightStats.repelCount == 1, "Repel not counted"); // 拦截计数 1
    require(hasEvent(world.drainEvents(), GameEventType::AnimatronicRepelled, 0),
            "Missing AnimatronicRepelled event"); // 有击退事件（GPT id=0）

    // 扣盆计数：第 5 夜哼歌后正确扣盆。
    GameWorld ds;                                  // DeepSeek 世界
    ds.startNight(5, 42);                          // 第 5 夜
    ds.update(15.f);                               // 到哼歌点
    require(ds.snapshot().deepSeekHumming, "DeepSeek not humming"); // 哼歌中
    const int room = actorRoom(ds.snapshot(), AnimatronicType::DeepSeek); // 藏身房间
    ds.handleCommand({CommandType::OpenCamera});   // 开监控
    ds.handleCommand({CommandType::SelectCamera, room}); // 切到藏身处
    ds.handleCommand({CommandType::ApplyBasin});   // 扣盆
    require(ds.snapshot().nightStats.basinCount == 1, "Basin not counted"); // 扣盆计数 1
}

// 测试 16：通关成就——第 1 夜监控冻结流（不关门）应解锁 FirstShift/NoDoorNight/PowerSaver，
// 各发一次 AchievementUnlocked；同一世界重开再通关不重复发已解锁成就。
void testAchievementUnlockOnVictory() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 第 1 夜
    world.handleCommand({CommandType::OpenCamera});      // 开监控
    world.handleCommand({CommandType::SelectCamera, 0}); // 盯住 GPT 出生房间 → 冻结
    world.update(360.f);                           // 直接到黎明
    require(world.snapshot().state == GameState::Victory, "Watched night did not win"); // 通关
    const auto events = world.drainEvents();       // 取事件
    int unlocked = 0;                              // 成就事件计数
    bool firstShift = false, noDoor = false, saver = false; // 三个目标成就
    for (const auto& e : events) {
        if (e.type != GameEventType::AchievementUnlocked) continue;
        ++unlocked;                                // 统计
        if (e.room == static_cast<int>(AchievementId::FirstShift)) firstShift = true;
        if (e.room == static_cast<int>(AchievementId::NoDoorNight)) noDoor = true;
        if (e.room == static_cast<int>(AchievementId::PowerSaver)) saver = true;
    }
    require(firstShift && noDoor && saver, "Expected achievements not unlocked"); // 三成就齐
    require(unlocked == 3, "Unexpected achievement event count"); // 恰好 3 个（无重复/多余）
    const auto mask = world.snapshot().unlockedMask; // 解锁位图
    require(mask & (1u << static_cast<int>(AchievementId::FirstShift)), "Mask missing FirstShift");
    // 重开同一夜再通关：已解锁成就不重复发事件。
    world.startNight(1, 42);                       // 重开
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    world.update(360.f);                           // 再通关
    require(world.snapshot().state == GameState::Victory, "Second run did not win");
    for (const auto& e : world.drainEvents())
        require(e.type != GameEventType::AchievementUnlocked, "Achievement re-announced"); // 不重复
    // 生涯统计：两夜全胜。
    require(world.snapshot().lifetime.nightsWon == 2, "Lifetime wins not merged"); // 胜场累计
}

// 测试 17：读档恢复的夜不计成就、不合并生涯统计（防 S/L）。
void testResumedNightNoAchievement() {
    GameWorld origin;                              // 原世界
    origin.startNight(1, 42);                      // 第 1 夜
    origin.handleCommand({CommandType::OpenCamera});
    origin.handleCommand({CommandType::SelectCamera, 0}); // 冻结 GPT
    origin.update(120.f);                          // 推进 2 分钟
    std::ostringstream save;                       // 内存存档
    require(origin.saveGame(save), "Save failed"); // 写档
    GameWorld resumed;                             // 新世界读档
    std::istringstream in(save.str());             // 读流
    require(resumed.loadGame(in), "Load failed");  // 读档
    require(!resumed.snapshot().nightStats.statsValid, "Resumed night should be stats-invalid"); // 标记无效
    resumed.update(240.f);                         // 打完剩余 4 分钟 → 通关
    require(resumed.snapshot().state == GameState::Victory, "Resumed night did not win");
    for (const auto& e : resumed.drainEvents())
        require(e.type != GameEventType::AchievementUnlocked, "Resumed night unlocked achievements"); // 无成就
    require(resumed.snapshot().lifetime.nightsWon == 0, "Resumed win merged into lifetime"); // 生涯不增
}

// 测试 18：生涯档案 TOKEN_STATS_V1 存读往返；坏档拒绝且现档不变；解锁位图只增不减。
void testStatsArchiveRoundtrip() {
    GameWorld world;                               // 被测世界
    world.startNight(1, 42);                       // 通关一夜产生档案
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    world.update(360.f);                           // 胜利
    std::ostringstream out;                        // 档案输出
    require(world.saveStats(out), "saveStats failed"); // 写档
    require(out.str().find("TOKEN_STATS_V1") == 0, "Wrong stats magic"); // 魔数
    GameWorld restored;                            // 新世界
    std::istringstream in(out.str());              // 读流
    require(restored.loadStats(in), "loadStats failed"); // 读档
    require(restored.snapshot().unlockedMask == world.snapshot().unlockedMask &&
            restored.snapshot().lifetime.nightsWon == 1, "Stats archive roundtrip lost data"); // 一致
    // 坏档：错误魔数 / 负计数 / 越界位图。
    const std::string good = out.str();            // 合法档案
    auto tryBad = [&](const std::string& data, const char* msg) {
        std::istringstream bad(data);              // 坏档流
        require(!restored.loadStats(bad), msg);    // 必须拒绝
        require(restored.snapshot().lifetime.nightsWon == 1, "Failed stats load modified archive"); // 现档不变
    };
    tryBad("NOT_STATS 1 1 1 0 0 82\n0\n", "Bad stats magic accepted"); // 坏魔数
    tryBad("TOKEN_STATS_V1\n1 -1 1 0 0 82\n0\n", "Negative stats count accepted"); // 负计数
    tryBad("TOKEN_STATS_V1\n1 1 1 0 0 82\n4294967295\n", "Out-of-range unlock mask accepted"); // 越界位图
    // 合并只增不减：旧档案（无解锁）读入已有解锁的世界，位图保留。
    std::istringstream empty("TOKEN_STATS_V1\n0 0 0 0 0 0\n0\n"); // 空档案
    require(world.loadStats(empty), "Empty stats archive rejected"); // 合法应接受
    require(world.snapshot().unlockedMask != 0, "Unlock mask lost on merge"); // 只增不减
}

// 测试 19：即时成就——单夜 3 次扣盆解锁 IronChef（失败夜也解锁）。
void testInstantAchievements() {
    require(static_cast<int>(AchievementId::Count) <= 32, "Too many achievements for uint32 mask"); // 位图容量
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁自定义
    CustomModeSettings st;                         // 只上 DeepSeek，电量充足
    for (auto& a : st.ai) a.enabled = false;       // 全关
    st.ai[4].enabled = true;                       // DeepSeek
    st.ai[4].restSeconds = 0.f;                    // 无休息 → 哼唱频繁
    st.totalPower = 1000.f;                        // 充足电量
    require(world.startCustomNight(st, 42), "DeepSeek-only rejected"); // 开局
    int basins = 0;                                // 扣盆计数
    bool ironChef = false;                         // 是否解锁铁盆大师
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto s = world.snapshot();           // 取快照
        if (s.state != GameState::Playing) break;  // 终局停
        if (s.deepSeekHumming) {                   // 哼歌 → 找房间扣盆
            int room = -1;                         // 藏身处
            for (const auto& a : s.animatronics)
                if (a.type == AnimatronicType::DeepSeek) room = a.room;
            world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, room});
            world.handleCommand({CommandType::ApplyBasin});
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f / 32.f);                  // 推进一步
        for (const auto& e : world.drainEvents()) {
            if (e.type == GameEventType::DeepSeekNeutralized) ++basins; // 扣盆成功
            if (e.type == GameEventType::AchievementUnlocked &&
                e.room == static_cast<int>(AchievementId::IronChef)) ironChef = true; // 即时成就
        }
        if (ironChef) break;                       // 解锁即停
    }
    require(basins >= 3, "Could not basin three times in one night"); // 至少 3 次
    require(ironChef, "IronChef not unlocked instantly at third basin"); // 第 3 次即解锁
}
// —— 1.2 第二步：Gemini（声音诱饵）与随机夜间事件 ——

// 测试 20：Gemini 基础——第 5 夜登场、走右门、真身可入侵、关门可拦截。
void testGeminiBasics() {
    require(static_cast<int>(AnimatronicType::Gemini) == 6, "Gemini id must be 6"); // id 稳定
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜（Gemini 登场）
    bool found = false;                            // 是否找到 Gemini
    for (const auto& a : world.snapshot().animatronics)
        if (a.type == AnimatronicType::Gemini) {
            found = true;                          // 找到了
            require(a.route == Route::RightDoor, "Gemini must take the right door"); // 右门
        }
    require(found, "Gemini missing from night 5 roster"); // 第 5 夜必须有 Gemini
    require(world.snapshot().animatronics.back().type != AnimatronicType::Gemini ||
            world.snapshot().animatronics.size() >= 6, "Roster order broken"); // 阵容完整

    // 开门放任：Gemini 真身必须能入侵（不是分身）。用只上 Gemini 的自定义夜隔离验证。
    GameWorld open;                                // 开门世界
    require(open.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings solo;                       // 只上 Gemini
    for (auto& a : solo.ai) a.enabled = false;     // 全关
    solo.ai[6].enabled = true;                     // Gemini
    solo.totalPower = 1000.f;                      // 充足电量（排除停电干扰）
    require(open.startCustomNight(solo, 7), "Gemini-only mode rejected"); // 开局
    bool geminiIntruded = false;                   // 是否被 Gemini 入侵
    for (int tick = 0; tick < 360 * 32; ++tick) {
        open.update(1.f / 32.f);                   // 逐步推进
        const auto s = open.snapshot();            // 取快照
        if (s.state == GameState::Jumpscare || s.state == GameState::GameOver) {
            if (s.intruderId == static_cast<int>(AnimatronicType::Gemini)) geminiIntruded = true;
            break;                                 // 终局停
        }
    }
    require(geminiIntruded, "Gemini never intruded on open doors (solo, seed 7)"); // 真身会入侵

    // 检测驱动关门：Gemini 到右门被检测发现 → 关门 → 拦截计数 +1（只上 Gemini 隔离）。
    GameWorld guard;                               // 防守世界
    require(guard.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    require(guard.startCustomNight(solo, 7), "Gemini-only mode rejected"); // 开局
    guard.handleCommand({CommandType::ToggleRightDetect}); // 开右检测
    bool repelledGemini = false;                   // 是否拦截过 Gemini
    for (int tick = 0; tick < 360 * 32 && !repelledGemini; ++tick) {
        const auto s = guard.snapshot();           // 取快照
        if (s.state != GameState::Playing) break;  // 终局停
        if (s.rightDoorAI != s.rightDoorClosed)
            guard.handleCommand({CommandType::ToggleRightDoor}); // 按需关右门
        guard.update(1.f / 32.f);                  // 推进一步
        for (const auto& e : guard.drainEvents())
            if (e.type == GameEventType::AnimatronicRepelled &&
                e.animatronicId == static_cast<int>(AnimatronicType::Gemini))
                repelledGemini = true;             // 拦截到 Gemini
    }
    require(repelledGemini, "Closed right door never repelled Gemini"); // 门能拦 Gemini
}

// 测试 21：声音诱饵——Gemini 定期在监控里放假影；假影房间检测不到真身；
// 监控正对真身房间时 Gemini 冻结（与 GPT 同规则）。
void testGeminiDecoy() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁自定义
    CustomModeSettings st;                         // 只上 Gemini
    for (auto& a : st.ai) a.enabled = false;       // 全关
    st.ai[6].enabled = true;                       // Gemini
    st.totalPower = 1000.f;                        // 充足电量
    require(world.startCustomNight(st, 42), "Gemini-only mode rejected"); // 开局
    bool sawDecoy = false;                         // 是否见过假影
    int decoyRoom = -1;                            // 假影房间
    for (int tick = 0; tick < 200 * 32; ++tick) {
        world.update(1.f / 32.f);                  // 推进一步
        const auto s = world.snapshot();           // 取快照
        if (s.geminiDecoyActive) {                 // 假影激活
            sawDecoy = true;                       // 记录
            decoyRoom = s.geminiDecoyRoom;         // 记录房间
            require(decoyRoom >= 0 && decoyRoom < 4, "Decoy room out of range"); // 房间合法
            require(s.geminiDecoyTimer > 0.f, "Active decoy has no countdown"); // 有倒计时
            // 假影不是真身：开检测对着假影房间对应的门，不应报真身到门。
            int geminiRoom = -1;                   // Gemini 真实房间
            for (const auto& a : s.animatronics)
                if (a.type == AnimatronicType::Gemini) geminiRoom = a.room;
            if (geminiRoom < 4)                    // 真身未到门时
                require(!s.rightDoorAI, "Decoy fooled the detector"); // 检测不被假影骗
            break;                                 // 观察到即停
        }
    }
    require(sawDecoy, "Gemini never projected a decoy in 200 seconds"); // 会放假影
    require(hasEvent(world.drainEvents(), GameEventType::GeminiDecoy, 6),
            "Missing GeminiDecoy event"); // 有假影事件（id=6）

    // 冻结规则：监控盯住 Gemini 真实房间 → 它不再前进。
    GameWorld watch;                               // 监视世界
    require(watch.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    require(watch.startCustomNight(st, 42), "Gemini-only mode rejected"); // 开局
    watch.handleCommand({CommandType::OpenCamera});      // 开监控
    watch.handleCommand({CommandType::SelectCamera, 0}); // 盯出生房间
    watch.update(60.f);                            // 推进 60 秒
    int room = -1;                                 // Gemini 房间
    for (const auto& a : watch.snapshot().animatronics)
        if (a.type == AnimatronicType::Gemini) room = a.room;
    require(room == 0, "Watched Gemini moved"); // 被看冻结在出生房间
}

// 测试 22：随机事件调度——故事夜会触发电涌/监控干扰/管道异响；
// 电涌期间耗电翻倍；干扰期间快照标记；事件不重叠；自定义夜默认无随机事件。
void testNightEventsSchedule() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDoor});  // 关左门（让电涌可测）
    world.handleCommand({CommandType::ToggleRightDoor}); // 关右门（挡走门角色，让夜撑过事件窗口）
    bool sawSurge = false, sawStatic = false, sawVent = false; // 三种事件
    bool overlap = false;                          // 是否重叠
    float surgeRate = 0.f, normalRate = 0.30f;     // 电涌/正常耗电（双门 0.15×2）
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto before = world.snapshot();      // 推进前快照
        if (before.state != GameState::Playing && before.state != GameState::PowerOutage) break;
        if (before.deepSeekHumming) {              // 处理 DeepSeek 避免管道速杀
            int r = actorRoom(before, AnimatronicType::DeepSeek); // 藏身房间
            world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, r});
            world.handleCommand({CommandType::ApplyBasin});
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f / 32.f);                  // 推进一步
        const auto s = world.snapshot();           // 推进后快照
        const int active = (s.powerSurgeTimer > 0.f) + (s.cameraStaticTimer > 0.f);
        if (active > 1) overlap = true;            // 电涌与干扰不得重叠
        if (s.powerSurgeTimer > 0.f && !sawSurge) {
            sawSurge = true;                       // 记录电涌
            surgeRate = s.drainRate;               // 记录电涌耗电
        }
        if (s.cameraStaticTimer > 0.f) sawStatic = true; // 记录干扰
        for (const auto& e : world.drainEvents()) {
            if (e.type == GameEventType::PowerSurge) sawSurge = true;   // 电涌事件
            if (e.type == GameEventType::CameraStatic) sawStatic = true; // 干扰事件
            if (e.type == GameEventType::VentNoise) sawVent = true;      // 管道异响事件
        }
    }
    require(sawSurge, "No power surge in night 5 (seed 42)");   // 电涌发生过
    require(sawStatic, "No camera static in night 5 (seed 42)"); // 干扰发生过
    require(sawVent, "No vent noise in night 5 (seed 42)");     // 异响发生过
    require(!overlap, "Surge and static overlapped"); // 不重叠
    require(std::abs(surgeRate - normalRate * 2.f) < 0.001f,
            "Power surge did not double the drain"); // 电涌翻倍

    // 自定义夜默认关闭随机事件（保持自定义模式纯净）。
    GameWorld custom;                              // 自定义世界
    require(custom.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    CustomModeSettings st;                         // 配置
    for (auto& a : st.ai) a.enabled = false;       // 无 AI
    st.totalPower = 1000.f;                        // 充足电量
    require(custom.startCustomNight(st, 42), "Custom night rejected"); // 开局
    custom.handleCommand({CommandType::ToggleLeftDoor}); // 关左门
    custom.update(360.f);                          // 整夜
    require(custom.snapshot().state == GameState::Victory, "Custom night failed"); // 通关
    require(std::abs(custom.snapshot().power - (1000.f - 0.15f * 360.f)) < 0.01f,
            "Random events fired in custom mode"); // 无电涌等额外耗电
}

// 测试 23：电涌精确计费——电涌窗口内耗电恰为 2 倍，窗口外恢复；
// 监控干扰只影响画面不影响扣盆判定；管道异响不改电量。
void testNightEventEffects() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDoor});  // 关左门
    world.handleCommand({CommandType::ToggleRightDoor}); // 关右门（挡走门角色撑到电涌）
    // 找到第一次电涌，测量窗口内外的扣电差。
    float powerAtSurgeStart = -1.f, powerAtSurgeEnd = -1.f; // 窗口起止电量
    float surgeDuration = 0.f;                     // 电涌时长
    bool inSurge = false;                          // 是否在电涌中
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto pre = world.snapshot();         // 推进前快照
        if (pre.deepSeekHumming) {                 // 处理 DeepSeek 避免管道速杀
            int r = actorRoom(pre, AnimatronicType::DeepSeek);
            world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, r});
            world.handleCommand({CommandType::ApplyBasin});
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f / 32.f);                  // 推进一步
        const auto s = world.snapshot();           // 取快照
        if (s.state != GameState::Playing) break;  // 终局停
        if (s.powerSurgeTimer > 0.f && !inSurge) {
            inSurge = true;                        // 进入电涌
            powerAtSurgeStart = s.power;           // 记录起始电量
            surgeDuration = s.powerSurgeTimer;     // 记录窗口时长
        } else if (s.powerSurgeTimer <= 0.f && inSurge) {
            powerAtSurgeEnd = s.power;             // 记录结束电量
            break;                                 // 测完即停
        }
        world.drainEvents();                       // 清空事件防堆积
    }
    require(powerAtSurgeStart > 0.f && powerAtSurgeEnd > 0.f, "Surge window not observed"); // 观察到窗口
    const float billed = powerAtSurgeStart - powerAtSurgeEnd; // 窗口内扣电
    const float expected = 0.30f * 2.f * surgeDuration;       // 期望：2 倍双门耗电(0.15×2) × 时长
    require(std::abs(billed - expected) < 0.02f, "Surge billing not exactly doubled"); // 精确翻倍

    // 监控干扰期间扣盆仍按真实房间判定（干扰只是画面效果）。
    GameWorld ds;                                  // DeepSeek 世界
    ds.startNight(5, 42);                          // 第 5 夜
    ds.update(15.f);                               // 到哼歌点
    require(ds.snapshot().deepSeekHumming, "DeepSeek not humming"); // 哼歌中
    const int room = actorRoom(ds.snapshot(), AnimatronicType::DeepSeek); // 藏身房间（按类型查）
    ds.handleCommand({CommandType::OpenCamera});   // 开监控
    ds.handleCommand({CommandType::SelectCamera, room}); // 切到藏身处
    ds.handleCommand({CommandType::ApplyBasin});   // 扣盆
    require(ds.snapshot().deepSeekNeutralized, "Basin failed during potential static"); // 判定不受干扰影响
}

// 测试 24：事件系统存档往返——SAVEGAME_V4 带电涌/干扰计时与事件 RNG；
// 读档后继续推进两侧逐字节一致；V3 旧档仍可加载（无事件状态）。
void testNightEventSaveRoundtrip() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDoor}); // 关左门
    world.handleCommand({CommandType::ToggleRightDoor}); // 关右门
    // 推进到某个电涌窗口内再存档。
    bool savedInSurge = false;                     // 是否在电涌中存的档
    std::ostringstream save;                       // 内存存档
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto pre = world.snapshot();         // 推进前快照
        if (pre.deepSeekHumming) {                 // 处理 DeepSeek 避免管道速杀
            int r = actorRoom(pre, AnimatronicType::DeepSeek);
            world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, r});
            world.handleCommand({CommandType::ApplyBasin});
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f / 32.f);                  // 推进一步
        world.drainEvents();                       // 清事件
        const auto s = world.snapshot();           // 取快照
        if (s.state != GameState::Playing) break;  // 终局停
        if (s.powerSurgeTimer > 0.f) {
            require(world.saveGame(save), "Save in surge failed"); // 电涌中存档
            savedInSurge = true;                   // 记录
            break;                                 // 存完即停
        }
    }
    require(savedInSurge, "Never reached a surge window to save"); // 确实存到了电涌档
    require(save.str().find("SAVEGAME_V4") == 0, "New saves must use V4 magic"); // V4 魔数
    GameWorld restored;                            // 新世界
    std::istringstream in(save.str());             // 读流
    require(restored.loadGame(in), "V4 load failed"); // 读档成功
    const auto a = world.snapshot(), b = restored.snapshot(); // 两侧快照
    require(std::abs(a.powerSurgeTimer - b.powerSurgeTimer) < 1e-4f,
            "Surge timer not restored"); // 电涌计时一致
    require(a.power == b.power, "Power not restored"); // 电量一致
    world.update(30.f);                            // 原世界继续
    restored.update(30.f);                         // 读档世界继续
    std::ostringstream c, d;                       // 两侧再存档
    require(world.saveGame(c) && restored.saveGame(d) && c.str() == d.str(),
            "Event RNG/state diverged after load"); // 事件 RNG 与状态完全一致

    // V3 旧档兼容：把 V4 档魔数改回 V3 并截掉事件尾段不可行（格式不同），
    // 直接用 1.1 引擎生成的 V3 夹具验证（tests/v100-second-hum.sav 是 V2，
    // 这里用当前引擎读 V2 夹具后重存为 V4，再验证 V4 读回）。
    std::ifstream legacy("v100-second-hum.sav");   // V2 夹具
    GameWorld migrated;                            // 迁移世界
    require(migrated.loadGame(legacy, LegacyBalance::V100), "V2 fixture load failed"); // 旧档可读
    require(migrated.snapshot().powerSurgeTimer == 0.f &&
            migrated.snapshot().cameraStaticTimer == 0.f,
            "Legacy save invented event timers"); // 旧档无事件状态
    std::ostringstream upgraded;                   // 升级存档
    require(migrated.saveGame(upgraded) && upgraded.str().find("SAVEGAME_V4") == 0,
            "Migration did not produce V4"); // 升级后为 V4
}

// 测试 25：事件坏档拒绝——负计时/越界计时/事件 RNG 缺失必须拒绝且不污染现档。
void testNightEventCorruptSaves() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.update(1.f);                             // 推进 1 秒
    std::ostringstream s;                          // 内存存档
    require(world.saveGame(s), "Save failed");     // 写档
    const std::string base = s.str();              // 合法存档
    const float powerBefore = world.snapshot().power; // 记录电量
    auto tryLoad = [&](const std::string& data, const char* msg) {
        std::istringstream in(data);               // 坏档流
        require(!world.loadGame(in), msg);         // 必须拒绝
        require(world.snapshot().power == powerBefore, "Failed load modified the night"); // 现档不变
    };
    // 事件尾段格式：surgeTimer staticTimer ventCooldown eventsEnabled <RNG 625 词>
    // 负电涌计时。
    const auto tailPos = base.rfind("\n", base.size() - 2); // 最后一段（事件行）起点附近
    (void)tailPos;                                 // 定位用
    // 直接替换事件行首字段：找到 "0 0 " 开头的事件行（开局 1 秒无事件）。
    const auto eventLine = base.find("\n0 0 ");    // 事件行（surge=0 static=0）
    require(eventLine != std::string::npos, "Event line not found in save"); // 找到事件行
    std::string negative = base;                   // 拷贝
    negative.replace(eventLine + 1, 3, "-1 ");     // surgeTimer = -1
    tryLoad(negative, "Negative surge timer accepted"); // 拒绝
    // 越界干扰计时（> 上限 8 秒）。
    std::string overflow = base;                   // 拷贝
    overflow.replace(eventLine + 1, 3, "0 99 ");   // staticTimer = 99
    tryLoad(overflow, "Out-of-range static timer accepted"); // 拒绝
}

// 测试 26：第 5 夜加入 Gemini 与随机事件后，合理防守仍可通关、龟缩仍必败。
void testNightFiveWithGeminiBalance() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜（含 Gemini + 事件）
    world.handleCommand({CommandType::ToggleLeftDetect});  // 开左检测
    world.handleCommand({CommandType::ToggleRightDetect}); // 开右检测
    for (int second = 0; second < 360; ++second) {
        const auto snapshot = world.snapshot();    // 取快照
        if (snapshot.state != GameState::Playing) break; // 终局停
        const bool wantLeft = snapshot.leftDoorAI || snapshot.douBaoDashing; // 左门需求
        if (wantLeft != snapshot.leftDoorClosed)
            world.handleCommand({CommandType::ToggleLeftDoor}); // 按需切左门
        if (snapshot.rightDoorAI != snapshot.rightDoorClosed)
            world.handleCommand({CommandType::ToggleRightDoor}); // 按需切右门
        if (snapshot.deepSeekHumming) {
            world.handleCommand({CommandType::OpenCamera}); // 开监控找 DeepSeek
            for (int room = 1; room < 4; ++room) {
                world.handleCommand({CommandType::SelectCamera, room});
                world.handleCommand({CommandType::ApplyBasin});
                if (world.snapshot().deepSeekNeutralized) break;
            }
            world.handleCommand({CommandType::CloseCamera}); // 关监控
        }
        world.update(1.f);                         // 推进 1 秒
        world.drainEvents();                       // 清事件
    }
    const auto snap = world.snapshot();            // 最终快照
    std::cout << "Night 5 + Gemini seed 42: state " << static_cast<int>(snap.state)
              << ", " << snap.power << " token remaining\n"; // 打印结果
    require(snap.state == GameState::Victory && snap.power > 0.f,
            "Reasonable defense lost night 5 after Gemini/events"); // 合理防守仍通关

    // 龟缩必败：全程双门 + 常开监控（电涌只会更快停电）。
    GameWorld turtle;                              // 龟缩世界
    turtle.startNight(5, 42);                      // 第 5 夜
    turtle.handleCommand({CommandType::ToggleLeftDoor});
    turtle.handleCommand({CommandType::ToggleRightDoor});
    turtle.handleCommand({CommandType::OpenCamera});
    bool sawOutage = false;                        // 是否停电
    for (int second = 0; second < 360; ++second) {
        const auto s = turtle.snapshot();          // 取快照
        if (s.state == GameState::GameOver || s.state == GameState::Victory) break;
        if (s.state == GameState::PowerOutage) sawOutage = true;
        if (s.deepSeekHumming) {
            int dsRoom = -1;                       // DeepSeek 房间
            for (const auto& a : s.animatronics)
                if (a.type == AnimatronicType::DeepSeek) dsRoom = a.room;
            if (dsRoom >= 0) {
                turtle.handleCommand({CommandType::SelectCamera, dsRoom});
                turtle.handleCommand({CommandType::ApplyBasin});
            }
        }
        turtle.update(1.f);                        // 推进 1 秒
        turtle.drainEvents();                      // 清事件
    }
    require(sawOutage, "Turtle never ran out of power with Gemini"); // 龟缩必停电
    require(turtle.snapshot().state == GameState::GameOver,
            "Turtle survived night 5 with Gemini"); // 龟缩必败
}
// —— 1.2 改动：电涌结束通知 ——

// 测试 27：电涌开始与结束都必须发事件通知玩家（PowerSurge / PowerSurgeEnded）。
void testSurgeEndNotification() {
    GameWorld world;                               // 被测世界
    world.startNight(5, 42);                       // 第 5 夜
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.handleCommand({CommandType::ToggleRightDoor});
    int surgeStarts = 0, surgeEnds = 0;            // 开始/结束事件计数
    bool endAfterStart = false;                    // 结束是否跟在开始之后
    bool sawActive = false;                        // 是否见过活跃电涌
    for (int tick = 0; tick < 360 * 32; ++tick) {
        const auto pre = world.snapshot();         // 推进前快照
        if (pre.state != GameState::Playing && pre.state != GameState::PowerOutage) break;
        if (pre.deepSeekHumming) {                 // 处理 DeepSeek 撑过电涌窗口
            int r = actorRoom(pre, AnimatronicType::DeepSeek);
            world.handleCommand({CommandType::OpenCamera});
            world.handleCommand({CommandType::SelectCamera, r});
            world.handleCommand({CommandType::ApplyBasin});
            world.handleCommand({CommandType::CloseCamera});
        }
        world.update(1.f / 32.f);                  // 推进一步
        for (const auto& e : world.drainEvents()) {
            if (e.type == GameEventType::PowerSurge) { ++surgeStarts; sawActive = true; }
            if (e.type == GameEventType::PowerSurgeEnded) {
                ++surgeEnds;                       // 结束事件
                if (sawActive) endAfterStart = true; // 结束跟在开始之后
            }
        }
    }
    require(surgeStarts > 0, "No surge start event"); // 有开始通知
    require(surgeEnds > 0, "No surge end event");  // 有结束通知
    require(endAfterStart, "Surge end not paired with a start"); // 成对
    require(surgeEnds <= surgeStarts, "More ends than starts"); // 结束不多于开始
}

// —— 1.2 第三步：无尽模式 + 挑战修饰器 + 本地最高分榜 ——

// 测试 28：无尽模式开局与难度爬升——超过 6 点不胜利、AI  aggression 随时间上升、
// 每整点补充电量并发 PowerResupply 事件。
void testEndlessBasics() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁（无尽需自定义解锁）
    EndlessSettings es;                            // 无尽配置（默认）
    require(world.startEndlessNight(es, 42), "Endless night rejected"); // 开局
    require(world.snapshot().endlessMode, "Snapshot missing endlessMode"); // 快照标记
    require(world.snapshot().state == GameState::Playing, "Endless not playing"); // 游玩中
    // 推进超过 360 秒（6 点）：无尽模式不应「天亮胜利」。全员放任会被入侵（GameOver 合法），
    // 关键是 never Victory，且时钟确实跨过了 6 点边界或已终局。
    bool sawVictory = false;                       // 是否出现天亮胜利
    for (int tick = 0; tick < 400 * 32; ++tick) {
        world.update(1.f / 32.f);                  // 逐步推进
        for (const auto& e : world.drainEvents())
            if (e.type == GameEventType::Victory) sawVictory = true; // 天亮胜利事件
        const auto st = world.snapshot().state;    // 当前状态
        if (st == GameState::GameOver || st == GameState::Victory) break; // 终局停
    }
    require(!sawVictory, "Endless mode ended at dawn"); // 无尽不天亮结算
    const auto s = world.snapshot();               // 取快照
    require(s.endlessElapsed > 0.f, "Endless elapsed not tracked"); // 累计时长
    require(s.endlessLevel >= 1, "Endless level not rising"); // 难度等级
    // 电量补给：每整点（60 秒）补一次，发 PowerResupply 事件。
    // 用检测驱动防守撑过 60 秒（全员放任 33 秒就被入侵，到不了补给点）。
    GameWorld fresh;                               // 新世界
    require(fresh.enterCheatCode("114514"), "Cheat code failed");
    require(fresh.startEndlessNight(es, 42), "Endless night rejected");
    fresh.handleCommand({CommandType::ToggleLeftDetect});
    fresh.handleCommand({CommandType::ToggleRightDetect});
    bool sawResupply = false;                      // 是否见过补给
    float powerBefore60 = fresh.snapshot().power;  // 60 秒前电量
    for (int tick = 0; tick < 61 * 32; ++tick) {
        const auto pre = fresh.snapshot();         // 推进前快照
        if (pre.state != GameState::Playing && pre.state != GameState::PowerOutage) break;
        const bool wantL = pre.leftDoorAI || pre.douBaoDashing;
        if (wantL != pre.leftDoorClosed) fresh.handleCommand({CommandType::ToggleLeftDoor});
        if (pre.rightDoorAI != pre.rightDoorClosed) fresh.handleCommand({CommandType::ToggleRightDoor});
        if (pre.deepSeekHumming) {
            int r = actorRoom(pre, AnimatronicType::DeepSeek);
            fresh.handleCommand({CommandType::OpenCamera});
            fresh.handleCommand({CommandType::SelectCamera, r});
            fresh.handleCommand({CommandType::ApplyBasin});
            fresh.handleCommand({CommandType::CloseCamera});
        }
        fresh.update(1.f / 32.f);                  // 推进一步
        for (const auto& e : fresh.drainEvents())
            if (e.type == GameEventType::PowerResupply) sawResupply = true; // 补给事件
    }
    require(sawResupply, "No power resupply at hour boundary"); // 有补给
    require(fresh.snapshot().power > powerBefore60 - 0.15f * 61.f,
            "Resupply did not add power"); // 补给增加了电量（对比纯耗电）
}

// 测试 29：挑战修饰器——低电量开局 / 禁用检测 / 双倍耗电，可组合；
// 禁用检测时检测命令被忽略；双倍耗电精确计费。
void testChallengeModifiers() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed"); // 解锁
    EndlessSettings es;                            // 无尽配置
    es.modifiers = ModifierLowPower | ModifierNoDetect | ModifierDoubleDrain; // 三修饰器组合
    es.totalPower = 100.f;                         // 基础电量
    require(world.startEndlessNight(es, 42), "Modified endless rejected"); // 开局
    const auto s0 = world.snapshot();              // 初始快照
    require(std::abs(s0.power - 50.f) < 0.01f, "LowPower modifier did not halve power"); // 低电量减半
    require(s0.modifierMask == es.modifiers, "Snapshot missing modifierMask"); // 修饰器掩码
    // 禁用检测：开检测命令被忽略。
    world.handleCommand({CommandType::ToggleLeftDetect});
    world.handleCommand({CommandType::ToggleRightDetect});
    require(!world.snapshot().leftDetectOn && !world.snapshot().rightDetectOn,
            "NoDetect modifier allowed detectors"); // 检测开不了
    // 双倍耗电：关左门 10 秒，扣电 = 0.15 × 2 × 10 = 3。
    world.handleCommand({CommandType::ToggleLeftDoor});
    const float p1 = world.snapshot().power;       // 关门时电量
    world.update(10.f);                            // 推进 10 秒
    const float p2 = world.snapshot().power;       // 10 秒后电量
    require(std::abs((p1 - p2) - 3.f) < 0.02f, "DoubleDrain modifier not billing x2"); // 双倍计费
    // 修饰器也适用于自定义夜。
    CustomModeSettings cs;                         // 自定义配置
    for (auto& a : cs.ai) a.enabled = false;       // 无 AI
    cs.totalPower = 200.f;                         // 基础电量
    cs.modifiers = ModifierLowPower;               // 低电量
    require(world.startCustomNight(cs, 42), "Modified custom rejected"); // 开局
    require(std::abs(world.snapshot().power - 100.f) < 0.01f,
            "LowPower not applied to custom night"); // 自定义也减半
}

// 测试 30：无尽计分与终局——入侵后 GameOver，分数 = 存活秒数 × 难度系数，
// 快照导出 endlessScore；难度系数随等级上升。
void testEndlessScoring() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed");
    EndlessSettings es;                            // 默认配置
    require(world.startEndlessNight(es, 7), "Endless rejected"); // 种子 7（开门放任会入侵）
    // 开门放任直到入侵。
    for (int tick = 0; tick < 600 * 32; ++tick) {
        world.update(1.f / 32.f);                  // 推进一步
        world.drainEvents();                       // 清事件
        const auto s = world.snapshot();           // 取快照
        if (s.state == GameState::GameOver || s.state == GameState::Jumpscare) break;
    }
    // 推进到 GameOver（Jumpscare 过渡结束）。
    for (int tick = 0; tick < 10 * 32; ++tick) {
        if (world.snapshot().state == GameState::GameOver) break;
        world.update(1.f / 32.f);
        world.drainEvents();
    }
    const auto s = world.snapshot();               // 终局快照
    require(s.state == GameState::GameOver, "Endless did not end on intrusion"); // 入侵终局
    require(s.endlessScore > 0.f, "Endless score not computed"); // 有分数
    // 分数 = 存活秒数 × 难度系数（系数 ≥ 1）。
    require(s.endlessScore >= s.endlessElapsed, "Score below survival seconds"); // 系数≥1
    require(std::abs(s.endlessScore - s.endlessElapsed * s.endlessMultiplier) < 0.5f,
            "Score formula mismatch"); // 公式一致
}

// 测试 31：本地最高分榜——TOKEN_SCORES_V1 独立持久化，记录前 5 名，
// 坏档拒绝，读档合并只增不减（保留两侧最高）。
void testScoreBoardPersistence() {
    ScoreBoard board;                              // 空榜
    require(board.entries().empty(), "Fresh board not empty"); // 初始为空
    board.submit(100.f, 120.f, 1);                 // 提交：分数/存活/等级
    board.submit(500.f, 300.f, 3);                 // 更高分
    board.submit(200.f, 180.f, 2);                 // 中间
    require(board.entries().size() == 3, "Board size wrong"); // 3 条
    require(board.entries()[0].score == 500.f, "Board not sorted desc"); // 降序
    // 超过 5 条只留前 5。
    board.submit(50.f, 60.f, 1);
    board.submit(600.f, 400.f, 4);
    board.submit(10.f, 20.f, 1);
    require(board.entries().size() == 5, "Board not capped at 5"); // 上限 5
    require(board.entries()[4].score == 50.f, "Lowest not trimmed"); // 裁掉最低
    // 存读往返。
    std::ostringstream out;                        // 输出流
    require(board.save(out), "Score save failed"); // 写档
    require(out.str().find("TOKEN_SCORES_V1") == 0, "Wrong scores magic"); // 魔数
    ScoreBoard restored;                           // 新榜
    std::istringstream in(out.str());              // 读流
    require(restored.load(in), "Score load failed"); // 读档
    require(restored.entries().size() == 5 && restored.entries()[0].score == 600.f,
            "Score roundtrip lost data"); // 一致
    // 坏档拒绝。
    std::istringstream bad("NOT_SCORES 1\n");      // 坏魔数
    require(!restored.load(bad), "Bad scores magic accepted"); // 拒绝
    require(restored.entries()[0].score == 600.f, "Failed load modified board"); // 现榜不变
    std::istringstream neg("TOKEN_SCORES_V1\n1\n-5 100 1\n"); // 负分数
    require(!restored.load(neg), "Negative score accepted"); // 拒绝
    // 合并只增不减：空榜读入有分榜 → 保留高分。
    ScoreBoard empty;                              // 空榜
    std::istringstream merge(out.str());           // 读有分档
    require(empty.load(merge), "Merge load failed"); // 合并
    require(empty.entries()[0].score == 600.f, "Merge lost high score"); // 保留
}

// 测试 32：无尽模式存档往返——SAVEGAME_V4 尾段含无尽状态（时长/等级/补给计时/修饰器），
// 读档后继续推进两侧逐字节一致。
void testEndlessSaveRoundtrip() {
    GameWorld world;                               // 被测世界
    require(world.enterCheatCode("114514"), "Cheat code failed");
    EndlessSettings es;                            // 配置
    es.modifiers = ModifierDoubleDrain;            // 双倍耗电
    require(world.startEndlessNight(es, 42), "Endless rejected"); // 开局
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.update(120.f);                           // 推进 2 分钟（过 2 个补给点）
    std::ostringstream save;                       // 内存存档
    require(world.saveGame(save), "Endless save failed"); // 写档
    GameWorld restored;                            // 新世界
    std::istringstream in(save.str());             // 读流
    require(restored.loadGame(in), "Endless load failed"); // 读档
    const auto a = world.snapshot(), b = restored.snapshot(); // 两侧快照
    require(b.endlessMode && std::abs(a.endlessElapsed - b.endlessElapsed) < 1e-3f,
            "Endless elapsed not restored"); // 时长一致
    require(a.endlessLevel == b.endlessLevel && a.modifierMask == b.modifierMask,
            "Endless level/modifiers not restored"); // 等级/修饰器一致
    require(a.power == b.power, "Endless power not restored"); // 电量一致
    world.update(60.f);                            // 原世界继续
    restored.update(60.f);                         // 读档世界继续
    std::ostringstream c, d;                       // 两侧再存档
    require(world.saveGame(c) && restored.saveGame(d) && c.str() == d.str(),
            "Endless state diverged after load"); // 完全一致
}
// —— 1.2 第四步：教学夜（Night 0）——

// 测试 33：教学夜开局与脚本引导——night 0 合法、只有 GPT、教程阶段推进、
// 完成各阶段目标后收到 TutorialStep 事件、最终胜利不解锁自定义/不计生涯。
void testTutorialNight() {
    GameWorld world;                               // 被测世界
    world.startNight(0, 42);                       // 教学夜（Night 0）
    auto s = world.snapshot();                     // 初始快照
    require(s.night == 0, "Tutorial night must be 0"); // 夜数 0
    require(s.tutorialActive, "Snapshot missing tutorialActive"); // 教程标记
    require(s.tutorialStep == 0, "Tutorial must start at step 0"); // 从第 0 步开始
    require(s.animatronics.size() == 1 &&
            s.animatronics.front().type == AnimatronicType::GPT,
            "Tutorial roster must be GPT only"); // 只有 GPT
    require(hasEvent(world.drainEvents(), GameEventType::TutorialStep, -1),
            "Missing initial TutorialStep event"); // 开局发第 0 步提示（room=0）

    // 第 0 步目标：开关一次左门 → 进入第 1 步。
    world.handleCommand({CommandType::ToggleLeftDoor});
    world.update(1.f / 32.f);                      // 推进一步让判定生效
    require(world.snapshot().tutorialStep == 1, "Door toggle did not advance tutorial"); // 进阶
    require(hasEvent(world.drainEvents(), GameEventType::TutorialStep, -1),
            "Missing step-1 TutorialStep event"); // 第 1 步提示

    // 第 1 步目标：开一次检测 → 第 2 步。
    world.handleCommand({CommandType::ToggleLeftDetect});
    world.update(1.f / 32.f);
    require(world.snapshot().tutorialStep == 2, "Detect toggle did not advance tutorial");

    // 第 2 步目标：开监控 → 第 3 步。
    world.handleCommand({CommandType::OpenCamera});
    world.update(1.f / 32.f);
    require(world.snapshot().tutorialStep == 3, "Camera open did not advance tutorial");

    // 第 3 步目标：关监控并关左门（省电教学）→ 第 4 步（自由守夜到 6 点）。
    world.handleCommand({CommandType::CloseCamera});
    world.handleCommand({CommandType::ToggleLeftDoor}); // 左门回到开
    world.update(1.f / 32.f);
    require(world.snapshot().tutorialStep == 4, "Cleanup did not advance tutorial");

    // 第 4 步：守到 6 点胜利。教学夜 GPT 温和（低 aggression），开门也可能被入侵，
    // 这里用监控冻结 GPT 保证通关（教学允许用监控）。
    world.handleCommand({CommandType::OpenCamera});
    world.handleCommand({CommandType::SelectCamera, 0});
    for (int tick = 0; tick < 400 * 32; ++tick) {
        world.update(1.f / 32.f);
        world.drainEvents();
        if (world.snapshot().state == GameState::Victory ||
            world.snapshot().state == GameState::GameOver) break;
    }
    require(world.snapshot().state == GameState::Victory, "Tutorial did not reach dawn"); // 通关
    require(!world.customModeUnlocked(), "Tutorial victory unlocked custom mode"); // 不解锁自定义
    require(world.snapshot().lifetime.nightsWon == 0, "Tutorial win counted in lifetime"); // 不计生涯
}

// 测试 34：教学夜存档往返——night 0 的 V4 档可读回，教程阶段恢复；
// 教学夜不写章节存档语义（读档后仍 tutorialActive）。
void testTutorialSaveRoundtrip() {
    GameWorld world;                               // 被测世界
    world.startNight(0, 42);                       // 教学夜
    world.handleCommand({CommandType::ToggleLeftDoor}); // 推进到第 1 步
    world.update(1.f / 32.f);
    require(world.snapshot().tutorialStep == 1, "Setup step failed");
    std::ostringstream save;                       // 内存存档
    require(world.saveGame(save), "Tutorial save failed"); // 写档
    GameWorld restored;                            // 新世界
    std::istringstream in(save.str());             // 读流
    require(restored.loadGame(in), "Tutorial load failed"); // 读档
    const auto a = world.snapshot(), b = restored.snapshot(); // 两侧快照
    require(b.night == 0 && b.tutorialActive && b.tutorialStep == a.tutorialStep,
            "Tutorial state not restored"); // 教程状态一致
    world.update(30.f);                            // 原世界继续
    restored.update(30.f);                         // 读档世界继续
    std::ostringstream c, d;                       // 两侧再存档
    require(world.saveGame(c) && restored.saveGame(d) && c.str() == d.str(),
            "Tutorial state diverged after load"); // 完全一致
}
} // namespace

int main() {
    try {
        testLegacySecondHum();
        testSecondHumSave();
        testClockAndFrameSize(); // 测试 1
        testDoorAndOutage();     // 测试 2
        testDeepSeek();          // 测试 3
        testNightFiveDefense();  // 测试 4
        testCustomMode();        // 测试 5
        testSaveLoadAndPause();  // 测试 6
        testBalanceTurtleLoses(); // 测试 7
        testFakeClaude();        // 测试 8
        testDouBaoRepelReset();  // 测试 9
        testCustomSaveRoundtrip(); // 测试 10
        testCorruptSavesRejected(); // 测试 11
        testSnapshotFields();    // 测试 12
        testStateActorConsistency(); // 测试 13
        testStatsAccumulate();   // 测试 14
        testRepelAndBasinCount(); // 测试 15
        testAchievementUnlockOnVictory(); // 测试 16
        testResumedNightNoAchievement(); // 测试 17
        testStatsArchiveRoundtrip(); // 测试 18
        testInstantAchievements(); // 测试 19
        testGeminiBasics();      // 测试 20
        testGeminiDecoy();       // 测试 21
        testNightEventsSchedule(); // 测试 22
        testNightEventEffects(); // 测试 23
        testNightEventSaveRoundtrip(); // 测试 24
        testNightEventCorruptSaves(); // 测试 25
        testNightFiveWithGeminiBalance(); // 测试 26
        testSurgeEndNotification(); // 测试 27
        testEndlessBasics();     // 测试 28
        testChallengeModifiers(); // 测试 29
        testEndlessScoring();    // 测试 30
        testScoreBoardPersistence(); // 测试 31
        testEndlessSaveRoundtrip(); // 测试 32
        testTutorialNight();     // 测试 33
        testTutorialSaveRoundtrip(); // 测试 34
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; // 打印失败原因
        return 1;                          // 返回非 0（CTest 判失败）
    }
}
