<h1 align="center">
  <img src=".github/assets/underlined.svg" width="100%" alt="Underlined 划词翻译示例。选中「Eos slipped into orbit.」，小窗显示「曙光号悄然入轨。」">
</h1>

<p align="center">
  <img src=".github/assets/stack.svg" width="472" alt="C++17 · Qt Quick 6.5+ · CMake 3.21+ · Conan 2">
</p>

<p align="center">
  <strong>Underlined</strong> 是一款划词翻译工具，支持截图识别、词典查询和离线翻译。<br>
  已在 <strong>Linux</strong> 和 <strong>Android</strong> 上验证
</p>

## 划词与截图

**Linux 和 Windows**　先按快捷键，再划词或框选。松开鼠标，译文就出现在选区旁。在线翻译时，点小窗底部的「译文」或「词典释义」切换视图，也可以右键点击小窗切换。按 <kbd>Esc</kbd> 关闭小窗。

| 默认快捷键 | 用法 |
| --- | --- |
| <kbd>Ctrl + Alt + Z</kbd> | 划选网页或文档中的文字 |
| <kbd>Ctrl + Alt + X</kbd> | 框选图片、视频字幕或扫描件中的文字，需安装 Tesseract 和对应语言包 |

Windows 优先直接读取选区。如果阅读器等应用没有提供选中文字，Underlined 会先备份剪贴板，再尝试在原窗口按 <kbd>Ctrl + C</kbd> 取词并恢复原内容。若剪贴板含有无法备份的格式或备份超过 32 MiB，程序会保留原内容并提示原因。遇到这种情况或原应用禁止复制时，可改用截图识别。开启剪贴板历史记录时，选中文字可能留在历史中。

关闭桌面主窗口后，翻译小窗、快捷键和后台任务仍可使用。从系统托盘或 macOS 菜单栏选择「显示主窗口」即可返回，选择「退出」才会结束程序。没有可用托盘时，关闭按钮会把主窗口最小化，退出入口在主窗口顶部。

在桌面端「翻译」首页，点源语言或目标语言的名称即可搜索，选好后立即保存。离线翻译时，若缺少对应模型，会转到设置页供你下载。窗口够宽时，语言名旁会显示最近一次翻译，点击可打开翻译历史。将鼠标悬停在「本机用量」的柱条上可查看当天明细。

**Android**　长按选中文字，点「翻译 · Underlined」，也可以把文字或截图分享给应用。拍照或从相册选图后，可框选区域，用本机 OCR 提取文字，或直接把选区发给支持图片的模型。

点输入页顶部的图表图标打开仪表盘，查看近 7 天或 30 天的流量、请求、翻译、词典、原文字符和 Token 用量。点折线图可查看当天明细，下滑可查看当前服务提供的配额信息。

## 整理划来的文字

在「设置 → 文本预处理」中，每行写一条规则，按从上到下的顺序执行。可以粘贴一段文字在本机预览，不会发起翻译。保存后从下一次取词生效。清空脚本并保存，就恢复为只去掉首尾空白。

例如从英文 PDF 划词时，行尾可能有断开的单词，段落中间也可能多出换行。点「填入示例」即可试用：

```text
dehyphenate
join
squeeze
```

- `dehyphenate` 把 `inter-` 和下一行的 `national` 接成 `international`。只处理字母后、下一行以小写字母开头的断词。原文含有需要保留的连字符时可省略。
- `join` 用一个空格连接同一段内的各行。中文、日文可改用 `join-tight`，拼接时不加空格。两者都会去掉每行首尾空白，并在段落间保留一个空行。
- `squeeze` 把行内的连续空格、制表符等压成一个空格，不合并换行。
- `replace "原文", "新文"` 按字面替换全部匹配，区分大小写，不使用正则表达式。用 `\n` 表示换行，`\t` 表示制表符，`\"` 表示双引号，`\\` 表示反斜杠。例如 `replace "\n", ""` 会删除所有换行，包括段落之间的空行。

空行和以 `#` 开头的注释行会被忽略。启用规则后会先统一换行符。脚本最多 4096 个字符、64 条规则。划词、Android 文本输入和本机 OCR 共用这些规则，直接翻译图片不受影响。预处理结果为空或替换规则造成异常膨胀时不会发送请求。普通文本不再设统一的字符数上限。

## 选择翻译服务

在设置中分别选择源语言和目标语言，Android 也可以直接点输入页或图片页顶部的语言名。两个列表都支持用中文、英文、拼音或语言代码模糊搜索。在线服务默认自动检测源语言；离线翻译需指定源语言，另一端会优先保留当前选择，没有对应模型时才会调整。

- **ChatGPT / OpenAI Responses**　登录 ChatGPT 或填写 API 密钥，支持流式预览和译后自动校对。
- **Gemini API (AI Studio)**　在设置中填写 [Google AI Studio 密钥](https://aistudio.google.com/apikey)，也可以设置环境变量 `GEMINI_API_KEY`。默认模型为 `gemini-flash-latest`，可改填支持函数调用的模型 ID。翻译和词典都选 Gemini 时可一次查询两种结果；与 OpenAI 混用时分别保存模型和密钥。
- **DeepL**　使用 DeepL API Free 或 Pro 密钥，可搭配 Free Dictionary 查询英文单词的释义。
- **Bergamot**　下载模型后即可离线翻译，无需密钥。支持英语与中文、日语、韩语、法语、德语互译。

设置会从当前服务获取可选模型，并显示接口提供的输入、输出或共享上下文上限。填入新密钥后也可以点「刷新」预览模型列表。部分接口只返回模型名称，未提供的上限不会用猜测值补齐。自定义网关未列出所需模型时，仍可填写模型 ID。

长译文可以分多轮写入。每次只追加已完成的片段，完整译文通过校验后才记入历史。分段会增加请求次数，原文、工具调用和已写入的译文仍需满足服务的上下文限制。

## 修正历史译文

在历史记录中打开一条翻译，点「编辑与评分」修改原文、译文或打 1–5 星，再点「保存」。再次点选当前星级可清除评分。编辑历史或术语表不会关闭当前翻译小窗。

模型检索默认关闭。开启后，1–2 星记录仍可在本机查看，但不会送往翻译、向量或重排服务。相同语言方向和原文只保留一个检索候选，优先采用人工修订和高分译法。检索预览可查看候选片段和评分。

## 让译名前后一致

在术语表中导入[「星海航行」示例术语表](examples/glossary.json)，将目标语言设为简体中文，再翻译下面这句话。

> Eos sent one last signal.

换了句子，飞船名 `Eos` 依然是封面里的「曙光号」。

你可以为每本书或每个项目单独建一份术语表。暂时拿不准的词可以留空，让 ChatGPT、OpenAI Responses 或 Gemini 根据多次划词积累的语境自动确定译法。

在「编辑术语表」里，用「全局描述」介绍作品背景，用「翻译规则」写整篇译文要遵循的约定，例如「把英制单位统一换算为公制」「时间使用 24 小时制」。可以分行填写。启用这份术语表后，即使没有命中词条，大模型翻译文本时也会参考这些规则。规则随术语表导入导出。

遇到多义词，保留主要译法，在「适用语境」里写明它指什么。其他用法也需要统一时，点「添加义项」。比如 `bank` 主要译作“银行”，指河流边缘时译作“河岸”。大模型会逐处辨义，同一句里的两次 `bank` 可以选不同的译法。没有合适义项时可按上下文自由翻译，不会改写词条。DeepL 和离线翻译只用主要译法。

升级会保留已有译法和语境，不需要重新导入。未写适用语境的已定词，大模型可参考该词的一条旧摘要。若编辑副本缺少语境，可在「编辑术语表 → 补充缺失的语境」选择原表并保存。只补当前语言下原词或词形匹配、主要译法相同且还没有语境的已定词，不覆盖已有内容。导出包含义项，不包含历史语境摘要。

在 Android 输入页点书本图标新建、切换或导入术语表。启用后，点「+」手动添加词条，或在翻译结果页点书本图标收词，确认原词和译法后保存。「设置 → 高级」可调整大模型收词策略和译文中的原文保留规则。

<details>
<summary>开发与构建</summary>

Linux 构建需要 C++17 编译器、Qt 6.5+（含 Widgets 和 SVG 图像插件）、CMake 3.21+、Ninja、Conan 2、pkg-config 及 AT-SPI 2 和 GObject 开发包。用 `make run` 启动应用，`make test` 运行测试。参见[构建预设](CMakePresets.json)和[架构说明](ARCHITECTURE.md)。

桌面端默认构建 Release，调试发布版问题时可用 `make BUILD_TYPE=RelWithDebInfo` 保留符号。Android 的 `make android` 和 `make android-x64` 默认构建 Debug 包，评估体积请使用同一 ABI 的 Release 包。

Windows 下在 PowerShell 或 cmd 中运行 `.\Underlined.exe`，终端会持续显示日志，直到应用退出。要跟踪划词过程，可在「设置 → 系统设置」将日志等级调为 `debug`。也可以在当前 PowerShell 会话中开启调试日志，同时将输出保存到文件。

```powershell
$env:UNDERLINED_LOG_LEVEL = 'debug'
.\Underlined.exe | Tee-Object -FilePath .\underlined.log
```

Android Release APK 压缩原生库和 DEX，减少下载体积。系统会在安装时解压原生库，因此安装后占用的空间可能增加。在 Qt Android 构建环境中运行 `bash tests/android-release.sh <APK 路径>`，可检查压缩方式、Qt 启动清单、必要插件、四种离线 OCR 模型和 ML Kit 反射入口，并检测多余的桌面模块和调试插件。

### 版本与发布

只修改根目录的 [VERSION](VERSION)，格式为 `主版本.次版本.修订号`，不加 `v` 或前导零。CMake 自动将版本传给 Qt、启动日志、HTTP User-Agent、Windows 文件属性、macOS 应用包和 Android `versionName`。Android `versionCode` 为 `主版本 × 1000000 + 次版本 × 1000 + 修订号`，主版本上限为 2099，其余两段上限为 999，不接受 `0.0.0`。

[GitHub Actions](.github/workflows/build.yml) 使用 Qt 6.11.2 构建 Linux x64、Windows x64 和 Android arm64-v8a。

- 分支推送和 PR：运行桌面测试、QML 检查、打包后启动测试和 Android Release APK 检查。首次加入 `VERSION` 只建立基线。
- 手动运行 `CI`：额外上传两个桌面归档和未签名 APK，不使用正式签名密钥，不创建标签或 Release。
- 默认分支升版：使用仓库 Secrets `BUILD_CERTIFICATE_BASE64`（PKCS#12 文件的 Base64）和 `P12_PASSWORD` 签名 APK，校验 `underlined-release` 证书指纹。全部平台通过后，从本次提交创建同名版本标签并发布三个安装包和 `SHA256SUMS`。降版会报错，不覆盖已发布的版本。

</details>

## Credits & Acknowledgements

感谢 [Firefox Translations](https://github.com/mozilla/translations)、[Bergamot](https://github.com/browsermt/bergamot-translator) 和 [Marian](https://github.com/marian-nmt/marian) 的贡献者为离线翻译提供模型和引擎。文字识别则得益于 [Tesseract](https://github.com/tesseract-ocr/tesseract)（Linux）和 [Google ML Kit](https://developers.google.com/ml-kit/vision/text-recognition/v2/android)（Android）。

## License

Underlined 的原创代码采用 [MIT License](LICENSE)。第三方代码、模型和服务遵循各自的条款，详见[致谢与许可说明](CREDITS.md)。

<!-- markdownlint-configure-file {"MD033":{"allowed_elements":["h1","p","img","strong","br","kbd","details","summary"]}} -->
