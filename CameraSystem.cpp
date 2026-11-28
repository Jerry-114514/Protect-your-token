#include "CameraSystem.h"
// 引入本类的声明

void CameraSystem::reset() {
    open_ = false;   // 关闭摄像头
    current_ = -1;   // 画面回到「未选中」
}

void CameraSystem::select(int cameraId) {
    // 越界就忽略，别把画面切到无效房间。
    if (cameraId >= 0 && cameraId < kCameraCount) {
        current_ = cameraId; // 只接受合法范围内的摄像头 id
    }
}
