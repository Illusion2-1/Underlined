# 致谢与许可说明

感谢以下项目的作者、维护者和贡献者。Underlined 的原创代码采用 [MIT 许可](LICENSE)。下列第三方文件、依赖、模型和服务保留各自的许可或使用条款。

## 仓库中的第三方文件

- **Qt Android 模板**　[build.gradle](packaging/android/build.gradle) 和 [AndroidManifest.xml](packaging/android/AndroidManifest.xml) 基于 The Qt Company Ltd. 的 Android 模板修改，加入了文字识别、系统分享和配置链接等支持。根据 [Qt 6.11.2 的许可声明](https://github.com/qt/qtbase/blob/v6.11.2/src/android/REUSE.toml)，这两份文件采用 [LGPL-3.0-only](LICENSES/LGPL-3.0-only.txt)。LGPLv3 引用的 [GPLv3 正文](LICENSES/GPL-3.0-only.txt)一并保留。
- **Wayland 协议**　[ext-data-control-v1](src/desktop/linux/protocols/ext-data-control-v1.xml) 由 Simon Ser、Ivan Molodetskikh 和 Neal Gompa 编写，[wlr-layer-shell-unstable-v1](src/desktop/linux/protocols/wlr-layer-shell-unstable-v1.xml) 由 Drew DeVault 编写。两份 XML 均保留原始版权和许可声明，来源与本地修改见[协议说明](src/desktop/linux/protocols/README.md)。

## 翻译与文字识别

| 功能 | 项目与来源 |
| --- | --- |
| 离线翻译 | [Firefox Translations](https://github.com/mozilla/translations) 的推理代码基于 [Bergamot](https://github.com/browsermt/bergamot-translator) 和 [Marian](https://github.com/marian-nmt/marian)。当前版本的上游许可为 [MPL-2.0](https://github.com/mozilla/translations/blob/1de4a085d3a7afb625c51a60aabb5ad298e4059f/LICENSE)，其中 [Marian 分支](https://github.com/mozilla/translations/blob/1de4a085d3a7afb625c51a60aabb5ad298e4059f/inference/marian-fork/LICENSE.md)采用 MIT 许可。 |
| 离线模型 | 仓库只包含[模型清单](src/services/translation/bergamot/models.json)。选定翻译方向后，用户可从 Mozilla 下载对应的模型。 |
| 本机 OCR | Linux 调用 [Tesseract](https://github.com/tesseract-ocr/tesseract)。Android 集成 [ML Kit Text Recognition](https://developers.google.com/ml-kit/vision/text-recognition/v2/android)，适用 [Google ML Kit 条款](https://developers.google.com/ml-kit/terms)。 |
| 在线翻译与查词 | [OpenAI](https://developers.openai.com/api/docs/guides/text)、[Gemini API](https://ai.google.dev/gemini-api/docs)、[DeepL](https://developers.deepl.com/) 和 [Free Dictionary API](https://dictionaryapi.dev/)。 |
| 翻译前的分步记录 | 工具设计参考了 [MCP Sequential Thinking](https://github.com/modelcontextprotocol/servers/tree/main/src/sequentialthinking)。 |

## 应用与运行库

- [Qt Quick](https://doc.qt.io/qt-6/qtquick-index.html) 用于桌面和移动界面，[SQLite](https://www.sqlite.org/) 存储术语与语境，[tl::expected](https://github.com/TartanLlama/expected) 用于传递结果和错误。
- [Mbed TLS](https://github.com/Mbed-TLS/mbedtls) 的 `mbedcrypto` 用于验证登录令牌，提供 [Apache-2.0 或 GPL-2.0-or-later](https://github.com/Mbed-TLS/mbedtls/blob/mbedtls-3.6.8/LICENSE) 两种许可选项。Android 使用 [KDAB 的 Android OpenSSL](https://github.com/KDAB/android_openssl) 为 Qt 提供 OpenSSL 库。
- 离线引擎还使用 SentencePiece、ssplit、PCRE2，以及按目标平台选用的 intgemm、ONNX.js、Eigen、ruy、cpuinfo 和 simd_utils。[离线引擎构建脚本](cmake/bergamot/CMakeLists.txt)列出了上游仓库、固定版本和本地修改。

## 分发安装包

安装包所含的组件因平台而异。分发时请核对随包提供的版权声明、许可正文和源码获取方式。

- **Qt**　按 [LGPLv3 分发 Qt](https://www.qt.io/development/open-source-lgpl-obligations) 时，需说明应用使用了 Qt，附上 LGPLv3 和 GPLv3 正文，提供所用 Qt 版本的对应源码或有效的书面提供承诺，并允许用户替换 Qt 库。
- **离线引擎**　分发包含 [MPL-2.0 代码](https://www.mozilla.org/en-US/MPL/2.0/FAQ/)的二进制文件时，需告知用户如何取得这部分代码的对应源码，包括对受许可文件的修改。
