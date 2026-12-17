# 罗彬的聊天室（2024414290324）

Qt 6 多线程聊天室 · 实验四《多线程程序设计》课程设计。学生：罗彬（学号 2024414290324，软件三班）。

源码仓库：<https://github.com/weeeeek777/Qt-Experiment4-ChatRoom>

本工程使用 **QTcpServer / QTcpSocket + QThreadPool + JSON 行协议**实现一个多用户聊天室：
客户端通过 TCP 连接服务器，登录后可以广播消息、查看实时在线用户列表，并通过服务器中转私聊。
界面、线程池会话、协议解析与自动化测试均为本仓库源码的一部分。

## 功能一览

| 要求 | 实现情况 |
| --- | --- |
| C/S 网络模型 | `QTcpServer` 监听、`QTcpSocket` 客户端非阻塞收发，一行一个 JSON 帧 |
| 多线程服务器 | 重写 `QTcpServer::incomingConnection`，每个连接交给线程池中的 `ClientSession`（`QRunnable` + 独立 `QTcpSocket`） |
| 消息广播 | 主线程为每条广播生成唯一帧，按在线快照逐个入队，保证不重复、不遗漏 |
| 私聊（选做） | 客户端选择“私聊 → 某人”，服务器只转发给目标与发送者回显，第三方不可见 |
| 线程池（选做） | `QThreadPool` 默认最多 32 个连接线程，界面实时显示工作线程数 |
| 用户列表同步 | 登录 / 主动退出 / 异常断开 / 停服均由服务器广播同一份 `userlist` 快照 |
| 界面响应 | 客户端 socket 与界面同在线程但全程非阻塞；服务器线程池与界面线程分离 |
| 异常与断线处理 | 连接失败、登录超时、重名登录、服务器停止均有中文内联提示；单客户端异常退出不影响服务器 |
| JSON 协议 | 客户端与服务器共用 `chat_shared` 协议库，含长度、类型、昵称/消息校验 |
| 安全细节 | 昵称与消息 HTML 转义，广播发送者由服务器按会话身份填写，不信任客户端自报字段 |

## 界面截图

| 登录页 | 三客户端广播 |
| --- | --- |
| ![登录页](docs/screenshots/01_login.png) | ![三客户端广播](docs/screenshots/02_chat_broadcast.png) |

| 私聊中转 | 服务器运行日志 |
| --- | --- |
| ![私聊](docs/screenshots/03_chat_private.png) | ![服务器日志](docs/screenshots/04_server_running.png) |

| 重名登录提示 | 异常断线日志 |
| --- | --- |
| ![重名登录](docs/screenshots/05_login_duplicate.png) | ![异常断线](docs/screenshots/06_server_abnormal_disconnect.png) |

| 主动退出后用户列表更新 | 服务器停止后客户端提示 |
| --- | --- |
| ![退出后列表](docs/screenshots/07_after_user_left.png) | ![服务器停止](docs/screenshots/08_client_server_stopped.png) |

更多截图见 [docs/screenshots](docs/screenshots)，自动化测试报告见 [docs/test_report.txt](docs/test_report.txt)，
测试演示视频见 [docs/demo_video.mp4](docs/demo_video.mp4)（约 52 秒，H.264 MP4，8 fps，1600×1200；可用 `scripts/run_demo.bat` 重新录制生成）。

## 工程结构

```text
ChatRoom/
├── CMakeLists.txt            # 顶层工程（C++17 / AUTOMOC / MSVC /utf-8）
├── shared/                   # chat_shared 静态库：JSON 协议与校验
│   ├── chatprotocol.h/.cpp
├── server/                   # chat_server 静态库 + ChatServerApp
│   ├── clientsession.h/.cpp  # QRunnable 会话，每个连接一个独立 socket 与发送队列
│   ├── chatserver.h/.cpp     # QTcpServer 子类 + 在线用户表/广播/线程池
│   ├── serverwindow.h/.cpp   # 服务器界面与实时日志
│   └── main.cpp
├── client/                   # chat_client 静态库 + ChatClientApp
│   ├── chatclient.h/.cpp     # 非阻塞 socket 状态机、超时与协议解析
│   ├── clientwindow.h/.cpp   # 登录页 / 聊天页 / 用户列表 / 私聊选择
│   └── main.cpp
├── tests/                    # ChatTests：协议、并发、异常与 GUI 冒烟测试
│   └── chattests.cpp
├── tools/                    # 真实窗口截图 / 自动演示录制 / 演示视频编码
│   ├── screenshot_main.cpp   # ChatScreenshots
│   ├── demo_main.cpp         # ChatDemo：17 个步骤的真实窗口演示
│   └── encode_main.cpp       # ChatVideoEncoder：8 fps H.264 MP4 编码
├── scripts/                  # build / run_tests / run_server / run_client / 截图 / 演示脚本
├── docs/                     # 测试报告、截图、演示视频、Git 日志
└── README.md
```

## 环境要求

- Windows 10/11 x64
- Visual Studio 2022（MSVC v143，Windows SDK 10.0.26100.0）或兼容的 MSVC 工具链
- Qt 6.5 及以上，开发环境为 **Qt 6.11.2 msvc2022_64**（`D:\Qt\6.11.2\msvc2022_64`）
- 重新录制演示视频需要 Qt Multimedia 模块（Qt 6.11.2 自带 FFmpeg 后端）；缺少该模块时工程仍可正常构建服务器、客户端与测试，只是跳过 `ChatVideoEncoder`
- CMake 3.21+（版本需支持 \"Visual Studio 17 2022\" 生成器）

> 由于工程路径包含中文，推荐使用 MSVC 套件并保留 `/utf-8` 编译选项；源码中的中文字符串全部为 UTF-8。

## 构建与运行

```bat
:: 在 ChatRoom 目录下
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
      -DCMAKE_PREFIX_PATH="D:\Qt\6.11.2\msvc2022_64"
cmake --build build --config Debug --parallel

:: 或用脚本（可用 QTDIR / CONFIG 环境变量覆盖默认值）
scripts\build.bat
scripts\run_server.bat
scripts\run_client.bat
```

运行前请把 Qt 的 `bin` 目录加入 `PATH`（脚本已自动处理），例如：
`D:\Qt\6.11.2\msvc2022_64\bin`。也可以用 Qt Creator 打开顶层 `CMakeLists.txt`，
分别运行 `ChatServerApp` 与多个 `ChatClientApp`。

启动顺序：

1. 打开服务器（可执行文件 `build/server/Debug/ChatServerApp.exe`），确认状态显示“服务器运行中”，记下监听端口（默认 8888）。
2. 打开至少三个客户端，填写 IP（本机为 `127.0.0.1`）、端口与昵称，点击“登录聊天室”。
3. 输入消息按 Enter 或点击“发送”；选择“私聊 → 昵称”或双击右侧用户列表即可切换私聊对象。
4. 点击“退出”主动离开；关闭服务器窗口或点击“停止服务器”会通知所有客户端并断开连接。
5. 日志同时显示在服务器界面并追加写入运行目录的 `logs/server_*.log`。

## 通信协议

所有消息都是一行一个紧凑 JSON 对象，以 `\n` 结束、UTF-8 编码；单行上限 64KB。
字段与类型由 `shared/chatprotocol.cpp` 统一校验，非法 JSON / 未知类型 / 字段类型错误会被服务器拒绝并断开该连接。

**客户端 → 服务器**

| type | 字段 | 说明 |
| --- | --- | --- |
| `login` | `username` | 首次登录，昵称 1–20 字符，不能含空白、控制字符或双引号 |
| `message` | `text` | 广播消息，非空且不超过 2000 字符 |
| `private` | `to`, `text` | 私聊，目标必须在线且不能是自己 |
| `logout` | — | 主动退出 |

**服务器 → 客户端**

| type | 字段 | 说明 |
| --- | --- | --- |
| `login_ok` | `username`, `users` | 登录成功并附当前在线列表 |
| `login_error` | `reason` | 昵称非法或被占用，随后服务器关闭该连接 |
| `userlist` / `user_joined` / `user_left` | `users` / `username` | 用户列表快照与增量事件 |
| `message` | `sender`, `text`, `time` | 广播消息（服务器填写 sender 与 time） |
| `private` | `sender`, `to`, `text`, `time` | 私聊，目标与发送者各收到一份 |
| `system` | `text`, `time` | 系统提示（加入/离开聊天室等） |
| `error` | `text` | 业务错误提示，不一定断开连接 |
| `shutdown` | `text` | 服务器停止通知，随后断开连接 |

## 关键设计

### 1. 线程池会话模型

`ChatServer` 继承 `QTcpServer` 并重写 `incomingConnection(qintptr)`，不创建主线程 socket，
而是把原生描述符交给 `QThreadPool` 中的 `ClientSession`。每个会话在自己的线程里：

- 用 `setSocketDescriptor` 创建局部 `QTcpSocket`，循环 `waitForReadyRead(40ms)`，不阻塞界面线程；
- 按 `\n` 拆包、缓存半包，处理 `login / message / private / logout`；
- 通过线程安全的 `enqueueFrame` 把要发送的 JSON 追加到自己的发送队列，线程内负责冲刷；
- 退出前先尽量 `waitForBytesWritten` 再 `disconnectFromHost`，保证 `login_error` / `shutdown` 等拒绝帧能发出去；
- `requestStop(reason)` 写停止原因并唤醒读循环，`disconnected` 信号带原因回到主线程。

所有在线用户表、广播、私聊路由都只在 **界面线程** 中处理（会话信号用 `Qt::QueuedConnection` 进入主线程），
避免多线程同时修改 `QHash` / `QStringList`。每个在线用户在表中至多出现一次，
发送 `userlist` 时直接取当时快照，所以各客户端最终看到一致的列表。

### 2. 不重复、不遗漏的广播

服务器收到一条 `message` 后只构造一个 JSON 对象，然后遍历该时刻的在线用户逐个 `enqueueFrame`。
会话发送队列由互斥量保护，发送线程按顺序取出；即使多个客户端同时发消息、粘包或拆包，
每条合法消息也只广播一次。客户端按行解析并区分半包，因而不会漏收。

### 3. 断线、停服与错误提示

- 客户端主动退出：发送 `logout` 后服务器移除其用户项，广播 `user_left` / `userlist` / `system`；
- 客户端异常退出（拔网线/强制杀进程）：读循环检测 socket 断开，走相同的清理路径，服务器不崩溃；
- 未登录的连接断开：只记录日志，不影响在线用户；
- 服务器停止：向已登录会话入队 `shutdown` 并请求停止，等待线程池清空后清理映射，客户端回登录页并显示原因；
- 连接被拒绝、连接/登录超时、重名登录、非法输入：都有中文提示，且不会卡住界面。

### 4. GUI 细节

- 登录页与聊天页使用 `QStackedWidget` 切换；登录状态、失败原因都在卡片内显示，不弹出阻塞式模态框。
- `QTextBrowser` 富文本默认会解释 HTML，所有昵称与消息先 `toHtmlEscaped()`，防止消息注入界面。
- 界面采用简洁白底布局：客户端顶部是写有“罗彬的聊天室（2024414290324）”的绿色横幅，登录页是一张小卡片，聊天页左侧消息区、右侧在线用户列表，底部是私聊下拉框、输入框、发送和退出按钮；服务器页是端口/启动/停止/清空按钮、运行状态、日志与线程池统计。
- 用户列表中的自己在昵称后加 `*` 并加粗；私聊对象通过“私聊 → 昵称”下拉框或双击列表选择，对方离线时自动切回“所有人”。
- 发送按钮、Enter 发送、退出按钮的状态与输入校验在客户端本地先做一次，服务器端再做权威校验。

## 自动化测试

测试使用 QtTest，在 `offscreen` 平台运行，内嵌端口为 0 的服务器与原始 `QTcpSocket` 客户端，
覆盖协议、并发、异常、断线与 GUI 冒烟。运行：

```bat
scripts\run_tests.bat
:: 或手动（Qt 6.11.2 MSVC Debug）
set QT_QPA_PLATFORM=offscreen
set PATH=D:\Qt\6.11.2\msvc2022_64\bin;%PATH%
build\tests\Debug\ChatTests.exe -o docs\test_report.raw.txt,txt
```

> QtTest 在 Windows 上按本机代码页（GBK/936）写 `-o` 报告，脚本会自动转成 UTF-8 并保存为
> `docs/test_report.txt`。无需转换时也可以直接看控制台输出。

测试用例（13 个功能测试 + 初始化/清理，共 15 项全部通过）：

1. `testProtocolValidation`：JSON 编码/解析、昵称与消息校验；
2. `testBroadcastToThreeClients`：三客户端登录与广播，每端恰好一次；伪造 sender 被服务器覆盖；
3. `testPrivateMessageRouting`：私聊只到目标与发送者，第三方收不到，自聊/离线目标报错；
4. `testNicknameRejection`：重名与非法昵称被拒绝，不影响已在线用户；
5. `testActiveLogout`：主动退出后列表、系统提示与加入顺序正确；
6. `testAbnormalDisconnect`：socket `abort()` 异常断开后列表一致，未登录连接不误删用户；
7. `testRapidMessages`：3 客户端各 100 条快速消息，粘包/拆包下无重复无遗漏；
8. `testMalformedFrames`：非法 JSON、未知类型、超 64KB、字段类型错误、未登录发消息；
9. `testStopAndRestart`：停服通知、线程池清空、同端口重启重连；
10. `testTwelveClients`：12 个客户端并发登录/广播，所有端用户列表与服务器一致；
11. `testChatClientCore`：ChatClient 信号、私聊回显、主动退出静默、重连与停服原因；
12. `testChatClientConnectionFailureAndTimeout`：连接被拒绝与登录超时；
13. `testGuiClientSmoke`：真实 `ServerWindow` / `ClientWindow` 登录、重名提示、退出、停服回登录页、HTML 转义与事件循环心跳。

最近一次运行结果：**15 passed, 0 failed, 0 skipped**（Qt 6.11.2 / MSVC Debug，约 14.2 秒），
完整输出见 [docs/test_report.txt](docs/test_report.txt)。

## 截图与演示

`scripts\make_screenshots.bat`（或 `build\tools\Debug\ChatScreenshots.exe docs\screenshots`）
会在本机用真实 Qt 窗口重放脚本化的登录、广播、私聊、重名、异常断开、主动退出与停服场景，
并把窗口截图保存到 `docs/screenshots/`。截图工具不依赖人工操作，便于在报告中保持截图一致。

`scripts\run_demo.bat` 会自动完成演示视频的录制：`ChatDemo` 用真实服务器窗口与 3 个客户端窗口按时间线执行
17 个步骤（约 50 秒），`ChatVideoEncoder` 再按时间戳把抓取的帧重采样为 8 fps 的 H.264 MP4。
视频 `docs/demo_video.mp4` 展示的操作包括：三客户端登录、广播、加入/退出后用户列表变化、
客户端异常断开、私聊（选做）、服务器停止与同端口重启重连、线程池并发展示、Git 提交历史与自动化测试结果。
也可以在 Qt Creator 里按上面“启动顺序”手动演示。

## AI 辅助说明

本实验的代码编写与测试过程中使用了 AI Coding 辅助（DeepSeek 助手）：
先由我阅读任务书并确定线程模型、协议与界面结构，再让 AI 帮助生成/审查 Qt 网络与线程池代码、
排查编译错误（如未包含 `QTcpSocket` 头文件）与测试中的竞态断言。所有 AI 生成的网络/多线程代码都通过
自动化测试（3 客户端广播、300 条快速消息、12 客户端并发、异常断线、停服重连与 GUI 冒烟）以及真实窗口截图/演示验证后，
才纳入提交。实验报告中记录了完整的“问题 → 提示词 → AI 方案 → 验证 → 修正”过程。

## 相关文档

- 实验报告：`实验4-实验报告-罗彬-2024414290324-简洁界面版.docx`（位于仓库上一级目录，含简洁界面截图、AI 辅助过程与测试分析）
- 自动化测试报告：[docs/test_report.txt](docs/test_report.txt)
- GitHub 仓库：<https://github.com/weeeeek777/Qt-Experiment4-ChatRoom>
- Git 提交记录：[docs/git_log.txt](docs/git_log.txt)
- 截图目录：[docs/screenshots](docs/screenshots)