# 安全说明 / Security

本包包含在游戏进程内执行的第三方 Windows DLL。启用模组和加载插件相互独立。即使工坊退订或在模组管理器停用资源，DLL 也可能继续加载。彻底停用须在退出游戏后移除 DLL。

- 官方遥测提供车辆运动、挡位、车轴与挂车数据。助手读取游戏主程序计算 SHA-256，并检查内存中的对应函数签名。版本不符时不会安装原生 Hook。
- MinHook 1.3.4 在游戏进程内临时修改两处执行入口，用于提交轨迹模型和在游戏退出前释放模型。助手不改写磁盘上的游戏 EXE。
- 运行时输出游戏日志及游戏根目录 ETS2ReverseEntityRuntime.log，后者到 512 KiB 后重新开始。可选安装器读取 Steam 安装路径、核对哈希，在文档/Euro Truck Simulator 2/ReverseAssist_Backups/ 保存替换前的文件和含本地路径的清单。不要公开含个人路径的原始清单。
- 当前助手及本地安装器未设计联网、自动下载、登录、后台服务、修改存档或游戏配置的功能。Windows、Steam 和其他插件的行为不由助手控制。
- DLL 没有数字签名。作者字段可被复制。以可信来源单独提供的 SHA256SUMS.txt 核对 ZIP，再按包内 FILE_HASHES.txt 检查文件。哈希相同只说明内容一致，无法保证软件没有缺陷。不要为此导入根证书或关闭安全防护。

```powershell
Get-FileHash -Algorithm SHA256 -LiteralPath '.\runtime\ETS2ReverseEntityRuntime.dll'
```

## English

The unsigned DLL runs third-party code inside ETS2 independently of the selected mod. The official SDK supplies vehicle telemetry. The runtime checks the game EXE hash and function signatures. MinHook 1.3.4 modifies two in-memory entry points for rendering and early quit cleanup. It does not patch the EXE on disk. Runtime status goes to the game log and ETS2ReverseEntityRuntime.log in the game directory, reset at 512 KiB.

Setup reads Steam installation paths and creates backups with local path information. The assistant and installer have no intended network access, credential collection, updater, persistent service or save editing. Compare the ZIP against SHA256SUMS.txt from a trusted source and contents against FILE_HASHES.txt. File metadata and hashes alone do not authenticate the publisher. Removing or disabling Workshop content does not remove the DLL.

## SCS Software

本模组由玩家独立制作。插件在游戏进程内运行，安全软件可能将插件行为显示为游戏活动。如遇可疑提示，请先停止安装并核查来源。参阅 SCS 的[《三思而后 MOD》](https://store.steampowered.com/news/app/227300/view/711167402164880997?l=schinese)。

This is an independent community project. Security tools may display plugin activity under the game process. If you see an unexpected prompt, stop and check the source. See the general guidance in SCS Software’s [Think Before You MOD](https://blog.scssoft.com/2026/11/think-before-you-mod.html).
