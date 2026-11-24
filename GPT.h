#pragma once

#include "DoorWalker.h"

// GPT：走右门；被摄像头盯着所在房间时暂停前进。
class GPT : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::GPT);
        state_.type = AnimatronicType::GPT;
        state_.route = Route::RightDoor;
        DoorWalker::reset(settings);
    }

protected:
    bool freezesWhenWatched() const override { return true; }
};
