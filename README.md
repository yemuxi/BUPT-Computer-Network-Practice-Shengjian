<p align="center">
  <img src="docs/header.svg" width="100%" alt="BUPT 计算机网络实践｜声间通话 Shengjian · 基于 SIP/RTP 的局域网音视频客户端">
</p>

<p align="center">
  <a href="https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases/latest"><img alt="Release v1.0.0" src="https://img.shields.io/badge/Release-v1.0.0-087f70?logo=github"></a>
  <img alt="Windows x64" src="https://img.shields.io/badge/Windows-x64-1176bd">
  <img alt="C++17" src="https://img.shields.io/badge/C%2B%2B-17-2765a1?logo=cplusplus">
  <img alt="Qt 6.12.1" src="https://img.shields.io/badge/Qt-6.12.1-248347?logo=qt">
  <img alt="PJSIP 2.18" src="https://img.shields.io/badge/PJSIP-2.18-6751ac">
  <img alt="FFmpeg 7.1.1" src="https://img.shields.io/badge/FFmpeg-7.1.1-16804a?logo=ffmpeg">
  <a href="声间通话/tests/"><img alt="Python 3 回环测试" src="https://img.shields.io/badge/Python-3%20Tests-3977a6?logo=python"></a>
</p>

<p align="center">
  <a href="https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases/latest/download/Shengjian-Setup-x64.exe"><b>下载 Windows 安装版</b></a>　·　
  <a href="https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases/latest/download/Shengjian-Windows-x64.zip">免安装 ZIP</a>　·　
  <a href="#通话演示">通话演示</a>　·　
  <a href="#快速启动">快速启动</a>　·　
  <a href="#从源码构建">源码构建</a>
</p>

# BUPT 计算机网络实践｜声间通话

**声间通话**是北京邮电大学计算机网络实践课程的一款 Windows 局域网音视频客户端。两台电脑连入同一局域网，输入对方的 `IP:端口` 即可通话。有 FreeSWITCH 服务器时，也可以注册分机，直接拨号。

## 通话演示

**[打开交互演示文件](docs/demo.html)**，点击右上角的 **Download raw file** 下载，用浏览器打开。试试甲方呼叫、乙方接听，再切换静音和视频，观察两条媒体线路的变化。演示为离线模拟，不采集音视频。

<details>
<summary><b>① 点击展开 · 从拨号到接听，双方交换了什么？</b></summary>

| 方向 | SIP 消息 | 你在客户端看到的变化 |
| --- | --- | --- |
| 甲 → 乙 | `INVITE + SDP` | 甲方发起呼叫，提出音视频参数 |
| 乙 → 甲 | `180 Ringing` | 乙方响铃，甲方等待接听 |
| 乙 → 甲 | `200 OK + SDP` | 乙方接听，返回协商结果 |
| 甲 → 乙 | `ACK` | 确认接通，进入通话页面 |

</details>

<details>
<summary><b>② 点击展开 · 甲方静音后，还能听见乙方吗？</b></summary>

能。甲方静音只关闭本端麦克风的声音发送，乙方的语音仍能传入。甲方还可以继续发送摄像头画面。点击「恢复麦克风」即可重新说话。

</details>

<details>
<summary><b>③ 点击展开 · 取消呼叫和挂断有什么区别？</b></summary>

对方仍在响铃时，主叫发送 `CANCEL` 撤回呼叫。已经接通时，任一端发送 `BYE` 结束会话。可以在 Wireshark 中用 `sip` 过滤并对比两次操作。

</details>

## 下载与安装

| Windows x64 | 使用方法 |
| --- | --- |
| [下载安装版 EXE](https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases/latest/download/Shengjian-Setup-x64.exe) | 推荐。按中文向导选择路径，安装后从桌面启动。可在 Windows 设置的「已安装的应用」中卸载。 |
| [下载免安装 ZIP](https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases/latest/download/Shengjian-Windows-x64.zip) | 完整解压，保留所有子目录，双击 `Shengjian.exe`。请勿单独移动主程序。 |
| [浏览版本与源码](https://github.com/yemuxi/BUPT-Computer-Network-Practice-Shengjian/releases) | Source code 供开发者编译使用。 |

安装包未做代码签名。安装版会检查 VC++ x64 运行库，缺失或版本过低时会请求管理员权限安装。免安装版可手动运行随包的 `VC_redist.x64.exe`。

## 快速启动


1. 两台 Windows x64 电脑连接同一局域网，接好耳机和麦克风。两端分别按上表任选一种方式启动。直拨无需安装 Qt 或搭建服务器。
2. 在乙方窗口左侧找到「本机通话地址」。如果有多个网卡，点「选择网卡」，选两台电脑能互通的 Wi-Fi 或以太网地址。
3. 甲方在「对方地址或分机号」输入乙方显示的完整地址，例如 `192.168.1.23:5060`，点击「呼叫」。乙方点击「接听」。示例地址请换成乙方实际显示的值。
4. 双方轮流说话确认声音。甲方点击「静音」后仍应听得到乙方，再点「恢复麦克风」。
5. 需要视频时，双方分别点「选择摄像头」和「开启摄像头」。主画面显示对方，小窗显示自己。关闭摄像头后可继续语音通话。任一方点「挂断」即可结束。

**只有一台电脑时**，打开两个程序窗口，选择同一网卡，确认两边显示的端口不同。若有冲突，在待机时点「修改端口」，给其中一端设置空闲端口，例如 `5062`。用第一个窗口拨第二个窗口的完整地址，即可演示来电、接听、静音与挂断。建议佩戴耳机以免啸叫。

## 主要功能与网络原理

| 功能 | 客户端操作 | 可观察的网络行为 |
| --- | --- | --- |
| 局域网直拨 | 输入对方 IPv4 地址和 SIP 端口 | SIP INVITE 直接发往对端，接听后可观察 200 OK 和 ACK |
| 呼叫控制 | 振铃时取消或拒接，接通后挂断 | 观察取消请求、拒接响应或挂断时的 BYE |
| 双向语音 | 通话中静音、恢复麦克风 | 通过 SDP 协商媒体参数，RTP 承载音频 |
| 视频通话 | 本地预览、收看远端视频、独立开关摄像头 | 对照 SDP 中的 `m=video` 和对应的 RTP 流 |
| 分机互拨 | 注册、按号码拨号、注销 | 观察 REGISTER 认证过程和经服务器路由的 INVITE |

### 可选：通过 FreeSWITCH 拨分机

运行包只包含客户端。请先准备已配置分机和拨号路由的 FreeSWITCH 服务器。两端进入「分机账号设置」，填写相同的服务器地址及各自的分机号和密码，点击「注册分机」。双方显示「已注册」后，假设甲为 `1001`、乙为 `1002`，甲输入 `1002` 即可呼叫乙。视频能否接通还取决于服务器的媒体与编解码配置。

## 项目成员 · Contributors

| [<img src="https://avatars.githubusercontent.com/u/119296915?s=128" width="64" alt="yemuxi">](https://github.com/yemuxi) | [<img src="https://avatars.githubusercontent.com/u/116145520?s=128" width="64" alt="ZYP123678">](https://github.com/ZYP123678) |
| :---: | :---: |
| [@yemuxi](https://github.com/yemuxi) | [@ZYP123678](https://github.com/ZYP123678) |

两位成员共同参与了北京邮电大学计算机网络实践课程项目「声间通话」。

## 仓库内容

| 路径 | 内容 |
| --- | --- |
| [声间通话/](声间通话/) | 客户端源码、CMake 工程、构建与打包脚本 |
| [main.cpp](声间通话/main.cpp)、[window.cpp](声间通话/window.cpp) | 程序入口、拨号页、来电和通话界面 |
| [engine.cpp](声间通话/engine.cpp) | SIP 传输、注册、呼叫状态与音频控制 |
| [video.cpp](声间通话/video.cpp)、[videoview.cpp](声间通话/videoview.cpp) | 视频设备、图像转换、预览与远端画面绘制 |
| [tests/](声间通话/tests/) | 双客户端测试驱动及语音、视频、注册、端口和媒体延迟测试 |
| [pjproject-overlay/](pjproject-overlay/) | PJPROJECT 2.18 的视频构建配置、编解码适配文件与原许可文本 |
| [详细使用说明](声间通话/README.md) | 设备设置、分机配置、抓包观察和回归测试步骤 |

## 从源码构建

准备 Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载、Windows SDK、Visual Studio 自带的 CMake 工具（建议 3.24 以上）和 Qt 6 MSVC 2022 x64 套件。

1. 从 [PJPROJECT 上游仓库](https://github.com/pjsip/pjproject/archive/refs/tags/2.18.zip) 获取 **2.18** 源码，解压到仓库根目录的 `pjproject-2.18`。确认其下直接包含 `pjproject-vs14.sln`。
2. 在仓库根目录打开 PowerShell，执行以下命令。第一行将项目适配文件覆盖到刚解压的依赖副本。请将 Qt 路径改为本机安装位置。

```powershell
Copy-Item .\pjproject-overlay\* .\pjproject-2.18\ -Recurse -Force
$env:QT_MSVC_ROOT = 'D:\Qt\6.12.1\msvc2022_64'
Set-Location .\声间通话
.\build.cmd
```

首次构建需要联网。脚本下载并校验 FFmpeg 7.1.1 和 SDL2 2.32.10，编译 PJPROJECT 与客户端，再部署 Qt 依赖。构建成功后执行 `.\out-vs\Release\Shengjian.exe`。

Python 3 仅用于测试。安装后，可在「声间通话」目录下构建测试驱动，运行双客户端回环测试。

```powershell
.\build.cmd test
python .\tests\loopback.py .\out-vs\Release\phone_driver.exe
python .\tests\video_loopback.py .\out-vs\Release\phone_driver.exe
```

## 常见问题

- **提示缺少 MSVCP 或 VCRUNTIME**：安装完整运行包中的 `VC_redist.x64.exe` 后重试。若提示缺少 Qt 或 FFmpeg DLL，请重新完整解压，保留 `platforms` 等目录。
- **对方不响铃**：核对网卡和实际端口，跨电脑时不要使用 `127.0.0.1`。检查 Wi-Fi 客户端隔离及实验网络的防火墙规则。
- **接通后没有声音或画面**：检查默认录音与播放设备、桌面应用的麦克风和摄像头权限，以及摄像头是否被占用。SIP 信令与 RTP 媒体使用不同端口，可结合 SDP 排查媒体路径。

## 制作安装包

构建完成后在「声间通话」目录执行 `.\package.ps1` 生成 dist。使用 Inno Setup 6.7.3，在编译器 Languages 目录放入 [ChineseSimplified.isl](https://github.com/jrsoftware/issrc/blob/main/Files/Languages/ChineseSimplified.isl)，打开仓库根目录的 [Shengjian.iss](Shengjian.iss) 编译。发行 ZIP 在 dist 基础上附带 [第三方说明](THIRD_PARTY.md) 和 Qt-LGPL-3.0.txt。安装脚本中的运行库版本对应本版随附的 VC++ 14.50.35719。

<details>
<summary>项目标签 · 中文 / English</summary>

`北京邮电大学` `计算机网络实践` `局域网通信` `网络电话` `语音通话` `视频通话` `分机互拨` `音视频传输`

`bupt` `computer-network` `voip` `sip` `rtp` `pjsip` `qt6` `cpp` `video-call` `audio-call` `freeswitch` `windows`

</details>
