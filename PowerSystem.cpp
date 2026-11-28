#include "PowerSystem.h"

void PowerSystem::reset() {
    power_ = 100.f;
    drainMultiplier_ = 1.0;
    cameraDrain_=kCameraDrain;
}

void PowerSystem::reset(const CustomModeSettings& settings) {
    power_ = settings.totalPower;
    drainMultiplier_ = settings.drainMultiplier;
    cameraDrain_=settings.cameraDrain;
}

void PowerSystem::update(float dt,
                         bool leftDoorClosed, bool rightDoorClosed,
                         bool leftDetectOn, bool rightDetectOn,
                         bool cameraOpen) {
    double drain = 0.0;
    if (leftDoorClosed)  drain += kDoorDrain;
    if (rightDoorClosed) drain += kDoorDrain;
    if (leftDetectOn)    drain += kDetectDrain;
    if (rightDetectOn)   drain += kDetectDrain;
    if (cameraOpen)      drain += cameraDrain_;

    const double remaining = power_ - drain * drainMultiplier_ * dt;
    power_ = remaining > 1e-9 ? remaining : 0.0;
}
