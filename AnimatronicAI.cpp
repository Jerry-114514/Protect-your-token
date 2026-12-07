#include "AnimatronicAI.h"
#include <cmath>
#include <utility>
// 引入本类声明

#include "Animatronic.h"
// 引入玩偶基类
#include "GPT.h"
// 引入 GPT
#include "Claude.h"
// 引入 Claude
#include "Qwen.h"
// 引入 Qwen
#include "DouBao.h"
// 引入 DouBao
#include "DeepSeek.h"
// 引入 DeepSeek
#include "FakeClaude.h"
// 引入 FakeClaude
#include "Gemini.h"
// 引入 Gemini（1.2 第二步）

#include <algorithm>
// 引入 std::clamp 等
#include <memory>
// 引入 std::make_unique
#include <ostream>
// 引入 std::ostream（saveState 写入用）
#include <istream>
// 引入 std::istream（loadState 读取用）

namespace {
// 匿名命名空间：工厂函数只在本文可见

// 按枚举类型建对应的玩偶对象，reset 时循环调用即可。
std::unique_ptr<Animatronic> makeAnimatronic(AnimatronicType type) {
    switch (type) {
    case AnimatronicType::GPT:        return std::make_unique<GPT>();
    // 建 GPT
    case AnimatronicType::Claude:     return std::make_unique<Claude>();
    // 建 Claude
    case AnimatronicType::Qwen:       return std::make_unique<Qwen>();
    // 建 Qwen
    case AnimatronicType::DouBao:     return std::make_unique<DouBao>();
    // 建 DouBao
    case AnimatronicType::DeepSeek:   return std::make_unique<DeepSeek>();
    // 建 DeepSeek
    case AnimatronicType::FakeClaude: return std::make_unique<FakeClaude>();
    // 建 FakeClaude
    case AnimatronicType::Gemini:     return std::make_unique<Gemini>();
    // 建 Gemini（1.2 第二步）
    case AnimatronicType::Count:      break;
    // Count 不是真实角色，跳过
    }
    return nullptr;
    // 未匹配到则返回空指针
}

} // namespace

AnimatronicAI::AnimatronicAI() = default;
// 默认构造（rng_ 用 random_device 初始化）
AnimatronicAI::~AnimatronicAI() = default;

AnimatronicAI& AnimatronicAI::operator=(AnimatronicAI&& other) noexcept {
    if (this == &other) return *this;
    animatronics_ = std::move(other.animatronics_);
    deepSeek_ = std::exchange(other.deepSeek_, nullptr);
    douBao_ = std::exchange(other.douBao_, nullptr);
    gemini_ = std::exchange(other.gemini_, nullptr);
    states_ = std::move(other.states_);
    movedIds_ = std::move(other.movedIds_);
    repelledIds_ = std::move(other.repelledIds_);
    reachedPlayer_ = other.reachedPlayer_;
    intruderId_ = other.intruderId_;
    aggression_ = other.aggression_;
    settings_ = other.settings_;
    rng_ = std::move(other.rng_);
    for (const auto& actor : animatronics_) actor->bindRandom(rng_);
    return *this;
}
// 默认析构（unique_ptr 自动释放）

// 故事模式开局：第 1..5 夜依次加入 GPT、Claude、Qwen、DouBao、DeepSeek。
void AnimatronicAI::reset(int night) {
    CustomModeSettings settings;
    // 局部配置，先按故事模式填
    // 故事模式登场数：第 1..4 夜依次 1..4 个；第 5 夜在 DeepSeek 之外再加 Gemini 增援。
    // FakeClaude 是彩蛋角色（下标 5），不计入推进登场数，单独按概率开关。
    const int count = std::clamp(night, 1, 5);       // 推进登场的核心角色数（GPT..DeepSeek）
    for (int i = count; i < kAnimatronicCount; ++i) settings.ai[i].enabled = false;
    // 把第 count 个之后的角色都关掉（含 FakeClaude 与 Gemini）
    settings.ai[static_cast<int>(AnimatronicType::FakeClaude)].enabled = false; // 彩蛋先关，下面按概率开
    if (night >= 5) settings.ai[static_cast<int>(AnimatronicType::Gemini)].enabled = true; // 第 5 夜 Gemini 增援
    // 彩蛋：Claude 登场后每夜有概率出现分身
    if (settings.ai[static_cast<int>(AnimatronicType::Claude)].enabled) {
        // 仅当 Claude 上场才掷彩蛋
        // 以 kFakeClaudeChance 概率成功
        if (rng_.chance(kFakeClaudeChance))
            settings.ai[static_cast<int>(AnimatronicType::FakeClaude)].enabled = true;
        // 掷中了就让分身上场
    }

    reset(settings);
    // 按上面的配置创建玩偶
    aggression_ = std::min(0.9f, 0.3f + count * 0.1f);
    // 按夜数设前进成功率：第 1 夜 0.4 → 第 5 夜 0.8
}

// 自定义模式开局：完全按传入配置创建/重置。
void AnimatronicAI::reset(const CustomModeSettings& settings) {
    settings_ = settings;
    // 保存配置副本
    animatronics_.clear();
    // 清空上一局的玩偶
    deepSeek_ = nullptr;
    // 快捷指针清空
    douBao_ = nullptr;
    // 快捷指针清空
    gemini_ = nullptr;
    // Gemini 快捷指针清空
    states_.clear();
    // 状态列表清空
    movedIds_.clear();
    // 移动者列表清空
    reachedPlayer_ = false;
    // 未入侵
    intruderId_ = -1;
    // 无入侵者
    aggression_ = 0.8f; // 自定义模式固定
    // 自定义模式难度固定 0.8

    for (int i = 0; i < kAnimatronicCount; ++i) {
        if (!settings_.ai[i].enabled) continue;
        // 未上场的角色跳过
        auto ai = makeAnimatronic(static_cast<AnimatronicType>(i));
        // 按 id 建对象
        if (!ai) continue;
        // 建失败（不该发生）则跳过
        ai->bindRandom(rng_);
        // 绑定共享随机源
        ai->reset(settings_.ai[i]);
        // 用该角色配置重置
        if (auto* ds = dynamic_cast<DeepSeek*>(ai.get())) deepSeek_ = ds;
        // 是 DeepSeek 就记录快捷指针
        if (auto* db = dynamic_cast<DouBao*>(ai.get())) douBao_ = db;
        // 是 DouBao 就记录快捷指针
        if (auto* gm = dynamic_cast<Gemini*>(ai.get())) gemini_ = gm;
        // 是 Gemini 就记录快捷指针
        animatronics_.push_back(std::move(ai));
        // 收进列表
    }
    rebuildStates();
    // 刷新聚合状态
}

// 每逻辑步更新所有玩偶。
void AnimatronicAI::update(float dt, float nightElapsed, int watchedRoom,
                           bool leftDoorClosed, bool rightDoorClosed) {
    movedIds_.clear();
    // 清空上一步移动者
    repelledIds_.clear();
    // 清空上一步被拦截者
    reachedPlayer_ = false;
    // 重置入侵标记
    intruderId_ = -1;
    // 重置入侵者

    AIContext ctx;
    // 本步上下文
    ctx.dt = dt;
    // 步长
    ctx.nightElapsed = nightElapsed;
    // 本夜累计秒数
    ctx.watchedRoom = watchedRoom;
    // 摄像头正对房间
    ctx.leftDoorClosed = leftDoorClosed;
    // 左门状态
    ctx.rightDoorClosed = rightDoorClosed;
    // 右门状态
    ctx.aggression = aggression_;
    // 前进成功率

    auto anyClaudeAtDoor = [&]() {
        for (const auto& a : animatronics_) {
            const AnimatronicType t = a->state().type;
            if ((t == AnimatronicType::Claude || t == AnimatronicType::FakeClaude) &&
                a->state().atDoor)
                return true;
        }
        return false;
    };
    // 判断当前是否有 Claude / FakeClaude 守在门口

    auto process = [&](Animatronic& a) {
        if (reachedPlayer_) return;
        // 已有人入侵则不再处理后续玩偶
        a.beginStep();
        // 重置本步移动标记
        a.update(ctx);
        // 驱动该玩偶推进
        if (a.movedThisStep()) movedIds_.push_back(a.state().id);
        // 记录了移动
        if (a.repelledThisStep()) repelledIds_.push_back(a.state().id);
        // 记录了成功拦截
        if (a.reachedPlayer()) {
            reachedPlayer_ = true;
            intruderId_ = a.state().id;
        }
        // 记录了入侵
    };

    // Gemini 假影「刚投放」标记在 update 前清零（基类 beginStep 非虚）。
    if (gemini_) gemini_->clearDecoyStarted();

    // DeepSeek 先处理（与原实现顺序一致）
    ctx.claudeGroupAtDoor = anyClaudeAtDoor();
    // 先算一次门口互斥状态
    if (deepSeek_) process(*deepSeek_);
    // DeepSeek 单独先跑
    for (const auto& a : animatronics_) {
        if (a.get() == deepSeek_) continue;
        // 跳过已单独处理的 DeepSeek
        ctx.claudeGroupAtDoor = anyClaudeAtDoor();
        // 每个玩偶处理前刷新门口互斥状态
        process(*a);
        // 处理该玩偶
        if (reachedPlayer_) break;
        // 有人入侵就停
    }

    rebuildStates();
    // 刷新聚合状态
}

// 把每个玩偶的当前状态拷贝到 states_，供快照/检测系统只读访问。
void AnimatronicAI::rebuildStates() {
    states_.clear();
    // 清空旧状态
    states_.reserve(animatronics_.size());
    // 预留容量避免多次分配
    for (const auto& a : animatronics_) states_.push_back(a->state());
    // 逐个拷状态
}

// 检测系统：某扇门口（左/右）是否有玩偶在门口（atDoor）。
bool AnimatronicAI::isAtDoor(Route route) const {
    for (const auto& s : states_) {
        if (s.route == route && s.atDoor) return true;
        // 路线匹配且在门口就返回 true
    }
    return false;
    // 没有则返回 false
}

// 存档：写前进成功率、每个角色的配置、以及每个玩偶的动态状态。
void AnimatronicAI::saveState(std::ostream& os) const {
    os << aggression_ << '\n';                       // 前进成功率
    for (int i = 0; i < kAnimatronicCount; ++i) {
        const auto& s = settings_.ai[i];             // 该角色配置
        os << s.enabled << ' ' << s.moveSpeed << ' ' << s.restSeconds << '\n'; // 上场/速度/休息
    }
    for (const auto& a : animatronics_) {
        a->saveState(os);                            // 玩偶自身状态
        os << '\n';                                  // 每个玩偶一行
    }
    os << rng_ << '\n';
}

// 读档：先读配置并按配置重建玩偶，再逐个恢复玩偶的动态状态。
bool AnimatronicAI::loadState(std::istream& is, bool includesRandomState, int rosterCount) {
    float aggression = 0.f;                          // 暂存前进成功率
    if (!(is >> aggression) || !std::isfinite(aggression) || aggression < 0.f || aggression > 1.f)
        return false;
    if (rosterCount < 1 || rosterCount > kAnimatronicCount) return false; // 角色数非法
    CustomModeSettings settings;                     // 重建用的配置
    for (int i = 0; i < kAnimatronicCount; ++i) {
        auto& s = settings.ai[i];                    // 该角色配置
        if (i < rosterCount) {
            if (!(is >> s.enabled >> s.moveSpeed >> s.restSeconds)) return false; // 读配置失败
        } else {
            s.enabled = false;                       // 存档时不存在的角色（如旧档无 Gemini）→ 不上场
        }
    }
    if (!settings.isValid()) return false;
    reset(settings);                                 // 按配置重建玩偶（会重设 aggression_）
    aggression_ = aggression;                        // 恢复保存的前进成功率
    for (const auto& a : animatronics_) {
        a->loadState(is);
        if (!is) return false;
        if (a->reachedPlayer()) {
            if (reachedPlayer_) return false;
            reachedPlayer_ = true;
            intruderId_ = a->state().id;
        }
    }
    if (includesRandomState && !(is >> rng_)) return false;
    rebuildStates();                                 // 刷新聚合状态
    return static_cast<bool>(is);                    // 流是否仍可用
}

bool AnimatronicAI::isDeepSeekHumming() const { return deepSeek_ && deepSeek_->humming(); }
// DeepSeek 是否哼歌（未上场则 false）
bool AnimatronicAI::isDeepSeekCrawling() const { return deepSeek_ && deepSeek_->crawling(); }
// DeepSeek 是否爬行
bool AnimatronicAI::isDeepSeekNeutralized() const { return deepSeek_ && deepSeek_->neutralized(); }
// DeepSeek 是否已扣盆
int AnimatronicAI::deepSeekRoom() const { return deepSeek_ ? deepSeek_->room() : -1; }
// DeepSeek 当前房间（未上场则 -1）
float AnimatronicAI::deepSeekHumTimer() const { return deepSeek_ ? deepSeek_->humTimer() : 0.f; }
// DeepSeek 哼歌窗口剩余秒数（未上场则 0）
int AnimatronicAI::deepSeekVentSteps() const { return deepSeek_ ? deepSeek_->ventSteps() : 0; }
// DeepSeek 已爬管道段数（未上场则 0）
bool AnimatronicAI::applyBasin(int watchedRoom) { return deepSeek_ && deepSeek_->applyBasin(watchedRoom); }
// 尝试扣铁盆

bool AnimatronicAI::douBaoDashing() const { return douBao_ && douBao_->dashing(); }
// DouBao 是否冲刺
float AnimatronicAI::douBaoUnseal() const { return douBao_ ? douBao_->unseal() : 0.f; }
// DouBao 解封进度（未上场则 0）

bool AnimatronicAI::geminiDecoyActive() const { return gemini_ && gemini_->decoyActive(); }
// Gemini 假影是否激活（未上场则 false）
int AnimatronicAI::geminiDecoyRoom() const { return gemini_ ? gemini_->decoyRoom() : -1; }
// 假影所在监控房间（未上场则 -1）
float AnimatronicAI::geminiDecoyTimer() const { return gemini_ ? gemini_->decoyTimer() : 0.f; }
// 假影剩余秒数（未上场则 0）
bool AnimatronicAI::geminiDecoyStarted() const { return gemini_ && gemini_->decoyStartedThisStep(); }
// 本步是否刚投放假影
