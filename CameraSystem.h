#pragma once
// 头文件保护：防止重复包含

#include <iosfwd>
// 引入 std::ostream / std::istream 前置声明（saveState/loadState 用）

// 摄像头：当前切到哪个摄像头、是否开着（这里摄像头 id == 房间 id，一一对应）
class CameraSystem {
public:
    void reset();                // 复位：关闭摄像头、清空当前画面
    void open()   { open_ = true; }   // 打开摄像头
    void close()  { open_ = false; }  // 关闭摄像头（停电时也会被调用）
    void select(int cameraId);   // 切换画面（id 越界则忽略）

    bool isOpen() const { return open_; }          // 摄像头是否开启
    int current() const { return current_; }       // 当前画面房间（未选为 -1）
    bool isObserving(int room) const { return open_ && current_ == room; }
    // 是否正观察某房间：只有「开启」且「画面正对该房间」才为 true
    void saveState(std::ostream& os) const; // 把开启状态/当前画面写入流
    void loadState(std::istream& is);       // 从流恢复（非法抛 SaveFormatError）

    static constexpr int kCameraCount = 5; // 摄像头数量（与房间数 kPathLength 一致）

private:
    bool open_ = false;   // 摄像头是否开启
    int current_ = -1;    // 当前画面房间
};
