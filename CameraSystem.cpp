#include "CameraSystem.h"
// 引入本类的声明
#include "SaveUtil.h"
// 引入序列化模板与异常体系（1.5 重构）
#include <ostream>
// 引入 std::ostream（saveState 写入用）
#include <istream>
// 引入 std::istream（loadState 读取用）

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

// 存档：写开启状态和当前画面。
void CameraSystem::saveState(std::ostream& os) const {
    saveutil::writeFields(os, open_, current_);
}

// 读档：读回开启状态和当前画面；非法抛 SaveFormatError。
void CameraSystem::loadState(std::istream& is) {
    saveutil::readFields(is, open_);
    current_ = saveutil::readChecked<int>(is, -1, kCameraCount - 1);
}
