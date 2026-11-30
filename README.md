# NG2vr

《忍者龙剑传 II》（2008 年 Xbox 360 版）的 Windows PC VR 项目。上游 `ng2recomp` 使用 ReXGlue 静态重编译 Xbox 360 游戏代码，并通过 Vulkan 渲染。NG2vr 在此基础上加入 OpenXR 双眼立体渲染、头显姿态追踪，以及随头部移动的 HUD 和菜单。

[上游 Ninja Gaiden II Recompiled](https://github.com/gamboozino/ng2recomp) · [NG2vr 下载](https://github.com/gjc9620/NG2vr/releases) · [English](#english)

## 兼容版本

| 项目 | 要求 |
| --- | --- |
| 桌面重编译版 | `ng2recomp v0.7.1` Windows x64，提交 `b6e92005e2a637920a675ee339d21f9ff69ee646` |
| 游戏 ROM／镜像 | 自备 Xbox 360《忍者龙剑传 II》World 版，Title ID `544307D5`，Media ID `69F555CB` |
| 游戏更新 | 对应该 World 版的 Title Update 3（`0.0.3.4`），更新包 `TU_1A461UL_000000G000000.00000000000O4`，也可提供从中提取的 `default.xexp` |
| PC 和头显 | Windows x64、x86-64-v3（含 AVX2）处理器、支持 Vulkan 1.3 的显卡驱动、已启用的 OpenXR 运行时 |

桌面安装器接受原盘镜像（`.iso`）、Games on Demand 数据包或已提取游戏中的 `default.xex`。Windows VR 补丁需要指定发行版的 `ng2-avx2.exe`，首次启动会验证其 SHA-256。请自备游戏和更新数据。

[上游 v0.7.1 Windows x64 ZIP](https://github.com/gamboozino/ng2recomp/releases/download/v0.7.1/NinjaGaiden2-windows-x64.zip) · [World 版 TU3 说明](https://github.com/gamboozino/ng2recomp/blob/v0.7.1/docs/title-update.md)

## 安装与启动

1. 解压上游 Windows x64 ZIP，运行 `ng2.exe`，按提示导入游戏和 World TU3，确认桌面版可以启动。
2. 连接头显，在头显软件中启用当前 OpenXR 运行时。
3. 下载 `NG2-VR-win64.zip`，把其中的 `NG2-VR` 文件夹解压到 `ng2.exe` 所在目录。
4. 双击 `NG2-VR\Play-VR.cmd`。首次启动会校验桌面程序并在本地生成 `ng2-vr.exe`。

在 `NG2-VR\VR-settings.ini` 的 `[VR]` 段中可调整每眼分辨率倍率 `render_scale`（默认 `1.0`，范围 `0.25`–`1.5`）和菜单水平张角 `menu_width_degrees`（默认 `48`，范围 `30`–`75` 度）。保存后重启生效。VR 存档和日志位于 `NG2-VR\userdata`。运行 `ng2.exe` 即可回到桌面版。

## 源码与构建

仓库提供 VR 源文件、针对固定上游版本和依赖的补丁、安装器源码和构建脚本。下载区的 `NG2-VR-source.zip` 对应同版 Windows 补丁。使用 Git 和 Python 3.9+ 准备源码树。

```shell
git clone https://github.com/gjc9620/NG2vr.git
git -c core.longpaths=true clone --branch v0.7.1 --depth 1 --recurse-submodules https://github.com/gamboozino/ng2recomp.git ng2-vr-src
py -3 NG2vr/source_kit.py apply ng2-vr-src
```

按上游说明准备 `game_files/default.xex` 和 `game_files/default.xexp`。从 x64 Visual Studio 开发者终端运行 `ng2-vr-src/packaging/windows/build-vr.ps1`，传入 `-FFmpegRoot` 和 `-OpenXRRoot`。[构建、测试与打包说明](SOURCE.txt)

## English

NG2vr adds OpenXR stereo rendering, headset tracking, and head-relative menus and HUD to the Windows build of Ninja Gaiden II Recompiled, the static recompilation of the 2008 Xbox 360 game. [Upstream project](https://github.com/gamboozino/ng2recomp)

Use ng2recomp v0.7.1 for Windows x64, your own Xbox 360 World copy (Title ID `544307D5`, Media ID `69F555CB`), and World Title Update 3 (`0.0.3.4`). Install the game and update with `ng2.exe`, connect your OpenXR headset, then extract `NG2-VR` from `NG2-VR-win64.zip` beside `ng2.exe` and run `NG2-VR\Play-VR.cmd`. The launcher verifies the stock `ng2-avx2.exe` before creating the local VR executable. The VR build requires Windows x64, an x86-64-v3 CPU with AVX2, and Vulkan 1.3 drivers. [Upstream v0.7.1 release](https://github.com/gamboozino/ng2recomp/releases/tag/v0.7.1)

[Download the Windows patch](https://github.com/gjc9620/NG2vr/releases) · [Setup and settings](README.txt) · [Build from source](SOURCE.txt)

## 许可与致谢 · License and credits

感谢 gamboozino 和 `ng2recomp` 贡献者提供静态重编译版，以及 ReXGlue SDK、XenosRecomp 和 plume 的贡献者。主体源码沿用 GPL-3.0-or-later，依赖保留各自的许可。原作版权与商标归权利人所有。

Credits go to gamboozino, the ng2recomp contributors, and the ReXGlue SDK, XenosRecomp, and plume contributors. The project code is GPL-3.0-or-later. Dependencies retain their own licenses. Ninja Gaiden is a trademark of Koei Tecmo.

[GPL 许可证](LICENSE) · [第三方许可](licenses/THIRD_PARTY.md)
