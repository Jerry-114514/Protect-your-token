## 保卫大白饭开发程序

# 背景
玩家扮演一个子智能体（subAgent），受命于用户（User）在用户睡觉时保护用户的token（大白饭）

# 场景
用户的工作区（场景为一个办公室），有左门和右门，也有管道，许多房间有摄像头，5个ai原来应在办公区办公

# 防御
主人在睡觉前为subagent留了一些预留token（相当于电量），subagent不可以动用除此之外的其他token
办公室左右门都有检测系统（耗token）和拦截系统（门）（打开系统耗token），当预留token耗尽时不能看监控和拦截系统和检测系统
检测系统：检测门口是否有ai
拦截系统：拦截门口的ai（拦截需至少开启3秒）

# 5个ai简介
GPT：被监控盯着就不会移动，否则会移动，从右门进攻，在右门门口可被拦截系统拦截
Claude：从左门进攻，在左门门口可被拦截系统拦截
Qwen：从右门进攻，在右门门口可被拦截系统拦截
Doubao：从左门进攻，分两阶段。第一阶段待在远处慢慢解封（看监控会减缓解封进度，不可逆），第二阶段 3 秒内冲刺到左门口（盯着看也不会停），到门口若没关门则触发 jumpscare
Deepseek：当场上出现deepseek的哼歌声时，要限时在监控中找到deepseek并为它带上铁盆，否则哼歌结束后deepseek将从管道进攻且不可拦截，速度比Claude快一点点

# 胜负机制
胜：subagent在用户6点起床前守护住大白饭就胜利
负：在用户起床前白饭被吃就落败

# JumpScare
本游戏为全年龄向绿色健康游戏，因此不存在恐怖元素
jumpscare：对应ai跑进房间跳进大白饭盆当中将白饭一扫二光的画面，subagent尝试拦截但无果
失败动画：User从床上起来，发现自己token没了，对subagent生气


### 2026/11/20 日更新内容

## 自定义模式

通关普通第 5 夜后解锁，也可输入作弊码 `114514` 解锁。解锁后可跨夜保留，通过存档恢复。自定义模式胜利不会触发普通第 5 夜的通关解锁。

在项目目录构建后，运行 `build/cmake_test.exe --custom`。首次进入时按提示输入作弊码，随后依次输入 5 个 AI 的上场开关（0 或 1）、移动速度倍率和休息秒数，最后输入总电量及耗电倍率。例如单个 AI 的输入 `1 2 10` 表示上场、两倍移动速度、移动后休息 10 秒。可全部关闭 AI。设置结束后进入原有命令行模拟演示。

| 参数 | 范围及含义 |
| --- | --- |
| 每个 AI 的移动速度 | 0.1～10 倍，移动尝试间隔除以该倍率。普通 AI 的前进概率保留第 5 夜水平。 |
| 每个 AI 的休息间隔 | 0～300 秒，每次成功移动或被击退后额外等待。首次普通移动只受速度控制。 |
| 总电量 | 0～1000000 token，0 表示开局即无电。 |
| 耗电倍率 | 0～100，统一乘到基础、门、检测、监控消耗。0 表示不耗电，初始电量仍需大于 0 才能使用设备。 |

DeepSeek 的速度影响管道爬行，休息间隔追加到首次哼歌前、扣盆后的随机等待以及每段管道爬行间隔。哼歌反应窗口仍为 12 秒，门启动时间仍为 3 秒，普通 AI 的门口反应窗口仍为 5 秒。

后端接入示例

```cpp
GameWorld world;
world.enterCheatCode("114514"); // 输入cheatcode（114514）或通过普通第 5 夜获得解锁
CustomModeSettings settings;
settings.ai[0].enabled = false; // 关闭 GPT，其余默认上场
settings.ai[3].moveSpeed = 2.f; // Doubao 两倍速度
settings.ai[3].restSeconds = 10.f;
settings.totalPower = 150.f;
settings.drainMultiplier = 0.8f;
bool started = world.startCustomNight(settings, 42);
```

`startCustomNight` 在未解锁或参数非法时返回 false，保留当前游戏状态。参数在开局时复制，`snapshot()` 提供 `customMode`、`customModeUnlocked` 和 `totalPower`，角色 ID 始终对应 `AnimatronicType`，角色列表只包含上场 AI。

后端提供 `saveProgress(std::ostream&)`、`loadProgress(std::istream&)` 保存和恢复解锁状态。命令行自动使用当前工作目录中的 `token-progress.txt`。该文件为可编辑的本地进度，格式为 `TOKEN_PROGRESS_V1 1`，支持主动作弊解锁。游戏中原有的 `update`、命令、快照及事件接口继续用于自定义模式。

## 更聪明的Claude
//注意：此为一个彩蛋（可能），解锁Claude 后每一夜有概率触发
claude大小姐带来了她从中转站带来的的子智能体（确信）作为分身，当你看到出现在门口的claude时，她不一定是真身，当然，分身和真身并不完全相同，怎么有点像只橙色的鲸鱼？

# 分身系统
分身只造成干扰，不jumpscare，也不需要防御

# 防御分身
分身无需防御，伪装进攻后就会走，不会进门

## 摄像头耗电

打开摄像头会耗电

##整体难度下调

下调了难度