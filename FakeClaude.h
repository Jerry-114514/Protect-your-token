#pragma once
// 头文件保护：防止重复包含

#include "DoorWalker.h"
// 引入走门类基类

// FakeClaude：Claude 的分身（彩蛋），走左门，只干扰、不入侵。
class FakeClaude : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::FakeClaude); // 设角色 id
        state_.type = AnimatronicType::FakeClaude;                 // 设角色类型
        state_.route = Route::LeftDoor;                            // 走左门
        DoorWalker::reset(settings);                               // 调用基类完成通用初始化
    }

protected:
    bool realAI() const override { return false; }   // 分身不入侵
    bool claudeGroup() const override { return true; } // 与真身互斥
};
