<p align="center">
  <img src=".github/assets/underlined.svg" width="100%" alt="Underlined 划词翻译示例。选中「Eos slipped into orbit.」，小窗显示「曙光号悄然入轨。」">
</p>

<p align="center">
  <img src=".github/assets/stack.svg" width="472" alt="C++17 · Qt Quick 6.5+ · CMake 3.21+ · Conan 2">
</p>

<p align="center">
  <strong>Underlined</strong> 是一款划词翻译工具，支持截图识别、词典查询和离线翻译。<br>
  已在 <strong>Linux</strong> 和 <strong>Android</strong> 上验证
</p>

## 划词与截图

**Linux**　先按快捷键，再划词或框选。松开鼠标，译文就出现在选区旁。在线翻译时，右键点击小窗可查看释义和例句。

| 默认快捷键 | 用法 |
| --- | --- |
| <kbd>Ctrl + Alt + Z</kbd> | 划选网页或文档中的文字 |
| <kbd>Ctrl + Alt + X</kbd> | 框选图片、视频字幕或扫描件中的文字，需安装 Tesseract 和对应语言包 |

**Android**　长按选中文字，点「翻译 · Underlined」，也可以把文字或截图分享给应用。拍照或从相册选图后，可框选区域，用本机 OCR 提取文字，或直接把选区发给支持图片的模型。

## 选择翻译服务

- **ChatGPT / OpenAI Responses**　登录 ChatGPT 或填写 API 密钥，支持流式预览和译后自动校对。
- **DeepL**　使用 DeepL API Free 或 Pro 密钥，可搭配 Free Dictionary 查询英文单词的释义。
- **Bergamot**　下载模型后即可离线翻译，无需密钥。支持英语与中文、日语、韩语、法语、德语互译。

## 让译名前后一致

在 Linux 上导入[「星海航行」示例术语表](examples/glossary.json)，将目标语言设为简体中文，再划选下面这句话。

> Eos sent one last signal.

换了句子，飞船名 `Eos` 依然是封面里的「曙光号」。

你可以为每本书或每个项目单独建一份术语表。暂时拿不准的词可以留空，让 ChatGPT 或 OpenAI Responses 根据多次划词积累的语境自动确定译法。

<details>
<summary>开发与构建</summary>

Linux 构建需要 C++17 编译器、Qt 6.5+、CMake 3.21+、Ninja、Conan 2、pkg-config 及 AT-SPI 2 和 GObject 开发包。用 `make run` 启动应用，`make test` 运行测试。参见[构建预设](CMakePresets.json)和[架构说明](ARCHITECTURE.md)。

</details>
