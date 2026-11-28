#pragma once
// 头文件保护：防止重复包含

#include "DoorWalker.h"
// 引入走门类基类

// GPT：走右门；被摄像头盯着所在房间时暂停前进。
class GPT : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::GPT); // 设角色 id
        state_.type = AnimatronicType::GPT;                 // 设角色类型
        state_.route = Route::RightDoor;                    // 走右门
        DoorWalker::reset(settings);                        // 调用基类完成通用初始化
    }

protected:
    bool freezesWhenWatched() const override { return true; } // 被看就冻结不动
};
