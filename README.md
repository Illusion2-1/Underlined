# Underlined

Underlined 是用 Qt Quick / QML 和 C++17 编写的划词翻译工具，支持 Windows、Linux、macOS 和 [Android](#android)。桌面端使用热键和覆盖窗口，Android 端使用系统选区菜单、分享、相册和相机。

## 使用

### 首次配置

首次启动时选择翻译模式，再核对服务、目标语言、模型和其他选项。API 密钥由你填写，已配置的密钥可留空保留。使用 ChatGPT 需自行登录，离线模型需手动下载。点「保存设置」（Android 点「完成」）后生效，之后随时可以在设置中修改。

「返回」会放弃本次草稿并重新选择模式。「跳过」保留当前设置，以后启动时直接进入首页。已保存翻译服务的用户升级后不会重复进入向导。分发方可以[定制模式列表](#分发时定制首次向导)。

### 配置链接

打开 `underlined://import` 链接，或在「设置 → 导入配置链接」中粘贴并预览。导入随时可用，直接进入可编辑的详情页。核对后保存，取消会丢弃草稿。登录账号和下载模型是单独的操作。

```text
underlined://import?translationId=deepl-free&dictionaryId=free-dictionary&language=JA
underlined://import?translationId=openai-responses&dictionaryId=openai-responses&baseUrl=https%3A%2F%2Fgateway.example%2Fv1&model=gpt-4.1-mini&language=ZH-HANS
underlined://import?translationId=bergamot&offlineModel=en_zh-Hans
```

每个链接都要指定 `translationId`。其他参数见[配置字段](#配置字段)，省略时沿用本机设置。用 UTF-8 百分号编码参数值，例如 `ocr=eng%2Bchi_sim`。布尔值用 `true` 或 `false`。链接最长 8192 个字符，重复、未知或不适用于所选服务的参数会使整条链接失效。

**请勿在链接中放密钥或登录令牌**，包括模型名称和地址路径。网址可能进入浏览器历史和命令行。修改基础地址时，需核对完整地址并勾选「我信任此地址」。该地址将收到对应的密钥和提交的内容。

### Android

安装 [Android 调试包](#构建-android) 后，可随时点右上角齿轮修改服务，再点右上角的 ✓ 保存。在线服务需要密钥或登录账号。想完全在本机翻译，可以选择 Bergamot，下载对应方向的模型。

- **切换服务和语言**。首页和图片预览页顶部可直接选择服务、目标语言或离线方向。已配置的选项立即生效。需要登录、填写密钥或下载模型时会打开对应设置。长按图标可查看名称，点首页的问号可查看使用帮助。
- **查看译文**。点铅笔编辑原文。在线文字翻译和 OCR 结果可在「译文」与「词典」之间切换。点复制图标复制当前内容。进入设置后直接返回会保留结果，放弃未保存的修改需要确认。保存新设置后回到输入或框选页，由你决定是否重新提交。

- **划词**。在其他应用中长按选中文字，点「翻译 · Underlined」。它可能在「⋮」里。若应用自定义了选区菜单，改用「分享 → Underlined」，也可以在首页粘贴文字。选区和分享的文字会自动翻译，单次上限为 8000 个 UTF-16 代码单元。
- **截图**。用系统快捷方式截屏，在截图预览中点「分享 → Underlined」。也可以在首页点「相册与截图」选择以前的截图。无需常驻悬浮窗、无障碍服务或录屏权限。
- **拍照**。点「拍照」，在系统相机中确认照片。应用用私有缓存接收照片，读完或取消后删除临时文件。
- **框选**。图片打开后先预览，可向任意方向拖动框选。拖动选区内部可移动，拖动四角可调整大小。点右上角的复位箭头恢复全图。确认范围后再选翻译方式。图片结果页按返回键可重新框选，保留原来的选区。从外部唤起时，点「返回原应用」退出当前会话，原文保持不变。

| 方式 | 图片如何处理 | 可用服务 |
| --- | --- | --- |
| 本机 OCR | 使用内置 [ML Kit](https://developers.google.com/ml-kit/vision/text-recognition/v2/android) 识别所选区域，只把文字交给翻译服务。在线模式可以切换词典 | 全部，含 DeepL 和 Bergamot |
| 图片直传 | 将所选区域重新编码为 JPEG，发送给当前翻译服务。直接请求译文，跳过 OCR、词典和术语匹配 | OpenAI Responses 和 ChatGPT，所选模型需支持图片输入和函数调用 |

图片解码时长边最多保留 2560 像素。**点「图片直传」时，未框选就会发送整张图**，自定义服务地址同样会收到图片。若模型只接收文字，点「重新框选」改用本机 OCR。选择 OCR 时不会自动切换为图片直传。Android OCR 支持拉丁文字、中文、日文和韩文，在设置中选择对应识别语言。

Android 版使用单窗口触控界面，包含翻译和服务设置，暂未提供桌面仪表盘、用量图表和术语表管理页面。保存的 API 密钥使用 Android Keystore 中的密钥加密。ChatGPT 登录信息单独保存在应用私有目录中。

### 桌面端

1. 在设置中选翻译服务。使用[离线翻译](#离线翻译)时，选择方向并手动下载模型。使用在线服务时，选择目标语言和词典，按服务要求填写密钥或[使用 ChatGPT 登录](#使用-chatgpt-登录)。点击「保存设置」生效。默认使用 OpenAI Responses 和简体中文。翻译和词典都用 OpenAI Responses 时共用一份密钥、模型和地址。
2. 保持程序运行，在目标应用中按热键，以仪表盘和「设置 → 快捷键」显示的实际按键为准。也可以点击仪表盘的划词方式，程序会先最小化主窗口。
3. 直接划词时，在原应用中按住左键选中文字，以原应用高亮为准。原生划词等待下一次选区，15 秒后自动取消，再按一次划词热键也可取消。截图模式下框选区域，Esc 或右键取消。松开后在终点右下方显示结果，靠近屏幕边缘时会向左或上方避让。
4. 按住结果窗顶部的标题或空白处可以移动小窗。拖动任一边缘或角落可调整大小，本次运行中再次划词会沿用这个尺寸。双击边缘或角落可恢复默认宽度，让高度随内容变化。
5. 在线模式下，右键查看完整释义，再右键返回译文。长内容可以滚动，点击「复制」复制当前内容。遇到网络错误、超时或服务暂时不可用时，点击右上角的 ↻ 即可用原文重试。
6. 按 Esc 或点击 × 关闭结果。默认点击窗外会保留结果。要让小窗在失去焦点时自动关闭，请在「设置」左下方勾选「点击小窗外部时自动关闭」并保存。关闭小窗或再次划词会取消未完成的请求。

| 模式 | Windows / Linux | macOS | 选取方式 |
| --- | --- | --- | --- |
| 直接划词 | Ctrl + Alt + Z | Control + Option + Z | 像平常复制前一样选中文字，支持反向和跨行拖动 |
| 截图 OCR | Ctrl + Alt + X | Control + Option + X | 用矩形框住一段文字，适合图片、视频、扫描件 |

### 翻译推理强度与流式预览

将翻译服务设为「OpenAI Responses」（自带 API 密钥）或「ChatGPT」后，可在模型下方选择「翻译推理强度」，再点击「保存设置」。两项服务分别保存档位。「模型默认」让服务自行决定，其他[推理强度](https://developers.openai.com/api/docs/guides/reasoning)的支持情况因模型而异。强度越高，翻译可能越慢，用量也可能越高。翻译与词典合并请求时共用这个档位，单独查词时不指定强度。

桌面小窗和 Android 结果页用灰色小字显示工具名、请求轮次和模型返回的推理摘要标题。即使模型只调用工具，也能看到进度。摘要取决于服务和模型支持情况。服务明确拒绝摘要参数时，本次查询会去掉该参数重试一次。

译文先逐字显示为浅灰色，随后深色字从下方轻轻浮现并对齐。一次收到较多文字时会自动加快出字。追加和修订都保留当前阅读位置。单独选择「全部译成目标语言」时，译文通过校验后才显示。开启循环检查时可提前阅读草稿，工具和摘要提示会一直保留到确认。取消、失败或重新划词会清空进度和草稿。

### 大模型翻译策略

在「设置」中选择 OpenAI Responses 或 ChatGPT，即可调整以下选项。两项服务共用这些设置，修改后点击「保存设置」。

**大模型收词策略**只在启用术语表时生效。三种策略都会沿用已有译法，为命中的待定词补充语境。切换策略不会清理旧词条或重置语境计数。

| 策略 | 允许新增的词条 |
| --- | --- |
| Reader | 不新增，适合先积累已有待定词的语境 |
| Translator（默认） | 仅限模型有把握、可能再次出现的人名、地名、机构名等专名 |
| Innovator | 也会主动收录专业术语、缩写和不确定的表达 |

**译文中的原文**单独控制哪些词可以保留原文。即使一个词仍在积累语境，模型也能先按当前句意翻译它。

- **全部译成目标语言**。名字也要翻译或音译。中文译文的文字只允许汉字，可使用数字、标点等符号。
- **仅允许保留待定专名（默认）**。只有本次识别为专名且尚未定译的术语表词条可以原样出现。未启用术语表时没有例外。
- **不检查**。跳过原文检查，仍要求沿用固定译法。需要始终保留某个外文缩写时，可选此档并把缩写本身填入译法。

前两档遇到含外文的固定译法时，要求模型为本次译文另作翻译，术语表保持原样。程序按文字系统检查译文，无法可靠识别同一文字系统内的照抄，例如英文混入法文。专名由模型根据当前上下文识别。

**多轮工具**默认关闭，可以分别开启。每轮都会向所选服务重新发送原始输入（可能包含截图）和本次工具调用历史，包括分步记录和已写入的草稿，会增加耗时和用量。分步记录和草稿只在本次查询的内存中保留。

- **翻译前分步推理**。模型在翻译前用 `sequential_thinking` 记录简短的歧义判断或用词约束，带入下一轮，最多 4 轮。它与服务的「翻译推理强度」独立。
- **译后循环检查并确认**。首稿边写边显示。模型检查或回看版本时，屏幕上保留当前稿。每次编辑返回完整修订稿后，只对改动部分重播动画。模型也可以确认旧版本。只有通过校验并确认后才开放复制、计入翻译次数并提交语境。从首份草稿到确认共限 12 轮，超限后可重试。此时词典改为切换视图时按需请求。

### 术语表

在「术语表」里点击「新建术语表」或「新建」，填写名称和全局描述，点击「创建并启用」。描述可以写作品背景、专业领域、人物关系和命名偏好。每次只启用一本，可用下拉框切换或停用。默认停用。词条按翻译目标语言分开，离线模式按所选模型的目标语言显示。

- **人工编辑**。点击「添加词条」，或点击已有词条查看语境并修改译法。译法留空表示待定，填入原词可以指定保留原文。改名或把已定词改回待定会清空该词旧语境。删除词条会同时删除摘要，删除整本术语表会移除其中所有语言的数据。
- **自动收词**。使用 OpenAI Responses 或 ChatGPT 时，翻译模型先查询术语，再根据查询结果翻译。新增词条和保留原文的规则见[大模型翻译策略](#大模型翻译策略)。只有翻译成功后才会新增语境。对同一个词，重复划选相同文本只算一条语境。
- **英文词形**。常见单复数、部分不规则复数和所有格共用词条。例如先遇到 `crystals`，再遇到 `crystal`，两次语境都记入同一条。定译后每次出现都使用固定译法。同一选区里的多次出现只算一条语境。匹配区分大小写，词形规则不能覆盖所有英语变形。
- **旧表和例外**。已有的单复数词条都保留。优先使用人工译法，两个自动译法冲突时沿用创建较早的词条。列表的「沿用」提示会显示译法来自哪里。若两种写法含义不同，可为它们分别填写人工译法。
- **自动定译**。默认每个词收集到 3 条语境后，后台结合摘要、全局描述和少量相关的已定词确定译法，下次翻译生效。点击「编辑」可设置 1–20 条的阈值。定译失败时保留待定词和语境，可以点击「定译达标词条」重试。
- **定译模型和推理强度**。点击「编辑」可为当前服务选择模型和「定译推理强度」，各本术语表和各服务分别保存。模型留空时沿用当前翻译模型。推理强度独立于划词翻译，初始为「模型默认」。仅支持推理强度的服务显示该选项。
- **其他翻译服务**。DeepL Free / Pro 用 XML 标记保护命中词，在本机为能识别的标记填入译法。标记丢失或损坏时，无法定位的部分直接显示 DeepL 返回的译文，不会因为缺少固定译法报错或重试。Bergamot 在本机分段翻译术语前后的文字，跨术语的语序可能受影响。这些服务只使用已有词条，待定词保留原文。匹配区分大小写，同一位置优先使用最长词。单独查词典不参与收词。

例如，给科幻小说建表后，首次遇到 `Eos`，译文可显示「Eos 驶入港口」。当多条语境表明它是一艘船，描述要求船名意译，定译模型可以给出「曙光号」。你也可以直接将它改为「黎明号」，后续翻译沿用该译法。

**数据与用量**。启用后，词条、描述、语境摘要及用于去重的原文指纹保存在配置目录的 `glossaries.sqlite`。摘要可能包含原文片段。模型翻译会把描述与本次命中词一起交给当前翻译服务，定译时会发送待定词、描述、关联摘要和最多 8 个相关已定词的原词及译法。自定义地址同样会收到这些数据。启用术语表的文本翻译多一次模型查询，每个达标词另有一次定译请求。未开启循环检查时，遗漏指定译法或违反原文限制会自动纠正一次。停用后不会再发送术语表信息。

#### 导入和导出术语表

- 选择一本术语表，点击「导出」，将当前表保存为 UTF-8 JSON 文件。文件包含名称、全局描述、定译阈值和**所有目标语言**的词条，包括待定词、人工译法和模型译法。搜索和「仅待定」筛选不会限制导出范围。
- 点击「导入」选择文件，预览各语言的词条数，可修改名称、描述和阈值。点击「导入并启用」后会新建一本表。同名时自动建议添加 `(2)` 等后缀，已有表保留。可以用[示例术语表](examples/glossary.json)试用。
- 语境摘要、原文指纹、模型、推理强度和凭据都留在本机。导入的待定词从零开始积累语境。分享前请检查全局描述和词条中是否包含私密内容。

文件大小上限为 16 MiB。手动编辑时，`language` 表示翻译目标语言，同一语言下的 `source` 必须唯一。将 `translation` 留空并将 `automatic` 设为 `false` 表示待定。格式错误或写入失败时，原有术语表保持不变。

### 使用 ChatGPT 登录

1. 在「设置」中将翻译服务或右键词典设为「ChatGPT」。如希望两项都走 ChatGPT，请分别选择。原有的「OpenAI Responses」仍使用 API 密钥。
2. 点击「使用 ChatGPT 继续」，在系统浏览器里选择账号和工作区，授权 Underlined 使用 ChatGPT 套餐。登录期间程序只在本机 `127.0.0.1` 的临时端口接收回调。完成后回到设置页。
3. 选择账号可用的推理模型，点击「保存设置」切换服务。登录、退出、切换账号及选择 ChatGPT 模型会立即生效。每个账号和工作区独立保存模型选择。首次默认使用列表第一项。

此功能按 OpenAI 的 [Sign in with ChatGPT 本地应用指南](https://developers.openai.com/siwc/token-sharing-open-source) 接入。符合条件的请求会消耗 ChatGPT 套餐额度或点数，能否使用取决于账号、工作区与授权。仅登录但未授权套餐时，可点击「授权使用 ChatGPT 套餐」。不会自动改用 API 密钥。服务地址固定为 OpenAI 官方地址，忽略自定义基础地址。混用服务时，密钥和地址输入框只属于相应的其他服务。

- 在账号下拉框选择已有注册可重新登录，使用「添加账号或工作区」连接另一个账号。切换前会验证返回的账号。退出登录会尝试撤销远程会话并清除该账号在本机的令牌，保留账号注册信息以便下次登录。
- 通过「管理用量」打开 [ChatGPT 用量设置](https://chatgpt.com/settings/usage)。达到套餐或应用上限后，程序暂停该账号的推理。额度恢复后，在设置页刷新模型列表。
- OAuth 登录信息单独保存在配置目录的 `chatgpt.json`。Linux 和 macOS 使用仅文件所有者可读写的权限，Windows 通过当前用户的 DPAPI 加密。请勿分享此文件。API 密钥管理器的开关只控制 API 密钥。

### 离线翻译

1. 打开「设置」，将翻译服务选为「Bergamot / Marian · 离线」。
2. 选择翻译方向，例如「英语 → 简体中文」，检查模型大小后点击「下载模型」。只有这一步会从 Mozilla 下载模型，可随时取消。反向翻译需要单独下载。
3. 显示「已安装」后点击「保存设置」。现在可以断网划词，重启应用后仍能使用。下载和移除立即生效，服务和方向在保存后切换。

支持英语与简体中文、繁体中文、日语、韩语、法语、德语之间的双向翻译，每个方向约 37–55 MB。请按原文语言选择方向。模型由应用进程内的 CPU 引擎按需加载，退出时释放。无需 API 密钥或另行启动翻译服务。离线模式下不调用联网词典，模型缺失或损坏时会提示处理，不会转发原文到在线服务。

### 本机文件

设置页的离线模型面板会显示实际目录。普通偏好和每日用量保存在系统用户配置目录下的 `.Underlined/settings.ini`，模型放在同级的 `models/bergamot/` 中。Linux 默认目录为 `~/.config/.Underlined/`，遵循 `XDG_CONFIG_HOME`。首次创建配置时会导入旧版的已知偏好和用量，保留旧配置。API 密钥不写入该目录。

### 用量和配额

- 「本机用量」按本地日期汇总最近 30 天的数据。选择近 7 天或近 30 天，点击任一指标切换趋势图，悬停查看当天的数值。只在本地保留每日合计，不记录原文、译文、截图和词典内容。
- 离线翻译计入请求次数和成功翻译的原文字符数，网络流量为零。手动下载模型的流量不计入查询统计。
- 流量按查询的请求体和响应体字节数计算，包含失败请求，不含 HTTP 头、加密传输开销和手动配额查询。请求次数不含取消和缓存命中。一次请求同时产生两份结果时，翻译和词典各计一次。原文字符按成功翻译的 Unicode 码点统计，Token 只累计服务报告的用量，未报告时显示「—」。
- 「服务配额」中，[OpenAI 速率限额](https://developers.openai.com/api/docs/guides/rate-limits)来自最近一次响应头，显示当时请求和 Token 的已用量与上限，无法据此查询账户余额。使用 DeepL 时，点击「刷新」可通过 [DeepL 用量接口](https://developers.deepl.com/api-reference/usage-and-quota/check-usage-and-limits)查询当前账期的账户字符用量、上限和服务返回的密钥配额。翻译和词典分别用 DeepL、OpenAI 时，可点击服务名切换。配额快照仅在本次运行中保留。

### API 密钥

默认勾选「使用系统密钥管理器」，保存时将新填入的密钥写入 Windows 凭据管理器、macOS 钥匙串或 Linux Secret Service。Linux 需要已启用 Secret Service 的桌面密钥环（如 GNOME Keyring 或支持该接口的 KWallet）以及 [`secret-tool`](https://manpages.debian.org/testing/libsecret-tools/secret-tool.1.en.html)（Fedora 的 `libsecret`，Debian / Ubuntu 的 `libsecret-tools`）。

- 密钥留空会保留现有值。点击「移除密钥」再保存即可清除应用保管的密钥。DeepL Free 和 Pro 共用一份密钥。
- 取消勾选后，新输入的密钥只在本次运行生效，已保存的密钥保持原样。在线服务优先使用系统保存的值，缺失时读取 `OPENAI_API_KEY` 或 `DEEPL_AUTH_KEY`。程序不会自动保存环境变量中的密钥。以离线模式启动时跳过系统密钥管理器，直到在设置中选用在线服务。
- 启动时无法读取密钥管理器，设置页会提示新密钥仅本次有效。解锁或安装相关组件后请重启。保存过程中写入失败会保留输入并提示重试。语言、模型、地址等普通偏好仍保存在本机设置中。

### 快捷键与选区

- **KDE Plasma** 下，打开「设置 → 快捷键 → 打开 KDE 快捷键设置」，或在系统设置的「快捷键」里搜索 `Underlined`。修改「直接划词」和「截图识别」后在 KDE 点击「应用」，程序同步新绑定。已配置或手动清空的快捷键会保留。若有冲突，直接在此处重新分配。
- **其他 Linux 桌面及沙盒安装** 使用桌面门户，首次可能需要授权。配置按钮需要门户支持 `ConfigureShortcuts`。**Windows 和 macOS** 当前使用表中的固定组合键。
- **Linux 原生选区** 只在本次划词等待期间响应新的 PRIMARY 文本选区，不读取原有选区和普通剪贴板。请在按下热键后再选中要翻译的文字。原应用如果不提供 PRIMARY，可能只看到高亮而没有翻译，请改用截图识别。
- **兼容模式** 在 Linux 缺少原生选区支持时使用辅助功能接口，蓝色区域仅提示拖动的两个端点。请在同一可访问控件内从首字拖至末字，按 Esc 或右键取消。

### 界面语言与服务地址

在「设置 → 界面语言」中选择简体中文（默认）或 English，保存后立即切换。界面语言、目标语言和 OCR 语言包分别保存。切换界面语言不会改变翻译和识别使用的语言。

在设置页选中 OpenAI Responses 或 DeepL 后，在右侧「基础地址」中填写兼容服务的 API 根地址，可包含代理路径和版本号。程序自动追加最后一段接口名。清空对应输入框并保存即可恢复默认地址。

| 服务 | 默认基础地址 | 自动追加 |
| --- | --- | --- |
| OpenAI Responses（翻译和词典共用） | `https://api.openai.com/v1` | `/responses` |
| DeepL Free | `https://api-free.deepl.com/v2` | `/translate`，手动刷新配额时用 `/usage` |
| DeepL Pro | `https://api.deepl.com/v2` | `/translate`，手动刷新配额时用 `/usage` |

例如填入 `https://gateway.example/openai/v1` 后，请求发往 `https://gateway.example/openai/v1/responses`。请使用 HTTPS，本机 `localhost`、`127.0.0.1` 和 `[::1]` 也支持 HTTP。地址不能包含账号密码、查询参数或片段。地址会保存在本机，请勿在路径中填写密钥。

**仅配置可信服务。** 自定义地址会收到提交的文本或图片和对应的 API 密钥，包括通过环境变量提供的密钥。DeepL Free 和 Pro 共用密钥，地址分别保存。修改地址后仍需支持原服务的认证方式和接口协议。

### 服务和数据范围

- 在线翻译支持 [ChatGPT 登录](#使用-chatgpt-登录)、[OpenAI Responses](https://developers.openai.com/api/docs/guides/migrate-to-responses) 和 [DeepL Free / Pro](https://developers.deepl.com/api-reference/translate/request-translation)。OpenAI 请求设置 `store: false`，请求不会自动跟随重定向。
- 词典可选 ChatGPT、OpenAI Responses 多语言释义或 [Free Dictionary](https://dictionaryapi.dev/) 英英释义。后者无需密钥，只接受单个英文单词。使用 DeepL 且没有 OpenAI 密钥时，可选择 ChatGPT 登录或英英词典。
- OpenAI 模型需要支持 [Responses 函数调用](https://developers.openai.com/api/docs/guides/function-calling)。译文和词典都选同一推理服务且关闭循环检查时，首次文本查询会请求两份结果。模型通过 `write_translation` 写入译文，通过 `write_dictionary` 写入结构化释义。生成词典会增加输出量，可能增加耗时和费用。若只收到一份有效结果，程序会在需要另一份时单独请求。
- 使用不同服务时，松开后只把选区文本发给翻译服务，首次切换词典时再发给所选词典服务。当前选区的成功结果在内存中复用，关闭或重新划词即清空。程序不保存完整的选区和结果历史，不模拟复制快捷键。启用术语表后保留的数据见[术语表](#术语表)。
- 桌面端截图交由本地 Tesseract 识别，程序不上传图片。Wayland 通过桌面门户请求截图，门户可能产生本地文件或要求授权。使用前请确认选区不包含敏感内容。

### 排查问题

在「设置 → 系统设置 → 日志等级」选择 `debug`、`info`（默认）、`warn` 或 `error`。程序输出所选等级及以上的日志。点击选项会自动保存并立即生效，不会提交「服务与语言」里尚未保存的修改。

从终端启动时，Underlined 将应用日志写入标准输出（stdout），每行一个 UTF-8 JSON 对象。也可以用环境变量临时开启 `debug`。以下示例使用 Linux 构建产物。

```sh
UNDERLINED_LOG_LEVEL=debug ./build/linux-x64/Underlined | tee build/underlined.jsonl
```

`UNDERLINED_LOG_LEVEL` 支持上述四档，还可以用 `off` 临时关闭日志。有效的环境变量优先于已保存的设置，面板会提示本次运行实际使用的等级。未设置或值无效时使用保存的等级。程序本身不创建日志文件，示例中的 `tee` 会把输出保存到 `build/underlined.jsonl`。Qt 和系统组件的诊断仍使用各自的输出通道。

排查启动慢时，先看 `app.ready` 的 `elapsed_ms`。用 `debug` 启动后，可以比较 `app.initialized`、`services.initialized`、`desktop.initialized`、`app.qml_loading` 和 `app.ready` 的累计耗时。热键实际绑定结果见 `shortcuts.bindings`。

排查翻译失败时，查找 `lookup.failed`，按相同的 `pid` 和 `session` 追踪这次划词。每次请求都有独立的 `request` 编号，可以比较重试前后的 `reason`、`http_status`、`network_error` 和 `elapsed_ms`。即使 HTTP 状态为 200，也可能返回无法解析的 JSON（`invalid_json`）或缺少预期内容（`invalid_response`）。开到 `debug` 还能看到取词路径、缓存命中和视图切换。

排查模型长时间没有译文时，从 `lookup.started` 取出 `trace`，在同一进程内按 `trace` 筛选本次查询，再按 `turn` 区分网络请求。

- `network.started` 和 `network.finished` 记录请求方法、流量、首批数据等待时间 `first_byte_ms`、总耗时和结果。多轮翻译可通过 `outcome` 区分工具回传、纠正、摘要降级重试、成功、失败和取消。
- `tools.call_started` 表示流中出现工具调用，`tools.call` 记录最终响应中的调用。两者通过 `output_index` 区分并行工具。只返回完整响应的服务可能只有后一条记录。
- `debug` 还会记录 `network.first_byte`、`stream.summary_started` 和 `stream.preview_started`，便于定位首批数据、摘要和译文各自出现的时间。`stream.draft_updated` 标记循环检查中首稿和修订稿的保存时间与长度。

所有日志等级都不记录原文、译文、推理摘要、截图、工具参数内容、密钥、登录令牌或请求地址。只有本轮声明的工具名会写入日志，其余统一记为 `unknown`。

## 构建

### 分发时定制首次向导

默认模式来自 [presets.json](src/ui/presets.json)。通过 CMake 的 `UNDERLINED_SETUP_PRESETS` 指定自己的 JSON 数组，顺序就是展示顺序。同一服务可以配置多个模式，分别指定名称、用途、模型和服务地址。清单在构建时打包，用户无需携带 JSON 文件。使用空数组 `[]` 可关闭首次向导，配置链接仍可用。

```sh
cmake --preset linux-x64 -DUNDERLINED_SETUP_PRESETS="$PWD/examples/oem-presets.json"
cmake --build --preset linux-x64
make android CMAKE_ARGS="-DUNDERLINED_SETUP_PRESETS=$PWD/examples/oem-presets.json"
```

[OEM 示例](examples/oem-presets.json)里的 `gateway.example` 仅作演示，请换成自己的兼容服务。CMake 会缓存路径，配置时传 `-UUNDERLINED_SETUP_PRESETS` 可恢复默认清单。请勿将密钥写入清单。构建时检查字段名和类型，运行时按服务能力和语言目录筛选可用模式。

#### 配置字段

| 字段 | 用法 |
| --- | --- |
| `name`、`description` | 仅供编译时清单使用。省略时显示服务名和内置说明 |
| `translationId` | 必填，支持 `openai-responses`、`chatgpt`、`deepl-free`、`deepl-pro`、`bergamot` |
| `dictionaryId` | 在线模式可用 `openai-responses`、`chatgpt` 或 `free-dictionary` |
| `baseUrl`、`dictionaryBaseUrl` | [基础地址](#界面语言与服务地址)。仅用于可改地址的服务。词典地址需要指定词典，翻译和词典共用服务时只填一个地址。空字符串恢复默认 |
| `model`、`chatgptModel` | 分别指定 OpenAI 兼容 API 的模型 ID 和 ChatGPT 账号模型 ID。ChatGPT 仅能选用登录后实际可用的模型，未匹配时保留账号当前选择 |
| `reasoningEffort` | 大模型翻译支持 `default`、`none`、`minimal`、`low`、`medium`、`high`、`xhigh`、`max` |
| `glossaryStrategy`、`sourceTolerance` | 大模型翻译的收词策略（`reader`、`translator`、`innovator`）和原文处理（`strict`、`names`、`unchecked`） |
| `sequentialThinking`、`loopConfirm` | 布尔值，控制大模型分步推理和循环检查 |
| `language`、`ocr`、`uiLanguage` | 对应[语言目录](src/ui/i18n/languages.json)中的 `targets`、`ocr`、`ui` ID。仅在线模式使用 `language` |
| `offlineModel` | 仅限 Bergamot，按[模型清单](src/services/translation/bergamot/models.json)填写 `来源_目标`，如 `en_zh-Hans` |
| `closeOnClickOutside` | 布尔值，控制桌面小窗在失去焦点后自动关闭 |

### 系统协议关联

Android 安装包和 macOS 应用包已声明 `underlined` 协议。Linux 安装桌面入口后，可用 `xdg-mime default io.underlined.Underlined.desktop x-scheme-handler/underlined` 设置处理程序。Windows 分发时，将程序放在最终位置后运行 `./packaging/register-protocol.ps1 -Executable 'C:\Apps\Underlined\Underlined.exe'`，为当前用户注册协议。桌面端也支持直接传入带引号的完整链接，例如 `Underlined 'underlined://import?translationId=bergamot&offlineModel=en_zh-Hans'`。

### 构建 Android

预设沿用 Linux 主机的 `~/develop/qt-cross/REPORT.zh-CN.txt` 配置。使用 Qt 6.11.2 的 Android 和同版本主机套件、JDK 21、NDK 27.2.12479018、SDK 36 / Build Tools 36.0.0、CMake、Ninja 和 Conan 2。最低支持 Android 9（API 28）。首次构建还会获取固定版本的 [Android OpenSSL](https://doc.qt.io/qt-6/android-openssl-support.html) 和 Gradle 依赖。OCR 模型随 APK 安装，离线翻译模型在应用中按需下载。

```sh
make android          # arm64-v8a 手机
make android-x64      # x86_64 模拟器
source ~/develop/qt-cross/env.sh
adb devices
adb install -r build/android-arm64/android-build/Underlined.apk
# 使用模拟器时换成 build/android-x64/android-build/Underlined.apk
```

两个命令默认生成可安装的 Debug APK。Make 仅在构建命令内加载 `~/develop/qt-cross/env.sh`。也可以先手动加载环境，再执行 `cmake --preset android-arm64` 和 `cmake --build --preset android-arm64`。预设默认读取 `~/develop/qt-cross/toolchains/<预设名>.cmake`，可用 `-DCMAKE_TOOLCHAIN_FILE=...` 覆盖。模拟器如出现圆角控件绘制异常，可尝试用 `emulator -avd <名称> -gpu swangle` 启动。

#### 发布 Android APK

后续版本沿用首次发布的密钥对（别名 `underlined-release`）。仅在命令行传入密钥库和口令文件的路径，不要读取、打印或提交其内容。请分别安全备份这两个文件，清理 Git 忽略文件时保留 `.signing/`。

```sh
make android-release KEYSTORE=.signing/underlined-release.p12 \
    KS_PASS_FILE="$HOME/.config/underlined/android-release.pass" \
    CMAKE_ARGS="-DUNDERLINED_SETUP_PRESETS=$PWD/examples/oem-presets.json"
```

将示例清单换成本次发布的 JSON。省略 `CMAKE_ARGS` 时使用项目默认清单。发布命令在独立目录构建 arm64-v8a Release APK，使用 `apksigner` 签名并验证，核对首次发布的证书指纹和 APK 对齐后，将 APK 和 SHA-256 校验文件写入 `build/releases/`。密钥缺失或证书不匹配时会停止，不会生成新密钥。

### 构建桌面端

需要 CMake 3.21+、Ninja、Conan 2、Qt 6.5+ 和 C++17 编译器。Qt 组件包括 Gui、Concurrent、Network、Sql、Quick、Quick Controls 2，术语表运行时需要 Qt SQLite 驱动（QSQLITE）和 Qt Quick Dialogs 模块，原生测试另需 Qt Test。Linux 还需要 Qt DBus、pkg-config、AT-SPI 2 和 GObject 开发包。Wayland 原生选区需安装 wayland-client 1.20+ 和 wayland-scanner（Fedora 的 `wayland-devel`），X11 建议安装 XCB 开发包。运行截图模式需要在 PATH 中提供 `tesseract` 和相应语言包，默认 `eng+chi_sim`，可用 `tesseract --list-langs` 检查。

```sh
make                  # 编译本机 Release
make run              # 构建并启动
make test             # 无界面运行工作流与启动测试
make lint             # qmllint 静态检查
make linux windows    # 在 Linux 构建两个目标
make linux BUILD_TYPE=Debug
make clean            # 删除下表各预设的构建目录和其中的依赖缓存
```

| 构建主机 | 命令 | CMake 预设 | 产物 |
| --- | --- | --- | --- |
| Linux x86_64 | `make linux` | `linux-x64` | `build/linux-x64/Underlined` |
| Linux x86_64 | `make windows` | `windows-x64` | `build/windows-x64/Underlined.exe` |
| Windows x86_64 | `make windows` | `windows-x64-native` | `build/windows-x64-native/Underlined.exe` |
| macOS Apple Silicon | `make macos` | `macos-arm64` | `build/macos-arm64/Underlined.app` |

可在 Qt Creator 打开 `CMakeLists.txt`。没有 GNU Make 时，使用 `cmake --preset linux-x64` 和 `cmake --build --preset linux-x64`，替换成目标预设即可。

CMake 配置阶段自动执行 Conan 2 的 profile detect、install 和 CMakeDeps。首构需要访问 Conan Center 以获取 `tl-expected/1.2.0`。各目标使用独立的 `conan-home` 和 `deps`，GCC 16 的兼容设置不会改动用户的 Conan 配置。Qt 沿用已有 SDK，Tesseract 使用本机程序。

首次配置会从 GitHub 获取并校验 [Mbed TLS 3.6.8](https://github.com/Mbed-TLS/mbedtls/releases/tag/mbedtls-3.6.8)，静态链接其中的 mbedcrypto 以验证 OpenAI 身份令牌。首次配置还会从 GitHub 获取[固定版本的 Bergamot / Marian](https://github.com/mozilla/translations/tree/1de4a085d3a7afb625c51a60aabb5ad298e4059f/inference) 和 CPU 推理依赖的源码，校验后用 C 和 C++ 编译并静态链接到程序中。x86_64 目标需要 SSE4.1。构建和常规测试都不下载翻译模型。

## 平台说明

- **Linux** 在 KDE 下通过 [KGlobalAccel](https://api.kde.org/kglobalaccel.html) 注册全局快捷键。Wayland 下原生划词依赖 [ext-data-control-v1](https://wayland.app/protocols/ext-data-control-v1) 和 layer-shell。其他桌面使用 [GlobalShortcuts](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.GlobalShortcuts.html) 门户。Wayland 截图使用 [Screenshot](https://flatpak.github.io/xdg-desktop-portal/docs/doc-org.freedesktop.portal.Screenshot.html) 门户。若桌面要求已安装的应用标识，可执行 `cmake --install build/linux-x64 --prefix "$HOME/.local"` 安装程序和桌面入口，确保 `~/.local/bin` 位于 PATH 中。桌面未实现全局热键门户时可使用仪表盘按钮。
- **Windows** 本机交叉工具链为 `$HOME/develop/qt-cross/toolchains/windows-x64.cmake`。首次配置可用 `make windows CMAKE_ARGS="-DCMAKE_TOOLCHAIN_FILE=/path/to/windows-x64.cmake"` 覆盖，并核对 `conan/windows-x64` 中的 MinGW 版本。原生构建需在 x64 编译器环境中使用 ABI 匹配的 Qt。跨机器运行需另行部署 Qt DLL、QML 模块、插件、TLS 后端与编译器运行库。
- **macOS** 使用 Xcode 命令行工具和包含 arm64 的 Qt，可运行 `CMAKE_PREFIX_PATH="$HOME/Qt/6.11.2/macos" make macos`。直接取词与截图需要在系统设置中授予辅助功能、屏幕录制权限。应用包未签名或公证。

Windows 和 macOS 直接取词依赖目标应用公开的辅助功能选区接口。请在触发时的同一屏幕内操作，跨屏选取及混合缩放可能受限。读不到文字时可改用 OCR。单次选择限 8000 个 UTF-16 代码单元。

架构、扩展方式和测试范围见 [ARCHITECTURE.md](ARCHITECTURE.md)。
