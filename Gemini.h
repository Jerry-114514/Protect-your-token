#pragma once
// 头文件保护：防止重复包含

#include "DoorWalker.h"
// 引入走门类基类（复用移动/到门/检查门/击退逻辑）
#include <cmath>
// 引入 std::isfinite（读档校验）

// Gemini 3.5 Pro：第 6 个角色，走右门，机制是「声音诱饵」。
// 与 GPT 一样被摄像头盯着真实房间会冻结；区别在于它会周期性地在某个
// 监控房间里投射一个自己的假影（decoy）：
//   - 假影只出现在监控画面里，检测系统不会被假影欺骗（检测只认真身 atDoor）；
//   - 玩家若只盯监控找「Gemini」，可能被假影引开注意力，真身趁机摸到右门；
//   - 甄别手段：开右检测——假影不会触发检测报警，真身到门才会。
// 假影是纯表现层信息（快照字段 + 事件），不参与移动/入侵判定，真身规则与
// 其他走门角色完全一致：到门停留 kDoorWait 秒后检查右门，关着则被拦截。
class Gemini : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::Gemini); // 设角色 id（6）
        state_.type = AnimatronicType::Gemini;                 // 设角色类型
        state_.route = Route::RightDoor;                       // 走右门
        DoorWalker::reset(settings);                           // 基类通用初始化
        decoyTimer_ = 0.f;                                     // 假影剩余时间清零
        decoyRoom_ = -1;                                       // 无假影
        decoyCooldown_ = kDecoyFirstDelay / settings_.moveSpeed; // 首次假影等待（受速度倍率影响）
    }

    void update(const AIContext& ctx) override {
        // 先推进假影生命周期（与真身移动互不干扰）。
        if (decoyTimer_ > 0.f) {
            decoyTimer_ -= ctx.dt;                 // 假影倒计时
            if (decoyTimer_ <= 0.f) {
                decoyTimer_ = 0.f;                 // 归零
                decoyRoom_ = -1;                   // 假影消失
            }
        } else {
            decoyCooldown_ -= ctx.dt;              // 冷却递减
            if (decoyCooldown_ <= 0.f) {
                // 冷却结束：在 0..3 号监控房间随机挑一个放假影（避开门口格）。
                decoyRoom_ = rng_->room(4) - 1;    // room(4) 返回 1..4 → 减 1 得 0..3
                decoyTimer_ = kDecoyDuration;      // 假影持续 8 秒
                decoyCooldown_ = rng_->uniform(kDecoyCooldownMin, kDecoyCooldownMax)
                                 / settings_.moveSpeed; // 重排下次冷却（受速度倍率）
                decoyStarted_ = true;              // 标记本步刚投放（调度器发事件用）
            }
        }
        DoorWalker::update(ctx);                   // 真身走门逻辑（冻结/移动/到门/检查门）
    }

    bool decoyActive() const { return decoyTimer_ > 0.f; }
    // 假影是否激活（快照用）
    int decoyRoom() const { return decoyRoom_; }
    // 假影所在监控房间（无假影为 -1）
    float decoyTimer() const { return decoyTimer_; }
    // 假影剩余秒数（倒计时用）
    bool decoyStartedThisStep() const { return decoyStarted_; }
    // 本步是否刚投放假影（调度器据此发 GeminiDecoy 事件）
    void clearDecoyStarted() { decoyStarted_ = false; }
    // 调度器在 update 前清掉「刚投放」标记（基类 beginStep 非虚，不能靠多态清）

    // 存档：基类公共字段 + 两个计时器之后，追加假影三字段。
    void saveState(std::ostream& os) const override {
        DoorWalker::saveState(os);                 // 公共 + 移动/停留计时
        saveutil::writeFields(os, decoyTimer_, decoyRoom_, decoyCooldown_); // 假影状态
        os << ' ';                                 // 历史格式尾随空格
    }
    // 读档：基类字段之后读假影三字段并校验；非法抛 SaveFormatError。
    void loadState(std::istream& is) override {
        DoorWalker::loadState(is);                 // 公共 + 移动/停留计时（含校验，失败即抛）
        saveutil::readFields(is, decoyTimer_, decoyRoom_, decoyCooldown_); // 读假影字段
        // 校验：计时有限非负、假影房间合法（激活时 0..3，否则 -1）、冷却非负。
        if (!std::isfinite(decoyTimer_) || decoyTimer_ < 0.f || decoyTimer_ > kDecoyDuration ||
            !std::isfinite(decoyCooldown_) || decoyCooldown_ < 0.f ||
            (decoyTimer_ > 0.f ? (decoyRoom_ < 0 || decoyRoom_ > 3) : decoyRoom_ != -1))
            throw SaveFormatError("Gemini 假影字段非法"); // 任一非法整档拒绝
    }

protected:
    bool freezesWhenWatched() const override { return true; } // 被摄像头盯着真实房间就冻结
    // realAI() 用基类默认 true：Gemini 是真身，会入侵、可被门拦截。

private:
    float decoyTimer_ = 0.f;      // 假影剩余秒数（0 = 无假影）
    int decoyRoom_ = -1;          // 假影所在监控房间（0..3；无假影 -1）
    float decoyCooldown_ = 0.f;   // 距下次投放假影的冷却秒数
    bool decoyStarted_ = false;   // 本步是否刚投放假影

    static constexpr float kDecoyFirstDelay = 20.f;    // 首次假影等待（开局 20 秒后）
    static constexpr float kDecoyDuration = 8.f;       // 假影持续 8 秒
    static constexpr float kDecoyCooldownMin = 25.f;   // 冷却下限
    static constexpr float kDecoyCooldownMax = 45.f;   // 冷却上限
};
