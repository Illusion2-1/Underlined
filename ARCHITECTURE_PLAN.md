# Underlined 架构优化方案

评估基线为 `13b2604`，对比上次拆分 Controller 的 `9d41fbe`。前三阶段已落地，第四阶段仍为建议。当前实现见[模块与扩展](ARCHITECTURE.md)。

**设置输入和保存流程已统一，下一阶段建议先统一桌面和移动端的结果表示。** 保留现有 Core 分层、服务注册方式和 Qt 信号机制。每次只替换一个边界，保持用户操作、服务请求、计费统计和已有数据兼容。

| 顺序 | 预期收益 | 主要回归风险 | 可以停下来的位置 |
| --- | --- | --- | --- |
| 一、术语表 | 降低大表查询和后台定译对交互的影响 | 词形冲突、旧索引和排序 | 已完成索引复用、按输入扫描与通知拆分 |
| 二、多轮推理 | 新增策略时只改对应阶段 | 提示词、历史回放、轮次与计费 | 已拆分校验、收词、草稿与提示词，显式调度各阶段 |
| 三、设置 | 降低增加配置项或入口的成本 | 凭据覆盖、草稿丢失、保存副作用顺序 | 已统一局部修改和提交顺序，拆分表单与各自的草稿 |
| 四、结果与平台 | 两端共享交互语义，减少跨平台编译依赖 | 取消时序、窗口焦点、外部输入 | 先完成两端结果模型迁移，再单独调整平台依赖 |

## 最近九次提交改变了什么

从词形匹配和术语表导入，到 Android、翻译策略、流式进度、动画、首次向导和 DeepL 容错，共涉及 112 个文件。按 `src` 下 C++、头文件、QML 和 `packaging/android` 下 Java 统计，产品代码净增 4,079 行，其中 `src/ui` 净增 2,299 行，约占 56%。同期 `core/ports` 只增加 9 行、删除 5 行。现有接口承接了多数扩展，优先处理多处共享同一状态的代码。

| 观察点 | 变化 | 对下一次功能开发的影响 |
| --- | --- | --- |
| [Controller](src/ui/controller.h) | 头文件被改动 6 次，桌面端可调用方法从 31 增至 37 | 首次向导、术语导入和平台操作仍共用一个入口 |
| [Preferences](src/ui/qml/Preferences.qml) | 487 → 700 行，向导也会创建该表单 | 新字段需要考虑预设、草稿、密钥加载、快捷切换和持久化 |
| [InferenceRun](src/services/inference/inferencerun.cpp) | 169 → 420 行，9 次提交中改动 5 次 | 新工具会同时触及提示词、阶段选择、校验、草稿历史和预览 |
| [UI 测试](tests/ui/test_ui.cpp)与[术语测试](tests/services/test_glossary.cpp) | 分别为 1,720 和 1,103 行，改动 7 次和 6 次 | 领域规则、存储事务、协议和窗口交互共用大测试文件，回归失败难以定位 |

统计使用 `git diff --numstat 9d41fbe..13b2604` 和逐提交文件清单。行数和变更频率用于定位调查范围，验收看行为、性能和依赖关系。

## 一、缩短划词到发出请求的时间（已完成）

### 重构前的调用链

[Session::lookup](src/core/application/session.cpp) 在创建请求前同步匹配术语。[GlossarySnapshot](src/core/domain/glossary.cpp) 每次构建词形索引，再遍历所有词形搜索原文。收词、选取下一个定译词、挑选参考词和 [QML 词条转换](src/ui/uimodels.cpp) 也分别建索引。

写入成功后 [GlossaryService::afterWrite](src/core/application/glossaryservice.cpp) 会重新加载活动语言。后台定译开始、失败等状态变化也会触发同一个 `changed`。桌面端 [GlossaryPanel](src/ui/qml/GlossaryPanel.qml) 常驻并绑定整个 `controller.glossary`，因此仅改变定译状态也会触发整表转换和列表筛选。

### 重构前的本地测量

Linux x86_64，Ryzen 7 5700G，Qt 6.11.2，Release。通过 `SqliteGlossary` 在临时库创建单语言表，词条为 `unit <序号> sensor`，译法为“传感器”。原文以 `unit 0 sensors ` 开头，用重复的 `sample article. ` 补到指定 UTF-16 长度。每项预热 1 次，取随后 9 次的中位数，单位为毫秒。

| 词条数 | 读取活动表 | 构建词形索引 | 匹配 200 字符 | 匹配 8,000 字符 | 预建索引后匹配 8,000 字符 | 转成 QML 所需列表 |
| ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 1,000 | 0.9 | 0.8 | 1.1 | 4.1 | 3.4 | 1.3 |
| 10,000 | 12.8 | 11.2 | 16.3 | 48.1 | 36.6 | 24.9 |
| 50,000 | 52.8 | 101.5 | 107.6 | 261.3 | 184.9 | 116.6 |

各列为独立测量。现有匹配和列表转换均含建索引成本，不可直接相加。预建列在临时对照程序中复用同一快照的索引，保留原搜索循环。列表列只测 `UiModels::glossary`，不含 QML 筛选、布局和绘制。合成数据共享前缀且命中较少，实际耗时随词形分布、文本和设备变化。**复用索引后长文本仍有明显的扫描成本。**

### 第一阶段验收结果

| 步骤 | 已完成的改动 | 验证 |
| --- | --- | --- |
| 1A | 独立的[术语规则测试](tests/core/test_terminology.cpp)和[手动基准](tests/core/bench_glossary.cpp) | 固定样例覆盖冲突、所有格、Unicode 边界、重叠和参考词优先级。固定种子的随机输入与逐词搜索对照 |
| 1B | 快照统一维护词条和词形索引，保存行号 | 查询、收词、选取定译任务、参考词和 UI 共用同一版本。验证复制、换语言、导入、写回与加载失败 |
| 1C | 分离快照通知和状态通知 | [glossaryStatusKeepsFilteredRows](tests/ui/test_ui.cpp) 验证开始、失败、重试时列表刷新零次，成功写回刷新一次 |
| 1D | 按原文位置、首字符与候选长度查词，复用单词边界判断 | 同机 1 万词、8,000 字符的各组热查询中位数均低于 16 ms。另在临时程序中对比 `13b2604` 与新实现，9,000 组输入的命中范围、原文、词头、译法和参考词输出一致 |

以下为同机 Release 对照，单位为毫秒。基准只测内存中一次 `lookup`，旧实现每次建索引，新实现在快照加载时建一次。前四组沿用相同前缀的词条，最后一组分散首字母和长度，原文为重复的英文字母表。每次输入均为 8,000 个 UTF-16 单元。

| 输入 | 1 万词原实现 | 1 万词新实现 | 5 万词原实现 | 5 万词新实现 |
| --- | ---: | ---: | ---: | ---: |
| 稀疏命中 | 45.07 | 0.016 | 238.41 | 0.016 |
| 无命中 | 61.23 | 0.067 | 278.35 | 0.049 |
| 密集命中 | 85.08 | 0.036 | 354.83 | 0.040 |
| 多语言混排 | 67.75 | 0.039 | 331.76 | 0.045 |
| 首字母和长度分散，无命中 | 17.85 | 2.016 | 86.21 | 1.905 |

**成本与后续取舍**　新实现 1 万和 5 万词首次建索引分别耗时 12.6 和 61.2 ms，修改译法后重建分别为 11.4 和 58.5 ms。同一套基准用 `/usr/bin/time` 测得进程峰值内存分别约为 16.1 和 35.3 MiB，较原实现增加约 1.2 和 5.9 MiB。峰值包含样本和 Qt 运行时。

临时 SQLite 测试中，读取活动表并建索引分别耗时 20.5 和 114.6 ms，单次完整 UI 列表转换分别为 6.1 和 36.3 ms。写入后的整表重载仍在界面线程。若大表连续写入成为主要瓶颈，优先测量增量更新与界面端的实际绘制开销，再决定是否引入 `QAbstractListModel` 或异步加载。当前保留原事务和顺序，热查询已达标。

## 二、让推理阶段决定工具行为（已完成）

重构前，普通 `write_translation` 可以结束请求，循环检查时同一工具只创建草稿。`confirm-uuid` 可能提交，也可能返回修改提示。工具本身无法决定是否追加历史，旧实现还需要将本轮的 `appendReply` 和下一轮计划中的 `toolOutput` 配对读取。

### 拆分结果

[InferenceRun](src/services/inference/inferencerun.cpp) 保留 `plan()` 和 `advance()` 入口，按收词、分步、写入、审稿阶段选择工具、并行许可和预览方式。单独查词典和后台定译保持直接输出。[ToolSet](src/services/inference/tools/tool.h) 继续统一工具声明和调用校验。

- [GlossaryDiscovery](src/services/inference/discovery.cpp) 筛选候选，返回译文约束、暂存语境与工具回复。仅有效译文携带语境回到会话，入库前仍由 `GlossaryService::record` 校验。
- [TranslationConstraints](src/services/inference/translationconstraints.cpp) 统一校验固定译法、专名保留次数和文字脚本。[DraftHistory](src/services/inference/drafthistory.cpp) 管理每次请求内的草稿版本、父子关系、确认和轮数。[Prompts](src/services/inference/prompts.cpp) 以纯函数构造输入和提示词。
- [本轮结果](src/services/inference/outcome.h) 中的 `ToolReply` 携带回复对象，`Correction` 只触发纠正。[Codec](src/services/inference/openai/codec.cpp) 负责命名空间、`call_id`、历史和图片编码。[Stream](src/services/inference/openai/stream.cpp) 继续负责 HTTP、超时、取消和用量。摘要降级留在协议层，用户重试与缺项补查留在 `Session`。

### 行为对照

以 `fd64cc0` 为基线，在 Linux 上用临时测试程序对照两条认证路径。动态 UUID 按首次出现顺序映射。

- 用 [FakeNetwork](tests/support/fakenetwork.h) 回放每条路径的 21 个场景，共 138 轮。请求体（含提示词、工具顺序和历史）、预览、结果、错误与用量一致，覆盖图片多轮、摘要降级、仅返回词典、取消与轮次上限。
- 在 `Codec` 层组合任务、目标语言、收词策略、原文容忍度、术语表、图片、分步和审稿开关。3,456 组输入共生成 6,576 轮请求，请求体、预览模式和结束结果一致。其中 48 组触发缺失译法错误，48 组触发审稿上限，其余返回成功。
- [推理测试](tests/services/test_inference.cpp) 和 [Responses 测试](tests/services/test_responses.cpp) 保留关键断言，覆盖普通纠正最多一次、分步最多 4 次、第 12 轮仍可确认有效稿、草稿分支、历史复用及图片保留。[DeepL 回归测试](tests/services/test_glossary.cpp) 验证标记损坏时仍在本地恢复。

SSE 分帧仍由 `Stream` 处理。后续若独立拆分，可用任意分片边界测试 UTF-8、多行 data 和终止事件。

## 三、让设置草稿与保存流程各有一个负责人（已完成）

### 输入与提交

普通表单、首次向导和移动端快捷选择共用 [SettingsPatch](src/ui/settingspatch.h)。字段缺省时保留旧值，显式传入空地址或默认推理强度可清除覆盖值。`false` 也是有效修改。密钥、移除列表与是否保存单独交给 [Credentials](src/ui/credentials.cpp)，不会进入普通修改或只读界面模型。

[Presets](src/ui/presets.cpp) 在转换前检查字段白名单和类型，再按服务能力、语言目录和模型清单做严格校验。已有设置仍兼容旧索引和旧词典开关。[构建期校验](cmake/ValidatePresets.cmake) 继续在打包之前拦截非法字段、错误类型及包含凭据、查询或片段的地址。

[SettingsFlow](src/ui/settingsflow.cpp) 接手候选校验、延迟读密钥后的重新校验、写凭据和提交。[UserSettings](src/ui/settings.cpp) 通过只读接口提供当前配置和语言目录，并负责向导完成判断与跳过标记。写密钥失败保留会话与原配置。凭据就绪后依次关闭会话、按需卸载模型和清除配额、应用设置、准备账号、切换语言、重配术语服务。普通设置仍先通知界面，再同步文件并报告结果，同步失败不回滚已生效的配置。

### 表单与验证

[常驻设置页](src/ui/qml/Preferences.qml) 和[向导](src/ui/qml/Setup.qml) 各自创建 [SettingsDraft](src/ui/qml/SettingsDraft.qml)，只有发起保存的表单处理提交结果。[服务选择](src/ui/qml/ServiceSelection.qml)、[凭据与地址](src/ui/qml/CredentialSettings.qml)和[翻译策略](src/ui/qml/TranslationSettings.qml) 分别提供本区块的值。表单一次性组装提交内容，仅读取当前服务的密钥与地址。地址确认绑定到当前目的地，修改地址后需要重新确认。

- [设置测试](tests/ui/test_settings.cpp) 将同一批合法与非法 JSON 交给 CMake 和运行时解析器，并验证局部修改和普通配置同步失败的通知顺序。
- [界面测试](tests/ui/test_ui.cpp) 覆盖离线转在线、仅本次使用、移除密钥、密钥写失败、桌面及移动端草稿隔离、未保存时收到链接和快捷切换。
- 以 `427eb2b` 为基线，Linux 临时对照程序回放 17,920 组设置修改和 13,300 条导入链接。候选设置、校验错误、链接是否被接受以及解析结果一致。离屏渲染对比覆盖设置页、首次向导、导入、翻译策略和快捷键面板。

## 四、统一两端结果表示，收窄平台依赖

[Session](src/core/application/session.h) 已经产出 `Presentation`，但 Controller 将它拆为 9 个位置参数，[桌面](src/ui/qml/Result.qml)与[移动端](src/ui/qml/Mobile.qml)再分别组装为对象。两端还通过比较本地化的 `status.done` 判断能否复制。流式进度和动画两次提交都需要修改这条链路。

1. 由会话提供明确的等待、预览、完成和失败状态。UI 只转换一次结果，两个窗口共用同一个只读模型。先保留现有信号作为兼容入口，迁移完消费者再移除。文案只负责显示。保持只有完整结果可复制，动画未结束时也能复制全文。
2. 保留 `Session` 对取消序号、缓存、补查和重试的所有权。把桌面热键、选区与窗口定位从 Controller 移至桌面组件。移动端单独整理外部输入、图片预览、设置覆盖与返回动作，区分 Java 图片编号、Qt 请求序号和页面状态。
3. [CredentialStore](src/desktop/credentialstore.h) 同时被 Android 和桌面使用。把读写接口移到公共端口，平台实现保留系统凭据的创建逻辑，继续在 [main](src/app/main.cpp) 注入。等共享 UI 不再引用桌面类型后，再移除 `underlined_ui` 对平台库的公开链接。

**验收**　同一组事件在两端产生一致的复制、重试、切换和进度状态。覆盖过期 OCR、快速切换、重新框选、返回来源应用、关闭设置保留会话与保存设置结束会话。桌面模拟测试不能替代 Android 冷热启动与原生选区、Wayland 拖动等平台验证。

## 扩展服务时再处理的边界

- [ChatGPT 请求适配器](src/services/inference/chatgpt/responses.cpp) 从 `client->state()["models"]` 读取用于界面展示的列表，判断定译模型是否可用。下次调整模型选择时，将判断收回 [Client](src/services/inference/chatgpt/client.cpp)，用类型明确的方法返回模型或错误。保留默认模型回退与显式指定无效模型时报错的区别。
- [ApiCatalog](src/core/ports/apicatalog.h) 允许不同服务各自携带账号或离线模型管理器，但 Controller 遍历目录后只保留一个账号指针和一个离线管理器。现有内置组合可以满足这个假设。接入第二个同类实现前，按活动视图和服务 ID 获取管理器，并测试切换时旧账号信号、下载进度与配额的归属。
- [Lookup](src/core/domain/types.h) 用文本、可选定译信息和 JPEG 的组合表示输入，[ApiFactory](src/services/apifactory.cpp) 负责拒绝非法组合。若继续增加输入类型，再改成互斥的文本、图片和后台定译输入，保留工厂对服务能力的二次检查。

## 交付与回退

- 下一步从第四阶段的共享结果表示开始，平台依赖单独调整。每次提交都应能独立构建和回退。
- 测试随对应模块迁移。词形规则仅链接 `underlined_core`，工具和阶段测试仅链接 `underlined_inference`。SQLite、DeepL、Responses 和 UI 各保留对应集成测试。沿用现有测试辅助对象，避免先做一次全仓测试搬迁。
- 保留 `ApiCatalog` 按视图和 ID 注册、`Lookup::wantsBoth` 统一判断、`Requester` 销毁即取消的约定。当前不引入通用插件框架，不改数据库版本和配置格式。
- 原始 Linux Release 基线有 12 组 CTest，第一阶段扩展为 13 组，第三阶段新增设置测试后共 14 组，连续三轮通过，`all_qmllint` 通过。Windows x64 和 Android arm64 的应用目标编译、链接通过。真实离线模型用例跳过，未运行 KDE 可选集成测试、真机或在线服务。后续每次提交应在同一环境回放相应场景，平台改动另做目标环境验证。

```sh
cmake --build build/linux-x64 -j6
ctest --test-dir build/linux-x64 --output-on-failure --no-tests=error
cmake --build build/linux-x64 --target all_qmllint -j6
```
