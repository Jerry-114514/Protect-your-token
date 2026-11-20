#include "PowerSystem.h"

void PowerSystem::reset() {
    power_ = 100.f;
}

void PowerSystem::update(float dt,
                         bool leftDoorClosed, bool rightDoorClosed,
                         bool leftDetectOn, bool rightDetectOn,
                         bool cameraOpen) {
    double drain = kBaseDrain;
    if (leftDoorClosed)  drain += kDoorDrain;
    if (rightDoorClosed) drain += kDoorDrain;
    if (leftDetectOn)    drain += kDetectDrain;
    if (rightDetectOn)   drain += kDetectDrain;
    if (cameraOpen)      drain += kCameraDrain;

    const double remaining = power_ - drain * dt;
    power_ = remaining > 1e-9 ? remaining : 0.0;
}
