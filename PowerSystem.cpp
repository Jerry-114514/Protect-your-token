#include "PowerSystem.h"
#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）
#include <cmath>
// 引入本类的声明
#include <ostream>
// 引入 std::ostream（saveState 写入用）
#include <istream>
// 引入 std::istream（loadState 读取用）

// 复位为普通模式：满电 100，耗电倍率 1，摄像头耗电取默认常量 0.05。
void PowerSystem::reset() {
    power_ = 100.f;             // 满电
    drainMultiplier_ = 1.0;     // 普通模式耗电倍率为 1
    eventDrainFactor_ = 1.0;    // 事件倍率复位
    modifierDrainFactor_ = 1.0; // 修饰器倍率复位
    doorDrain_ = kDoorDrain;
    cameraDrain_=kCameraDrain;  // 摄像头每秒耗电用默认常量
}

// 按自定义模式配置复位：电量/倍率/摄像头耗电全部来自玩家输入。
void PowerSystem::reset(const CustomModeSettings& settings) {
    power_ = settings.totalPower;          // 总电量
    drainMultiplier_ = settings.drainMultiplier; // 耗电倍率
    eventDrainFactor_ = 1.0;               // 事件倍率复位（自定义夜无事件）
    modifierDrainFactor_ = 1.0;            // 修饰器倍率复位（由 applyModifiers 重设）
    doorDrain_ = kDoorDrain;
    cameraDrain_=settings.cameraDrain;     // 摄像头每秒耗电
}

// 当前设备组合下每秒耗电（含总倍率），update 与快照共用。
double PowerSystem::drainPerSecond(bool leftDoorClosed, bool rightDoorClosed,
                                 bool leftDetectOn, bool rightDetectOn,
                                 bool cameraOpen) const {
    double drain = 0.0;                    // 每秒基准耗电累加值
    if (leftDoorClosed)  drain += doorDrain_;   // 左门关着就加左门耗电
    if (rightDoorClosed) drain += doorDrain_;   // 右门关着就加右门耗电
    if (leftDetectOn)    drain += kDetectDrain; // 左检测开着就加
    if (rightDetectOn)   drain += kDetectDrain; // 右检测开着就加
    if (cameraOpen)      drain += cameraDrain_; // 摄像头开着就加
    return drain * drainMultiplier_ * eventDrainFactor_ * modifierDrainFactor_; // 总×事件×修饰器
}

// 分系统每秒耗电（含总倍率）：与 drainPerSecond 同一套常量与开关判断，
// 三项之和恒等于总速率（由 testStatsAccumulate 守护）。
void PowerSystem::drainBreakdown(bool leftDoorClosed, bool rightDoorClosed,
                                 bool leftDetectOn, bool rightDetectOn, bool cameraOpen,
                                 double& doorOut, double& detectOut, double& cameraOut) const {
    doorOut = 0.0;                         // 门耗电清零
    detectOut = 0.0;                       // 检测耗电清零
    cameraOut = 0.0;                       // 监控耗电清零
    if (leftDoorClosed)  doorOut += doorDrain_;   // 左门关着计入
    if (rightDoorClosed) doorOut += doorDrain_;   // 右门关着计入
    if (leftDetectOn)    detectOut += kDetectDrain; // 左检测开着计入
    if (rightDetectOn)   detectOut += kDetectDrain; // 右检测开着计入
    if (cameraOpen)      cameraOut += cameraDrain_; // 监控开着计入
    doorOut *= drainMultiplier_ * eventDrainFactor_ * modifierDrainFactor_;   // 总×事件×修饰器
    detectOut *= drainMultiplier_ * eventDrainFactor_ * modifierDrainFactor_; // 总×事件×修饰器
    cameraOut *= drainMultiplier_ * eventDrainFactor_ * modifierDrainFactor_; // 总×事件×修饰器
}

// 每步结算耗电。
void PowerSystem::update(float dt,
                         bool leftDoorClosed, bool rightDoorClosed,
                         bool leftDetectOn, bool rightDetectOn,
                         bool cameraOpen) {
    const double drain = drainPerSecond(leftDoorClosed, rightDoorClosed,
                                        leftDetectOn, rightDetectOn, cameraOpen);
    // 扣完低于 1e-9 就归零，免得浮点误差出现负值。
    const double remaining = power_ - drain * dt;
    power_ = remaining > 1e-9 ? remaining : 0.0;
}

// 存档：写剩余电量、耗电倍率、摄像头每秒耗电。
void PowerSystem::saveState(std::ostream& os) const {
    saveutil::writeFields(os, power_, drainMultiplier_, cameraDrain_, doorDrain_);
}

// 读档：范围校验模板读回，非法抛 SaveFormatError（由公共边界捕获）。
void PowerSystem::loadState(std::istream& is, bool hasDoorRate, LegacyBalance legacy) {
    doorDrain_ = legacy == LegacyBalance::V09 ? 0.10 : kDoorDrain;
    power_ = saveutil::readChecked<double>(is, 0.0, 1000000.0);
    drainMultiplier_ = saveutil::readChecked<double>(is, 0.0, 100.0);
    cameraDrain_ = saveutil::readChecked<double>(is, 0.0, 100.0);
    if (hasDoorRate) doorDrain_ = saveutil::readChecked<double>(is, 0.0, 100.0);
    // 门耗电只允许两个历史平衡值（V09 旧档 0.10 / 现行 0.15）。
    if (doorDrain_ != 0.10 && doorDrain_ != kDoorDrain)
        throw SaveFormatError("存档门耗电值非法");
}
