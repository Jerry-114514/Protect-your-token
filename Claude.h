#pragma once

#include "DoorWalker.h"

// Claude：走左门；与分身（FakeClaude）互斥，不同时守门。
class Claude : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::Claude);
        state_.type = AnimatronicType::Claude;
        state_.route = Route::LeftDoor;
        DoorWalker::reset(settings);
    }

protected:
    bool claudeGroup() const override { return true; }
};
