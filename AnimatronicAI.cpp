#include "AnimatronicAI.h"

#include "Animatronic.h"
#include "GPT.h"
#include "Claude.h"
#include "Qwen.h"
#include "DouBao.h"
#include "DeepSeek.h"
#include "FakeClaude.h"

#include <algorithm>
#include <memory>

namespace {

std::unique_ptr<Animatronic> makeAnimatronic(AnimatronicType type) {
    switch (type) {
    case AnimatronicType::GPT:        return std::make_unique<GPT>();
    case AnimatronicType::Claude:     return std::make_unique<Claude>();
    case AnimatronicType::QWen:       return std::make_unique<Qwen>();
    case AnimatronicType::DouBao:     return std::make_unique<DouBao>();
    case AnimatronicType::DeepSeek:   return std::make_unique<DeepSeek>();
    case AnimatronicType::FakeClaude: return std::make_unique<FakeClaude>();
    case AnimatronicType::Count:      break;
    }
    return nullptr;
}

} // namespace

AnimatronicAI::AnimatronicAI() = default;
AnimatronicAI::~AnimatronicAI() = default;

void AnimatronicAI::reset(int night) {
    CustomModeSettings settings;
    const int count = std::clamp(night, 1, kStoryAnimatronics); // 故事模式下登场的 AI 个数
    for (int i = count; i < kAnimatronicCount; ++i) settings.ai[i].enabled = false;
    // 彩蛋：Claude 登场后每夜有概率出现分身
    if (settings.ai[static_cast<int>(AnimatronicType::Claude)].enabled) {
        std::bernoulli_distribution egg(kFakeClaudeChance);
        if (egg(rng_))
            settings.ai[static_cast<int>(AnimatronicType::FakeClaude)].enabled = true;
    }

    reset(settings);
    aggression_ = std::min(0.9f, 0.3f + count * 0.1f);
}

void AnimatronicAI::reset(const CustomModeSettings& settings) {
    settings_ = settings;
    animatronics_.clear();
    deepSeek_ = nullptr;
    douBao_ = nullptr;
    states_.clear();
    movedIds_.clear();
    reachedPlayer_ = false;
    intruderId_ = -1;
    aggression_ = 0.8f; // 自定义模式固定

    for (int i = 0; i < kAnimatronicCount; ++i) {
        if (!settings_.ai[i].enabled) continue;
        auto ai = makeAnimatronic(static_cast<AnimatronicType>(i));
        if (!ai) continue;
        ai->bindRandom(rng_);
        ai->reset(settings_.ai[i]);
        if (auto* ds = dynamic_cast<DeepSeek*>(ai.get())) deepSeek_ = ds;
        if (auto* db = dynamic_cast<DouBao*>(ai.get())) douBao_ = db;
        animatronics_.push_back(std::move(ai));
    }
    rebuildStates();
}

void AnimatronicAI::update(float dt, float nightElapsed, int watchedRoom,
                           bool leftDoorArmed, bool rightDoorArmed,
                           bool leftDoorClosed, bool rightDoorClosed) {
    movedIds_.clear();
    reachedPlayer_ = false;
    intruderId_ = -1;

    AIContext ctx;
    ctx.dt = dt;
    ctx.nightElapsed = nightElapsed;
    ctx.watchedRoom = watchedRoom;
    ctx.leftDoorArmed = leftDoorArmed;
    ctx.rightDoorArmed = rightDoorArmed;
    ctx.leftDoorClosed = leftDoorClosed;
    ctx.rightDoorClosed = rightDoorClosed;
    ctx.aggression = aggression_;

    auto anyClaudeAtDoor = [&]() {
        for (const auto& a : animatronics_) {
            const AnimatronicType t = a->state().type;
            if ((t == AnimatronicType::Claude || t == AnimatronicType::FakeClaude) &&
                a->state().atDoor)
                return true;
        }
        return false;
    };

    auto process = [&](Animatronic& a) {
        if (reachedPlayer_) return;
        a.beginStep();
        a.update(ctx);
        if (a.movedThisStep()) movedIds_.push_back(a.state().id);
        if (a.reachedPlayer()) {
            reachedPlayer_ = true;
            intruderId_ = a.state().id;
        }
    };

    // DeepSeek 先处理（与原实现顺序一致）
    ctx.claudeGroupAtDoor = anyClaudeAtDoor();
    if (deepSeek_) process(*deepSeek_);
    for (const auto& a : animatronics_) {
        if (a.get() == deepSeek_) continue;
        ctx.claudeGroupAtDoor = anyClaudeAtDoor();
        process(*a);
        if (reachedPlayer_) break;
    }

    rebuildStates();
}

void AnimatronicAI::rebuildStates() {
    states_.clear();
    states_.reserve(animatronics_.size());
    for (const auto& a : animatronics_) states_.push_back(a->state());
}

bool AnimatronicAI::isAtDoor(Route route) const {
    for (const auto& s : states_) {
        if (s.route == route && s.atDoor) return true;
    }
    return false;
}

bool AnimatronicAI::isDeepSeekHumming() const { return deepSeek_ && deepSeek_->humming(); }
bool AnimatronicAI::isDeepSeekCrawling() const { return deepSeek_ && deepSeek_->crawling(); }
bool AnimatronicAI::isDeepSeekNeutralized() const { return deepSeek_ && deepSeek_->neutralized(); }
int AnimatronicAI::deepSeekRoom() const { return deepSeek_ ? deepSeek_->room() : -1; }
bool AnimatronicAI::applyBasin(int watchedRoom) { return deepSeek_ && deepSeek_->applyBasin(watchedRoom); }

bool AnimatronicAI::douBaoDashing() const { return douBao_ && douBao_->dashing(); }
float AnimatronicAI::douBaoUnseal() const { return douBao_ ? douBao_->unseal() : 0.f; }
