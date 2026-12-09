#pragma once
// 头文件保护：防止重复包含
#include "CustomMode.h"
// 引入自定义配置结构
#include <iosfwd>
// 引入 std::ostream / std::istream 前置声明（saveState/loadState 用）

// 电力（预留 token）：每种系统额外消耗，归零则停电
enum class LegacyBalance { V09, V100 };

class PowerSystem {
public:
    void reset();                          // 复位为普通模式默认值（100 token）
    void reset(const CustomModeSettings& settings); // 按自定义配置复位
    void update(float dt,                  // 本步时长（秒），按秒结算耗电
                bool leftDoorClosed, bool rightDoorClosed,   // 两扇门是否关闭
                bool leftDetectOn, bool rightDetectOn,       // 两侧检测是否开启
                bool cameraOpen);                           // 摄像头是否开启
    // 当前设备组合下每秒耗电（未乘步长），update 与快照 drainRate 共用，保证一致。
    double drainPerSecond(bool leftDoorClosed, bool rightDoorClosed,
                          bool leftDetectOn, bool rightDetectOn, bool cameraOpen) const;
    // 分系统每秒耗电（含总倍率）：三项之和恒等于 drainPerSecond（统计归属用）。
    void drainBreakdown(bool leftDoorClosed, bool rightDoorClosed,
                        bool leftDetectOn, bool rightDetectOn, bool cameraOpen,
                        double& doorOut, double& detectOut, double& cameraOut) const;
    float level() const { return static_cast<float>(power_); } // 剩余电量
    bool isOut() const { return power_ <= 0.f; }              // 是否已停电
    void addPower(float amount) { power_ += amount; }         // 无尽模式电量补给（1.2 第三步）
    void setEventDrainFactor(double factor) { eventDrainFactor_ = factor; }
    // 夜间事件耗电倍率（电涌=2，否则=1）：乘在总倍率之外，update/drainPerSecond/breakdown 共用。
    void setModifierDrainFactor(double factor) { modifierDrainFactor_ = factor; }
    // 挑战修饰器耗电倍率（双倍耗电=2，否则=1）：与事件倍率相乘，可叠加（1.2 第三步）。
    void saveState(std::ostream& os) const; // 把剩余电量/耗电倍率/摄像头耗电写入流
    void loadState(std::istream& is, bool hasDoorRate, LegacyBalance legacy);       // 从流恢复（非法抛 SaveFormatError）

private:
    double doorDrain_ = kDoorDrain;
    double power_ = 100.0;             // 剩余电量（double 避免小步长累积误差）
    double drainMultiplier_ = 1.0;     // 总耗电倍率（普通模式为 1）
    double cameraDrain_=kCameraDrain;  // 摄像头每秒耗电（普通模式取默认常量）
    double eventDrainFactor_ = 1.0;    // 夜间事件倍率（电涌=2；不持久化，读档后由事件状态重设）
    double modifierDrainFactor_ = 1.0; // 挑战修饰器倍率（双倍耗电=2；不持久化，读档后由修饰器重设）


    // 每秒消耗（可调平衡）（默认参数）
    // 门耗电须保证「全程关双门 + 常开监控」在 6 点前停电：
    // (2*kDoorDrain + kCameraDrain) * 360 > 100，故 kDoorDrain 取 0.15。
    static constexpr double kDoorDrain   = 0.15; // 每扇拦截中的门
    static constexpr double kDetectDrain = 0.07; // 每侧检测系统
    static constexpr double kCameraDrain = 0.05; // 开着摄像头时
};
