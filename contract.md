# 开发契约

本文件规定本项目的命名规范与代码逻辑约定。所有新增/修改的代码必须遵守本文；
若某处旧代码与本文冲突，以本文为准并顺手修正。

---

## 一、命名契约

| 目标 | 规则 | 示例 |
| --- | --- | --- |
| `struct` / `class` / `enum class` | 大驼峰（PascalCase），每个单词首字母大写 | `AnimatronicAI`、`GameWorld`、`GameSnapshot` |
| 枚举值 | 大驼峰，**不加 `k` 前缀** | `GameState::Playing`、`Route::LeftDoor` |
| 常量（`constexpr` / `static` / `const`） | `k` + 大驼峰 | `kAnimatronicCount`、`kDoorDrain`、`kHourDuration` |
| 函数 / 方法 | 小驼峰（lowerCamelCase），首单词小写，其余单词首字母大写 | `isAtDoor`、`startNight`、`applyBasin` |
| 类内 `private` 成员变量 | 名称 + 尾部下划线 `_` | `power_`、`states_`、`reachedPlayer_` |
| 文件内局部 helper | 匿名 `namespace` 内，小驼峰 | `stateName`、`eventName` |

补充说明：

- **类型定义**：`enum class` 一律用 `enum class`（不要裸 `enum`），如 `GameState`、`CommandType`、`Route`、`AnimatronicType`。
- **枚举值命名**：不用全大写宏、不用 `k` 前缀，直接大驼峰（`NightIntro`、`ToggleLeftDoor`、`GPT`）。
- **`public` 成员变量**：仅在纯数据 struct 中使用，不加下划线，如 `Command::type`、`AnimatronicState::room`、`GameSnapshot::power`。
- **角色 id 与枚举值一一对应**：`AnimatronicType` 的枚举值即角色 id（`GPT = 0 … Count`），不要在别处另造一套 id。

---

## 二、代码逻辑要点

### 1. 帧与时间
- **`dt`**：游戏帧时长（单位：秒）。所有 `update(float dt, ...)` 的参数都是秒。
- **固定逻辑步长**：`kStep = 1.f / 32.f`（秒）。`GameWorld::update(dt)` 内部用 `pendingTime_` 累积传入的 `dt`，再按 `kStep` 逐步调用 `advanceStep()`，保证逻辑与帧率无关。
- 非法 `dt`（`!std::isfinite(dt) || dt <= 0.f`）直接忽略。

### 2. 游戏内时间
- `hour` 取值 `0~6`，对应 **12AM~6AM**；每 1 小时为 `kHourDuration` 秒（demo 取 60 秒）。
- `hour` 变化时发 `GameEventType::HourChanged`（`room` 字段携带新小时数）。
- `hour == 6` 时进入 `Victory`。

### 3. 电量（预留 token）
- `power`：主人预留的 token，范围 `0~100`；**归零即停电**，进入 `PowerOutage`。
- 停电后调用 `disableDefenses()`：关闭两扇门、检测系统与摄像头。
- 每秒消耗（`PowerSystem` 内常量，可调平衡）：
  - `kDoorDrain`：每扇正在拦截的门
  - `kDetectDrain`：每侧开启的检测系统
  - `kCameraDrain`：摄像头开着时
- **平衡约束**：普通模式须满足 `(2*kDoorDrain + kCameraDrain) * 6 * kHourDuration > 100`，即「全程关双门 + 常开监控」必在黎明前停电，避免龟缩必胜。调参后由 `testBalanceTurtleLoses` 守护此约束。

### 4. 状态机（`GameState`）
```
NightIntro → Playing → PowerOutage ─┐
                       ↓             ├→ GameOver
                     Jumpscare ──────┘
                       ↓
                     Victory
```
- 终态（`GameOver` / `Victory` / `NightIntro`）不再推进逻辑。
- `Jumpscare` 持续 `kJumpscareDuration` 秒后转 `GameOver`。

### 5. 命令（`Command` → 逻辑层）
- 玩家命令通过 `handleCommand(const Command&)` 传入，**仅在 `Playing` 状态响应**，其他状态一律忽略。
- 命令类型见 `CommandType`；`SelectCamera` 用 `Command::cameraId` 指定摄像头。

### 6. 拦截系统（门）
- 门路 AI 到达门口后停留 `kDoorWait`（默认 5 秒），时间到检查该路线的门是否关闭：关闭则成功防御（AI 退回），未关闭则入侵（触发 jumpscare）。
- 分身（FakeClaude）始终不入侵，停留时间到即离开。
- 切换门状态发 `GameEventType::DoorSound`。

### 7. 快照与事件（逻辑层 → 表现层）
- **快照**：`snapshot()` **按值返回**只读的 `GameSnapshot`，每帧拷给渲染层；渲染层只读快照、不反向改逻辑。快照含 `nightElapsed`、`drainRate`、`intruderId`、`deepSeekHumTimer`、`deepSeekVentSteps` 等字段，表现层据此显示时钟/耗电/倒计时，不必自行从事件推算。
- **事件**：逻辑层通过 `emit(...)` 写事件队列，表现层用 `drainEvents()` **取走并清空**队列（`swap` 实现）。**表现层每帧必须调用 `drainEvents()`**，否则队列持续增长。
- 逻辑层与表现层**只通过 `GameEvent` 通信**，事件类型见 `GameEventType`。

### 8. 各 AI 特殊机制
- **GPT**：被摄像头盯着就不动，否则移动；从右门进攻。
- **Claude**：从左门进攻；登场后有概率触发彩蛋分身 `FakeClaude`（`kFakeClaudeChance`）。
- **Qwen**：从右门进攻。
- **DouBao**：从左门进攻，两阶段。第一阶段在远处慢慢解封（看监控减缓解封速率，不可逆）；第二阶段 3 秒内冲刺到门口（盯着看也不会停），到门口若门未关闭则入侵；被门挡住后解封进度清零、重新解封。冲刺中发 `GameEventType::Noise`（声响）。
- **DeepSeek**：走管道。流程：
  `Dormant → Humming（限时 kHummingDuration 秒）→ Neutralized（扣铁盆）或 Crawling（不可拦截）`
  - 哼歌时需在摄像头里找到它并 `ApplyBasin`（摄像头正对 DeepSeek 时成功），成功发 `DeepSeekNeutralized`；
  - 哼歌结束未处理则进入 `Crawling`，从管道进攻且**不可拦截**，发 `DeepSeekCrawling`。
- 有玩偶冲到玩家（`reachedPlayer()`）时触发 `triggerJumpscare(intruderId())`。

### 9. 摄像头
- 摄像头 id == 房间 id（一一对应），共 `kCameraCount` 个。
- `isObserving(room)` 判断摄像头是否开着且正对某房间。
- 打开摄像头发 `GameEventType::CameraNoise`。

### 10. 自定义模式与存档
- 作弊码 `114514` 或通关普通第 5 夜解锁自定义模式。
- 解锁进度格式：`TOKEN_PROGRESS_V1 <0|1>`，通过 `saveProgress(std::ostream&)` / `loadProgress(std::istream&)` 读写，命令行使用当前目录 `token-progress.txt`。
- 整局存档：`saveGame` / `loadGame`，当前魔数 `SAVEGAME_V2`（兼容 `SAVEGAME_V1`），含随机数引擎状态与暂停标志。`loadGame` 用临时对象做事务性恢复，**读档失败保留当前局**。
- 存档校验：各角色 `loadState` 校验计时器范围、相位↔房间/到门一致性；`loadCommon` 要求 atDoor 时房间为最末格；DeepSeek 拒绝「爬满段数却未入侵」的越界档。坏档一律拒绝。
- 自定义模式参数合法性由 `CustomModeSettings::isValid()` 统一校验；非法则 `startCustomNight` 返回 `false` 并保留当前状态。

---

## 三、文件组织

- 逻辑层（后端）编译为静态库 `game_backend`，对外只暴露头文件（`GameWorld.h`、`Types.h` 等）。
- 表现层 / 入口在 `main.cpp`，通过 `GameWorld` 的快照与事件接口驱动。
- 测试位于 `tests/`，经 CTest（`BUILD_TESTING`）编译运行。
