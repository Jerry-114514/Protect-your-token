#pragma once
// 1.5 重构新增：通用序列化模板 + 游戏异常体系 + 文件流工具（header-only）。
// 设计目标：各子系统 saveState/loadState 复用同一套变参模板读写；
// 坏档以 SaveFormatError 在内部传播、在公共 bool 接口处统一捕获（对外语义不变）；
// 磁盘写入统一走 storeText 的「临时文件 + 原子替换」事务语义（与桌面版 store() 一致）。

#include <cmath>
// std::isfinite（浮点字段校验）
#include <filesystem>
// std::filesystem::path / rename / remove（文件流工具）
#include <fstream>
// std::ifstream / std::ofstream（文件流）
#include <functional>
// std::function（storeText 写回调）
#include <istream>
// std::istream
#include <ostream>
// std::ostream
#include <sstream>
// std::ostringstream（readText 缓冲）
#include <stdexcept>
// std::runtime_error（异常基类）
#include <string>
// std::string
#include <type_traits>
// std::is_floating_point_v（if constexpr 编译期分支）
#include <utility>
// std::exchange（writeFields 首字段判定）

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
// MoveFileExW / GetCurrentProcessId（Windows 原子替换与临时文件名）
#else
#include <unistd.h>
// getpid（POSIX 临时文件名）
#endif

// 游戏异常体系：可预期的业务错误统一派生自 GameError；
// 存档/档案格式错误用 SaveFormatError，既能按具体类型也能按基类捕获。
class GameError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error; // 继承构造（消息透传）
};

class SaveFormatError : public GameError {
public:
    using GameError::GameError; // 继承构造
};

namespace saveutil {
// 通用序列化工具：输出与手写 operator<< 逐字节兼容（空格分隔、无尾随空格）。

// 变参模板写出：折叠表达式按参数顺序逐个写入，字段间恰好一个空格。
template<typename... Args>
void writeFields(std::ostream& out, const Args&... args) {
    bool first = true; // 首字段前不加分隔空格
    ((out << (std::exchange(first, false) ? "" : " ") << args), ...);
}

// 变参模板读回：任一字段缺失/格式错误即抛 SaveFormatError（截断流安全）。
template<typename... Args>
void readFields(std::istream& in, Args&... args) {
    ((in >> args), ...); // 一旦失败流进入 fail 态，后续读取自动跳过
    if (!in) throw SaveFormatError("存档字段缺失或格式错误");
}

// 带范围校验的读取模板：越界/非有限数一律抛异常，校验通过才返回值。
template<typename T>
T readChecked(std::istream& in, T low, T high) {
    T value{}; // 接收字段
    if (!(in >> value)) throw SaveFormatError("存档字段缺失或格式错误");
    if constexpr (std::is_floating_point_v<T>) {
        if (!std::isfinite(value)) throw SaveFormatError("存档包含非有限数值");
        // NaN/Inf 视为坏档（仅浮点类型做此检查）
    }
    if (value < low || value > high) throw SaveFormatError("存档数值越界");
    return value;
}

// 原子写文件：先写同目录临时文件，成功后整体替换目标；
// 任何一步失败都清理临时文件、保留旧档并返回 false（事务性）。
inline bool storeText(const std::filesystem::path& dest,
                      const std::function<bool(std::ostream&)>& write) {
    namespace fs = std::filesystem;
    auto temp = dest;
#ifdef _WIN32
    temp += "." + std::to_string(GetCurrentProcessId()); // 进程号防并发碰撞
#endif
    temp += ".tmp";
    struct Cleanup { // RAII：提前返回时清理临时文件
        const fs::path& path;
        bool owned = false;
        ~Cleanup() {
            if (owned) { std::error_code ignored; fs::remove(path, ignored); }
        }
    } cleanup{temp};
    std::ofstream out(temp, std::ios::binary);
    if (!out) return false; // 临时文件打不开：旧档未动
    cleanup.owned = true;
    if (!write(out)) return false; // 写回调失败：旧档未动
    out.close();
    if (!out) return false; // 落盘失败
#ifdef _WIN32
    const bool replaced = MoveFileExW(temp.c_str(), dest.c_str(),
                                      MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    std::error_code ec;
    fs::rename(temp, dest, ec); // POSIX rename 原子覆盖
    const bool replaced = !ec;
#endif
    if (replaced) cleanup.owned = false; // 替换成功：临时文件已不存在
    return replaced;
}

// 读整个文本文件；打不开或读失败抛 SaveFormatError（由调用方决定兜底策略）。
inline std::string readText(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw SaveFormatError("无法打开文件: " + path.string());
    std::ostringstream buffer;
    buffer << in.rdbuf(); // 一次搬空文件内容
    if (in.bad()) throw SaveFormatError("读取文件失败: " + path.string());
    return buffer.str();
}

} // namespace saveutil
