#include "AnimatronicAI.h"

#include <algorithm>

namespace {
struct CharacterDef {
    AnimatronicType type;
    Route route;
    bool freezesWhenWatched; // GPT：被监控盯着就不动
    float moveIntervalMin;
    float moveIntervalMax;
};

// 固定阵容：夜 1 先出 GPT，之后每夜按顺序多登场一个
const CharacterDef kRoster[AnimatronicAI::kMaxAnimatronics] = {
    {AnimatronicType::GPT,      Route::RightDoor, true,  4.0f, 6.0f}, // 被盯着就不动
    {AnimatronicType::Claude,   Route::LeftDoor,  false, 4.0f, 6.0f},
    {AnimatronicType::QWen,     Route::RightDoor, false, 4.0f, 6.0f},
    {AnimatronicType::DouBao,   Route::LeftDoor,  false, 1.5f, 2.5f}, // 移动极快
    {AnimatronicType::DeepSeek, Route::Vent,      false, 0.0f, 0.0f}, // 特殊机制，不走通用逻辑
};
} // namespace

void AnimatronicAI::reset(int night) {
    states_.clear();
    moveTimers_.clear();
    retreatTimers_.clear();
    attackTimers_.clear();
    movedIds_.clear();
    reachedPlayer_ = false;
    intruderId_ = -1;

    // 登场数量 = 夜数，封顶 5 个；按固定阵容顺序逐个登场
    int count = std::max(1, std::min(night, kMaxAnimatronics));
    for (int i = 0; i < count; ++i) {
        AnimatronicState a;
        a.id = i;
        a.type = kRoster[i].type;
        a.route = kRoster[i].route;
        a.room = 0;
        states_.push_back(a);
        moveTimers_.push_back(kRoster[i].moveIntervalMin);
        retreatTimers_.push_back(0.f);
        attackTimers_.push_back(0.f);
    }

    // 夜数越高越凶
    aggression_ = std::min(0.9f, 0.3f + night * 0.1f);

    // DeepSeek 状态复位
    deepSeekPhase_ = DeepSeekPhase::Dormant;
    deepSeekHumTimer_ = 0.f;
    deepSeekCrawlTimer_ = 0.f;
    deepSeekNeutralizedTimer_ = 0.f;
    deepSeekVentSteps_ = 0;
}

bool AnimatronicAI::isAtDoor(Route route) const {
    for (const AnimatronicState& s : states_) {
        if (s.route == route && s.atDoor) return true;
    }
    return false;
}

bool AnimatronicAI::isDeepSeekHumming() const { return deepSeekPhase_ == DeepSeekPhase::Humming; }
bool AnimatronicAI::isDeepSeekCrawling() const { return deepSeekPhase_ == DeepSeekPhase::Crawling; }
bool AnimatronicAI::isDeepSeekNeutralized() const { return deepSeekPhase_ == DeepSeekPhase::Neutralized; }

int AnimatronicAI::deepSeekRoom() const {
    for (const AnimatronicState& s : states_) {
        if (s.type == AnimatronicType::DeepSeek) return s.room;
    }
    return -1;
}

bool AnimatronicAI::applyBasin(int watchedRoom) {
    // 只有在哼歌阶段、且摄像头正对着 DeepSeek 藏身房间时才能带上铁盆
    if (deepSeekPhase_ != DeepSeekPhase::Humming) return false;
    if (watchedRoom != deepSeekRoom()) return false;
    deepSeekPhase_ = DeepSeekPhase::Neutralized;
    // 铁盆只是暂缓：随机等待（不超过 1 分钟）后 DeepSeek 会再次行动
    std::uniform_real_distribution<float> delay(0.f, kNeutralizedDelayMax);
    deepSeekNeutralizedTimer_ = delay(rng_);
    return true;
}

void AnimatronicAI::startHumming(AnimatronicState& ds) {
    deepSeekPhase_ = DeepSeekPhase::Humming;
    deepSeekHumTimer_ = kHummingDuration;
    std::uniform_int_distribution<int> roomPick(1, kPathLength - 2);
    ds.room = roomPick(rng_); // 换个房间再次哼歌
}

void AnimatronicAI::updateDeepSeek(float dt, float nightElapsed) {
    AnimatronicState* ds = nullptr;
    for (AnimatronicState& s : states_) {
        if (s.type == AnimatronicType::DeepSeek) { ds = &s; break; }
    }
    if (!ds) return; // DeepSeek 尚未登场（night < 5）

    switch (deepSeekPhase_) {
    case DeepSeekPhase::Dormant:
        if (nightElapsed >= kHummingDelay) {
            startHumming(*ds); // 首次藏到某个房间哼歌
        }
        break;

    case DeepSeekPhase::Humming:
        deepSeekHumTimer_ -= dt;
        if (deepSeekHumTimer_ <= 0.f) {
            // 没处理掉：开始爬管道进攻，不可拦截
            deepSeekPhase_ = DeepSeekPhase::Crawling;
            deepSeekCrawlTimer_ = 0.f;
            ds->atDoor = false;
            ds->room = 0;
        }
        break;

    case DeepSeekPhase::Crawling:
        deepSeekCrawlTimer_ += dt;
        if (deepSeekCrawlTimer_ >= kDeepSeekCrawlInterval) {
            deepSeekCrawlTimer_ -= kDeepSeekCrawlInterval;
            ++deepSeekVentSteps_;
            ds->room = deepSeekVentSteps_;
            movedIds_.push_back(ds->id);
            if (deepSeekVentSteps_ == kDeepSeekVentSteps) {
                ds->room = kPathLength - 1;
                reachedPlayer_ = true;
                intruderId_ = ds->id; // 不可拦截，直接冲进来
            }
        }
        break;

    case DeepSeekPhase::Neutralized:
        // 已带铁盆：暂缓一段时间后再次开始哼歌，玩家需重新找到并带上铁盆
        deepSeekNeutralizedTimer_ -= dt;
        if (deepSeekNeutralizedTimer_ <= 0.f) {
            startHumming(*ds);
        }
        break;
    }
}

void AnimatronicAI::update(float dt, float nightElapsed, int watchedRoom,
                           bool leftDoorArmed, bool rightDoorArmed) {
    movedIds_.clear();

    // 1. DeepSeek 特殊状态机
    updateDeepSeek(dt, nightElapsed);
    if (reachedPlayer_) return;

    // 2. 其余 4 个玩偶的通用路线逻辑
    for (std::size_t i = 0; i < states_.size(); ++i) {
        AnimatronicState& s = states_[i];
        if (s.type == AnimatronicType::DeepSeek) continue;

        const CharacterDef& def = kRoster[s.id];
        float& moveTimer = moveTimers_[i];
        float& retreat = retreatTimers_[i];
        float& attack = attackTimers_[i];

        bool blocked = (s.route == Route::LeftDoor) ? leftDoorArmed : rightDoorArmed;

        // 到入口后先等待。连续拦截三秒使其退回。
        if (s.atDoor) {
            attack -= dt;
            if (!blocked) {
                retreat = kRetreatDelay;
                if (attack <= 0.f) {
                    reachedPlayer_ = true;
                    intruderId_ = s.id;
                    return;
                }
                continue;
            }
            retreat -= dt;
            if (retreat <= 0.f) {
                s.room = kPathLength - 3;
                s.atDoor = false;
                moveTimer = def.moveIntervalMin;
                movedIds_.push_back(s.id); // 退回也算一次移动
            }
            continue;
        }

        if (def.freezesWhenWatched && watchedRoom == s.room) continue;
        moveTimer -= dt;
        if (moveTimer > 0.f) continue;

        std::uniform_real_distribution<float> interval(def.moveIntervalMin, def.moveIntervalMax);
        moveTimer += interval(rng_);

        std::bernoulli_distribution roll(aggression_);
        if (roll(rng_)) {
            ++s.room;
            movedIds_.push_back(s.id);
            if (s.room >= kPathLength - 1) {
                s.room = kPathLength - 1;
                s.atDoor = true;
                retreat = kRetreatDelay;
                attack = kAttackDelay;
            }
        }
    }
}
