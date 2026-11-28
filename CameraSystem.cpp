#include "CameraSystem.h"

void CameraSystem::reset() {
    open_ = false;
    current_ = -1;
}

void CameraSystem::select(int cameraId) {
    if (cameraId >= 0 && cameraId < kCameraCount) {
        current_ = cameraId;
    }
}
