#pragma once
// 头文件保护：防止重复包含

#include <algorithm>
// 引入 std::sort / std::min
#include <cmath>
// 引入 std::isfinite
#include <istream>
// 引入 std::istream
#include <ostream>
// 引入 std::ostream
#include <string>
// 引入 std::string（魔数）
#include <vector>
// 引入 std::vector

// 本地最高分榜（1.2 第三步）：记录无尽模式前 5 名，独立持久化 TOKEN_SCORES_V1。
// 与对局存档、生涯档案相互独立；读档合并保留两侧最高（只增不减语义）。

// 单条榜单记录。
struct ScoreEntry {
    float score = 0.f;     // 分数（存活秒数 × 难度系数）
    float survived = 0.f;  // 存活秒数
    int level = 1;         // 终局难度等级
};

class ScoreBoard {
public:
    // 提交一条成绩：插入并按分数降序排序，只保留前 kMaxEntries 名。
    void submit(float score, float survived, int level) {
        if (!std::isfinite(score) || score < 0.f) return; // 非法分数忽略
        entries_.push_back(ScoreEntry{score, survived, level}); // 插入
        std::sort(entries_.begin(), entries_.end(),
                  [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; }); // 降序
        if (entries_.size() > kMaxEntries) entries_.resize(kMaxEntries); // 裁剪
    }

    const std::vector<ScoreEntry>& entries() const { return entries_; }
    // 榜单（只读，降序）

    // 序列化：魔数 + 条数 + 每条（分数 存活 等级）。
    bool save(std::ostream& output) const {
        output << "TOKEN_SCORES_V1\n";             // 版本魔数
        output << entries_.size() << '\n';         // 条数
        for (const auto& e : entries_)
            output << e.score << ' ' << e.survived << ' ' << e.level << '\n'; // 逐条
        return static_cast<bool>(output);          // 流是否可用
    }

    // 读档：校验后与现榜合并（取两侧并集的前 5 名），坏档拒绝且不改动现榜。
    bool load(std::istream& input) {
        std::string magic;                         // 魔数
        if (!(input >> magic) || magic != "TOKEN_SCORES_V1") return false; // 魔数校验
        int count = 0;                             // 条数
        if (!(input >> count) || count < 0 || count > kMaxEntries) return false; // 条数校验
        std::vector<ScoreEntry> loaded;            // 临时榜单
        for (int i = 0; i < count; ++i) {
            ScoreEntry e;                          // 临时记录
            if (!(input >> e.score >> e.survived >> e.level)) return false; // 读失败
            if (!std::isfinite(e.score) || e.score < 0.f ||
                !std::isfinite(e.survived) || e.survived < 0.f ||
                e.level < 1 || e.level > 20)
                return false;                      // 取值非法拒绝
            loaded.push_back(e);                   // 收集
        }
        input >> std::ws;                          // 吃尾部空白
        if (input.bad() || !input.eof()) return false; // 不允许多余内容
        // 合并：现榜 + 读入榜 → 排序 → 取前 5。
        for (const auto& e : loaded) entries_.push_back(e); // 并入
        std::sort(entries_.begin(), entries_.end(),
                  [](const ScoreEntry& a, const ScoreEntry& b) { return a.score > b.score; });
        if (entries_.size() > kMaxEntries) entries_.resize(kMaxEntries); // 裁剪
        return true;                               // 成功
    }

private:
    std::vector<ScoreEntry> entries_;              // 榜单（降序，≤5 条）
    static constexpr std::size_t kMaxEntries = 5;  // 榜单上限
};
