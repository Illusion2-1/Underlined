# Underlined 的模块与扩展

应用入口 [src/app/main.cpp](src/app/main.cpp) 负责创建网络管理器、注册服务、注入会话和加载 QML。核心层只依赖 Qt Core 和 Conan 提供的 tl::expected。Qt SQL 由存储层私有链接。Android 入口也直接链接 Qt SQL，以便部署工具找到 SQLite 驱动。

| 目录 | CMake 目标 | 职责 |
| --- | --- | --- |
| [src/core](src/core) | `underlined_core` | 会话状态、取词和请求工厂接口、服务目录与结果类型 |
| [src/storage](src/storage) | `underlined_storage` | SQLite 术语和历史仓库、配置文件与用量统计 |
| [src/services/inference](src/services/inference) | `underlined_inference` | 推理计划、工具定义与参数校验、多轮调用 |
| [src/services](src/services) | `underlined_services` | 请求工厂、翻译、推理和词典适配器、HTTP 传输 |
| [Bergamot / Marian](cmake/bergamot/CMakeLists.txt) | `underlined_decoder` | 进程内 CPU 推理、模型加载和释放 |
| [src/desktop](src/desktop) | `underlined_desktop` | 取词、OCR、全局热键和系统密钥管理器 |
| [src/android](src/android) 与 [packaging/android](packaging/android) | `underlined_android` 和 Android Activity | 系统选区与分享、图片输入、本机 OCR、Android Keystore |
| [src/ui](src/ui) | `underlined_ui` | 控制器、设置、结果模型与 [QML 组件](src/ui/qml) |
| [DesktopActions](src/app/desktopactions.cpp) | `underlined_desktop_ui` | 桌面快捷键、选区提示、框选层和浮窗定位 |
| [src/app](src/app) | `Underlined` | 组装上述模块、启动程序与辅助取词进程 |

核心层分为三个目录。

- [domain](src/core/domain) 定义设置、结果、用量、历史策略、术语表快照和匹配规则。
- [ports](src/core/ports) 定义取词、查询与请求器、服务目录、历史检索、术语持久化和系统凭据读写接口。
- [application](src/core/application) 负责划词会话、术语管理与后台定译的生命周期。应用入口将同一个术语服务注入会话和控制器，控制器负责向 QML 暴露数据。

[应用入口](src/app/main.cpp) 在桌面端注入 `Controller` 和 `DesktopActions`，在 Android 端注入 `Controller` 和 `AndroidInput`。共享的 `underlined_ui` 只依赖核心层、存储层和 Qt。桌面应用通过 `underlined_desktop_ui` 连接共享 UI 与桌面后端，Android 应用直接链接 `underlined_android`。

桌面端和 Android 端分别实现取词接口。存储层实现 [GlossaryRepository](src/core/ports/glossaryrepository.h)，每次修改在一个事务中完成。推理计划和工具可以仅链接核心层运行。具体网络协议和认证实现在 `underlined_services` 中，界面层和服务适配器通过存储层访问本地配置。

## 依赖边界与 SOLID 检查

原生构建后运行 `ctest --test-dir build/linux-x64 -R '^architecture$' --output-on-failure`（其他平台替换构建目录）。[架构测试](tests/architecture.cmake) 随 `make test` 执行，检查 `src` 下 C++ 源文件和头文件的直接项目引用，以及 `underlined_core` 和 `underlined_inference` 的直接链接。它不分析宏生成的引用、QML 绑定或运行时行为。

- 核心层内部依赖方向为 `application → ports → domain`，应用服务也可直接使用领域类型。`domain` 不依赖端口。[历史策略和记录](src/core/domain/history.h) 是值类型；[Lookup](src/core/ports/requestfactory.h) 携带 `HistoryReader`，属于请求端口。
- `storage` 和 `platform` 只引用自身与核心层。桌面与 Android 后端可使用 `platform`，不互相引用。`ui` 与 `services` 可使用存储和核心层，不互相引用。跨层组装放在 `app`。
- 推理计划与协议适配器位于同一目录，按 [CMake 目标的源文件列表](src/services/CMakeLists.txt) 区分。`underlined_inference` 只能引用自身和核心层，不能引入网络、存储或具体协议。

其余原则按变更场景检查，不能仅凭类的行数判断：

| 原则 | 评审问题与验证方式 |
| --- | --- |
| 单一职责 | 改动协议分帧是否要改会话或工具？改 SQLite 权限是否要分别改两个仓库？分帧归 `StreamBody`，连接、权限和事务归 [SqliteConnection](src/storage/sqliteconnection.cpp)，表结构与淘汰规则仍由各仓库维护。 |
| 开闭 | 同类服务能否只增加适配器、注册和测试，而不在 `Session` 中判断服务 ID？新能力应显式声明，不能假设所有推理服务都支持。 |
| 里氏替换 | [请求器契约测试](tests/services/test_services.cpp) 对 OpenAI 和 Gemini 回放分片，要求同次读取合并预览、失败只结束一次、忽略过期事件。新流协议应加入同一组用例。 |
| 接口隔离 | 模型检索只拿 [HistoryReader](src/core/ports/history.h) 的读取和访问计数能力，不应获得删除、更改保留策略等管理权限。 |
| 依赖倒置 | 核心流程能否用 [测试替身](tests/support/fakes.h) 运行而无需 Qt Network 或 SQLite？新增外部能力先确定调用方需要的最小契约。 |

## 应用日志

主程序在分流 `--read-range` 后调用 [Log::initialize](src/core/log.cpp) 读取日志级别。辅助进程的 stdout 专供选区文本传输。各层通过 [core/log.h](src/core/log.h) 记录事件，使用固定的 `模块.事件` 名称和便于筛选的字段。封装统一添加 UTC 毫秒时间 `time`、进程号 `pid`、`level`、`event`，串行写入 stdout 并逐行刷新。在 Linux 上可用 `UNDERLINED_LOG_LEVEL=debug ./build/linux-x64/Underlined` 临时开启调试日志。

Windows 主程序使用控制台子系统，使 cmd 和 PowerShell 等待应用退出。双击启动时，Windows 11 24H2 及以上版本通过[应用清单](packaging/underlined.manifest.in)中的 `consoleAllocationPolicy` 避免创建控制台。旧版系统由 [Desktop::detachPrivateConsole](src/desktop/windows/windows.cpp) 释放仅有本进程且标准输出连接到控制台的窗口，保留共享终端和重定向输出。

[系统设置](src/ui/qml/SystemSettings.qml) 与快捷键面板共用设置页导航。日志等级由 `Controller::setLogLevel` 单独保存到 `settings.ini` 的 `logLevel`，写入成功后更新原子变量并发出 `logLevelChanged`。这条路径保留服务表单草稿和当前划词会话。启动时按有效的 `UNDERLINED_LOG_LEVEL`、保存的等级、默认值 `info` 依次选择。`off` 仅用于环境变量。

```cpp
Log::write(Log::Debug, "capture.reading", {{"session", sessionId}});
```

`debug` 记录初始化阶段、分支选择和缓存复用，`info` 记录启动就绪、会话及请求等关键结果，`warn` 记录单次操作失败或配置回退，`error` 记录组件初始化、持久化或推理引擎故障。避免在指针轮询、下载进度或流式数据分片中逐次写日志。

`session` 沿用本次划词开始时的序号，`request` 使用发起请求时的序号。初始化阶段的 `elapsed_ms` 从主程序启动时累计，取词和请求则分别计时。服务适配器通过 `RequestUsage::failureReason` 传递固定英文原因码，由会话统一记录请求结果。原因码、HTTP 状态及 Qt 网络错误码只用于诊断，不写入每日用量。仅选择已知安全的字段，避免输出可能包含远端数据的界面错误、请求头、URL、载荷、设置对象或凭据。

每个 `Requester` 在进程内分配独立的 `trace`，前台查询通过它关联会话和底层调用，后台定译也有独立编号。[NetworkTrace](src/services/network/networktrace.cpp) 按 `turn` 单独统计每次 HTTP 请求的耗时、首批数据和流量。流请求器另记 SSE 事件数、工具调用和各轮结果。工具名先通过命名空间和当前 `ToolSet` 校验。摘要和译文只在首次出现时记录时间，不记录内容。

## 一次划词

1. 系统热键和[桌面首页](src/ui/qml/Dashboard.qml)的划词、截图按钮都调用 [DesktopActions::begin](src/app/desktopactions.cpp)。读取凭据期间忽略触发，重复触发原生划词会取消当前选区。其余请求由 `Controller::begin` 附上当前设置。[Session](src/core/application/session.cpp) 结束上一轮工作，记录设置快照并进入 `Selecting`。
2. [ScreenCapture](src/desktop/screencapture.cpp) 选择目标屏幕。直接划词优先由源程序选中和高亮文字，截图模式由 QML 记录矩形。程序保存松手位置作为结果窗锚点，进入 `Reading`。业务坐标使用 Qt 逻辑像素。
3. Linux 原生划词监听本次新产生的 PRIMARY 选区。Windows 通过子进程调用 UI Automation 读取选区，必要时尝试复制选中的文字。OCR 先裁剪截图，再通过标准输入把 PNG 交给本机 Tesseract。
4. 选区有效且缓存未命中时，会话调用 [RequestFactory::create](src/core/ports/requestfactory.h)。创建失败时显示错误。成功后进入 `Waiting`，连接结果信号并调用 `Requester::start()`。
5. 请求器通过 `finished(LookupResult, bool retryable)` 返回结构化数据或错误。会话分别缓存译文和词典条目，在 `Showing` 阶段展示当前视图。网络错误、超时和 HTTP 5xx 会进入 `Retryable`，允许用户用原选区和设置重试，保留另一视图已取得的结果。关闭回到 `Idle`，清空选区数据。

[Session](src/core/application/session.h) 通过 `Presentation` 描述当前视图。只有进度、没有草稿时状态为 `Waiting`，出现译文草稿后为 `Preview`，最终结果和缓存命中为 `Complete`，失败为 `Failed`。能否重试由失败结果的 `retryable` 决定。关闭时 `hidden` 还会通知选区层和正在识别图片的页面，即使此时尚无译文。

[Controller](src/ui/controller.cpp) 每次接收展示数据时构造一份只读 [ResultModel](src/ui/resultmodel.h)，关闭时将其重置为 `Hidden`。[桌面浮窗](src/ui/qml/Result.qml) 和[移动结果页](src/ui/qml/MobileResult.qml) 读取同一个 `controller.result` 属性。只有 `complete` 为真时才显示复制按钮。[ResultBody](src/ui/qml/ResultBody.qml) 直接读取完整译文或将词典条目排成纯文本，状态文案和动画进度均不参与判断。

[结果窗](src/ui/qml/Result.qml) 默认高度随内容变化。拖动顶部或底部操作栏的空白处时，优先使用系统拖动，全屏或系统不支持时由 [DesktopActions::place](src/app/desktopactions.cpp) 按位移重新定位。拖动边缘或角落时固定对边，窗口不超出屏幕可用区域。Wayland 下小窗位于全屏透明窗口中，输入区域随小窗更新。手动尺寸保留到双击边缘复位或退出程序，下一次划词仍使用新锚点。启用点击外部关闭时，仅在首次显示小窗时请求激活，失去焦点后关闭。

每轮操作使用递增序号，过期回调无法写回当前会话。会话独占请求器，销毁未完成的请求器会取消工作。底部的「译文」「词典释义」和右键共用 `Controller::toggle`。等待双工具结果时只改变当前视图，其余情况下切换视图会取消原请求并优先读取缓存。

## Android 输入

[ReceiveActivity](packaging/android/src/io/underlined/app/ReceiveActivity.java) 接收 [PROCESS_TEXT](https://developer.android.com/reference/android/content/Intent#ACTION_PROCESS_TEXT) 和 [SEND](https://developer.android.com/training/sharing/receive)。系统文本控件可能要求返回结果，接收页只提取文字或单张图片的 `content://` URI，转发到应用自己的任务并结束，不回写选区。这样能复用已有 Qt 实例。[MainActivity](packaging/android/src/io/underlined/app/MainActivity.java) 在冷启动时保留最新输入，等 QML 和 JNI 就绪后交付，热启动由 `onNewIntent` 交付。

[Mobile.qml](src/ui/qml/Mobile.qml) 负责标题栏、页面切换、弹层与键盘。[输入页](src/ui/qml/MobileHome.qml)、[图片页](src/ui/qml/MobileCrop.qml)和[结果页](src/ui/qml/MobileResult.qml) 通过属性取得数据，用信号上报操作。三页都由[纸面](src/ui/qml/MobilePaper.qml)和底部操作栏组成，纸面只放内容，按钮集中在操作栏。颜色、字号和间距统一定义在单例 [MobileStyle](src/ui/qml/MobileStyle.qml) 中，桌面与移动共用的设置组件只能引用这一个移动端类型。[MobileFlow](src/ui/qml/MobileFlow.qml) 接收输入、等待凭据加载并提交文字，协调图片预览、设置覆盖和返回动作。分享、系统选图和系统相机共用后台解码与 [框选预览](src/ui/qml/ImageSelection.qml)。框选坐标相对于实际绘制区域归一化，旋转时保留选区。Java 在裁剪前核对图片编号 `imageToken`。同一张图可以多次框选，每次都有新的会话请求序号。[AndroidInput](src/android/androidinput.cpp) 在 Qt 线程核对 `activeRequest` 后才通知页面识别文本，`Session` 再检查序号和取词阶段。原始位图只留在 Java 侧，预览不进入服务请求。

[MobileSheet](src/ui/qml/MobileSheet.qml) 提供首页快捷选择和设置页的触控菜单，滚动时复用列表项。设置页由 Loader 按需创建，返回时销毁表单草稿。只打开设置不会结束已有会话，提交配置时由 `SettingsFlow::commit` 结束会话。

移动端界面文字只用于操作名称、当前取值、用户内容和需要处理的问题，不解释实现方式。图片页的主按钮标明翻译整图还是选区。服务支持图片时直接发送图片，旁边的图标按钮改用本机 OCR。其他服务由主按钮先识别再翻译。结果页不显示标题栏，使用系统返回键和边缘手势。图片结果返回预览时保留框选范围，关闭预览时释放位图。手动输入的文字返回编辑页，外部分享的文字直接返回来源应用，分享的图片在关闭预览时返回来源应用。Activity 重新获得焦点时显示系统栏，以免沿用相机的沉浸模式，导致第一次侧滑只唤出系统栏。

本机 OCR 走 `Capture::finished`，复用文本校验、词典和翻译。直传走 `Capture::imageReady`，仅接受显式声明 `ImageInput` 的翻译服务。会话保留裁剪后的 JPEG 供重试，结束会话时释放。请求工厂拒绝将图片交给词典、术语定译或纯文本适配器。[Responses 编码器](src/services/inference/openai/codec.cpp) 把 JPEG 转成 [input_image](https://developers.openai.com/api/docs/guides/images-vision)。默认提供 `write_translation` 和 `append_translation`，启用分步记录或循环检查时会按阶段开放相应工具，并在历史中保留原图。图片直传计入成功翻译次数，原文字符数记为零。

## 全局快捷键与原生划词

[Shortcuts](src/desktop/desktop.h) 负责按键注册、触发、实际绑定变更和打开系统配置页。[KDE 实现](src/desktop/linux/kdeshortcuts.cpp) 通过会话 D-Bus 注册稳定的组件名 `Underlined` 和动作 `text`、`ocr`，将用户绑定交给 KGlobalAccel 保存。界面订阅变更通知。其他 Linux 桌面使用 [GlobalShortcuts 门户](src/desktop/linux/linuxdesktop.cpp)。

[Wayland 选区](src/desktop/linux/waylandselection.cpp) 在触发后临时连接，丢弃初始选区和普通剪贴板，只请求新增 PRIMARY 的纯文本。提示层不获取键盘焦点，初始输入区域为空。首次收到文本选区时重新映射透明层。拖动期间指针由原应用持有，松开后通过 `wl_pointer.enter` 获取位置，等待最后一次选区变更后才读取文字。取消、超时或完成后销毁此次连接。

[X11 选区](src/desktop/linux/selection.cpp) 使用 Qt 的 Selection 事件，安装 XCB 开发包时还会查询左键释放状态。Linux 缺少原生协议时回退到 [AT-SPI](src/desktop/linux/linuxtext.cpp) 端点取词。Windows 仅在原生划词期间采样鼠标按钮，拖动时保持源应用焦点。

[Windows 取词](src/desktop/windows/selection.cpp) 在子进程内查询拖选起点、终点和焦点控件的 UI Automation 选区。拖出窗口翻页时忽略窗口外的终点，仍查询原窗口的焦点。已失效的页面控件可跳过，叶节点只返回插入点时继续向父控件查找。同一控件返回多段选区时按顺序合并。首次读空或控件暂时不可用时，若时间充足，等待 120 毫秒后重新查询一次。遇到密码控件、始终无法确认密码属性或切换窗口时停止取词。

未读到选区时，仅在原窗口和焦点保持不变、剪贴板可备份时尝试一次 `Ctrl+C`。备份先枚举格式，再依次读取数据。保留各编码的文本、HTML、富文本和可复制的注册格式。[图元文件和调色板](src/desktop/windows/clipboarddata.h) 按各自的句柄类型复制和释放。跳过原所有者的 OLE 管理信息，有 DIB 时由系统重建位图。若数据暂时读不到且时间充足，释放剪贴板锁，等待 30 毫秒后重新备份一次。遇到不支持的格式、备份超过 32 MiB 或仍无法完成备份时，提示原因并停止取词。

仅接受原前台窗口或其焦点子窗口所属进程写入的文字。等待期间释放剪贴板锁。若源程序已接管剪贴板，即使序号尚未变化，也会请求 Unicode 文本以触发延迟渲染。读取后，只有确认序号已更新且写入进程未变，才在同一次打开中恢复备份。恢复不完整时提示用户检查剪贴板。用 `debug` 日志排查偶发失败时，查看 `capture.reader_exit` 的 `reason` 字段。日志不记录选区、剪贴板内容或窗口标题。

## 界面控制器

[Controller](src/ui/controller.cpp) 保留 QML 使用的属性、信号和方法，负责连接会话、术语表、设置、账号和用量统计。它持有一份服务目录，供以下组件在控制器存活期间使用。

| 组件 | 职责 |
| --- | --- |
| [SettingsPatch](src/ui/settingspatch.h) | 表示非密钥字段的局部修改，区分未传值、显式清空和指定值 |
| [SettingsFlow](src/ui/settingsflow.cpp) | 协调候选校验、密钥加载和写入、设置生效与保存结果 |
| [HistoryFlow](src/ui/historyflow.cpp) | 记录最终译文，管理历史策略、异步预览和最近一次模型检索，向会话提供 `HistoryReader` |
| [GlossaryFlow](src/ui/glossaryflow.cpp) | 协调术语表文件预览、导入确认和导出，词条编辑仍由 `GlossaryService` 处理 |
| [UserSettings](src/ui/settings.cpp) | 维护当前设置和界面语言，校验修改副本，读写向导状态，按白名单写入普通配置和日志等级 |
| [Credentials](src/ui/credentials.cpp) | 读取环境变量，异步读写系统密钥管理器，区分已保存、临时和已移除的密钥 |
| [UsageTracker](src/ui/usagetracker.cpp) | 记录用量，跨日通知界面，维护内存配额并取消过期查询 |
| [UiModels](src/ui/uimodels.cpp) | 把词典、术语表、偏好设置和离线模型数据转换成 QML 所需的列表和映射 |

`Controller::apply` 将表单或两端快捷选择的输入拆成 `SettingsPatch` 与 `Credentials::Changes`。未传入的字段保留当前值，空地址清除该服务的覆盖值，`reasoningEffort=default` 只清除所选翻译服务的推理强度。空密钥表示保留，移除操作使用单独的列表。

`SettingsFlow` 先校验候选设置。首次从离线切回需要密钥的在线服务时，读取已存密钥后用原修改重新生成候选设置。密钥写入失败会保留原会话与配置。校验及所需的密钥操作成功后，`commit` 结束当前会话，按需卸载离线模型、清除配额，再应用新设置、准备账号、切换语言并更新术语服务。`UserSettings::save` 先通知界面刷新，随后同步文件，最后由 `saveFinished` 报告结果。同步失败时已生效的配置仍保留。日志等级单独保存。

## 桌面界面

[DesktopStyle](src/ui/qml/DesktopStyle.qml) 和 [PanelControls](src/ui/qml/PanelControls.qml) 都编入两端共用的 QML 视图。桌面沿用 `MobileStyle` 的基础色，用衬线体排原文、无衬线体排译文。`Mark` 用下划线标出可操作的文字，用底色突出选中项；`Trace` 用线条表示进度或配额比例；`Hanging` 让菜单从控件的下划线处展开。

桌面入口使用 `QApplication` 和 `QSystemTrayIcon`，关闭最后一个窗口时仍然运行。托盘菜单可恢复主窗口和退出，收到导入链接也会恢复主窗口。没有可用托盘时保留任务栏入口。Android 继续使用 `QGuiApplication`。

[主窗口](src/ui/qml/Main.qml) 保留各页实例。导航指示器的位置和宽度按 `Main.slide` 插值，内容区只让 `pageIndex` 指定的页面短距离滑入并淡入，跨页切换时不展示中间页。

## 语言资源与用户设置

[语言目录](src/ui/i18n/languages.json) 定义界面语言（`ui`）、翻译语言（`targets`）和 OCR 语言包（`ocr`）。在线源语言列表（`sources`）在翻译语言前加上 `AUTO`，每组首项是默认值。`sourceLanguage` 和 `language` 分别保存在线源语言和目标语言。DeepL 自动检测时省略 `source_lang`，手动指定时使用不带地区和文字变体的语言代码；大模型在提示中接收源语言或自动检测指令。OCR 语言包独立选择。

[TranslationLanguages](src/ui/qml/TranslationLanguages.qml) 为两端的设置和快捷入口提供统一的语言选择。离线模式根据模型清单分别列出源语言和目标语言，优先保留另一端，不支持时优先反转原方向，再回退到匹配所选语言的首个模型。[LanguageSearch](src/ui/qml/LanguageSearch.qml) 对语言代码、名称和 `aliases` 中的拼音、原生名称等做模糊匹配。桌面首页的[语言菜单](src/ui/qml/LanguageMenu.qml)选定后立即提交；若离线模型未安装，则打开设置页并预选该模型，等待用户下载。

[Languages](src/ui/languages.cpp) 从 Qt 资源加载 JSON 文案，用 `QTranslator` 为 QML 的 `qsTrId` 和 C++ 的 `qtTrId` 提供翻译，缺失条目回退到默认语言。新增界面语言时，复制 [en.json](src/ui/i18n/en.json) 为 `<语言 ID>.json`，翻译各项并保留占位符，在语言目录中添加选项，并将文件加入 [qt_add_resources](src/ui/CMakeLists.txt) 后重新构建。服务名称可用 `service.<服务 ID>` 覆盖注册名称。

[设置页](src/ui/qml/Preferences.qml) 的每个实例各有一份 [SettingsDraft](src/ui/qml/SettingsDraft.qml)。保存时统一读取[服务选择](src/ui/qml/ServiceSelection.qml)、[翻译策略](src/ui/qml/TranslationSettings.qml)和[凭据与地址](src/ui/qml/CredentialSettings.qml)。凭据按所选服务的 `keyEnv` 分组，只提交活动表单。密钥文本留在密码框内，提交时按需读取，成功或放弃草稿后清除。ChatGPT 使用独立的[账号面板](src/ui/qml/ChatGptPanel.qml)，翻译和词典共用登录状态。切换服务会保留未提交的输入。移动端把同一份表单分成主页和高级页，`advanced` 只切换行的可见性，草稿保持不变。是否提交某项设置取决于服务是否支持，与该行当前是否可见无关。Android 高级页和桌面端共用收词策略和原文保留选项。

[AppSettings](src/storage/appsettings.cpp) 将 [设置读写](src/ui/settings.cpp) 和用量统计统一到 `QStandardPaths::GenericConfigLocation` 下的 `.Underlined/settings.ini`。文件首次创建时，按白名单导入旧 QSettings 的服务、语言、模型、合法基础地址和每日数值，保留原存储。测试模式使用临时目录。

[CredentialStore](src/core/ports/credentialstore.h) 只定义读写协议。[systemCredentialStore](src/platform/credentials.h) 由各平台实现，应用入口将实例注入控制器，`Credentials` 在后台线程读写 API 密钥。一个应用条目保存用户明确提交的密钥集合，支持一次替换多份密钥，移除最后一份时删除条目。Windows 使用通用凭据，Linux 通过标准输入将数据传给 `secret-tool`，Android 使用 Android Keystore。读失败和条目不存在分别处理。已保存的密钥优先于同名环境变量。QML 的 `preferences` 只提供凭据名称与状态。保存时先校验地址，再写入密钥管理器，成功后才更新普通设置并发出 `saveFinished`。冒烟测试不访问系统凭据，界面测试使用注入的内存实现。

### 向量服务

[向量服务](src/ui/qml/VectorSettings.qml)在桌面设置和 Android 高级设置中独立配置。`Settings.vector` 保存基础地址和两个模型名，密钥使用系统密钥管理器或 `UNDERLINED_VECTOR_API_KEY`。旧版的两个模型名继续保留，不沿用翻译服务的地址或密钥。

调用方通过 [VectorApi::fromSettings](src/services/vectorapi.h) 取得地址、密钥和模型名。向量模型和重排序模型共用基础地址和密钥，分别调用相对路径 `embeddings` 和 `rerank`。各功能自行检查数据访问授权。

### 首次向导与配置链接

[构建脚本](cmake/SetupPresets.cmake)调用[清单校验](cmake/ValidatePresets.cmake)检查字段、类型与地址中的敏感部分，将指定的 JSON 嵌入 `:/presets.json`。[Presets](src/ui/presets.cpp) 分别读取编译期清单和 `underlined://import` 查询参数，共用服务能力、语言、枚举和地址校验。只向 QML 传递通过校验的非敏感字段，忽略无效的内置模式，整条拒绝无效链接。新增可预设字段时同步更新构建脚本和解析器，并在[设置测试](tests/ui/test_settings.cpp)中用同一批样例验证两端。

QML 加载后，`Controller::startSetup` 调用 `UserSettings::setupNeeded`，根据 `translationId`、旧版 `translator` 和 `setupSkipped` 判断是否展示模式选择。协议入口独立调用 `Controller::importLink`。Android 的 `ACTION_VIEW` 复用 Activity 的冷启动队列，通过单独的 JNI 回调进入 Qt。Linux 和 Windows 通过命令行接收链接，由 [ImportLinks](src/desktop/importlinks.cpp) 尝试将链接转发到当前用户的运行中实例。

[Setup.qml](src/ui/qml/Setup.qml) 为选中的模式或有效链接单独创建设置表单。预设覆盖表单初值，返回时销毁草稿。已有未保存修改时拒绝用链接覆盖。基础地址变动需单独确认，编辑地址会撤销先前的确认。保存沿用 `Controller::apply` 和现有密钥管理流程，普通保存成功后无需额外写入首次完成标记。ChatGPT 登录和离线模型下载仍由用户在对应面板中主动执行。

## 翻译历史

[HistoryFlow](src/ui/historyflow.cpp) 在桌面和 Android 上创建 [SqliteHistory](src/storage/sqlitehistory.cpp)，监听会话首次接受最终译文的 `translated` 信号。记录文本和 OCR 的成功翻译，不保存直传图片。相同语言方向、原文和译文复用一条记录，重复翻译更新翻译时间并计一次访问。历史页按翻译时间倒序展示，点击、复制和返回给模型的记录更新访问序号和计数，浏览列表本身不计访问。FIFO 按首次插入顺序淘汰，LRU 按访问序号淘汰，LFU 按次数淘汰、同次数先淘汰更久未访问的记录。写入和淘汰使用同一事务。

桌面首页通过 `controller.latestTranslation` 预览最近一次翻译，点击后打开历史页并定位到最新记录。`SqliteHistory::latest()` 用 `ORDER BY stamp DESC, id DESC LIMIT 1` 读取单条记录，不加载完整列表，也不调用 `touch` 更新访问统计。

[桌面历史页](src/ui/qml/HistoryPanel.qml)与[移动历史页](src/ui/qml/MobileHistory.qml)共用 [HistoryView](src/ui/qml/HistoryView.qml) 的快照、筛选和语言名称。Android 输入页底部的时钟按钮打开历史列表，返回列表时保留搜索词和滚动位置。历史设置单独保存，降低上限需要删除记录时先确认。模型访问默认关闭。

历史库升级时保留原记录和访问计数，新增 `rating` 和 `edited`。0 表示未评分，1–2 星记录在本地排名和远程候选生成前排除。同语言方向、相同原文只取一个译法，优先保留高分和手工修订项。精确命中的原文优先展示，其余按融合排名和用户反馈排序。重复翻译不清除反馈。

用户授权后，仅在前台大模型文本翻译的写入阶段向模型提供一个历史检索工具。向量服务四项配置齐全时只提供语义检索，否则只提供本地检索。模型可以不查，或单独调用一次。查询与其他工具混用会被拒绝。

`Codec` 校验 `call_id` 并暂存调用，[HistoryLookup](src/services/inference/historylookup.cpp) 读取同目标语言的记录，在工作线程计算字符二元组词频向量的余弦相似度和关键词子串得分，通过 RRF 合并排名。语义检索取前 24 条候选（不足用最近记录补充），与查询一并向量化，取余弦相似度前 10 条送重排。接口失败时内部回退到本地结果，不向模型开放本地工具。每次最多返回 5 组原文和译文，各截取 500 个 UTF-16 单元。后续轮次不再声明历史工具。撤销授权、编辑、评分、删除或清空历史会让旧的检索快照失效。后续请求不再转发旧片段，翻译继续进行。

[检索预览](src/ui/qml/HistoryPreview.qml) 的本地试搜与模型工具共用 [HistoryRanking](src/core/domain/historyranking.cpp)，不调用网络接口，也不更新访问计数。字符相似度是相邻字符对的余弦相似度；关键词按空格切分，每个命中的子串加 1 分，完整短语命中再加词数加 1。两项分别从第 1 名开始排名，仅正分项参与 `RRF = Σ 1 / (60 + 名次)`。总分表示相对次序，不是置信度。

「最近一次模型调用」显示工具回送时的查询与片段，不在新译文入库后重跑检索。仅在内存保留最近一次结果，修改历史设置、编辑或删除记录、退出应用后清除。工具输出包含查询、目标语言、实际检索方式和示例。示例附带源语言、评分（未评分为 `null`）、人工编辑及截断标记，不附带本地算法分数或记录 ID。查询和片段不写入诊断日志。

## 用量与配额

两端共用 [UsageData](src/ui/qml/UsageData.qml) 选择近 7 天或 30 天的指标、汇总并格式化数值。桌面首页并排显示[柱状图](src/ui/qml/UsagePanel.qml)和[配额](src/ui/qml/QuotaPanel.qml)，悬停在柱条上显示当天明细。[Android 仪表盘](src/ui/qml/MobileDashboard.qml) 纵向排列[折线图](src/ui/qml/MobileUsage.qml)和[配额](src/ui/qml/MobileQuota.qml)，点图表选中日期，再点同一天或更换时段返回汇总。

[HttpRequester](src/services/network/httprequester.cpp) 和 [Inference::Stream](src/services/inference/stream.cpp) 统计请求体和响应体大小。流请求器累计各分片字节数，每轮只统计一次 Token 用量，使用 API 密钥时还读取可用的限额响应头。会话只对仍有效的已结束请求发出一次 `measured`，携带结果类型和成功翻译的原文码点数。取消、过期响应及缓存切换不会重复计数。

[Usage](src/storage/usagestore.cpp) 按本地日期写入 `usage/YYYY-MM-DD`，读取时清理超过 30 天的记录并补齐空白日期。账户配额只驻留内存。支持手动刷新的适配器可在 `ApiInfo.fetchQuota` 注册查询函数，接收验证后的地址、对应凭据、生命周期上下文与回调。切换服务、模型、密钥、地址或界面语言会使旧查询失效。仅修改翻译目标语言时保留配额。

## 请求工厂

[ApiFactory](src/services/apifactory.cpp) 根据视图和服务 ID 选择已注册的适配器。每个适配器收到当前请求的专用参数和对应密钥。[ApiCatalog](src/core/ports/apicatalog.h) 每次注册保存一条记录，包含可用视图、服务能力、凭据配置和可选的配额查询函数。会话和术语服务通过 [RequestFactory](src/core/ports/requestfactory.h) 读取当前翻译服务的能力，设置页从同一目录中生成选项。

| 注册方法 | 可用视图 | 适配器输入 | 内置实现 |
| --- | --- | --- | --- |
| `addTranslation` | 译文 | 原文、源语言、目标语言、密钥、基础地址、离线方向 | [DeepL Free / Pro](src/services/translation/deepl.cpp)、[Bergamot / Marian](src/services/translation/bergamot/models.cpp) |
| `addInference` | 译文、词典或两者 | 原文、源语言、目标语言、模型、密钥、任务类型、基础地址、可选的推理强度和术语信息 | [OpenAI Responses](src/services/inference/openai/responses.cpp)、[ChatGPT](src/services/inference/chatgpt/responses.cpp)、[Gemini](src/services/inference/gemini/generate.cpp) |
| `addDictionary` | 词典 | 词条、密钥 | [Free Dictionary](src/services/dictionary/freedictionary.cpp) |

`addInference` 的第三个参数声明服务能力。省略时使用 `defaultInference`，只支持文本输入。处理图像的翻译适配器需另行声明 `Capability::ImageInput`。传入显式集合时，至少要有 `Translation` 或 `Dictionary`，工厂自动标记 `Inference`。例如，支持流式翻译和独立查词的适配器可传入 `Capability::Translation | Capability::Dictionary | Capability::Streaming`。

- `CombinedLookup` 要求同一适配器支持两种视图。仅当首次翻译的两个服务 ID 相同且已声明合并能力时，[Lookup::wantsBoth](src/core/ports/requestfactory.h) 才允许会话和工厂共用一次请求。两个独立适配器可以在不同视图使用同一个 ID。
- `GlossaryDiscovery` 允许翻译时发送术语信息并记录语境，`GlossaryResolution` 允许后台定译，`ReasoningEffort` 允许传入翻译推理强度。三者均要求支持翻译，可分别启用。`Streaming` 控制会话是否接收译文预览。
- 普通翻译适配器通过 `ApiInfo.offline` 提供离线模型管理器，工厂据此标记 `Offline`。离线模式禁用词典，保留原在线服务设置。

使用密钥的翻译或推理服务设置 `ApiInfo.defaultBaseUrl` 即可在设置页生成地址输入框。工厂按服务 ID 选取覆盖值或默认值，验证并补齐末尾斜杠。适配器调用 `input.baseUrl.resolved(...)` 时使用相对路径以保留代理前缀。推理服务的两种视图共用地址。

使用密钥的推理服务通过 `ApiInfo.defaultModel` 声明默认模型。模型按服务 ID 存储在 `models/<id>`，OpenAI Responses 沿用旧键 `model`。预设和导入链接的 `model` 优先用于翻译服务；如果只有词典使用 API 模型，则用于词典。后台定译优先使用术语表为该服务指定的模型。

[Http::send](src/services/network/http.cpp) 统一禁止自动重定向，按[请求策略](src/services/network/http.h) 设置客户端标识、总时限和传输空闲时限。前台大模型翻译（含合并查询）不限总时长，连续 180 秒没有数据传输才超时。单独查词典和后台定译的流请求仍有 120 秒总时限和 45 秒空闲时限。普通查询和账号请求的总时限为 45 秒，配额与向量检索为 15 秒。账号和模型下载另有 45 秒空闲时限，下载不限总时长。适配器保留认证头、Cookie 策略和响应处理；POST 默认使用 JSON，OAuth 显式指定表单类型。

[HttpRequester](src/services/network/httprequester.cpp) 处理普通 JSON 请求。[Inference::Stream](src/services/inference/stream.cpp) 以模板方法统一取消、计量和多轮调度，每轮从独立的 [StreamBody](src/services/inference/streambody.cpp) 逐个取出 SSE 事件，终止或换轮后不再消费旧响应。[InferenceInput](src/services/inference/input.h) 统一判断翻译任务、摘要和历史检索是否适用。各协议分别处理认证、事件和工具历史，最终转换为 [LookupOutput](src/core/domain/lookupresult.h)。

循环检查进入审稿后，遇到临时断网、超时、SSE 提前结束或暂时性服务错误，只重发中断的那一轮。默认等待 1 秒、2 秒，各重试一次；若 `Retry-After` 指定更长的秒数则延后，超过 60 秒或无法解析时交给用户手动重试。未完成的响应不进入历史，不消耗审稿轮数。自动重试计入本次用量，服务商也可能对重复请求计费。若仍未恢复，会话保留内存中的请求器和草稿，点击「重试」后沿用版本和工具历史，重新统计新增用量。切换视图、关闭结果或更换账号会取消续审。

## 内嵌离线翻译

[模型清单](src/services/translation/bergamot/models.json) 从 [Mozilla 模型记录](https://firefox.settings.services.mozilla.com/v1/buckets/main/collections/translations-models/records) 选取固定版本，包含每个方向的文件名、长度和 SHA-256，作为 Qt 资源编入程序。启动、查看设置和保存方向只读取本地信息。`offlineModel` 独立保存源语言和目标语言组合，切回在线模式时保留原目标语言和词典。离线会话禁用词典视图切换，请求工厂也拒绝离线词典请求。

[模型管理器](src/services/translation/bergamot/models.cpp) 由请求工厂与界面共享。用户点击下载后，管理器从 Mozilla CDN 逐个获取文件，边写临时目录边校验，全部通过后才重命名到 `.Underlined/models/bergamot/<方向>-<版本>/`。取消、失败和正常退出都会清理未完成的下载。移除操作只删除清单列出的文件。

[推理引擎](src/services/translation/bergamot/engine.cpp) 静态链接到应用，在首次翻译时启动单个工作线程，重新校验后从内存加载一个方向的模型并复用。每次划词只提交当前选区，关闭结果或重新划词时取消后续批次。切换服务、切换方向或移除模型时在工作线程释放模型。应用退出时等待工作线程完成清理。翻译不启动额外进程，不监听端口，加载或推理失败时直接报错。

## ChatGPT OAuth 推理

[ChatGPT 适配器](src/services/inference/chatgpt) 的 ID 是 `chatgpt`。`keyEnv` 和 `defaultBaseUrl` 均为空，工厂跳过自定义地址解析。OAuth 令牌由适配器独立管理，账号接口只向界面传递显示信息和操作状态。仅在选择此服务时初始化，选用离线翻译时不会因保留的词典选项而连接 ChatGPT。

1. [授权](src/services/inference/chatgpt/oauth.cpp) 遵循 [OpenAI 动态注册和登录流程](https://developers.openai.com/siwc/token-sharing-open-source/sign-in)。首次注册使用稳定的 UUID 主机标识，收到回调先校验 state 和注册信息，保存签发的 client ID 后再用 PKCE 换取令牌。签名依据 OpenAI 的 JWKS 用 mbedcrypto 验证，同时校验签发者、受众、有效时间、nonce 和已绑定的主体。仅有身份授权时禁止推理。
2. [AuthFlow](src/services/inference/chatgpt/authflow.cpp) 按已签发的 client ID 区分注册，校验成功后才切换账号。按[会话指南](https://developers.openai.com/siwc/token-sharing-open-source/profiles-and-sessions)在即将过期时按需刷新令牌，使用文件锁串行化刷新和[原子写入](src/services/inference/chatgpt/profiles.cpp)。退出时停止请求并尝试撤销会话。认证、密钥集与撤销地址固定为 [OpenAI 发现文档](https://auth.openai.com/.well-known/openid-configuration)公布的 HTTPS 地址。
3. [模型与推理](https://developers.openai.com/siwc/token-sharing-open-source/models-and-inference)固定使用 `GET https://api.openai.com/v1/models` 和 `POST https://api.openai.com/v1/responses`，不跟随重定向。只展示 `visibility=list` 的模型。遵循[预览限制](https://developers.openai.com/siwc/token-sharing-open-source/preview-limitations)，输入是用户消息数组，函数放入 `underlined` 命名空间，使用 `tool_choice: required`、`store: false` 和 `stream: true`。仅在 SSE 收到 `response.completed` 后复用下述工具校验。流中断、失败或不完整时丢弃部分内容。

[Client](src/services/inference/chatgpt/client.cpp) 向界面暴露账号状态，管理可选模型与用量限制。它和 `AuthFlow` 共用 [AccountHttp](src/services/inference/chatgpt/accounthttp.cpp) 串行发送账号请求。加载模型需要刷新令牌时，界面保持忙碌，推理请求可以等待同一次刷新；等待方销毁后不再接收令牌。推理的 SSE 传输不占用账号请求通道。

## 推理任务和工具

[模型目录](src/services/inference/models.cpp) 在服务配置生效、凭据加载完成或手动刷新时分页读取当前地址下的 `models`。模型元数据按接入地址和凭据隔离，不写入配置。Gemini 区分 `inputTokenLimit` 和 `outputTokenLimit`，Responses 兼容网关可能返回独立限制或共享的 `context_length`。ChatGPT 从当前账号可见的模型中读取能力。缺失的字段保持未知，输入限制由服务按实际分词、工具和上下文判定。

[ApiFactory](src/services/apifactory.cpp) 注册推理适配器时，将服务 ID、默认模型和能力交给 [InputMapper](src/services/inference/inputmapper.cpp)。工厂校验请求并选择地址与密钥，映射器按任务生成 `InferenceInput`。`Dictionary` 不继承翻译策略、术语或历史；`Translation` 与 `Both` 按能力和授权附加这些数据。后台定译只分派给支持定译的服务，`Glossary` 从 `Lookup::resolution` 读取描述、语境、模型和推理强度。

[InferenceRun](src/services/inference/inferencerun.cpp) 为一次查询调度各轮请求。翻译依次经过可选的收词（`Discovery`）和分步（`Thinking`），进入写入（`Writing`）。开启循环检查后，首稿写入会转入审稿（`Review`）。单独查词典（`Dictionary`）和后台定译（`Resolution`）直接输出。切换结果视图和缺项补查仍由会话负责。

`plan()` 给出当前阶段、输入、提示词、工具集合、并行许可和预览策略。[Prompts](src/services/inference/prompts.cpp) 用纯函数构造输入与指令。`advance()` 返回[本轮结果](src/services/inference/outcome.h)。`ToolReply` 携带要追加到历史的 JSON 对象，`Correction` 沿用历史并调整指令，`LookupOutput` 和 `Failure` 结束查询。工具能否结束请求由阶段和校验结果共同决定。

[ToolSpec](src/services/inference/tools/tool.h) 把名称、描述、参数 Schema 和解码函数放在一起。每轮只用一份 [ToolSet](src/services/inference/tools/tool.cpp) 声明和校验可用工具。新增工具时，在 [tools](src/services/inference/tools) 中定义参数和类型化返回值，在推理计划中选择它并处理结果。工具处理函数不访问网络、会话和数据库。

## Gemini API (AI Studio)

[Gemini 适配器](src/services/inference/gemini/generate.cpp) 的 ID 是 `gemini`。默认向 `https://generativelanguage.googleapis.com/v1beta/models/<模型>:streamGenerateContent?alt=sse` 发送请求。密钥 `GEMINI_API_KEY` 只放在 `x-goog-api-key` 请求头。模型 ID 可带 `models/` 前缀，不允许嵌入其他路径或查询参数。

[编码器](src/services/inference/gemini/codec.cpp) 将当前阶段的工具声明为 `functionDeclarations`，使用 `ANY` 强制函数调用，图片通过 `inlineData` 传递。只接受单个候选的 `STOP` 终态，普通文本仅用于允许回退的预览。多轮调用保留原始用户消息、模型各部分及其 `thoughtSignature`，按调用顺序回送 `functionResponse`，有调用 ID 时一并回送。普通纠错不回放被拒绝的译文。

显式的 Gemini 3 系列模型使用 `thinkingLevel`，其他模型使用 `thinkingBudget`。Gemini 3 不能关闭思考，选择 `none` 时使用最低级别并关闭摘要。译文预览的粒度取决于模型：仅声明两个译文写入工具且允许预览时，Gemini 3 请求参数增量；其余情况按服务返回的完整工具调用更新。服务明确拒绝参数增量或公开摘要时，关闭对应选项并重试当前轮。[协议测试](tests/services/test_gemini.cpp) 通过模拟网络覆盖流式分片、历史回放、校对、纠错和错误处理。

## OpenAI Responses 工具约定

翻译推理强度按服务 ID 保存到 `reasoningEffort/<id>`，用于 `Translation` 和 `Both` 请求。`Glossary` 使用当前术语表对该服务单独配置的推理强度。选择「模型默认」、读到无效配置、服务不支持推理强度或单独查词典时省略 `reasoning.effort`。

两种认证方式均请求 SSE。前台翻译在推理强度未设为 `none` 时请求 [推理摘要](https://developers.openai.com/api/docs/guides/reasoning#reasoning-summaries)（`reasoning.summary=auto`）。若服务明确拒绝摘要，本次查询禁用摘要并重试当前轮，保留显式推理强度和历史。只有 API 密钥模式兼容忽略 `stream` 并直接返回完整 JSON 的服务。

[Preview](src/services/inference/openai/preview.cpp) 按输出索引和条目 ID 区分并行调用，从 `write_translation` 和 `append_translation` 的参数增量中解码译文。允许文本回退时，译文出现前可先显示普通文本。工具名与摘要标题独立于草稿策略。摘要按条目和分段更新，仅读取公开摘要的标题或首行，最多保留 120 个 UTF-16 单元。

`Requester::preview(text, progress)` 同时替换当前草稿和进度。普通纠正清空被拒绝的草稿。循环检查的首稿按已确认片段和当前参数增量预览，后续轮次保留 `InferencePlan::reviewDraft`。只有写入或编辑成功创建版本后才替换草稿，回看、无效版本和被拒绝的确认不改变显示内容。会话只在翻译视图展示这两个临时字段，结束或取消后清空，均不写入结果缓存。

桌面与移动端共用 [ResultBody](src/ui/qml/ResultBody.qml)。Android 端通过 Qt Quick 的 `Text` 显示纯文本，正文随 `Flickable` 内容移动，场景图复用字形。滚动时无需逐帧重绘并上传整个视口。草稿追加、修订和确认时保留阅读位置，进度条提示请求仍在进行，工具调用明细不占用阅读区。

桌面端通过 [TextReveal](src/ui/textreveal.cpp) 按字素簇安排出字时间，追加时沿用已出现字符的时间戳，修订时用 Myers 差异算法保留未改动的片段。编辑距离超过 256 时保留公共前后缀，重新呈现中间区域。待显示队列约束在 620 毫秒内。[TranslationText](src/ui/translationtext.cpp) 用同一份 `QTextLayout` 绘制浅灰字和延迟上浮的深色字，绘制范围限于可见区域。桌面端将正文起点对齐到物理像素，按窗口的实际设备像素比绘制字形，关闭纹理的二次平滑。可见行的动画结束后，帧时钟仍为屏外文字计时，但不再触发重绘。滚动或重新排版时按当前进度绘制。复制和确认直接使用完整文本，不等待动画结束。

[Codec](src/services/inference/openai/codec.cpp) 负责请求体、命名空间、工具调用及历史回放，遵循 [Responses 函数调用协议](https://developers.openai.com/api/docs/guides/function-calling)。程序仅接受完成的响应，从 `function_call.arguments` 解码 JSON。两条认证路径都使用 `store: false`。收到 `ToolReply` 时，保留原始用户消息（含图片），依次追加服务返回的推理项、工具调用及对应 `call_id` 的 `function_call_output`。普通纠正复用上一次有效历史。普通消息、推理内容和 Markdown 都不作为译文来源。

| 工具 | 必填字段 | 写入位置 |
| --- | --- | --- |
| `glossary` | `other_senses` 数组（`term`、`quote`、`sense`）和 `terms` 数组（`term`、`context`、`kind`） | 当前请求的异义命中、本地查询及暂存语境 |
| `write_glossary` | `translation`、适用语境 `meaning`、有语境依据的附加义项 `alternatives` | 当前定译任务绑定的待定词 |
| `vector_similarity_rrf` | `query` 为非空短语 | 端侧混合检索历史翻译 |
| `vectored_sematic_search` | `query` 为非空短语 | 使用独立配置的向量和重排序服务进行语义检索 |
| `sequential_thinking` | `thought`、`thoughtNumber`、`totalThoughts`、`nextThoughtNeeded` | 本次请求后续轮次的简短翻译记录 |
| `append_translation` | `translation` 为非空字符串 | 单独调用，保存一个非末尾片段并继续下一轮 |
| `write_translation` | `translation` 为非空字符串 | 写入全文或最后一段，拼接后提交或创建校对草稿 |
| `view-uuid` | `uuid` | 返回草稿全文和校验结果 |
| `edit-uuid` | `uuid`、`edits` 数组，每项含 `old`、`new`、`occurrence` | 批量替换局部文本，返回新 UUID 和父 UUID |
| `confirm-uuid` | `uuid` | 提交本次请求中通过校验的指定版本 |
| `write_dictionary` | `term`、`pronunciation`、`senses`、`collocations` | `LookupOutput.entries` |

分段写入在写作阶段进行，原样保留片段间的空格和换行。完整译文共用一次术语和原文残留检查，校验失败时回退到分段开始前的对话。输出被服务明确截断时丢弃不完整调用，最多两次要求模型缩短片段。为避免无限发起计费请求，每次写作最多接受 64 次追加。片段不会单独计为一次翻译。

每个义项包含 `part_of_speech`、`definition`、`example` 和 `example_translation`。至少一个义项必须存在，每个释义均需非空。没有读音或词性时使用空字符串。例句和译例须成对提供或同时为空，搭配允许空数组。每层对象都禁止额外属性。除并行编辑外，同一轮不得重复调用同名工具。未知或当前任务未开放的工具，以及结构错误的参数，都会使本轮响应校验失败。

- **支持合并查询的同一推理服务**。关闭循环检查时，首次文本查询的结果写入阶段同时声明译文写入和词典工具，设置 `tool_choice: required`，允许并行调用这两个工具。按工具名分发，调用顺序不影响结果。模型可能只调用一个输出工具。已有的有效结果会保留，如果当前视图缺失，会额外定向请求一次，另一个视图缺失时等用户切换再请求。
- **独立查询或补充查询**。仅开放当前任务的工具，禁用并行调用。使用不同服务时，首次切换到词典视图才将选区文本发送给词典服务。
- **展示与复制**。[DictionaryView.qml](src/ui/qml/DictionaryView.qml) 逐项展示词条、读音、词性、释义、双语例句和搭配，按纯文本渲染。复制时才把这些字段排成文本。

### 大模型翻译策略与草稿

[TranslationPolicy](src/core/domain/translationpolicy.h) 只作用于前台大模型翻译。配置项为 `glossaryStrategy`、`sourceTolerance`、`sequentialThinking` 和 `loopConfirm`。前两项默认 `translator` 和 `names`，后两项独立且默认关闭。术语查询、分步记录、草稿和确认共用一次请求的历史，查询取消或结束后释放。严格模式单独使用时隐藏草稿，与循环检查同时开启时预览草稿，最终确认仍需通过严格校验。

- **翻译前**。可选的 [分步工具](src/services/inference/tools/review.cpp) 参考 [MCP Sequential Thinking](https://github.com/modelcontextprotocol/servers/tree/main/src/sequentialthinking) 的编号和续步字段。在术语查询之后、写入之前，从 1 开始逐轮核对编号并回送本轮简短的用词决定。每步最多 480 个 UTF-16 单元，遇到 `nextThoughtNeeded=false` 或达到 4 步即进入写入阶段。
- **循环检查**。首稿通过 `write_translation` 写入，之后每轮只做写入、查看、编辑或确认中的一种操作。[DraftHistory](src/services/inference/drafthistory.cpp) 为每轮写入和编辑生成不可变的 UUID 版本，并返回校验结果和剩余轮数。可从任意旧版继续分支。未知 UUID 或校验不通过时返回错误供下一轮修正。只有 `confirm-uuid` 命中有效版本才能返回译文和语境。含首稿和确认最多 12 轮，超限后返回可重试错误。词典在切换视图时单独查询。
- **局部编辑**。`edit-uuid` 在指定父稿中精确匹配非空的 `old`。`occurrence` 为 0 时要求唯一匹配，正数表示从左到右第几处（从 1 开始，含重叠匹配）。`new` 为空表示删除，插入时在新旧文本中保留同一个短锚点。全文重写用 `write_translation`。
- **并行编辑**。审稿阶段允许同一轮发出多个 `edit-uuid` 调用，必须指定同一个父 UUID，合计最多 32 处修改。所有修改按父稿定位，合并后只校验一次、生成一个子版本、消耗一轮。定位失败、修改范围重叠、结果为空白或没有变化时，整批不生成新版本，预览不变。定位和重叠错误通过 `edit_number` 标明调用内的序号，并行时还返回 `call_number`，均从 1 开始。每个调用必须有独立的 `call_id`，编码器按调用顺序逐一回送同一批次的结果。

## 术语表和关联语境

[桌面端](src/ui/qml/GlossaryPanel.qml)和[移动端](src/ui/qml/MobileGlossary.qml)共用 [GlossaryView](src/ui/qml/GlossaryView.qml) 的筛选、状态、导入预览和导出反馈。桌面端用 `QtQuick.Dialogs` 选择文件；Android 通过 `AndroidInput` 调用系统文档选择器，直接读写获授权的单个 `content://` URI，不需要访问整个存储目录。结果页收词只预填编辑器，原词已存在时打开已有词条，不自动覆盖译法。

[GlossaryFile](src/storage/glossaryfile.cpp) 导出 `underlined.glossary` 版本 2 JSON，兼容读取[版本 1](examples/glossary.json)。可选的 `usage` 包含主要译法的适用语境及最多四个附加义项，不含历史摘要、指纹或模型设置。导出按原词条 ID 升序读取活动表的所有语言，保留自动译法冲突时的优先顺序，用 `QSaveFile` 原子保存。导入先检查文件版本、字段、长度、目标语言和重复词条。[GlossaryFlow](src/ui/glossaryflow.cpp) 暂存预览时解析的词条，取消或导入成功后释放。确认后，在同一个 SQLite 事务中创建新表、写入词条并切换活动表。与新建术语表一样，成功后会取消过期的推理任务。

控制器在加载设置、凭据或切换账号时更新 [GlossaryService](src/core/application/glossaryservice.cpp) 的配置。[SqliteGlossary](src/storage/sqliteglossary.cpp) 读写 SQLite 文件 `glossaries.sqlite`。`books` 用部分唯一索引限制活动表数量。`terms` 按术语表、目标语言和原词唯一，空译法表示待定。`contexts` 以词条 ID 外键关联，按词条和规范化选区的 SHA-256 指纹去重，级联删除。每条摘要最长 480 个 UTF-16 单元，每词最多 20 条。列表只加载条数，编辑、定译和前台辨义时按需读取。

`glossary_models` 按 `(book_id, provider_id)` 保存定译模型和推理强度。首次打开无版本号的旧库时，仓库把所有术语表的非空 `api_model` 和 `chat_model` 分别迁入 `openai-responses` 和 `chatgpt`。旧列保留，后续只使用新表。无版本号和版本 1 的库先添加默认为空的 `reasoning_effort` 列。版本 3 增加 `terms.sense_data`，版本 4 增加 `books.rules`，两列均默认空字符串。升级在一个事务中完成，不改旧行、语境或活动表，不触发定译。保存术语表只更新当前支持定译的服务。模型留空沿用当前翻译模型，推理强度留空使用模型默认值。两项都为空时删除该服务的记录。

翻译规则按表保存，最多 2000 个 UTF-16 单元，导出为可选的顶层 `rules` 字符串。与全局描述不同，规则不参与收词和后台定译。前台大模型文本翻译在 `glossary` 工具结果中接收非空的 `translation_rules`，不要求命中词条。分步检查、写译文和复核仅按翻译约定使用规则，不把用户或导入文件的内容拼进系统指令。

[TermUsage](src/core/domain/terminology.h) 将主要译法的适用语境和附加义项作为一组校验，以紧凑 JSON 保存。每个附加义项需有不同的适用语境和译法，分别最多 240 和 320 个 UTF-16 单元。桌面和移动端共用 [GlossarySenses](src/ui/qml/GlossarySenses.qml)。编辑术语表时可一次性从指定表补充语境，按当前语言和来源表的生效词形匹配，只复制主要译法相同且目标尚无语境的已定词，保留摘要顺序及指纹。复制随本次编辑一起提交，不建立跨表依赖。

[GlossarySnapshot](src/core/domain/glossary.cpp) 在 `setEntries` 中一次性接收当前语言的词条，按词形记录生效行号，并按首个 UTF-16 单元记录候选长度。读取时 `find` 只查原词，`effective` 返回考虑词形和冲突优先级后的生效词条。前台匹配与参考词搜索共用扫描逻辑，按长度从大到小尝试，复用 [TermMatch](src/core/domain/terminology.cpp) 的单词边界规则。前台命中后跳过整个范围，参考词搜索保留嵌套和重叠命中。切表、换语言和写后重载都整体替换快照，索引只驻留内存。

词条与后台状态分别通知 [GlossaryPanel](src/ui/qml/GlossaryPanel.qml)。`snapshotChanged` 更新 `controller.glossary` 中的表信息、词条和服务能力。`statusChanged` 更新 `controller.glossaryStatus` 中的 `resolving`、`failed` 和 `error`。仅定译状态变化时，界面复用上一次的词条列表、筛选结果和可定译标记。

1. [Session](src/core/application/session.cpp) 在译文请求前匹配活动表，优先使用同一位置最长的完整匹配。[TermMatch](src/core/domain/terminology.cpp) 保留原文范围，用 `headword` 关联词条。英语名词末词的单复数双向匹配，收词时去掉所有格。已定优先于待定，人工优先于自动，人工分别指定时优先精确拼写，其余冲突按最小词条 ID 选择。匹配、收词、定译和界面共用这套规则，旧行和旧语境保持原样。DeepL 使用 [XML 忽略标签](https://developers.deepl.com/docs/translate/translating-xml) 和编号保护命中范围。编号不可用时尝试按标签内的原词精确匹配。无法定位时保留服务译文，XML 损坏时移除程序添加的标记。只有大模型翻译强制校验固定译法的出现次数。离线引擎仅翻译未命中范围。词典请求不附带术语表。
2. [InferenceRun](src/services/inference/inferencerun.cpp) 在启用术语表的文本翻译前要求一次批量 `glossary` 调用。仅发送命中词的 `usage`，按原词去重。已定词缺少主义项说明时，`past_context` 提供首条历史摘要作为线索，每词最多 240、每次合计最多 1600 个 UTF-16 单元。模型逐处核对词义和指代，在 `other_senses` 中报告最多 64 处明确不同的用法。[GlossaryDiscovery](src/services/inference/discovery.cpp) 要求原文短引（最长 320 个 UTF-16 单元）在选区中唯一，且只覆盖一处指定词形的已定命中。`sense` 从 1 开始索引本地附加义项，选中后以该译法替代本次主译计数；0 表示按语境自由翻译。按原文位置去重，不写入词库。模型未报告、索引不对应或无法定位时沿用原约束。

   `terms` 另收最多 32 个候选。三档均可为待定词补充语境，忽略已定词和重复词。`reader` 在推理和入库两处拦截新增，`translator` 只允许新增模型明确标为 `name` 的专名，`innovator` 也接受 `term` 和 `uncertain`。分类仅对当前选区有效，旧表无需迁移。
3. 工具返回固定译法 `translations`、最低出现次数 `required_counts`、可选保留的待定专名 `allowed_verbatim` 和需当场翻译的 `translate_now`。普通译文和草稿共用 [TranslationConstraints](src/services/inference/translationconstraints.cpp)，按长度降序匹配固定译法，再按原文出现次数豁免允许的专名，最后检查其余文字的 Unicode 脚本。`strict` 不豁免任何专名，`names` 只豁免当次标为专名的待定词，两者都要求当场翻译含外文的固定译法。`unchecked` 跳过文字检查，仍校验固定译法。普通模式校验失败最多纠正一次。取消、失败和仅返回词典的响应不会提交语境。有效译文连同 `observations` 回到会话后，每个词条每次选区只写入一条摘要。多轮调用累计流量、请求次数与 Token，划词翻译只计一次。
4. 达到阈值后，[GlossaryResolver](src/core/application/glossaryresolver.cpp) 使用独立请求器串行处理活动表中当前目标语言的达标词。每次 `Glossary` 推理任务提供一个词、关联摘要、全局描述和可选的 `references`，仅允许 `write_glossary`。优先引用待定词中的已定术语，其次是摘要中提到的术语，再次是含共同单词的术语。最多 8 条，原词与译法合计不超过 1000 个 UTF-16 单元。定译请求单独统计用量，不更新结果框和翻译计数。失败的词保留语境，可手动重试。关闭结果框不影响后台定译，切表、人工编辑、修改服务设置或切换账号会取消过期的定译任务。手动修改术语表后，前台翻译继续，旧快照上的术语观察不再写回。写回时再次检查活动表、描述、词条 ID、原词、语言和待定状态。

## 扩展与测试

按行为而非类名组织测试。重构时复查旧断言，删除失效或重复的路径，保留不同入口特有的契约。例如历史排序直接验证 `HistoryRanking`，配置组合只检查工具选择，完整请求只验证一次本地检索回放；桌面和移动端分别验证文件选择、取消等平台行为。新增回归优先扩展已有场景，不为每个内部组件复制整套流程。

1. 在 [src/services](src/services) 的对应目录新增适配器，在 [makeApiFactory](src/services/providers.h) 中注册并更新 [服务层构建文件](src/services/CMakeLists.txt)。同一视图的服务 ID 必须唯一。密钥字段留空表示无需密钥，使用同一环境变量名的服务共享凭据。设置页根据目录生成选项，桌面首页显示当前服务。
2. 新推理服务按声明的能力处理对应的 `Translation`、`Dictionary`、`Both` 或 `Glossary` 任务，在适配器内部将目标协议转换为统一结果。可以复用现有 HTTP 请求器，也可以实现自定义 `Requester`，在销毁时终止未完成的操作。
3. 更换取词技术时遵守 [Capture](src/core/ports/capture.h) 的 `reading → finished`（文本）、`reading → imageReady`（图片）或 `cancelled` 信号约定。新增桌面平台时，在[顶层构建文件](CMakeLists.txt)中声明支持的目标系统，在 [src/desktop](src/desktop) 实现平台接口并配置源文件，再添加构建预设和 Conan 配置。
4. `make test` 运行启动、[会话](tests/core/test_session.cpp)、[术语匹配](tests/core/test_terminology.cpp)、[日志](tests/core/test_logging.cpp)、[服务](tests/services/test_services.cpp)、[离线翻译](tests/services/test_offline.cpp)、[术语表](tests/services/test_glossary.cpp)、[推理计划与工具](tests/services/test_inference.cpp)、[Responses 协议](tests/services/test_responses.cpp)、[翻译历史](tests/services/test_history.cpp)、[ChatGPT 授权和流式推理](tests/services/test_chatgpt.cpp)、[桌面](tests/desktop/test_desktop.cpp)、[界面组件逻辑](tests/ui/test_uimodels.cpp)、[设置](tests/ui/test_settings.cpp) 和[界面](tests/ui/test_ui.cpp)等检查。其中 `popup_fractional_scale` 在 170% 缩放下拖动结果窗边角，检查文字起点对齐物理像素，并逐像素比较调整大小前后的同一行译文。Qt 6.6 及以上版本还在桌面测试中加载移动页面，向两端回放相同的进度、草稿、切换、失败、重试和完成事件，检查复制内容与请求次数。ChatGPT 测试使用临时签名密钥与真实本机回调，不使用个人账号。外部网络由 [FakeNetwork](tests/support/fakenetwork.h) 拦截。安装 Tesseract 和英文语言包后可测试合成截图识别。`UNDERLINED_PREVIEW=1 make test` 在原生构建目录输出桌面首页、移动仪表盘、设置、翻译历史、译文和词典预览。桌面首页预览使用合成数据，包含空状态、最近一次翻译和小窗口布局。

[术语表性能基准](tests/core/bench_glossary.cpp) 仅链接核心层，按需构建，不参与常规测试。Linux Release 构建下可运行以下命令，参数为词条数，默认 10,000。首次建索引单独计时，其余各项预热一次后取九次中位数。重建计时不含 SQLite 读取和界面更新。

```sh
cmake --build build/linux-x64 --target bench_glossary
build/linux-x64/tests/bench_glossary 10000
build/linux-x64/tests/bench_glossary 50000
```

使用 Qt 6.6 及以上版本时，`test_ui` 另行加载 Android QML，通过模拟输入测试结果页与设置页的返回流程、横屏编辑和框选手势。原生选区菜单回归需要在 Android 上从其他应用的可选择文本控件长按触发，分别验证冷启动、热启动和返回。单独使用 `adb shell am start` 无法覆盖文本控件请求返回结果的场景。

真实模型测试默认跳过。运行 `UNDERLINED_TEST_MODEL=en_zh-Hans make test` 会把指定模型下载到临时目录，重建请求工厂并拦截网络，验证本机翻译、取消和复用，结束后删除临时文件。如已有对应版本的模型，可同时指定 `UNDERLINED_TEST_MODEL_DIR` 为包含 `model` 和词表文件的目录，测试会复制这些文件并跳过下载。

可选的 [KDE 集成测试](tests/desktop/test_kde.cpp) 需要 Xvfb、kwin_wayland、dbus-run-session、gdbus、xcb-xtest 开发包和 Qt Widgets。执行 `make test CMAKE_ARGS=-DUNDERLINED_KDE_TESTS=ON` 在隔离的 KWin、D-Bus 和用户配置中验证两个快捷键、改键同步、原生拖选、取消、剪贴板隔离、结果窗拖动和点击外部关闭。用 `make test CMAKE_ARGS=-DUNDERLINED_KDE_TESTS=OFF` 恢复常规测试。

实际服务兼容性、桌面门户授权、不同应用的辅助功能实现和多屏缩放仍需在目标环境中验证。
