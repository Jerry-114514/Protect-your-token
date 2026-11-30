#pragma once
// 头文件保护：防止重复包含

#include "Animatronic.h"
// 引入玩偶基类

// DeepSeek：走管道。哼歌 → 限时带铁盆（Neutralized）或超时爬管道（不可拦截）。
class DeepSeek : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;                            // 保存本角色配置
        state_.id = static_cast<int>(AnimatronicType::DeepSeek); // 设角色 id
        state_.type = AnimatronicType::DeepSeek;               // 设角色类型
        state_.route = Route::Vent;                            // 走管道
        state_.room = 0;                                 // 初始房间
        state_.atDoor = false;                           // 尚未到入口
        reachedPlayer_ = false;                          // 尚未入侵
        phase_ = Phase::Dormant;                         // 初始静默
        humTimer_ = 0.f;                                 // 哼歌计时清零
        crawlTimer_ = 0.f;                               // 爬行计时清零
        neutralizedTimer_ = 0.f;                         // 扣盆后等待计时清零
        ventSteps_ = 0;                                  // 已爬管道段数清零
    }

    void update(const AIContext& ctx) override {
        // 每段管道爬行间隔 = 基础间隔 / 速度 + 休息。
        const float crawlInterval = kCrawlInterval / settings_.moveSpeed + settings_.restSeconds;

        switch (phase_) {
        case Phase::Dormant:
            // 到点（开局延迟 + 休息）后开始哼歌。
            if (ctx.nightElapsed >= kHummingDelay + settings_.restSeconds) {
                startHumming(); // 开始哼歌
            }
            break;

        case Phase::Humming:
            humTimer_ -= ctx.dt;                        // 哼歌窗口递减
            if (humTimer_ <= 0.f) {
                // 没处理掉：开始爬管道进攻，不可拦截
                phase_ = Phase::Crawling;                // 切到爬行
                crawlTimer_ = 0.f;                       // 爬行计时清零
                state_.atDoor = false;                   // 不在门口
                state_.room = 0;                         // 回到管道起点
            }
            break;

        case Phase::Crawling:
            crawlTimer_ += ctx.dt;                       // 爬行计时累加
            if (crawlTimer_ >= crawlInterval) {
                crawlTimer_ -= crawlInterval;            // 扣掉一段的时长
                ++ventSteps_;                            // 爬过一段
                state_.room = ventSteps_;                // 位置更新为已爬段数
                markMoved();                             // 标记移动
                if (ventSteps_ >= kVentSteps) {          // 到达玩家（>= 防御坏档越界）
                    state_.room = kPathLength - 1;       // 固定到最末格
                    reachedPlayer_ = true;               // 不可拦截
                }
            }
            break;

        case Phase::Neutralized:
            neutralizedTimer_ -= ctx.dt;                 // 扣盆后等待递减
            if (neutralizedTimer_ <= 0.f) {
                neutralizedTimer_ = 0.f;
                startHumming();
            } // 到点再次哼歌
            break;
        }
    }

    // 扣铁盆：只有哼歌阶段且摄像头正对其藏身房间才算成功。
    bool applyBasin(int watchedRoom) {
        if (phase_ != Phase::Humming) return false;      // 不在哼歌阶段则失败
        if (watchedRoom != state_.room) return false;    // 摄像头没正对藏身处则失败
        phase_ = Phase::Neutralized;                     // 转成已扣盆
        std::uniform_real_distribution<float> delay(0.f, kNeutralizedDelayMax); // 随机等待 0..60 秒
        neutralizedTimer_ = delay(*rng_) + settings_.restSeconds; // 等待 + 休息
        return true;                                     // 成功
    }

    bool humming() const { return phase_ == Phase::Humming; }       // 是否哼歌
    bool crawling() const { return phase_ == Phase::Crawling; }     // 是否爬行
    bool neutralized() const { return phase_ == Phase::Neutralized; } // 是否已扣盆
    int room() const { return state_.room; }                       // 当前房间
    float humTimer() const { return humTimer_; }                   // 哼歌窗口剩余秒数（快照倒计时用）
    int ventSteps() const { return ventSteps_; }                   // 已爬管道段数（快照进度用）

    // 存档：公共字段 + 阶段/各计时器/已爬段数。
    void saveState(std::ostream& os) const override {
        saveCommon(os);                                     // 公共字段
        os << static_cast<int>(phase_) << ' ' << humTimer_ << ' ' << crawlTimer_ << ' '
           << neutralizedTimer_ << ' ' << ventSteps_ << ' '; // 私有字段
    }
    // 读档：公共字段 + 私有字段。
    void loadState(std::istream& is) override {
        loadCommon(is);                                     // 公共字段
        int phase = 0;                                      // 暂存阶段枚举值
        if (!(is >> phase >> humTimer_ >> crawlTimer_ >> neutralizedTimer_ >> ventSteps_)) return;
        // Older saves can retain the final sub-step remainder after the basin expires.
        if ((phase == static_cast<int>(Phase::Humming) || phase == static_cast<int>(Phase::Crawling)) &&
            neutralizedTimer_ < 0.f && neutralizedTimer_ >= -1.f / 32.f)
            neutralizedTimer_ = 0.f;
        if (phase < static_cast<int>(Phase::Dormant) || phase > static_cast<int>(Phase::Crawling) ||
            !std::isfinite(humTimer_) || humTimer_ < 0.f || humTimer_ > kHummingDuration ||
            !std::isfinite(crawlTimer_) || crawlTimer_ < 0.f ||
            !std::isfinite(neutralizedTimer_) || neutralizedTimer_ < 0.f ||
            ventSteps_ < 0 || ventSteps_ > kVentSteps ||
            // 爬满段数必须已入侵，否则读档后继续 ++ 会越出房间界（坏档拒绝）。
            (ventSteps_ == kVentSteps && !reachedPlayer_) ||
            // 爬行阶段房间号须与已爬段数一致（末段固定在最末格）。
            (phase == static_cast<int>(Phase::Crawling) &&
             state_.room != (ventSteps_ >= kVentSteps ? kPathLength - 1 : ventSteps_))) {
            is.setstate(std::ios::failbit);
            return;
        }
        phase_ = static_cast<Phase>(phase);                 // 恢复阶段
    }

private:
    enum class Phase { Dormant, Humming, Neutralized, Crawling }; // 四阶段

    // 开始哼歌：随机挑个房间藏起来（1..kPathLength-2），藏身处不通过事件暴露。
    void startHumming() {
        phase_ = Phase::Humming;                              // 切到哼歌
        humTimer_ = kHummingDuration;                         // 设哼歌窗口时长
        std::uniform_int_distribution<int> roomPick(1, kPathLength - 2); // 在中间房间随机挑
        state_.room = roomPick(*rng_);                        // 确定藏身房间
    }

    Phase phase_ = Phase::Dormant; // 当前阶段
    float humTimer_ = 0.f;         // 哼歌剩余秒数
    float crawlTimer_ = 0.f;       // 距下一段管道爬行还剩多少秒
    float neutralizedTimer_ = 0.f; // 距再次哼歌还剩多少秒
    int ventSteps_ = 0;            // 已爬过的管道段数

    static constexpr float kHummingDelay = 15.f;         // 开局多久后开始哼歌
    static constexpr float kHummingDuration = 12.f;      // 哼歌窗口（限时）
    static constexpr float kNeutralizedDelayMax = 60.f;  // 带铁盆后最多多久再次行动
    static constexpr float kCrawlInterval = 3.5f;        // 每段管道爬行间隔
    static constexpr int kVentSteps = 3;                 // 管道段数
};
