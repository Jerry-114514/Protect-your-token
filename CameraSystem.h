#pragma once

// 摄像头：当前切到哪个摄像头、是否开着（这里摄像头 id == 房间 id，一一对应）
class CameraSystem {
public:
    void reset();
    void open()   { open_ = true; }
    void close()  { open_ = false; }
    void select(int cameraId);

    bool isOpen() const { return open_; }
    int current() const { return current_; }
    bool isObserving(int room) const { return open_ && current_ == room; }

    static constexpr int kCameraCount = 5;

private:
    bool open_ = false;
    int current_ = -1;
};
