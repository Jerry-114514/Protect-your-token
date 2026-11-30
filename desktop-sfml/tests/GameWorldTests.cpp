#include "GameWorld.h"
// 引入游戏世界（被测对象）
#include <sstream>
// 引入字符串流（模拟存档读写）

#include <cmath>
// 引入 std::abs
#include <iostream>
// 引入 std::cout / std::cerr
#include <limits>
// 引入 std::numeric_limits（拿 NaN / inf 等特殊值）
#include <stdexcept>
// 引入 std::runtime_error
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

    // 全开防御设备 → 快速停电；停电后仍会因入侵而失败。
    world.startNight(1, 42);                       // 重新开局
    world.handleCommand({CommandType::ToggleLeftDoor});   // 关左门
    world.handleCommand({CommandType::ToggleRightDoor});  // 关右门
    world.handleCommand({CommandType::ToggleLeftDetect}); // 开左检测
    world.handleCommand({CommandType::ToggleRightDetect});// 开右检测
    world.handleCommand({CommandType::OpenCamera});       // 开摄像头
    world.handleCommand({CommandType::SelectCamera, 0});  // 切房间 0
    world.update(280.f);                           // 推进直到停电
    const auto outage = world.snapshot();          // 取快照
    require(outage.state == GameState::PowerOutage, "Expected outage"); // 停电
    require(!outage.leftDoorClosed && !outage.rightDoorClosed &&
            !outage.leftDetectOn && !outage.rightDetectOn &&
            !outage.cameraOpen, "Outage left defenses active"); // 防御全关
    require(hasEvent(world.drainEvents(), GameEventType::PowerOut), "Missing outage event"); // 有停电事件
    world.handleCommand({CommandType::OpenCamera}); // 停电后命令被忽略
    require(!world.snapshot().cameraOpen, "Unpowered camera reopened"); // 摄像头开不了
    world.update(8.f);                             // 再推进 8 秒
    require(world.snapshot().state == GameState::PowerOutage, "Outage caused automatic defeat"); // 停电本身不直接失败
    world.update(180.f);                           // 继续推进到 GPT 入侵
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
    const int room = world.snapshot().animatronics.back().room; // DeepSeek 藏身房间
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
void testCustomInitialization() {
    CustomModeSettings settings;
    for (auto& actor : settings.ai) actor.enabled = false;
    settings.ai[0].enabled = true;
    GameWorld world;
    world.enterCheatCode("114514");
    require(world.startCustomNight(settings, 73), "Custom start failed");
    AnimatronicAI expected;
    expected.seed(73);
    expected.reset(settings);
    std::ostringstream game, direct;
    world.saveGame(game);
    direct.precision(17);
    expected.saveState(direct);
    // The RNG is the last serialized line. A redundant story reset consumes it.
    const auto rngLine = [](std::string data) {
        data.erase(data.find_last_not_of(" \r\n")+1);
        return data.substr(data.find_last_of('\n')+1);
    };
    require(rngLine(game.str()) == rngLine(direct.str()), "Custom start consumed story RNG");
}
} // namespace

int main() {
    try {
        testClockAndFrameSize(); // 测试 1
        testDoorAndOutage();     // 测试 2
        testDeepSeek();          // 测试 3
        testNightFiveDefense();  // 测试 4
        testCustomInitialization();
        testCustomMode();        // 测试 5
        testSaveLoadAndPause();  // 测试 6
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n'; // 打印失败原因
        return 1;                          // 返回非 0（CTest 判失败）
    }
}
