#pragma once

#include "DoorWalker.h"

// Qwen：走右门，标准行为。
class Qwen : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::QWen);
        state_.type = AnimatronicType::QWen;
        state_.route = Route::RightDoor;
        DoorWalker::reset(settings);
    }
};
