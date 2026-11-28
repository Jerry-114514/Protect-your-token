#pragma once

#include "DoorWalker.h"

// FakeClaude：Claude 的分身（彩蛋），走左门，只干扰、不入侵。
class FakeClaude : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::FakeClaude);
        state_.type = AnimatronicType::FakeClaude;
        state_.route = Route::LeftDoor;
        DoorWalker::reset(settings);
    }

protected:
    bool realAI() const override { return false; }
    bool claudeGroup() const override { return true; }
};
