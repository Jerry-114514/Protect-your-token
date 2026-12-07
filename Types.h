#pragma once
// 头文件保护：防止本头文件被多次包含导致重复定义

#include <vector>
// 引入 std::vector，快照里的 animatronics 用它存玩偶列表
#include <cstdint>
// 引入 std::uint32_t，成就解锁位图用
#include "StatsTypes.h"
// 引入每夜统计/生涯档案/成就 id（1.2 成就与统计系统）

// 全局共用的类型都放这里：状态机、命令、事件、玩偶枚举和快照结构，
// 保证输入层 / 逻辑层 / 表现层用的都是同一套定义。

// 游戏顶层状态机：一局游戏所处的宏观阶段，逻辑层据此决定是否推进、响应哪些命令。
enum class GameState {
    NightIntro,//开始界面
    Playing,//游玩
    PowerOutage,//停电（token 耗尽，防御失效但时钟和 AI 继续）
    Jumpscare,//Jumpscare：有 AI 入侵
    GameOver,//结束
    Victory//胜利（撑到 6 点）
};

// 玩家命令：输入层转成这种结构，再交给 GameWorld::handleCommand 统一处理。
enum class CommandType {
    ToggleLeftDoor,    // 拦截系统：左门（开/关）
    ToggleRightDoor,   // 拦截系统：右门（开/关）
    ToggleLeftDetect,  // 检测系统：左门（开/关）
    ToggleRightDetect, // 检测系统：右门（开/关）
    OpenCamera,        // 打开摄像头
    CloseCamera,       // 关闭摄像头
    SelectCamera,      // 切换摄像头画面（配合 cameraId）
    ApplyBasin         // 给 DeepSeek 带铁盆
};

// 一条命令的数据载体
struct Command {
    CommandType type;  // 命令类型
    int cameraId = -1; // 仅 SelectCamera 使用，其余命令忽略该字段
};

// 逻辑层 -> 表现层的事件：表现层据此播动画 / 音效。
enum class GameEventType {
    HourChanged,//时间+1h（room 字段存新小时数）
    PowerOut,//停电
    JumpscareTriggered,//Jumpscare（animatronicId 是入侵者）
    Victory,//胜利
    AnimatronicMoved,//ai移动（room 是新房间）
    DoorSound,//大门的声音
    CameraNoise,//摄像机声音
    Noise,              // DouBao 移动的声响
    DeepSeekHumming,    // DeepSeek 开始哼歌（不带房间号，得自己找）
    DeepSeekCrawling,   // 哼歌结束未处理，DeepSeek 从管道进攻（不可拦截）
    DeepSeekNeutralized, // 铁盆成功带上
    // —— 1.2 新增：只在尾部追加，保持既有枚举下标不变（跨端 parity 按下标比对）——
    AnimatronicRepelled, // 成功拦截：真身被关着的门挡回（animatronicId 是被挡回者）
    AchievementUnlocked, // 成就解锁（room 字段复用为成就 id，同 HourChanged 先例）
    // —— 1.2 第二步：Gemini 与随机夜间事件（继续只在尾部追加）——
    GeminiDecoy,         // Gemini 投放声音诱饵（room = 假影所在监控房间）
    PowerSurge,          // 电涌开始（持续期间耗电翻倍）
    CameraStatic,        // 监控干扰开始（画面雪花，不影响判定）
    VentNoise,           // 管道异响（瞬时声响）
    // —— 1.2 第三步：电涌结束通知 + 无尽模式（继续只在尾部追加）——
    PowerSurgeEnded,     // 电涌结束（耗电恢复正常，通知玩家）
    PowerResupply,       // 无尽模式电量补给（room 字段复用为补给量整数）
    EndlessLevelUp,      // 无尽模式难度升级（room 字段复用为新等级）
    // —— 1.2 第四步：教学夜（继续只在尾部追加）——
    TutorialStep         // 教学阶段推进（room 字段复用为新阶段号）
};

// 一条事件的数据载体
struct GameEvent {
    GameEventType type;     // 事件类型
    int animatronicId = -1; // 相关玩偶 id，无关联时为 -1
    int room = -1;          // 相关房间；HourChanged 事件复用为「新小时数」
};

// 玩偶的进攻路线：左门、右门、通风管道。
enum class Route {
    LeftDoor,  // 左门
    RightDoor, // 右门
    Vent       // 管道
};

// 玩偶角色，枚举值直接当 id 用（别的地方不再另造编号）。
enum class AnimatronicType {
    GPT         = 0, // GPT 6 Astra（右门，被看会停）
    Claude      = 1, // Claude Fable 5.2（左门，可能带出分身）
    Qwen        = 2, // Qwen 4 Max（右门）
    DouBao      = 3, // DouBao（左门，两阶段）
    DeepSeek    = 4,  // DeepSeek V4.1 Flash（走管道）
    FakeClaude  = 5,  //claude的子智能体（分身，只捣乱不入侵）
    Gemini      = 6,  // Gemini 3.5 Pro（右门，声音诱饵：监控里放假影）
    Count           //角色种类数，不是真实角色
};

// 角色名，给用户看或打日志用。
inline const char* animatronicName(AnimatronicType type) {
    switch (type) {
    case AnimatronicType::GPT:      return "GPT 6 Astra";      // GPT 的名字
    case AnimatronicType::FakeClaude:
    case AnimatronicType::Claude:   return "Claude Fable 5.2"; // Claude 的名字
    case AnimatronicType::Qwen:     return "Qwen 4 Max";       // Qwen 的名字
    case AnimatronicType::DouBao:   return "DouBao";           // DouBao 的名字
    case AnimatronicType::DeepSeek: return "DeepSeek V4.1 Flash"; // DeepSeek 的名字
    case AnimatronicType::Gemini:   return "Gemini 3.5 Pro";   // Gemini 的名字
    case AnimatronicType::Count: return "?";                   // Count 不是真实角色
    }
    return "?"; // 兜底：未知类型返回 ?
}

inline const char* setupName(AnimatronicType type) {
    return type == AnimatronicType::FakeClaude ? "SubClaude" : animatronicName(type);
}

// 角色种类总数（Count 的值恰好等于种类数）
constexpr int kAnimatronicCount = static_cast<int>(AnimatronicType::Count);

// 一条路线 5 格：0 是起点，kPathLength-1 是门口/入口。
constexpr int kPathLength = 5;

// 单个 ai 的当前状态，渲染层靠它决定画谁、画在哪。
struct AnimatronicState {//依照gpt来初始化
    int id = 0;                          // 角色 id（== AnimatronicType 枚举值）
    AnimatronicType type = AnimatronicType::GPT; // 角色类型
    Route route = Route::LeftDoor;       // 走左门/右门/管道
    int room = 0;                        // 房间 0..kPathLength-1，kPathLength-1=门口
    bool atDoor = false;                 // 已到入口（门 / 管道口）
};

// 快照：每帧拷给渲染层的只读数据。
struct GameSnapshot {
    GameState state = GameState::NightIntro; // 当前顶层状态
    int night = 1;                           // 当前夜数
    int hour = 0;                            // 0~6，对应 12AM~6AM
    float nightElapsed = 0.f;                // 本夜累计秒数（平滑时钟/进度条用）
    float power = 100.f;                     // 当前剩余 token（0~100）
    float totalPower = 100.f;                // 本夜开局总 token
    float drainRate = 0.f;                   // 当前每秒耗电（含倍率；非游玩态为 0）
    bool customMode = false;                 // 是否自定义模式
    bool customModeUnlocked = false;         // 自定义模式是否已解锁

    // 拦截系统（门）
    bool leftDoorClosed = false;             // 左门是否关闭
    bool rightDoorClosed = false;            // 右门是否关闭

    // 检测系统
    bool leftDetectOn = false;               // 左检测是否开启
    bool rightDetectOn = false;              // 右检测是否开启
    bool leftDoorAI = false;                 // 检测到左门口有 AI（仅检测开启时有效）
    bool rightDoorAI = false;                // 检测到右门口有 AI

    // 摄像头
    bool cameraOpen = false;                 // 摄像头是否开启
    int currentCamera = -1;                  // 当前画面房间

    // DeepSeek 特殊阶段
    bool deepSeekHumming = false;            // 哼歌
    bool deepSeekCrawling = false;           // 爬行
    bool deepSeekNeutralized = false;        // 被带铁盆
    float deepSeekHumTimer = 0.f;            // 哼歌窗口剩余秒数（倒计时用）
    int deepSeekVentSteps = 0;               // 已爬管道段数（爬行进度用）

    // DouBao 特殊阶段
    bool douBaoDashing = false;              // 第二阶段：冲刺中
    float douBaoUnseal = 0.f;                // 第一阶段解封进度 0..1

    bool paused = false;                       // 是否处于暂停（暂停时不推进）
    int intruderId = -1;                       // 最近一次入侵者 id（无则 -1）

    std::vector<AnimatronicState> animatronics; // 本夜上场的所有玩偶状态列表

    // —— 1.2 新增：成就与统计（尾部追加，不动既有字段）——
    NightStats nightStats;             // 本夜统计累计（读档恢复的夜 statsValid=false）
    LifetimeStats lifetime;            // 生涯档案（跨夜累计）
    std::uint32_t unlockedMask = 0;    // 成就解锁位图

    // —— 1.2 第二步：Gemini 诱饵与随机夜间事件（尾部追加）——
    bool geminiDecoyActive = false;    // Gemini 假影是否激活
    int geminiDecoyRoom = -1;          // 假影所在监控房间（0..3；无则 -1）
    float geminiDecoyTimer = 0.f;      // 假影剩余秒数
    float powerSurgeTimer = 0.f;       // 电涌剩余秒数（>0 时耗电翻倍）
    float cameraStaticTimer = 0.f;     // 监控干扰剩余秒数（>0 时画面雪花）

    // —— 1.2 第三步：无尽模式与挑战修饰器（尾部追加）——
    bool endlessMode = false;          // 是否无尽模式
    float endlessElapsed = 0.f;        // 无尽存活秒数
    int endlessLevel = 1;              // 无尽难度等级（1..20）
    float endlessScore = 0.f;          // 无尽当前分数（存活 × 系数）
    float endlessMultiplier = 1.f;     // 无尽难度系数
    std::uint32_t modifierMask = 0;    // 挑战修饰器掩码（低电量/禁检测/双倍耗电）

    // —— 1.2 第四步：教学夜（尾部追加）——
    bool tutorialActive = false;       // 是否教学夜
    int tutorialStep = 0;              // 当前教学阶段号（0..4）
};
