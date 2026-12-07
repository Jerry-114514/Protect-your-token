# 保卫大白饭 1.2

桌面版与网页版共用 `art/portraits` 下的六张角色原图（含 Gemini），发布时请保留此目录。自定义名单、监控和入侵画面按角色显示对应形象；Claude 分身在对局中使用 Claude 的名字和原图；配置时仍可用 SubClaude 单独选择分身。

Windows 桌面版请双击本目录的 **RiceWatch.exe**，三个配套 DLL 请与程序放在一起。办公室和监控场景已嵌入程序，角色立绘由 art/portraits 加载。网页端请完整解压后打开 **保卫大白饭-UI.html**，同目录的 web/rice-backend.js 内含 WebAssembly。可离线游玩。

游戏会尝试微软雅黑、思源系 Noto Sans SC、黑体、宋体及等线。精简版 Windows 也可在运行程序旁创建 `fonts` 文件夹，将支持简体中文的 TrueType 字体放为 `fonts/RiceWatch-CJK.ttf`，启动时优先使用。

首页选择剧情或自定义模式，再选择新游戏或继续。第五夜通关或在自定义模式的进度选择页输入 **114514** 解锁；可以使用键盘或屏幕数字键。P 打开暂停菜单，可以手动保存或保存退出。右上角设置可改键。剧情胜利时自动记录章节。桌面存档位于 Windows 当前用户的 %LOCALAPPDATA%/RiceWatch，剧情与自定义各有一个存档槽。

## 1.2 下载与在线游玩

在 [GitHub Release](https://github.com/Jerry-114514/Protect-your-token/releases/tag/v1.2) 下载 Windows x64 安装包（`.msi`，按用户安装无需管理员），安装后从开始菜单启动 Protect Your Token。也可以下载 Release 中的 `Protect-Your-Token-1.2-Web.zip`，完整解压后用浏览器打开 index.html 离线游玩；`Protect-Your-Token-1.2.zip` 为含源码与桌面程序的完整包。

### 1.2 更新内容

- **成就与统计系统**：每夜统计（设备时长/分系统耗电/拦截/扣盆）+ 10 个成就 + 生涯档案（TOKEN_STATS_V1 独立文件）；读档恢复的夜不计成就（防 S/L）。
- **第 6 角色 Gemini**：第 5 夜增援，走右门，「声音诱饵」机制——在监控里放假影，检测不会被骗，被盯着会冻结；真身可入侵可拦截。
- **随机夜间事件**：电涌（6 秒耗电翻倍，开始/结束都通知）、监控干扰（5 秒雪花）、管道异响；独立 RNG 不污染 AI 随机流；仅故事第 2–5 夜启用。
- **无尽模式 + 挑战修饰器 + 最高分榜**：全员上场、难度爬升、每整点补电、分数=存活×系数；低电量/禁检测/双倍耗电可组合；TOKEN_SCORES_V1 本地前 5 名。
- **教学夜（Night 0）**：5 阶段脚本引导（门→检测→监控→省电→自由守夜），通关不解锁自定义、不计生涯。
- **桌面表现层**：夜前简报过场、摄像头地图视图（M 键）、电量消耗曲线、设置页声音开关、教学/无尽入口与 HUD。
- **存档**：SAVEGAME_V4（V3 + 事件/无尽/教学尾段），V1–V3 旧档照常加载。
- **验证**：34/34 后端回归测试通过；原生/wasm 跨端一致性 PASS（70 事件、序列化状态与 RNG 完全一致）。

### 1.1 更新内容

- **后端存档校验**：拒绝「游玩/停电却已有角色入侵」「入侵过渡/失败却无入侵者」的矛盾坏档，新增回归测试 13。SAVEGAME_V3 格式不变，合法存档照常读取。
- **桌面版**：显示 DeepSeek 哼唱倒计时与管道爬行进度、低电量（<25%）警告；暂停菜单新增「读取存档」；结束页新增「重试本夜」/「调整自定义参数」；单帧 dt 钳制 0.25 秒防止卡顿后快进。
- **网页版**：门/检测键位统一到桌面默认 **A/D 门、Q/E 检测**（原 Q/E 门、A/D 检测），同步更新全部键位提示与帮助；单帧 dt 钳制 0.25 秒。
- **验证**：13/13 后端回归测试通过；原生/wasm 跨端一致性 PASS（57 事件、序列化状态与 RNG 完全一致）。

## 1.07 网页与桌面规则统一

网页版不再使用独立 JS 引擎，而是加载由 C++ 后端经 Emscripten 编译的 WebAssembly（`web/rice-backend.js`，内含 wasm，桥接见 `web/bridge.cpp`）。网页与桌面因此共用同一套 `GameWorld` 逻辑、常量与 SAVEGAME_V3 存档语义。已用 Node 加载该 wasm 跑与 C++ 回归相同的场景做 parity 验证：第 5 夜种子 42 防守剩 26.95 token、龟缩流停电失败、门耗 0.15、DeepSeek 哼歌/管道时序、分身不入侵、二次哼唱存读档修复，全部与桌面一致。网页本地存储键沿用 1.05 命名，规则与存档格式未变，旧网页存档可继续读取。

## 存档规则

修复 DeepSeek 扣盆等待结束、再次哼唱时的存档恢复。旧游戏产生的一个逻辑步以内的负余数可在对应阶段恢复。

新局每扇门耗电 0.15 / 秒，新完整存档采用 SAVEGAME_V3，并保存本局门费率。V1 按 0.9 的 0.10 读取。0.9 与 1.00 的 V2 没有写入费率，桌面端首次读取 V2 时请选择创建存档的原版本。手动保存为 V3 后，续玩会自动沿用所选费率。CLI 的 --load 和局内 load 以 1.00 规则导入 V2；0.9 来源请用 --load-v09 或局内 load09。

## 构建和回归

使用 CMake、Ninja、C++17 和 SFML 3。在本目录运行：

    cmake --preset ninja-release
    cmake --build --preset ninja-release
    ctest --preset ninja-release

单独构建后端可在配置时加 -DBUILD_DESKTOP=OFF。桌面构建优先查找已安装的 SFML 3，否则从源码获取依赖。测试包含用原始 1.00 程序生成的第二次哼唱存档样本。

## 1.00 项目记录

## 保卫大白饭开发程序

# 背景
玩家扮演一个子智能体（subAgent），受命于用户（User）在用户睡觉时保护用户的token（大白饭）

# 场景
用户的工作区（场景为一个办公室），有左门和右门，也有管道，许多房间有摄像头，5个ai原来应在办公区办公

# 防御
主人在睡觉前为subagent留了一些预留token（相当于电量），subagent不可以动用除此之外的其他token
办公室左右门都有检测系统（耗token）和拦截系统（门）（打开系统耗token），当预留token耗尽时不能看监控和拦截系统和检测系统
检测系统：检测门口是否有ai
拦截系统：ai 到门口停留 5 秒后检查门是否关闭，关则拦截成功，未关则触发 jumpscare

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

在项目目录构建后，运行 `build/cmake_test.exe --play --custom` 进入可交互的自定义夜（单独 `--custom` 只会跑自动演示）。首次进入时按提示输入作弊码，随后依次设置 GPT、Claude、Qwen、Doubao、DeepSeek 和 Claude 分身（SubClaude）。每个角色输入上场开关（0 或 1）、移动速度倍率和休息秒数。例如 `1 2 10` 表示上场、两倍移动速度、移动后休息 10 秒。把六个上场开关都设为 0 即可开启无 AI 的夜晚。最后依次输入总电量、总耗电倍率和每秒监控耗电，例如 `150 0.8 0.1`。设置结束后进入命令行模拟。

| 参数 | 范围及含义 |
| --- | --- |
| 每个 AI 的移动速度 | 0.1～10 倍，移动尝试间隔除以该倍率。普通 AI 的前进概率保留第 5 夜水平。 |
| 每个 AI 的休息间隔 | 0～300 秒，每次成功移动或被击退后额外等待。首次普通移动只受速度控制。 |
| 总电量 | 0～1000000 token，0 表示开局即无电。 |
| 耗电倍率 | 0～100，统一乘到门、检测、监控消耗。0 表示不耗电，初始电量仍需大于 0 才能使用设备。 |
| 监控耗电 | 0～100 token/秒，默认 0.10。监控开启时按此值乘总耗电倍率扣除。 |

Doubao 的解封时长为 30 秒除以速度倍率，再加休息秒数。监控盯着时解封速率减半，解封后的冲刺固定 3 秒。DeepSeek 的速度影响管道爬行，休息间隔追加到首次哼歌前、扣盆后的随机等待以及每段管道爬行间隔。哼歌反应窗口为 12 秒，普通走门 AI 的门口停留窗口为 5 秒，时间到时检查门是否关闭。

后端接入示例

```cpp
GameWorld world;
world.enterCheatCode("114514"); // 输入cheatcode（114514）或通过普通第 5 夜获得解锁
CustomModeSettings settings;
settings.ai[0].enabled = false; // 关闭 GPT，其余默认上场
settings.ai[3].moveSpeed = 2.f; // Doubao 的基础解封时长减半，再加休息时间
settings.ai[3].restSeconds = 10.f;
settings.totalPower = 150.f;
settings.drainMultiplier = 0.8f;
settings.cameraDrain = 0.1f;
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

### 2026/11/26 更新内容

## 拦截系统改进
不再需要防御特定秒数才可拦截，当前只需在AI出现在门口即将进入的最后一刻关门也可拦截（最后一秒也可以哦）

### 2026/11/27 更新内容

## 模糊的时间
游戏时间按小时显示。命令行状态和换小时事件使用 `hour` 字段（0～6 对应午夜至早上 6 点）。

## 成功防御后机制微调
成功防御后AI将退回至初始房间

## 其它
下调了默认难度

### 2026/11/28 更新内容

## 存档

在项目目录构建后，运行 `build/cmake_test.exe --play 1` 试玩第 1 夜。把 `1` 换成 `1～5` 可选择夜数。用 `--play --custom` 可进入自定义夜。试玩通过 `step` 推进 1 秒，`step 10` 推进 10 秒。输入 `left`、`right`、`detect-left`、`detect-right` 操作门和检测器，`cam 0` 至 `cam 4` 打开指定监控，`cam-off` 关闭监控，`basin` 扣铁盆。

输入 `save` 将当前夜晚写入当前工作目录的 `token-save.txt`，再次保存会替换这一存档。输入 `load` 或重新启动程序时使用 `--load` 读档。读档后停在保存的时间点，输入 `resume` 后再用 `step` 推进。完整存档包含游戏时刻、门和检测器、剩余电量、摄像头、各角色状态与计时器、随机数状态和暂停标记。已有 `SAVEGAME_V1` 也可读，旧格式没有保存随机数状态。解锁进度仍独立保存为 `token-progress.txt`。

## 暂停

输入 `pause` 冻结当前夜晚的计时、耗电和 AI。暂停时还可以查看状态、存档和读档。输入 `resume` 后重新接受设备操作和时间推进。

表现层可直接使用 `GameWorld::pause()`、`resume()` 和 `snapshot().paused`。用 `saveGame(std::ostream&)`、`loadGame(std::istream&)` 存读整局。读档失败会保留当前局。实时界面从暂停状态恢复时，应从恢复时刻重新计算帧间隔。

## 网页版暂停与存档

在浏览器中打开 `保卫大白饭-UI.html`。进入游戏后按 `P` 或点击顶栏暂停按钮，暂停菜单可继续、保存、读档，或保存后返回准备室。按 `P` 或 `Esc` 可关闭暂停菜单并继续。读档会打开暂停菜单，确认继续后才恢复计时。

网页按剧情和自定义分别保存到本浏览器的本地存储，完整对局使用 C++ SAVEGAME_V3。通关后剧情槽自动记录章节。旧网页原型的整局 JSON 与当前规则不兼容，原存储键保留；已解锁标志继续有效。桌面与浏览器进度分别保存。
 
## 其它，修复了一些bug

### 2026/11/30 更新内容

## 平衡调整（命令行/后端）
门耗电由 0.10 提到 0.15 token/秒/扇。现在「开局关双门 + 常开监控后全程不操作」会在 6 点前停电并失败，需要按需开关门、管理电量才能通关。合理操作第 5 夜仍可通关并剩余约 27 token。

## 快照新增字段
`GameSnapshot` 新增 `nightElapsed`（本夜累计秒数）、`drainRate`（当前每秒耗电）、`intruderId`（最近入侵者）、`deepSeekHumTimer`（哼歌倒计时）、`deepSeekVentSteps`（爬行进度），表现层可直接显示平滑时钟、耗电率与 DeepSeek 倒计时。

## 存档更稳健
坏档（负计时器、到门标记与房间不一致、DeepSeek 越界爬行等）一律拒绝，且不破坏当前对局。

## 重新构建网页版

两个入口链接同一份 game_backend；随机取样和存档的随机状态格式由 GameRandom 明确定义。在激活 Emscripten 4.0.22 的终端执行：

    emcmake cmake -S . -B build/web -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF
    cmake --build build/web --target rice_web
    cmake -E copy build/web/rice-backend.js web/rice-backend.js

修改 AI、平衡或存档后，请重建网页和桌面两个目标。桌面通过 SFML 渲染，网页保留 HTML 画面、键盘操作和浏览器音效。

跨端回放回归（Node.js + MinGW）：

    g++ -std=c++17 -I . tests/WebParity.cpp build/libgame_backend.a -o build/parity.exe
    build/parity.exe > build/native-replay.txt
    node tests/WebParity.cjs build/native-replay.txt

测试从第 5 夜种子 42 开始，逐秒发送同一组命令，比较所有事件和结束后的 V3 状态（含随机引擎）。
