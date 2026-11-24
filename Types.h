#pragma once

#include <vector>

// 游戏顶层状态机
enum class GameState {
    NightIntro,//开始界面
    Playing,//游玩
    PowerOutage,//停电
    Jumpscare,//Jumpscare
    GameOver,//结束
    Victory//胜利
};

// 玩家命令：输入层 -> 逻辑层
enum class CommandType {
    ToggleLeftDoor,    // 拦截系统：左门
    ToggleRightDoor,   // 拦截系统：右门
    ToggleLeftDetect,  // 检测系统：左门
    ToggleRightDetect, // 检测系统：右门
    OpenCamera,
    CloseCamera,
    SelectCamera,
    ApplyBasin         // 给 DeepSeek 带铁盆
};

struct Command {
    CommandType type;
    int cameraId = -1; // 仅 SelectCamera 使用
};

// 逻辑层 -> 表现层的事件
enum class GameEventType {
    HourChanged,//时间+1h
    PowerOut,//停电
    JumpscareTriggered,//Jumpscare
    Victory,//胜利
    AnimatronicMoved,//ai移动
    DoorSound,//大门的声音
    CameraNoise,//摄像机声音
    Noise,              // DouBao 移动的声响
    DeepSeekHumming,    // DeepSeek 开始哼歌
    DeepSeekCrawling,   // 哼歌结束未处理，DeepSeek 从管道进攻（不可拦截）
    DeepSeekNeutralized // 铁盆成功带上
};

struct GameEvent {
    GameEventType type;
    int animatronicId = -1;
    int room = -1;
};

// 玩偶的进攻路线：左门、右门、通风管道
enum class Route {
    LeftDoor,
    RightDoor,
    Vent
};

// 玩偶角色（id 与枚举值一一对应，见 roster）
enum class AnimatronicType {
    GPT         = 0, // GPT 6 Astra
    Claude      = 1, // Claude Fable 5.2
    QWen        = 2, // QWen 4 Max
    DouBao      = 3, // DouBao
    DeepSeek    = 4,  // DeepSeek V4.1 Flash（走管道）
    FakeClaude  = 5,  //claude的子智能体
    Count           //角色种类数
};

// 角色名（渲染层/日志用）
inline const char* animatronicName(AnimatronicType type) {
    switch (type) {
    case AnimatronicType::GPT:      return "GPT 6 Astra";
    case AnimatronicType::Claude:   return "Claude Fable 5.2";
    case AnimatronicType::QWen:     return "QWen 4 Max";
    case AnimatronicType::DouBao:   return "DouBao";
    case AnimatronicType::DeepSeek: return "DeepSeek V4.1 Flash";
    case AnimatronicType::FakeClaude: return "SubClaude";
    case AnimatronicType::Count: return "?";
    }
    return "?";
}

constexpr int kAnimatronicCount = static_cast<int>(AnimatronicType::Count);

// 玩偶前进路线上的房间数：房间 0..kPathLength-1，kPathLength-1 = 到门口/入口
constexpr int kPathLength = 5;

// 单个ai的当前状态（渲染层据此决定画谁、画在哪）
struct AnimatronicState {
    int id = 0;
    AnimatronicType type = AnimatronicType::GPT;
    Route route = Route::LeftDoor; // 走左门/右门/管道
    int room = 0;//房间 0..kPathLength-1，kPathLength-1=门口
    bool atDoor = false;           // 已到入口（门 / 管道口）
};

// 快照：每帧拷给渲染层的只读数据
struct GameSnapshot {
    GameState state = GameState::NightIntro;
    int night = 1;
    int hour = 0;                // 0~6，对应 12AM~6AM
    float power = 100.f;         // 0~100（预留 token）
    float totalPower = 100.f;
    bool customMode = false;
    bool customModeUnlocked = false;

    // 拦截系统（门）
    bool leftDoorClosed = false;
    bool rightDoorClosed = false;
    bool leftDoorArmed = false;  // 拦截已生效（开启 >= 3 秒）
    bool rightDoorArmed = false;

    // 检测系统
    bool leftDetectOn = false;
    bool rightDetectOn = false;
    bool leftDoorAI = false;     // 检测到左门口有 AI（仅检测开启时有效）
    bool rightDoorAI = false;

    // 摄像头
    bool cameraOpen = false;
    int currentCamera = -1;

    // DeepSeek 特殊阶段
    bool deepSeekHumming = false;//哼歌
    bool deepSeekCrawling = false;//爬行
    bool deepSeekNeutralized = false;//被带铁盆

    // DouBao 特殊阶段
    bool douBaoDashing = false; // 第二阶段：冲刺中
    float douBaoUnseal = 0.f;   // 第一阶段解封进度 0..1

    std::vector<AnimatronicState> animatronics;
};
