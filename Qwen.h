#pragma once
// 头文件保护：防止重复包含

#include "DoorWalker.h"
// 引入走门类基类

// Qwen：走右门，标准行为（不冻结、真身、非 Claude 系），无需覆写虚函数。
class Qwen : public DoorWalker {
public:
    void reset(const CustomAISettings& settings) override {
        state_.id = static_cast<int>(AnimatronicType::QWen); // 设角色 id
        state_.type = AnimatronicType::QWen;                 // 设角色类型
        state_.route = Route::RightDoor;                     // 走右门
        DoorWalker::reset(settings);                         // 调用基类完成通用初始化
    }
};
