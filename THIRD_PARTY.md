# 声间通话的第三方组件

运行包中的库保留各自的许可。以下链接提供源码与构建资料。

- [PJPROJECT 2.18](https://github.com/pjsip/pjproject/tree/2.18) 为 SIP 与媒体协议栈。项目对视频编译选项和 FFmpeg 编解码适配做了调整，见仓库 pjproject-overlay 及 PJPROJECT-COPYING.txt。
- [Qt 6.12.1](https://download.qt.io/archive/qt/6.12/6.12.1/submodules/) 提供窗口、网络、SVG 与平台插件，动态加载。见 Qt-LGPL-3.0.txt 和随包的 GPL 第三版文本。可替换为 ABI 兼容的 Qt 动态库。
- [FFmpeg 7.1.1](https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz) 使用 [GyanD shared 构建](https://github.com/GyanD/codexffmpeg/releases/tag/7.1.1)，见 FFmpeg-LICENSE.txt。
- [SDL 2.32.10](https://github.com/libsdl-org/SDL/tree/release-2.32.10) 用于图像处理，见 SDL-LICENSE.txt。
- Microsoft Visual C++ Redistributable x64 使用微软提供的安装程序与许可。
