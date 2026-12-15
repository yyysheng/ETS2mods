# 倒车姿态助手 / ETS2 Reverse Posture Assistant

[下载 / Downloads](https://github.com/yyysheng/ETS2mods/releases/tag/reverse-posture-assistant-v1.62.4.2) · [工坊 / Workshop](https://steamcommunity.com/sharedfiles/filedetails/?id=3776052935) · [许可范围 / Licensing](LICENSE) · [B1](licenses/Source-Available-B1.txt) · [文件清单 / Scope](LICENSE_SCOPE.json) · [联系 / Issues](https://github.com/yyysheng/ETS2mods/issues)

免费使用，可查看源码及自用编译。运行时和安装器新增原创部分的再发行受限。历史 MIT 授权不变。自有工具及测试按 MIT 提供。

Free to use and inspect. Redistribution of new runtime and installer expression is restricted. Prior MIT rights remain. Project tools and tests are MIT licensed.

**yyysheng · 1.62.4.2 · ETS2 Steam Windows x64**

仅适配游戏 1.62.4.2（25ba9cb527ff）。倒挡显示蓝色牵引车和橙色挂车轨迹，预测距离 5 米。无需安装挂件。轨迹根据车辆运动估计，不检测墙体或障碍物。

## 安装或更新

1. 退出游戏，备份存档。下载来源请核对 [GitHub Releases](https://github.com/yyysheng/ETS2mods/releases/tag/reverse-posture-assistant-v1.62.4.2) 与[工坊条目](https://steamcommunity.com/sharedfiles/filedetails/?id=3776052935)。核对外部 SHA256SUMS.txt 中的压缩包哈希，完整解压，勿直接在 ZIP 内运行。
2. 只选一种安装包。**Full** 含 DLL 和本地 .scs。**Runtime_for_Workshop** 只安装 DLL，需要另行订阅同版本工坊资源。
3. 双击 **Install-Update.cmd**。青色是进度，黄色是待处理项或提醒，绿色表示成功，红色说明失败。确认游戏和文档路径后输入 Y。备份路径显示在窗口中，操作结束后按键关闭。
4. 进入模组管理器，只启用一种资源来源。工坊用户请停用本地副本。Full 版更新后如文件名变化，请重新选择新版本。

如果 Windows 限制脚本运行，直接手动安装即可。无需关闭杀毒软件、更改系统策略或安装证书。

## 覆盖、修复与卸载

| 入口 | 行为 |
|---|---|
| Install-Update.cmd | 新装或覆盖旧文件，哈希相同则跳过。 |
| Reinstall.cmd | 备份后强制覆盖，即使版本和哈希相同也重新写入。 |
| Uninstall.cmd | 备份后移除匹配本包的文件，遇到其他版本或改过的文件会停下。 |

Full 会将较早的倒车姿态助手版本包和 ETS2_DAF_Reverse_Assist_Screen_1.60.scs 备份到 mod 目录之外。较新版本的资源包会阻止降级。工坊运行组件只覆盖 DLL，工坊资源由 Steam 管理。所有覆盖都需要先退出游戏，执行前请核对清单。

## 手动安装

- 将 runtime/ETS2ReverseEntityRuntime.dll 复制到游戏根目录的 bin/win_x64/plugins/。替换前把旧文件备份到游戏外。
- Full 版另将 mod/ 下的 .scs 复制到文档/Euro Truck Simulator 2/mod/，把旧版同名系列 .scs 备份到 mod 外。工坊版跳过这一步。
- 脚本检测到游戏目录错误时可在解压目录用 PowerShell 运行下列预览。确认后去掉 -Preview 重新运行。DocumentsRoot 指向“文档”目录。

```powershell
.\installer\Setup.ps1 -GameRoot 'D:\SteamLibrary\steamapps\common\Euro Truck Simulator 2' -DocumentsRoot ([Environment]::GetFolderPath('MyDocuments')) -Preview
```

文件属性中作者为 yyysheng。DLL 未签名。参阅 [安全及校验](SECURITY.md) 和 [卸载与恢复](UNINSTALL.md)。

## English

For ETS2 1.62.4.2 Steam Windows x64 only. Blue tractor and orange trailer lines predict 5 m in reverse. No accessory is required. The lines cannot detect obstacles.

Close ETS2, back up profiles, compare the ZIP digest against the published SHA256SUMS.txt, and extract everything. Use only one package. Full includes a local .scs. Runtime_for_Workshop needs the matching Steam subscription. Run **Install-Update.cmd**, review paths and changes, and type Y to proceed. Cyan shows steps, yellow lists actions, green indicates success and red indicates failure. The window stays open until a key is pressed. Enable only your chosen mod source.

**Install-Update.cmd** backs up and overwrites existing files, skipping identical copies. **Reinstall.cmd** replaces even identical files after backup. Full archives older local packages including the legacy DAF screen. Workshop runtime changes only the DLL. **Uninstall.cmd** removes matching copies only.

For manual setup, back up previous copies outside the live folders. Copy the DLL from runtime/ to the game's bin/win_x64/plugins/ folder. For Full also copy the .scs from mod/ to Documents/Euro Truck Simulator 2/mod/. If scripts are blocked, use manual setup. Do not disable security software or import certificates. This DLL is unsigned. See SECURITY.md and UNINSTALL.md.
