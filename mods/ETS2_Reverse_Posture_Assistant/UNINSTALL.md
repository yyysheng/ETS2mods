# 卸载与恢复 / Removal and recovery

1. 退出游戏。使用安装时同版本、同类型的完整解压目录，双击 **Uninstall.cmd**，核对清单后输入 Y。Full 处理助手 DLL 和本版 .scs，Runtime_for_Workshop 仅处理助手 DLL。文件与安装包哈希不同会停止操作。
2. 工坊用户另行取消订阅。不想使用脚本时，退出游戏后将下列文件移到游戏外的备份目录。
   - 游戏根目录/bin/win_x64/plugins/ETS2ReverseEntityRuntime.dll
   - 仅独立版：文档/Euro Truck Simulator 2/mod/ETS2_Reverse_Posture_Assistant_1.62.4.2.scs
3. 脚本保留日志、备份、工坊缓存及其他插件。Reverse Planner 是另一个项目，无需删除。若使用过本地测试挂件，可在旧版环境中先卸下。
4. 失败时安装器尝试自动回滚。手动恢复时退出游戏，打开文档/Euro Truck Simulator 2/ReverseAssist_Backups/ 对应操作目录。先把新装的文件移到别处，再按 changes.json 的 Path 将备份逐个复制回原路径。Before 为空表示之前不存在。仅恢复与当前游戏构建对应的 DLL 与资源，随后在模组管理器确认。

## English

Close ETS2, open the same extracted package and run **Uninstall.cmd**. Confirm with Y. Unknown or modified files are protected. Full removes matching local assets and DLL. Workshop runtime removes only the DLL. Unsubscribe separately. For manual removal move the exact files listed above outside the game and mod directories. Leave other plugins alone.

On failure setup attempts rollback. For manual recovery use the operation folder in Documents/Euro Truck Simulator 2/ReverseAssist_Backups/. Move new files aside and copy each saved file to its Path in changes.json. Empty Before means the path did not exist previously. Use only a version matching your game. Logs and backups remain available.
