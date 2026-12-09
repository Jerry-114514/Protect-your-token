#include "GameWorld.h"
// 引入本类声明
#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）

#include <algorithm>
// 引入 std::min / std::max / std::find_if
#include <cmath>
// 引入 std::isfinite
#include <istream>
// 引入 std::istream
#include <ostream>
// 引入 std::ostream
#include <iomanip>
#include <locale>
#include <sstream>
#include <utility>
// 引入 std::setprecision（存档时保证浮点精度）

// 开局公共复位：时钟、防御设备、摄像头、事件队列与顶层状态。
// 电力与 AI 阵容由调用方按故事/自定义模式分别设置，避免无谓的重复重置。
void GameWorld::beginNight() {
    nightElapsed_ = 0.f;                        // 本夜秒数清零
    pendingTime_ = 0.0;                         // 待推进时间清零
    currentHour_ = 0;                           // 从 12AM 开始
    leftDoorClosed_ = false;                    // 左门开
    rightDoorClosed_ = false;                   // 右门开
    leftDetectOn_ = false;                      // 左检测关
    rightDetectOn_ = false;                     // 右检测关
    jumpscareTimer_ = 0.f;                      // Jumpscare 计时清零
    paused_ = false;                            // 开局不暂停
    dsWasHumming_ = false;                      // DeepSeek 哼歌标记复位
    dsWasCrawling_ = false;                     // DeepSeek 爬行标记复位
    state_ = GameState::Playing;                // 立即进入游玩状态
    cameras_.reset();                           // 摄像头复位
    events_.clear();                            // 事件队列清空
    nightStats_ = NightStats{};                 // 本夜统计清零（完整开局 → statsValid=true）
    endless_.deactivate();                      // 无尽状态默认关闭（由 startEndlessNight 激活）
    modifiers_ = 0;                             // 修饰器默认无（由开局函数设置）
    tutorial_.deactivate();                     // 教学状态默认关闭（由 startNight(0) 激活）
}

// 应用挑战修饰器（1.2 第三步）：低电量减半。禁用检测在 handleCommand 拦截；
// 双倍耗电走独立的修饰器倍率通道（与电涌倍率相乘，可叠加）。
void GameWorld::applyModifiers(std::uint32_t mask) {
    modifiers_ = mask;                          // 记录本局修饰器
    if (mask & ModifierLowPower) {
        const float halved = power_.level() * 0.5f; // 当前电量减半
        power_.addPower(halved - power_.level());   // 调整到一半
    }
    power_.setModifierDrainFactor((mask & ModifierDoubleDrain) ? 2.0 : 1.0); // 双倍耗电倍率
}

// 故事模式开局：重置所有子系统到第 night 夜的初始状态。
// night == 0 为教学夜（1.2 第四步）：只有 GPT、低难度、脚本引导。
void GameWorld::startNight(int night) {
    customMode_ = false;                        // 不是自定义模式
    totalPower_ = 100.f;                        // 总电量 100
    night_ = std::max(0, std::min(night, 5));   // 夜数夹在 0..5（0 = 教学夜）
    beginNight();                               // 公共复位
    power_.reset();                             // 满电
    if (night_ == 0) {
        // 教学夜：只上 GPT，低 aggression，无随机事件，激活引导。
        CustomModeSettings roster;              // 教学阵容
        for (int i = 0; i < kAnimatronicCount; ++i) roster.ai[i].enabled = false;
        roster.ai[static_cast<int>(AnimatronicType::GPT)].enabled = true; // 只有 GPT
        ai_.reset(roster);                      // 创建 GPT
        ai_.setAggression(0.3f);                // 温和难度
        tutorial_.reset();                      // 激活教学引导
        eventsNight_.reset(nightSeed_, false);  // 教学夜无随机事件
        emit(GameEventType::TutorialStep, -1, 0); // 发第 0 步提示
    } else {
        ai_.reset(night_);                      // 按夜数创建玩偶（含分身彩蛋）
        eventsNight_.reset(nightSeed_, true, night_); // 故事模式启用随机夜间事件（第 1 夜豁免持续型）
    }
}

// 输入作弊码：只有 "114514" 能解锁自定义模式。
bool GameWorld::enterCheatCode(std::string_view code) {
    if (code != "114514") return false;         // 不是正确作弊码
    customUnlocked_ = true;                     // 解锁
    return true;                                // 成功
}

// 自定义模式开局（无种子）：需已解锁且配置合法。
bool GameWorld::startCustomNight(const CustomModeSettings& settings) {
    if (!customUnlocked_ || !settings.isValid()) return false; // 未解锁/非法 → 拒绝
    customMode_ = true;                  // 标记自定义模式
    night_ = 5;                          // 自定义夜固定按第 5 夜框架
    totalPower_ = settings.totalPower;   // 覆盖总电量
    beginNight();                        // 公共复位（不掷故事彩蛋、不重复重置 AI）
    power_.reset(settings);              // 覆盖电力配置
    ai_.reset(settings);                 // 按配置创建玩偶
    eventsNight_.reset(nightSeed_, false); // 自定义夜默认关闭随机事件（保持纯净可精确计费）
    applyModifiers(settings.modifiers);  // 应用挑战修饰器（1.2 第三步）
    return true;                         // 成功
}

// 无尽模式开局（1.2 第三步）：需自定义解锁；全员上场、难度随时间爬升、每整点补电。
bool GameWorld::startEndlessNight(const EndlessSettings& settings, std::uint32_t seed) {
    if (!customUnlocked_ || !settings.isValid()) return false; // 未解锁/非法 → 拒绝
    nightSeed_ = seed;                   // 记录种子
    customMode_ = false;                 // 无尽独立于故事/自定义标记
    night_ = 5;                          // 按第 5 夜框架（全员）
    totalPower_ = settings.totalPower;   // 基础电量
    beginNight();                        // 公共复位（会 deactivate endless，下面重新激活）
    power_.reset();                      // 先按普通满电复位
    power_.addPower(settings.totalPower - power_.level()); // 调整到配置电量
    CustomModeSettings roster;           // 全员上场配置
    for (int i = 0; i < kAnimatronicCount; ++i) roster.ai[i].enabled = true;
    roster.ai[static_cast<int>(AnimatronicType::FakeClaude)].enabled = false; // 分身不上（无尽用真身）
    ai_.seed(seed);                      // 固定种子
    ai_.reset(roster);                   // 创建全员
    endless_.reset(settings);            // 激活无尽状态
    ai_.setAggression(endless_.aggression()); // 初始难度
    eventsNight_.reset(seed, true, 5);   // 无尽启用随机事件（按第 5 夜规则）
    applyModifiers(settings.modifiers);  // 应用挑战修饰器
    return true;                         // 成功
}

// 最高分榜存读：转发给 ScoreBoard（独立 TOKEN_SCORES_V1 文件）。
bool GameWorld::saveScores(std::ostream& output) const { return scores_.save(output); }
bool GameWorld::loadScores(std::istream& input) { return scores_.load(input); }

// 自定义模式开局（带种子）：先固定随机种子再开局。
bool GameWorld::startCustomNight(const CustomModeSettings& settings, std::uint32_t seed) {
    if (!customUnlocked_ || !settings.isValid()) return false; // 未解锁/非法 → 拒绝
    nightSeed_ = seed;                   // 记录种子（事件 RNG 派生用）
    ai_.seed(seed);                      // 固定随机种子
    return startCustomNight(settings);   // 走无种子版本的逻辑
}

// 存档：写出解锁状态（格式 TOKEN_PROGRESS_V1 <0|1>）。
bool GameWorld::saveProgress(std::ostream& output) const {
    output << "TOKEN_PROGRESS_V1 ";       // 版本号
    saveutil::writeFields(output, customUnlocked_); // 解锁标记
    output << '\n';
    return static_cast<bool>(output);     // 流是否仍可用
}

// 读档：校验版本与取值，成功后合并解锁状态（只增不减）；异常在边界捕获转 bool。
bool GameWorld::loadProgress(std::istream& input) {
    try {
        std::string version;              // 版本字符串
        int unlocked = -1;                // 解锁标记
        saveutil::readFields(input, version, unlocked);
        if (version != "TOKEN_PROGRESS_V1" || (unlocked != 0 && unlocked != 1))
            throw SaveFormatError("进度档案版本/取值非法");
        customUnlocked_ = customUnlocked_ || unlocked == 1; // 解锁只增不减
        return true;                      // 成功
    } catch (const GameError&) {
        return false;                     // 公共边界：坏档拒绝
    }
}

// 带种子开局：先固定随机种子再按故事模式开局。
void GameWorld::startNight(int night, std::uint32_t seed) {
    nightSeed_ = seed;                    // 记录种子（事件 RNG 派生用）
    ai_.seed(seed);                       // 固定随机种子
    startNight(night);                    // 走无种子版本的逻辑
}

// 写入一条事件到队列（逻辑层 -> 表现层的唯一通道）。
void GameWorld::emit(GameEventType type, int animatronicId, int room) {
    GameEvent e;                          // 新建事件
    e.type = type;                        // 事件类型
    e.animatronicId = animatronicId;      // 相关玩偶 id
    e.room = room;                        // 相关房间/小时
    events_.push_back(e);                 // 压入队列
}

// 进入 Jumpscare 状态：设定过渡时长并发出入侵事件。
void GameWorld::triggerJumpscare(int animatronicId) {
    state_ = GameState::Jumpscare;        // 切到 Jumpscare
    jumpscareTimer_ = kJumpscareDuration; // 设过渡时长
    emit(GameEventType::JumpscareTriggered, animatronicId); // 发入侵事件
}

// 处理玩家命令：只有 Playing 状态才响应，其余状态一律忽略。
void GameWorld::handleCommand(const Command& cmd) {
    if (state_ != GameState::Playing || paused_) return; // 非游玩状态或暂停时不响应

    // 教学夜：命令应用前捕获前置快照，供阶段目标「命令前 vs 命令后」对比（1.2 第四步）。
    if (tutorial_.active()) tutorial_.captureBefore(snapshot());

    switch (cmd.type) {
    case CommandType::ToggleLeftDoor:
        leftDoorClosed_ = !leftDoorClosed_;  // 开关左门
        emit(GameEventType::DoorSound);      // 发开关门音效事件
        break;
    case CommandType::ToggleRightDoor:
        rightDoorClosed_ = !rightDoorClosed_; // 开关右门
        emit(GameEventType::DoorSound);       // 发开关门音效事件
        break;
    case CommandType::ToggleLeftDetect:
        if (modifiers_ & ModifierNoDetect) break; // 禁用检测修饰器：忽略命令（1.2 第三步）
        leftDetectOn_ = !leftDetectOn_;      // 开关左检测
        break;
    case CommandType::ToggleRightDetect:
        if (modifiers_ & ModifierNoDetect) break; // 禁用检测修饰器：忽略命令
        rightDetectOn_ = !rightDetectOn_;    // 开关右检测
        break;
    case CommandType::OpenCamera:
        cameras_.open();                     // 开摄像头
        emit(GameEventType::CameraNoise);    // 发摄像头音效事件
        break;
    case CommandType::CloseCamera:
        cameras_.close();                    // 关摄像头
        break;
    case CommandType::SelectCamera:
        cameras_.select(cmd.cameraId);       // 切换画面（越界自动忽略）
        break;
    case CommandType::ApplyBasin:
        // 扣铁盆：摄像头必须开启且正对 DeepSeek 藏身房间才成功。
        if (ai_.applyBasin(cameras_.isOpen() ? cameras_.current() : -1)) {
            emit(GameEventType::DeepSeekNeutralized, static_cast<int>(AnimatronicType::DeepSeek));
            // 成功则发「已扣盆」事件
            ++nightStats_.basinCount;            // 扣盆计数
            announceInstantAchievements();       // 即时成就判定（铁盆大师）
        }
        break;
    }
}

// 统计埋点：按逻辑步累加设备使用时长与分系统耗电归属。
// 只在 Playing 态调用（停电后设备全关、不再耗电，无需累计）。
void GameWorld::accumulateStats(float dt) {
    if (leftDoorClosed_)  nightStats_.doorClosedSeconds[0] += dt; // 左门关闭时长
    if (rightDoorClosed_) nightStats_.doorClosedSeconds[1] += dt; // 右门关闭时长
    if (leftDetectOn_)    nightStats_.detectOnSeconds[0] += dt;   // 左检测开启时长
    if (rightDetectOn_)   nightStats_.detectOnSeconds[1] += dt;   // 右检测开启时长
    if (cameras_.isOpen()) nightStats_.cameraOpenSeconds += dt;   // 监控开启时长
    if ((leftDetectOn_ && ai_.isAtDoor(Route::LeftDoor)) ||
        (rightDetectOn_ && ai_.isAtDoor(Route::RightDoor)))
        nightStats_.detectAlertSeconds += dt;                     // 检测报警时长
    double door = 0.0, detect = 0.0, camera = 0.0;                // 分系统速率
    power_.drainBreakdown(leftDoorClosed_, rightDoorClosed_,
                          leftDetectOn_, rightDetectOn_, cameras_.isOpen(),
                          door, detect, camera);                  // 取分系统耗电
    nightStats_.powerByDoor += static_cast<float>(door * dt);     // 门耗电归属
    nightStats_.powerByDetect += static_cast<float>(detect * dt); // 检测耗电归属
    nightStats_.powerByCamera += static_cast<float>(camera * dt); // 监控耗电归属
}

// 夜末结算：完整开局且有效的夜才合并生涯档案并判定夜末成就。
// 读档恢复的夜（statsValid=false）跳过 → 防 S/L 刷成就。
void GameWorld::settleNightStats() {
    if (!nightStats_.statsValid) return;           // 读档夜不计
    const auto snapshotNow = snapshot();           // 取当前快照（Victory 已置位）
    const auto unlocked = stats_.settleNight(nightStats_, snapshotNow); // 合并+判定
    for (auto id : unlocked)
        emit(GameEventType::AchievementUnlocked, -1, static_cast<int>(id)); // 逐个发事件
}

// 即时成就判定：扣盆/拦截计数变化时调用；新解锁发事件。
// 读档夜同样跳过（与夜末规则一致）。
void GameWorld::announceInstantAchievements() {
    if (!nightStats_.statsValid) return;           // 读档夜不计
    const auto snapshotNow = snapshot();           // 取当前快照
    const auto unlocked = stats_.checkInstant(nightStats_, snapshotNow); // 即时判定
    for (auto id : unlocked)
        emit(GameEventType::AchievementUnlocked, -1, static_cast<int>(id)); // 逐个发事件
}

// 生涯档案存读：转发给 StatsSystem（独立于 SAVEGAME_V3 与解锁进度）。
bool GameWorld::saveStats(std::ostream& output) const { return stats_.save(output); }
bool GameWorld::loadStats(std::istream& input) { return stats_.load(input); }

// 停电后关闭所有防御设备（门、检测、摄像头）。
void GameWorld::disableDefenses() {
    leftDoorClosed_ = false;                 // 左门打开
    rightDoorClosed_ = false;                // 右门打开
    leftDetectOn_ = false;                   // 左检测关
    rightDetectOn_ = false;                  // 右检测关
    cameras_.close();                        // 摄像头关
}

// 每帧推进入口：把外部传入的 dt 累积后按固定步长细分执行。
void GameWorld::update(float dt) {
    if (paused_) return;                          // 暂停时不推进
    if (!std::isfinite(dt) || dt <= 0.f) return; // 非法 dt 直接忽略

    pendingTime_ += dt;                      // 累加待推进时间
    while (pendingTime_ >= kStep) {
        if (state_ == GameState::NightIntro || state_ == GameState::GameOver ||
            state_ == GameState::Victory) {
            pendingTime_ = 0.0;              // 终态：清空并停止
            return;
        }
        pendingTime_ -= kStep;               // 扣掉一步
        advanceStep();                       // 推进一个逻辑步
    }
}

// 推进一个固定逻辑步（1/32 秒）。
void GameWorld::advanceStep() {
    constexpr float dt = kStep;              // 本步时长
    if (state_ == GameState::Playing || state_ == GameState::PowerOutage) {
        nightElapsed_ += dt;                 // 时钟持续推进（含停电期间）

        // 随机夜间事件推进（Playing/PowerOutage 都推进计时，但只在 Playing 结算耗电）。
        const auto nightEvent = eventsNight_.update(dt);
        if (nightEvent.surgeStarted) emit(GameEventType::PowerSurge);   // 电涌开始
        if (nightEvent.surgeEnded) emit(GameEventType::PowerSurgeEnded); // 电涌结束（通知玩家）
        if (nightEvent.staticStarted) emit(GameEventType::CameraStatic); // 干扰开始
        if (nightEvent.ventNoise) emit(GameEventType::VentNoise);        // 管道异响

        // 无尽模式推进：难度爬升 + 电量补给（1.2 第三步）。
        if (endless_.active()) {
            const int prevLevel = endless_.level(); // 升级前等级
            const bool resupply = endless_.update(dt); // 推进无尽状态
            if (endless_.level() > prevLevel) {
                ai_.setAggression(endless_.aggression()); // 难度爬升 → AI 更激进
                emit(GameEventType::EndlessLevelUp, -1, endless_.level()); // 升级事件
            }
            if (resupply && state_ == GameState::Playing) {
                power_.addPower(endless_.resupplyAmount()); // 补充电量
                emit(GameEventType::PowerResupply, -1,
                     static_cast<int>(endless_.resupplyAmount())); // 补给事件
            }
        }

        if (state_ == GameState::Playing) {
            // 电涌倍率：先乘到电力系统，再结算（统计与快照 drainRate 自动一致）。
            power_.setEventDrainFactor(eventsNight_.drainMultiplier());
            // 统计埋点：设备使用时长与分系统耗电归属（与电量结算同一步，帧率无关）。
            accumulateStats(dt);
            power_.update(dt, leftDoorClosed_, rightDoorClosed_,
                          leftDetectOn_, rightDetectOn_, cameras_.isOpen());
            // 只在有电时结算耗电
            if (power_.isOut()) {
                disableDefenses();           // 停电：关掉所有防御
                state_ = GameState::PowerOutage; // 切到停电状态
                emit(GameEventType::PowerOut);   // 发停电事件
            }
        }

        const int newHour = static_cast<int>(nightElapsed_ / kHourDuration); // 计算当前小时
        if (newHour > currentHour_) {
            currentHour_ = newHour;          // 更新小时
            emit(GameEventType::HourChanged, -1, currentHour_); // 发换小时事件
        }
        if (currentHour_ == 6 && !endless_.active()) {
            // 撑到 6 点：胜利；普通第 5 夜通关还会解锁自定义模式。
            // 无尽模式不天亮结算（1.2 第三步）：继续推进直到入侵。
            state_ = GameState::Victory;     // 切到胜利
            if (!customMode_ && night_ == 5) customUnlocked_ = true; // 第 5 夜解锁自定义
            // 教学夜（night 0）胜利不计生涯、不判成就（1.2 第四步）。
            if (!tutorial_.active()) settleNightStats(); // 夜末统计合并 + 成就判定
            emit(GameEventType::Victory);    // 发胜利事件
            return;                          // 本步结束
        }

        // 教学夜引导推进：对比快照判定阶段目标，完成则发 TutorialStep（1.2 第四步）。
        if (tutorial_.active()) {
            const auto snapNow = snapshot(); // 当前快照
            if (tutorial_.update(snapNow))   // 判定是否进阶
                emit(GameEventType::TutorialStep, -1, tutorial_.step()); // 发新阶段提示
        }

        const int watchedRoom = cameras_.isOpen() ? cameras_.current() : -1; // 摄像头正对房间
        ai_.update(dt, nightElapsed_, watchedRoom, leftDoorClosed_, rightDoorClosed_);
        // 推进所有玩偶

        // 移动事件（DouBao 移动附带声响）
        for (int id : ai_.movedIds()) {
            const auto found = std::find_if(ai_.states().begin(), ai_.states().end(),
                [id](const AnimatronicState& actor) { return actor.id == id; });
            // 在状态列表里找该移动者的状态
            if (found == ai_.states().end()) continue;
            const AnimatronicState& actor = *found; // 移动者的状态
            emit(GameEventType::AnimatronicMoved, id, actor.room); // 发移动事件
            if (actor.type == AnimatronicType::DouBao) emit(GameEventType::Noise, id); // DouBao 附声响
        }

        // Gemini 假影投放事件（room = 假影所在监控房间）。
        if (ai_.geminiDecoyStarted())
            emit(GameEventType::GeminiDecoy, static_cast<int>(AnimatronicType::Gemini),
                 ai_.geminiDecoyRoom());

        // 成功拦截事件与计数（真身被门挡回 / DouBao 冲刺被挡）。
        for (int id : ai_.repelledIds()) {
            ++nightStats_.repelCount;            // 拦截计数
            emit(GameEventType::AnimatronicRepelled, id); // 发拦截事件
        }
        if (!ai_.repelledIds().empty()) announceInstantAchievements(); // 即时成就（铜墙铁壁）

        // DeepSeek 阶段变化事件：仅在「刚进入某阶段」的那一步发一次。
        int dsId = static_cast<int>(AnimatronicType::DeepSeek); // DeepSeek 的 id
        if (ai_.isDeepSeekHumming() && !dsWasHumming_)
            emit(GameEventType::DeepSeekHumming, dsId); // 刚进入哼歌才发
        if (ai_.isDeepSeekCrawling() && !dsWasCrawling_)
            emit(GameEventType::DeepSeekCrawling, dsId); // 刚进入爬行才发
        dsWasHumming_ = ai_.isDeepSeekHumming();  // 记录本步阶段
        dsWasCrawling_ = ai_.isDeepSeekCrawling(); // 记录本步阶段

        // 有玩偶冲进来了
        if (ai_.reachedPlayer()) {
            triggerJumpscare(ai_.intruderId()); // 触发 Jumpscare
        }
    } else if (state_ == GameState::Jumpscare) {
        jumpscareTimer_ -= dt;               // Jumpscare 过渡倒计时
        if (jumpscareTimer_ <= 0.f) {
            state_ = GameState::GameOver;    // 过渡结束转 GameOver
            if (endless_.active())           // 无尽终局：提交分数到本地榜（1.2 第三步）
                scores_.submit(endless_.score(), endless_.elapsed(), endless_.level());
        }
    }
    // GameOver / Victory / NightIntro：终态，不做任何推进
}

// 生成只读快照：把当前所有状态拷进 GameSnapshot，交给渲染层。
GameSnapshot GameWorld::snapshot() const {
    GameSnapshot s;                          // 快照对象
    s.state = state_;                        // 顶层状态
    s.night = night_;                        // 夜数
    s.hour = currentHour_;                   // 小时
    s.nightElapsed = nightElapsed_;          // 本夜累计秒数
    s.power = power_.level();                // 剩余电量
    s.totalPower = totalPower_;              // 总电量
    s.drainRate = !paused_ && state_ == GameState::Playing
        ? static_cast<float>(power_.drainPerSecond(leftDoorClosed_, rightDoorClosed_,
                                                   leftDetectOn_, rightDetectOn_, cameras_.isOpen()))
        : 0.f;                               // 当前每秒耗电（仅游玩态结算）
    s.customMode = customMode_;              // 是否自定义
    s.customModeUnlocked = customUnlocked_;  // 是否已解锁
    s.leftDoorClosed = leftDoorClosed_;      // 左门
    s.rightDoorClosed = rightDoorClosed_;    // 右门
    s.leftDetectOn = leftDetectOn_;          // 左检测
    s.rightDetectOn = rightDetectOn_;        // 右检测
    s.leftDoorAI = leftDetectOn_ && ai_.isAtDoor(Route::LeftDoor);  // 左门检测提示
    s.rightDoorAI = rightDetectOn_ && ai_.isAtDoor(Route::RightDoor); // 右门检测提示
    s.cameraOpen = cameras_.isOpen();        // 摄像头
    s.currentCamera = cameras_.current();    // 当前画面
    s.deepSeekHumming = ai_.isDeepSeekHumming();      // DeepSeek 哼歌
    s.deepSeekCrawling = ai_.isDeepSeekCrawling();    // DeepSeek 爬行
    s.deepSeekNeutralized = ai_.isDeepSeekNeutralized(); // DeepSeek 扣盆
    s.deepSeekHumTimer = ai_.deepSeekHumTimer();      // 哼歌窗口倒计时
    s.deepSeekVentSteps = ai_.deepSeekVentSteps();    // 爬行进度
    s.douBaoDashing = ai_.douBaoDashing();    // DouBao 冲刺
    s.douBaoUnseal = ai_.douBaoUnseal();      // DouBao 解封进度
    s.paused = paused_;                       // 是否暂停
    s.intruderId = ai_.intruderId();          // 最近入侵者 id
    s.animatronics = ai_.states();            // 玩偶状态列表
    s.nightStats = nightStats_;               // 本夜统计（1.2）
    s.lifetime = stats_.lifetime();           // 生涯档案（1.2）
    s.unlockedMask = stats_.unlockedMask();   // 成就解锁位图（1.2）
    s.geminiDecoyActive = ai_.geminiDecoyActive(); // Gemini 假影激活（1.2 第二步）
    s.geminiDecoyRoom = ai_.geminiDecoyRoom();     // 假影房间
    s.geminiDecoyTimer = ai_.geminiDecoyTimer();   // 假影倒计时
    s.powerSurgeTimer = eventsNight_.surgeTimer(); // 电涌剩余
    s.cameraStaticTimer = eventsNight_.staticTimer(); // 干扰剩余
    s.endlessMode = endless_.active();        // 无尽模式标记（1.2 第三步）
    s.endlessElapsed = endless_.elapsed();    // 无尽存活秒数
    s.endlessLevel = endless_.level();        // 无尽难度等级
    s.endlessScore = endless_.score();        // 无尽当前分数
    s.endlessMultiplier = endless_.multiplier(); // 难度系数
    s.modifierMask = modifiers_;              // 挑战修饰器掩码
    s.tutorialActive = tutorial_.active();    // 教学夜标记（1.2 第四步）
    s.tutorialStep = tutorial_.step();        // 教学阶段号
    return s;                                 // 返回快照
}

// 取走并清空事件队列：用 swap 保证原子取走，避免拷贝大列表。
std::vector<GameEvent> GameWorld::drainEvents() {
    std::vector<GameEvent> out;               // 输出容器
    out.swap(events_);                        // 交换，原队列变空
    return out;                               // 返回取走的事件
}

// 暂停：置位暂停标志。暂停期间 update 不推进、handleCommand 不响应。
void GameWorld::pause() {
    paused_ = true;                           // 置暂停标志
}

// 恢复：清除暂停标志，继续推进。
void GameWorld::resume() {
    paused_ = false;                          // 清暂停标志
}

// 是否处于暂停。
bool GameWorld::isPaused() const {
    return paused_;                           // 返回暂停标志
}

// 存档：把完整游戏进度写成带版本号的文本。
// 格式：首行魔数，随后是 GameWorld 自身字段、电力、摄像头、AI 三块。
bool GameWorld::saveGame(std::ostream& output) const {
    std::ostringstream out;
    out.imbue(std::locale::classic());
    out << std::setprecision(17);
    out << "SAVEGAME_V4\n";                   // 1.2 第二步：V4 = V3 + 夜间事件尾段
    saveutil::writeFields(out, static_cast<int>(state_), night_,
                          customMode_, customUnlocked_, totalPower_,
                          nightElapsed_, pendingTime_, currentHour_); // 顶层字段
    out << '\n';
    saveutil::writeFields(out, leftDoorClosed_, rightDoorClosed_,
                          leftDetectOn_, rightDetectOn_, jumpscareTimer_,
                          dsWasHumming_, dsWasCrawling_, paused_); // 防御字段
    out << '\n';
    power_.saveState(out);                    // 电力
    out << '\n';
    cameras_.saveState(out);                  // 摄像头
    out << '\n';
    ai_.saveState(out);                       // AI
    eventsNight_.saveState(out);              // 夜间事件状态 + 独立 RNG（V4 尾段）
    endless_.saveState(out);                  // 无尽状态 + 配置（V4 尾段，1.2 第三步）
    out << modifiers_ << '\n';                // 挑战修饰器掩码
    tutorial_.saveState(out);                 // 教学夜状态（V4 尾段，1.2 第四步）
    if (!out) return false;
    const std::string data = out.str();
    return static_cast<bool>(output.write(data.data(), static_cast<std::streamsize>(data.size())));
}

bool GameWorld::loadGame(std::istream& in, LegacyBalance legacy) {
    GameWorld loaded;
    try {
        loaded.readGame(in, legacy);              // 内部异常契约：坏档抛 SaveFormatError
    } catch (const GameError&) {
        return false;                             // 公共边界：异常转 bool（坏档拒绝，语义不变）
    }
    loaded.customUnlocked_ = loaded.customUnlocked_ || customUnlocked_;
    // 生涯档案跨读档保留（与解锁进度同语义）；本夜统计标记无效 → 读档夜不计成就。
    loaded.stats_ = stats_;
    loaded.nightStats_ = NightStats{};
    loaded.nightStats_.statsValid = false;
    loaded.scores_ = scores_;                 // 最高分榜跨读档保留
    // 读档后按恢复的事件状态重设电涌倍率（eventDrainFactor_ 不持久化）。
    loaded.power_.setEventDrainFactor(loaded.eventsNight_.drainMultiplier());
    // 按修饰器重设双倍耗电倍率（modifierDrainFactor_ 不持久化）。
    loaded.power_.setModifierDrainFactor((loaded.modifiers_ & ModifierDoubleDrain) ? 2.0 : 1.0);
    // 无尽读档后恢复难度对应的 AI 激进度。
    if (loaded.endless_.active()) loaded.ai_.setAggression(loaded.endless_.aggression());
    // 教学夜读档后恢复温和难度。
    if (loaded.tutorial_.active()) loaded.ai_.setAggression(0.3f);
    *this = std::move(loaded);
    return true;
}

void GameWorld::readGame(std::istream& in, LegacyBalance legacy) {
    // 内部异常契约：任一字段缺失/非法抛 SaveFormatError，loadGame 统一捕获转 bool。
    std::string magic;                        // 版本魔数
    saveutil::readFields(in, magic);
    if (magic != "SAVEGAME_V1" && magic != "SAVEGAME_V2" &&
        magic != "SAVEGAME_V3" && magic != "SAVEGAME_V4")
        throw SaveFormatError("存档魔数不符");
    const bool includesRandomState = magic != "SAVEGAME_V1";
    const bool hasNightEvents = magic == "SAVEGAME_V4"; // V4 才有夜间事件尾段
    const bool hasDoorRate = magic == "SAVEGAME_V3" || magic == "SAVEGAME_V4"; // V3/V4 带门耗电
    int state = 0;                            // 顶层状态（先读成 int）
    saveutil::readFields(in, state, night_, customMode_, customUnlocked_,
                         totalPower_, nightElapsed_, pendingTime_, currentHour_);
    saveutil::readFields(in, leftDoorClosed_, rightDoorClosed_, leftDetectOn_, rightDetectOn_,
                         jumpscareTimer_, dsWasHumming_, dsWasCrawling_);
    if (includesRandomState) saveutil::readFields(in, paused_);
    // 先读顶层字段中的无尽标记不可行（无尽状态在尾段），故时钟上限校验放到读尾段之后：
    // 这里只校验与无尽无关的字段；nightElapsed/currentHour 的一致性在后面按模式分别校验。
    if (state < static_cast<int>(GameState::NightIntro) || state > static_cast<int>(GameState::Victory) ||
        night_ < 0 || night_ > 5 || (customMode_ && (night_ != 5 || !customUnlocked_)) ||
        !std::isfinite(totalPower_) || totalPower_ < 0.f || totalPower_ > 1000000.f ||
        !std::isfinite(nightElapsed_) || nightElapsed_ < 0.f ||
        !std::isfinite(pendingTime_) || pendingTime_ < 0.0 || pendingTime_ >= kStep ||
        !std::isfinite(jumpscareTimer_) || jumpscareTimer_ < 0.f || jumpscareTimer_ > kJumpscareDuration)
        throw SaveFormatError("存档顶层字段非法");
    power_.loadState(in, hasDoorRate, includesRandomState ? legacy : LegacyBalance::V09); // 电力（非法即抛）
    cameras_.loadState(in);                   // 摄像头（非法即抛）
    // V4 存档含 Gemini（7 角色）；V1/V2/V3 旧档只有 6 角色，读档时 Gemini 不上场。
    const int rosterCount = hasNightEvents ? kAnimatronicCount : kAnimatronicCount - 1;
    if (power_.level() > totalPower_) throw SaveFormatError("剩余电量超过总电量");
    ai_.loadState(in, includesRandomState, rosterCount); // AI（多态读档，非法即抛）
    if (hasNightEvents) {
        eventsNight_.loadState(in);           // V4 事件尾段（非法即抛）
        endless_.loadState(in);               // 无尽状态（非法即抛）
        saveutil::readFields(in, modifiers_); // 修饰器掩码
        if ((modifiers_ & ~ModifierAll) != 0) throw SaveFormatError("未知修饰器位");
        tutorial_.loadState(in);              // 教学夜状态（非法即抛）
        // 教学夜标记与夜数一致性：night 0 必须 tutorialActive，反之亦然。
        if ((night_ == 0) != tutorial_.active()) throw SaveFormatError("教学夜标记与夜数矛盾");
    } else {
        eventsNight_.reset(0, false);         // V1/V2/V3 旧档：无事件状态（清零、关闭）
        endless_.deactivate();                // 旧档无无尽状态
        modifiers_ = 0;                       // 旧档无修饰器
        tutorial_.deactivate();               // 旧档无教学状态
        if (night_ == 0) throw SaveFormatError("旧档不可能有教学夜");
    }
    in >> std::ws;
    if (in.bad() || !in.eof()) throw SaveFormatError("存档含多余内容");
    // 时钟一致性：无尽模式可超过 6 点（无上限）；故事/自定义仍限制在 6 点内。
    if (currentHour_ != static_cast<int>(nightElapsed_ / kHourDuration))
        throw SaveFormatError("时钟与累计秒数矛盾");
    if (!endless_.active() && nightElapsed_ > 6 * kHourDuration)
        throw SaveFormatError("非无尽模式时钟越界");

    // 状态与角色一致性：游玩/停电档不允许已有角色入侵（读档后会立刻跳杀）；
    // 入侵过渡/失败档必须恰有一个入侵者（结算画面要用）。矛盾档视为坏档拒绝。
    const bool invaded = ai_.reachedPlayer();
    if (((state == static_cast<int>(GameState::Playing) || state == static_cast<int>(GameState::PowerOutage)) && invaded) ||
        ((state == static_cast<int>(GameState::Jumpscare) || state == static_cast<int>(GameState::GameOver)) && !invaded))
        throw SaveFormatError("顶层状态与入侵标记矛盾");
    state_ = static_cast<GameState>(state);
}
