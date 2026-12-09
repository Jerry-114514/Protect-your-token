#pragma once
// 头文件保护：防止重复包含

#include "Types.h"
// 引入 CommandType / GameSnapshot（目标判定需要）
#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）
#include <array>
// 引入 std::array（教学阶段表，替代裸 C 数组）
#include <istream>
// 引入 std::istream（读档）
#include <ostream>
// 引入 std::ostream（存档）

// 教学夜（Night 0）脚本化引导状态机（1.2 第四步）。
// 五个阶段，逐步教会门 / 检测 / 监控 / 省电，最后自由守夜到 6 点：
//   步骤 0：开关一次左门（学会拦截系统）
//   步骤 1：开一次检测（学会检测系统）
//   步骤 2：开一次监控（学会监控系统）
//   步骤 3：关监控并把左门恢复开启（学会省电收尾）
//   步骤 4：自由守夜到 6 点（综合运用）
// 每步完成发 TutorialStep 事件（room = 新阶段号），表现层据此显示提示文案。
// 教学夜只有 GPT、低难度；胜利不解锁自定义、不计生涯统计（由 GameWorld 控制）。

// 单个教学阶段的定义。
struct TutorialStage {
    const char* title;       // 阶段标题（表现层展示）
    const char* hint;        // 操作提示
    // 目标判定：输入本步命令快照与当前快照，返回是否完成。
    bool (*done)(const GameSnapshot& before, const GameSnapshot& after);
};

namespace tutorialDetail {
// 步骤 0：左门状态发生变化（开关过一次）。
inline bool doorToggled(const GameSnapshot& before, const GameSnapshot& after) {
    return before.leftDoorClosed != after.leftDoorClosed;
}
// 步骤 1：左检测从关到开。
inline bool detectOpened(const GameSnapshot& before, const GameSnapshot& after) {
    return !before.leftDetectOn && after.leftDetectOn;
}
// 步骤 2：监控从关到开。
inline bool cameraOpened(const GameSnapshot& before, const GameSnapshot& after) {
    return !before.cameraOpen && after.cameraOpen;
}
// 步骤 3：监控已关且左门已开（省电收尾）。
inline bool cleanedUp(const GameSnapshot&, const GameSnapshot& after) {
    return !after.cameraOpen && !after.leftDoorClosed;
}
// 步骤 4：自由守夜，无命令目标（由 GameWorld 在胜利时结束）。
inline bool freePlay(const GameSnapshot&, const GameSnapshot&) {
    return false; // 永不自动进阶，等 6 点胜利
}
} // namespace tutorialDetail

// 教学阶段表（std::array，顺序即阶段号）。
inline constexpr std::array<TutorialStage, 5> kTutorialStages = {{
    {"拦截系统", "按左门键开关一次左门——关着的门能挡住门口的 AI。", tutorialDetail::doorToggled},
    {"检测系统", "按左检测键开启检测——它只报警不拦截，帮你提前发现门口动静。", tutorialDetail::detectOpened},
    {"监控系统", "按监控键打开监控——能看到各房间，但会持续耗电。", tutorialDetail::cameraOpened},
    {"省电收尾", "关掉监控、把左门恢复开启——设备按需使用，别浪费 token。", tutorialDetail::cleanedUp},
    {"自由守夜", "综合运用所学，守到早上 6 点。提示：监控盯住 GPT 它就不动。", tutorialDetail::freePlay},
}};

// 教学阶段总数（std::array::size()，替代 sizeof 除法）。
constexpr int kTutorialStageCount = static_cast<int>(kTutorialStages.size());

// 教学夜运行时状态：当前阶段 + 上一步快照（用于目标判定的 before/after 对比）。
class TutorialState {
public:
    void reset() {
        active_ = true;            // 激活
        step_ = 0;                 // 从第 0 步开始
        hasBefore_ = false;        // 尚无前置快照
    }
    void deactivate() { active_ = false; }
    bool active() const { return active_; }
    int step() const { return step_; }

    // 命令应用前捕获前置快照：目标判定对比的是「命令前 vs 命令后」，
    // 而命令在 handleCommand 里立即改状态，故必须在改之前记录 before。
    void captureBefore(const GameSnapshot& preCommand) {
        before_ = preCommand;      // 记录命令前快照
        hasBefore_ = true;
    }

    // 每逻辑步推进：对比前置/当前快照判定目标，完成则进阶。
    // 返回 true 表示本步刚进阶（调用方发 TutorialStep 事件）。
    bool update(const GameSnapshot& current) {
        if (!active_ || step_ >= kTutorialStageCount - 1) {
            before_ = current;     // 更新前置快照
            hasBefore_ = true;
            return false;          // 未激活或已到自由守夜阶段，不进阶
        }
        bool advanced = false;     // 是否进阶
        if (hasBefore_ && kTutorialStages[step_].done(before_, current)) {
            ++step_;               // 进阶
            advanced = true;       // 标记
            before_ = current;     // 进阶后以当前状态作为下一阶段的前置基准
        }
        // 未进阶时不覆盖 before_：前置快照由 captureBefore（命令前）维护，
        // 这样「命令前 vs 命令后」的对比才成立。
        return advanced;           // 返回是否进阶
    }

    // 存档：激活标志 + 阶段号（前置快照不持久化，读档后重建）。
    void saveState(std::ostream& os) const {
        saveutil::writeFields(os, active_, step_);
        os << '\n';
    }
    // 读档：范围校验模板；非法抛 SaveFormatError（公共边界捕获）。
    void loadState(std::istream& is) {
        const int active = saveutil::readChecked<int>(is, 0, 1); // 激活标志
        const int step = saveutil::readChecked<int>(is, 0, kTutorialStageCount - 1); // 阶段号
        active_ = active != 0;     // 提交
        step_ = step;
        hasBefore_ = false;        // 前置快照重建
    }

private:
    bool active_ = false;          // 是否激活
    int step_ = 0;                 // 当前阶段号
    GameSnapshot before_;          // 上一步快照（目标判定用）
    bool hasBefore_ = false;       // 是否已有前置快照
};
