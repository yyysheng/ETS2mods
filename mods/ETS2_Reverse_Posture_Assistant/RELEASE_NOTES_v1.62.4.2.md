# ETS2 Reverse Posture Assistant v1.62.4.2

**倒车姿态助手 · 仅支持 ETS2 1.62.4.2 Steam Windows x64（25ba9cb527ff）**

挂倒挡时，蓝线显示牵引车轨迹，橙线显示挂车轨迹，预测距离为 5 米。暂停时隐藏。轨迹用于估计车辆走向，无法检测障碍物。

## 选择一种安装方式

| 使用方式 | 下载 | 在模组管理器中启用 |
|---|---|---|
| 已订阅[创意工坊](https://steamcommunity.com/sharedfiles/filedetails/?id=3776052935) | [Runtime_for_Workshop](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/ETS2_Reverse_Posture_Assistant_v1.62.4.2_Runtime_for_Workshop.zip) | 仅启用工坊版 |
| 本地独立安装 | [Full](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/ETS2_Reverse_Posture_Assistant_v1.62.4.2_Full.zip) | 仅启用包内的本地 .scs |

**工坊订阅只更新资源，升级时请同步更新 DLL。** 备份存档，退出游戏，对照 [SHA256SUMS.txt](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/SHA256SUMS.txt) 核对压缩包。完整解压后运行 `Install-Update.cmd`，核对路径及备份清单，再输入 Y。`Reinstall.cmd` 可强制覆盖相同文件。`Workshop_Content.zip` 是工坊资源存档，普通玩家无需下载。

卸载时退出游戏，运行对应安装包的 `Uninstall.cmd`。工坊用户另行退订。只退订或停用资源，插件仍可能加载。脚本受限时可按[手动安装说明](https://github.com/yyysheng/ETS2mods/tree/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant#手动安装)复制 DLL，无需关闭安全软件。

## 更新与注意事项

- 使用 MinHook 1.3.4，仅保留车辆绘制和退出清理两处 Hook。启动时检查游戏程序 SHA-256 和相关函数签名，构建不符时保留遥测，停用原生轨迹。
- 移除旧 GPS 覆盖资源和实验挂件。安装器支持预览、备份、覆盖更新和卸载。
- 本版 DLL 未签名，在游戏进程内运行。助手和安装器无需账号，不自动下载，不改写磁盘上的游戏主程序或存档。
- 启动时游戏日志可能记录车轮遥测通道索引无效的错误。此前实测仍能显示轨迹。本版保留原有轮数上限。若没有轨迹，请同时检查游戏构建、DLL 和启用的资源版本。

## English

**ETS2 1.62.4.2 Steam Windows x64 only (25ba9cb527ff).** In reverse, blue lines show the tractor path and orange lines show the trailer path for the next 5 m. The lines hide when paused and cannot detect obstacles.

- **[Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3776052935) subscribers** need [Runtime_for_Workshop](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/ETS2_Reverse_Posture_Assistant_v1.62.4.2_Runtime_for_Workshop.zip). Steam updates the assets only. Update the DLL separately and disable local copies.
- **Standalone players** need [Full](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/ETS2_Reverse_Posture_Assistant_v1.62.4.2_Full.zip) with the DLL and local .scs. Enable only the local copy. Workshop_Content.zip is provided as an archive of the Workshop assets.
- Back up profiles, close ETS2, verify the ZIP against [SHA256SUMS.txt](https://github.com/yyysheng/ETS2mods/releases/download/reverse-posture-assistant-v1.62.4.2/SHA256SUMS.txt) and extract it fully. Run `Install-Update.cmd`, review the paths and backups, then type Y. `Reinstall.cmd` forces replacement. To remove the DLL, close ETS2 and run `Uninstall.cmd` from the matching package. Unsubscribe separately.
- MinHook 1.3.4 uses two in-memory hooks for drawing and exit cleanup. Executable or signature mismatches leave telemetry only. Legacy GPS overrides and the experimental accessory have been removed.
- The unsigned DLL runs inside ETS2. The mod and installer require no login or automatic downloads and do not rewrite the game EXE or saves. If scripts are blocked, use [manual installation](https://github.com/yyysheng/ETS2mods/tree/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant#english).
- The game may log invalid wheel channel indices during startup. Guidance continued to work in the observed session. The wheel limit is unchanged.

## 许可与支持 / Rights and support

© 2026 yyysheng（幽笙）。允许免费使用、源码审查、自用编译修改和直播录像。除已有授权或法律允许的情形外，再发行 B1 涵盖的运行时与安装器新增原创部分及对应编译内容须事先取得书面许可。历史 MIT 授权、第三方权利和平台权限保留。自有工具及测试按 MIT 提供。资源不适用 B1。

Free to use, inspect, build and modify privately. Gameplay videos and streams are welcome. Redistribution of the new runtime and installer portions covered by B1, including corresponding compiled portions, requires written permission unless otherwise authorized. Existing MIT grants, third-party rights and platform permissions remain intact. The author's tools and tests are MIT licensed. Assets are outside B1.

[源码 / Source](https://github.com/yyysheng/ETS2mods/tree/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant) · [安全及校验 / Security](https://github.com/yyysheng/ETS2mods/blob/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant/SECURITY.md) · [卸载与恢复 / Removal](https://github.com/yyysheng/ETS2mods/blob/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant/UNINSTALL.md) · [许可 / License](https://github.com/yyysheng/ETS2mods/blob/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant/LICENSE) · [B1](https://github.com/yyysheng/ETS2mods/blob/reverse-posture-assistant-v1.62.4.2/mods/ETS2_Reverse_Posture_Assistant/licenses/Source-Available-B1.txt) · [反馈与授权 / Issues](https://github.com/yyysheng/ETS2mods/issues)
