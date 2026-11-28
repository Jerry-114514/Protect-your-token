#pragma once
// 头文件保护：防止重复包含

#include "DoorWalker.h"
// 引入走门类基类

// Claude：走左门；与分身（FakeClaude）互斥，不同时守门。
class Claude : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::Claude); // 设角色 id
        state_.type = AnimatronicType::Claude;                 // 设角色类型
        state_.route = Route::LeftDoor;                        // 走左门
        DoorWalker::reset(settings);                           // 调用基类完成通用初始化
    }

protected:
    bool claudeGroup() const override { return true; } // 属于 Claude 系，参与门口互斥
};
