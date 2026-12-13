OpenXR test build for ng2recomp v0.7.1 / Windows x64. 120 Hz target. Performance varies by scene and headset.
Extract into an empty folder. Rename the extracted NG2-VR folder to NG2-VR-120, place it beside the stock ng2-avx2.exe, and start Play-VR.cmd inside that folder.
For Discord parts, put all three parts in an empty folder, extract NG2-VR-Installer.zip there and run Join-VR.cmd. Use a new folder to keep your old saves separate.

Ninja Gaiden II VR • Windows x64

安装
1. 需要支持 x86-64-v3（含 AVX2）的处理器。先运行现有重编译版，确认它能读取你的游戏和 World Title Update 3。
2. 用头显软件设置当前 OpenXR 运行时，启动头显并连接这台电脑。
3. 把 ZIP 中的 NG2-VR 文件夹解压到 ng2.exe 所在目录。双击 NG2-VR\Play-VR.cmd。
   首次启动将在本地校验原版程序并生成 ng2-vr.exe。需要该目录有可写空间。

首次启动会在 Play-VR.cmd 旁创建 VR-settings.ini。用记事本打开它，在 [VR] 下修改 render_scale，
保存后重启游戏。首次启动前也可以将 VR-settings.default.ini 复制为 VR-settings.ini 再修改。
  render_scale = 1.0   使用 OpenXR 运行时给当前头显建议的每眼宽度和高度（默认）。
  render_scale = 0.5   将每眼宽和高各减半。例如建议 2400×2400 时使用 1200×1200，像素数为四分之一。
可填 0.25 至 1.5 的小数，使用英文小数点。超过运行时或显卡尺寸上限时会使用允许的尺寸。
Start 和 Select / Back 打开的物品栏与暂停菜单共用 [VR] 段下的 menu_width_degrees。
它表示整个菜单的水平张角，默认 48 度，
范围 30 至 75 度。例如要缩小菜单，在 render_scale 下一行写 menu_width_degrees = 40，保存并重启。
旧版 INI 只有 render_scale 时会自动使用 48 度。游戏会根据左右眼共同可见的范围进一步收窄面板。
初始画质开启 8× MSAA、16× 各向异性过滤、高分辨率阴影和完整泛光。
战斗中的血条等 HUD 以及平面菜单显示在头部正前方约 2 米处，转头时随视线一起移动。
首次进入 VR 和在 OpenXR 运行时重置视角时，场景会按你面朝的水平方向对齐。头显会追踪你随后的抬头、低头和侧倾。
120 Hz 对应每帧 8.33 毫秒；实际帧率取决于场景、头显与硬件。设置和存档放在 NG2-VR\userdata。
在 NG2-VR\userdata\ng2.log 中查找 “OpenXR: eye left” 和 “OpenXR: eye right”，可以看到每眼的
建议尺寸（recommended）、倍率、请求尺寸（requested）和实际尺寸（actual）。
运行几秒后，“OpenXR: stereo” 行记录应用每秒提交的完整双眼帧数、
提交间隔的第 95 百分位和运行时报告的显示周期。打开原版 ng2.exe 即可回到桌面版。
每个 VR 显示帧同时提交两个眼位。在相邻 60 Hz 游戏更新之间，支持匹配的网格和骨骼可以
插入一个运动采样。启动前设置环境变量 NG2_VR_MOTION=0 可关闭这个采样。
移除前退出游戏。如需保留 VR 进度，先把 NG2-VR\userdata\user 复制到其他地方，
再删除 NG2-VR 文件夹。用完整 ZIP 升级时，先退出游戏，将新版解压到原安装目录并替换包内文件，
再运行 Play-VR.cmd。玩家的 VR-settings.ini 和 userdata 会保留。
出现校验错误时核对 manifest.json 中 base 对应的 SHA256，并重新下载完整的 ZIP。
如使用 Discord 分卷，请将所有分卷和安装器 ZIP 存在同一目录，解压安装器并双击 Join-VR.cmd。
目录内已有 NG2-VR 时，安装器会生成校验后的完整更新 ZIP，按上面的完整 ZIP 升级步骤操作。

Setup
1. Use an x86-64-v3 CPU (AVX2). Run the matching Windows release and finish its game data and World TU3 setup.
2. Connect the headset, choose its active OpenXR runtime, then start the headset software.
3. Extract the NG2-VR folder beside ng2.exe. Double-click NG2-VR\Play-VR.cmd.
   First launch verifies the stock executable and creates a local VR executable. Allow roughly
   twice the final executable size in free disk space for setup.

VR has its own settings, log, and saves under NG2-VR\userdata. To return to desktop play,
start the original ng2.exe. To uninstall, close the game, keep a copy of NG2-VR\userdata\user
if you want its saves, then delete NG2-VR. To update with the full ZIP, close the game,
extract over the existing VR install, replace the package files and run Play-VR.cmd.
Your VR-settings.ini and userdata are kept.
For a base version mismatch, compare the stock file against the baseHash in manifest.json.
First launch creates VR-settings.ini beside Play-VR.cmd. Edit render_scale under [VR], save
and relaunch. To edit it before first launch, copy VR-settings.default.ini to VR-settings.ini.
  render_scale = 1.0   Use the OpenXR runtime's recommended width and height for each eye (default).
  render_scale = 0.5   Halve both dimensions. A recommended 2400x2400 eye becomes 1200x1200.
Use a decimal point and a value from 0.25 through 1.5. Runtime and GPU limits cap the result.
menu_width_degrees controls the total horizontal angle of the inventory and pause menus, from 30 to 75 degrees.
It defaults to 48, including when you upgrade an existing INI containing only render_scale.
For a smaller menu, add menu_width_degrees = 40 below render_scale, then save and restart.
The game may narrow the panel further to keep it visible in both eyes.
In userdata/ng2.log, find "OpenXR: eye left" and "OpenXR: eye right" for the recommended,
requested, and actual dimensions of each eye.
Both eyes are submitted together. The profile can insert a half-tick mesh and bone pose
between consecutive 60 Hz simulation updates. Set NG2_VR_MOTION=0 to disable that sample.
The gameplay HUD and flat menus follow your head on a panel two metres in front of you.
At startup and after recentering, the scene aligns to your horizontal heading. Pitch and roll remain tracked.

Sharing
Share the original release ZIP. The generated ng2-vr.exe, game assets, logs and personal
saves belong to the local installation. Source changes and build notes are in source.zip.
For Discord parts, download all parts and the installer ZIP into one folder. Extract the
installer and run Join-VR.cmd. If NG2-VR already exists, it produces a verified update ZIP.
xdelta3 v3.1.0 reconstructs the executable on first launch. The matching source and its
COPYING file are included in xdelta-3.1.0-source.tar.gz.
