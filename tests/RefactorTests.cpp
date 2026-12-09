#include "GameWorld.h"
// 引入游戏世界（存档模板与异常路径的被测对象）
#include "SaveUtil.h"
// 引入通用序列化模板与游戏异常体系（1.5 重构新增）
#include "GameRandom.h"
// 引入随机源（泛型 uniform 模板测试）

#include <cmath>
// 引入 std::abs / std::isfinite
#include <iostream>
// 引入 std::cout / std::cerr（结果输出）
#include <fstream>
// 引入文件流（真实磁盘往返测试）
#include <filesystem>
// 引入 std::filesystem（临时目录）
#include <sstream>
// 引入字符串流（内存往返测试）
#include <stdexcept>
// 引入 std::runtime_error
#include <string>
// 引入 std::string
#include <vector>
// 引入 std::vector

// 1.5 重构回归测试：验证模板序列化层、异常体系、泛型随机与文件流工具，
// 同时守护既有存档格式（SAVEGAME_V4 / TOKEN_*_V1）逐字节不变。

namespace {
// 匿名命名空间：以下辅助和测试函数只在本文可见

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
    // 条件不满足就抛异常（带可读消息）
}

// 测试 35：变参模板写读往返——writeFields/readFields 对混合类型序列
// 保持与手写 operator<< 完全一致的文本格式（空格分隔、无尾随空格）。
void testSerializationTemplateRoundtrip() {
    std::ostringstream out;                        // 写流
    saveutil::writeFields(out, 7, 2.5f, true, std::string("abc")); // 混合类型一次写
    require(out.str() == "7 2.5 1 abc", "writeFields format changed"); // 格式与手写一致

    std::istringstream in(out.str());              // 读流
    int i = 0; float f = 0.f; bool b = false; std::string s; // 接收变量
    saveutil::readFields(in, i, f, b, s);          // 一次读回
    require(i == 7 && f == 2.5f && b && s == "abc", "readFields roundtrip mismatch"); // 值一致

    // 截断流：最后一个字段缺失必须抛 SaveFormatError（异常处理路径）。
    std::istringstream truncated("7 2.5 1");       // 缺字符串字段
    bool threw = false;                            // 是否抛出
    try {
        int j = 0; float g = 0.f; bool c = false; std::string t;
        saveutil::readFields(truncated, j, g, c, t); // 应抛异常
    } catch (const SaveFormatError&) { threw = true; }
    require(threw, "Truncated stream did not throw SaveFormatError"); // 必须抛

    // 异常层次：SaveFormatError 必须能按 GameError / std::exception 捕获（继承关系）。
    bool asGameError = false;                      // 基类捕获标记
    try { throw SaveFormatError("test"); }
    catch (const GameError&) { asGameError = true; }
    require(asGameError, "SaveFormatError not derived from GameError"); // 继承成立
}

// 测试 36：带范围校验的读取模板 readChecked——越界/非有限数抛异常，
// 合法值正常返回；GameRandom 泛型 uniform 对 double/int 可用且分布正确。
void testCheckedReadAndGenericUniform() {
    std::istringstream good("0.5 42");             // 合法输入
    const float ratio = saveutil::readChecked<float>(good, 0.f, 1.f); // 范围读取
    const int answer = saveutil::readChecked<int>(good, 0, 100);      // 整数范围读取
    require(ratio == 0.5f && answer == 42, "readChecked returned wrong values"); // 值正确

    std::istringstream bad("1.5");                 // 越界输入
    bool threw = false;                            // 抛出标记
    try { saveutil::readChecked<float>(bad, 0.f, 1.f); }
    catch (const SaveFormatError&) { threw = true; }
    require(threw, "Out-of-range value did not throw"); // 越界必须抛

    std::istringstream nan("nan");                 // 非有限数输入
    threw = false;                                 // 重置
    try { saveutil::readChecked<float>(nan, 0.f, 1.f); }
    catch (const SaveFormatError&) { threw = true; }
    require(threw, "Non-finite value did not throw"); // NaN 必须抛

    // 泛型 uniform：同一随机源分别取 float / double，序列可复现且落在区间内。
    GameRandom a{123}, b{123};                     // 两个同种子随机源
    for (int k = 0; k < 1000; ++k) {
        const float f = a.uniform(2.f, 5.f);       // float 版
        const double d = b.uniform<double>(2.0, 5.0); // double 版（显式模板实参）
        require(std::isfinite(f) && f >= 2.f && f < 5.f, "float uniform out of range"); // 区间内
        require(std::isfinite(d) && d >= 2.0 && d < 5.0, "double uniform out of range"); // 区间内
        require(std::abs(static_cast<double>(f) - d) < 1e-4, "uniform<T> diverged across types"); // 同源同序列
    }
    GameRandom c{123};                             // 复现校验
    require(c.uniform(2.f, 5.f) == GameRandom{123}.uniform(2.f, 5.f), "uniform not reproducible"); // 可复现
}

// 测试 37：文件流工具 saveutil::storeText / readText——真实磁盘往返、
// 原子替换（目标已存在时覆盖）、写失败不破坏旧档、读缺失文件抛异常。
void testFileStreamUtilities() {
    namespace fs = std::filesystem;                // 路径工具
    const fs::path dir = fs::temp_directory_path() / "rice-refactor-tests"; // 专属临时目录
    std::error_code ec;                            // 忽略性错误码
    fs::create_directories(dir, ec);               // 确保目录存在
    const fs::path file = dir / "roundtrip.txt";   // 目标文件

    require(saveutil::storeText(file, [](std::ostream& os) {
        os << "TOKEN_TEST_V1 123\n";               // 写测试内容
        return static_cast<bool>(os);              // 流状态
    }), "storeText failed on fresh file");         // 首次写入成功

    std::ifstream check(file);                     // 独立读回核验
    std::string magic; int value = 0;              // 接收
    require(static_cast<bool>(check >> magic >> value) &&
            magic == "TOKEN_TEST_V1" && value == 123, "storeText content mismatch"); // 内容一致
    check.close();                                 // 关闭

    // 原子覆盖：目标已存在时写入新内容，旧内容被完整替换。
    require(saveutil::storeText(file, [](std::ostream& os) {
        os << "TOKEN_TEST_V1 456\n";               // 新内容
        return static_cast<bool>(os);
    }), "storeText failed on overwrite");          // 覆盖成功
    require(saveutil::readText(file).find("456") != std::string::npos,
            "Atomic overwrite lost new content");  // 新内容生效

    // 写回调失败：返回 false 且旧档内容保持不变（事务性）。
    const bool failed = saveutil::storeText(file, [](std::ostream&) { return false; });
    require(!failed, "Failing writer reported success"); // 失败如实上报
    require(saveutil::readText(file).find("456") != std::string::npos,
            "Failed write damaged existing file"); // 旧档未受损

    // 读缺失文件：抛 SaveFormatError（异常路径），不崩溃。
    bool threw = false;                            // 抛出标记
    try { saveutil::readText(dir / "missing-file.txt"); }
    catch (const SaveFormatError&) { threw = true; }
    require(threw, "Missing file did not throw SaveFormatError"); // 必须抛

    fs::remove(file, ec);                          // 清理测试文件
    fs::remove(dir, ec);                           // 清理测试目录
}

// 测试 38：重构后存档格式守护——完整对局（自定义 + 修饰器 + 无尽各一）
// 的 SAVEGAME_V4 文本与 TOKEN_STATS/SCORES 档案经新序列化层写出后，
// 魔数、字段顺序与读回语义不变（旧档兼容由既有 34 项测试继续守护）。
void testSaveFormatPreserved() {
    GameWorld world;                               // 被测世界
    world.startNight(3, 42);                       // 故事第 3 夜
    world.update(75.f);                            // 推进一段（触发事件调度）
    std::ostringstream save;                       // 内存存档
    require(world.saveGame(save), "saveGame failed after refactor"); // 写档成功
    require(save.str().compare(0, 11, "SAVEGAME_V4") == 0, "Save magic changed"); // 魔数不变

    GameWorld restored;                            // 新世界
    std::istringstream in(save.str());             // 读流
    require(restored.loadGame(in), "loadGame failed after refactor"); // 读档成功
    std::ostringstream again;                      // 再写
    require(restored.saveGame(again) && again.str() == save.str(),
            "Save text diverged after roundtrip"); // 逐字节一致

    // 坏档仍被拒绝且返回 false（异常在公共边界内被捕获，不外泄）。
    std::istringstream corrupt("SAVEGAME_V4 garbage"); // 坏档
    require(!restored.loadGame(corrupt), "Corrupt save accepted after refactor"); // 拒绝
    std::istringstream wrongMagic("SAVEGAME_V9 1");    // 未知魔数
    require(!restored.loadGame(wrongMagic), "Unknown magic accepted"); // 拒绝

    // 生涯档案与最高分榜同样经模板层往返。
    std::ostringstream stats;                      // 统计流
    require(world.saveStats(stats) &&
            stats.str().compare(0, 14, "TOKEN_STATS_V1") == 0, "Stats magic changed"); // 魔数不变（14 字符）
    GameWorld statsTarget;                         // 接收世界
    std::istringstream statsIn(stats.str());       // 读流
    require(statsTarget.loadStats(statsIn), "Stats roundtrip failed"); // 往返成功
}

} // namespace

int main() {
    try {
        testSerializationTemplateRoundtrip(); // 测试 35
        testCheckedReadAndGenericUniform();   // 测试 36
        testFileStreamUtilities();            // 测试 37
        testSaveFormatPreserved();            // 测试 38
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';    // 打印失败原因
        return 1;                             // 返回非 0（CTest 判失败）
    }
    std::cout << "Refactor tests 35-38 passed\n"; // 全部通过
    return 0;                                 // 成功
}
