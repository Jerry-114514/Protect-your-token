#pragma once

#include "Animatronic.h"

// DeepSeek：走管道。哼歌 → 限时带铁盆（Neutralized）或超时爬管道（不可拦截）。
class DeepSeek : public Animatronic {
public:
    void reset(const CustomAISettings& settings) override {
        settings_ = settings;
        state_.id = static_cast<int>(AnimatronicType::DeepSeek);
        state_.type = AnimatronicType::DeepSeek;
        state_.route = Route::Vent;
        state_.room = 0;
        state_.atDoor = false;
        reachedPlayer_ = false;
        phase_ = Phase::Dormant;
        humTimer_ = 0.f;
        crawlTimer_ = 0.f;
        neutralizedTimer_ = 0.f;
        ventSteps_ = 0;
    }

    void update(const AIContext& ctx) override {
        const float crawlInterval = kCrawlInterval / settings_.moveSpeed + settings_.restSeconds;

        switch (phase_) {
        case Phase::Dormant:
            if (ctx.nightElapsed >= kHummingDelay + settings_.restSeconds) {
                startHumming();
            }
            break;

        case Phase::Humming:
            humTimer_ -= ctx.dt;
            if (humTimer_ <= 0.f) {
                // 没处理掉：开始爬管道进攻，不可拦截
                phase_ = Phase::Crawling;
                crawlTimer_ = 0.f;
                state_.atDoor = false;
                state_.room = 0;
            }
            break;

        case Phase::Crawling:
            crawlTimer_ += ctx.dt;
            if (crawlTimer_ >= crawlInterval) {
                crawlTimer_ -= crawlInterval;
                ++ventSteps_;
                state_.room = ventSteps_;
                markMoved();
                if (ventSteps_ == kVentSteps) {
                    state_.room = kPathLength - 1;
                    reachedPlayer_ = true;   // 不可拦截
                }
            }
            break;

        case Phase::Neutralized:
            neutralizedTimer_ -= ctx.dt;
            if (neutralizedTimer_ <= 0.f) startHumming();
            break;
        }
    }

    bool applyBasin(int watchedRoom) {
        if (phase_ != Phase::Humming) return false;
        if (watchedRoom != state_.room) return false;
        phase_ = Phase::Neutralized;
        std::uniform_real_distribution<float> delay(0.f, kNeutralizedDelayMax);
        neutralizedTimer_ = delay(*rng_) + settings_.restSeconds;
        return true;
    }

    bool humming() const { return phase_ == Phase::Humming; }
    bool crawling() const { return phase_ == Phase::Crawling; }
    bool neutralized() const { return phase_ == Phase::Neutralized; }
    int room() const { return state_.room; }

private:
    enum class Phase { Dormant, Humming, Neutralized, Crawling };

    void startHumming() {
        phase_ = Phase::Humming;
        humTimer_ = kHummingDuration;
        std::uniform_int_distribution<int> roomPick(1, kPathLength - 2);
        state_.room = roomPick(*rng_);
    }

    Phase phase_ = Phase::Dormant;
    float humTimer_ = 0.f;
    float crawlTimer_ = 0.f;
    float neutralizedTimer_ = 0.f;
    int ventSteps_ = 0;

    static constexpr float kHummingDelay = 15.f;         // 开局多久后开始哼歌
    static constexpr float kHummingDuration = 12.f;      // 哼歌窗口（限时）
    static constexpr float kNeutralizedDelayMax = 60.f;  // 带铁盆后最多多久再次行动
    static constexpr float kCrawlInterval = 3.5f;        // 每段管道爬行间隔
    static constexpr int kVentSteps = 3;                 // 管道段数
};
