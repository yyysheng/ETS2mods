#requires -Version 5.1
[CmdletBinding()]
param(
    [ValidateSet('Install','Reinstall','Uninstall')][string]$Action='Install',
    [string]$GameRoot,
    [string]$DocumentsRoot=[Environment]::GetFolderPath('MyDocuments'),
    [switch]$Preview,
    [switch]$ConfirmPlan,
    [switch]$KeepOpen
)
$ErrorActionPreference='Stop'
Set-StrictMode -Version 2
$homeDir = Split-Path -Parent $PSScriptRoot
$exitCode=0
$backup=''
$changed=[Collections.Generic.List[object]]::new()
$plan=[Collections.Generic.List[object]]::new()
function Show-Step($num,$title) {
    Write-Host ("{0}  [{1}/5] {2}" -f (('#' * $num)+('-' * (5-$num))),$num,$title) -ForegroundColor Cyan
}
function Get-Digest([string]$file) {
    if (!(Test-Path -LiteralPath $file -PathType Leaf)) { throw "缺少文件 / Missing file  $file" }
    return (Get-FileHash -LiteralPath $file -Algorithm SHA256).Hash
}
function Find-GameFolder {
    $paths=@()
    foreach ($key in 'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 227300','HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 227300','HKCU:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Steam App 227300') {
        $paths+=Get-ItemPropertyValue -LiteralPath $key -Name InstallLocation -ErrorAction SilentlyContinue
    }
    $steam=Get-ItemPropertyValue -LiteralPath 'HKCU:\Software\Valve\Steam' -Name SteamPath -ErrorAction SilentlyContinue
    if (!$steam) { $steam='C:\Program Files (x86)\Steam' }
    $libs=@($steam)
    $vdf=Join-Path $steam 'steamapps\libraryfolders.vdf'
    if (Test-Path -LiteralPath $vdf) {
        foreach ($line in Get-Content -LiteralPath $vdf -Encoding UTF8) {
            if ($line -match '"path"\s+"([^"]+)"') { $libs+=$Matches[1].Replace('\\','\') }
        }
    }
    foreach ($library in $libs) { $paths+=Join-Path $library 'steamapps\common\Euro Truck Simulator 2' }
    foreach ($path in $paths) {
        if ($path -and (Test-Path -LiteralPath (Join-Path $path 'bin\win_x64\eurotrucks2.exe') -PathType Leaf -ErrorAction SilentlyContinue)) {return $path}
    }
}
function Assert-GameClosed {
    if (Get-Process -Name eurotrucks2 -ErrorAction SilentlyContinue) {throw '请完全退出欧卡 2 后再试。 / Close ETS2 before continuing.'}
}
function Add-PlanItem([string]$target,[string]$source,[string]$hash) {
    $before=''
    if (Test-Path -LiteralPath $target) {
        $item=Get-Item -LiteralPath $target -Force
        if ($item.PSIsContainer -or ($item.Attributes -band [IO.FileAttributes]::ReparsePoint)) {throw "目标异常 / Unexpected destination  $target"}
        $before=Get-Digest $target
    }
    if ($Action -eq 'Uninstall') {
        if (!$before) {Write-Host "  已不存在 / Absent  $target" -ForegroundColor DarkGray;return}
        if ($before -ne $hash) {throw "文件与此包不匹配，已保护。 / Different version or modified file. Use the matching package.  $target"}
        $source=''
    }
    if ($source) {
        if ((Get-Digest $source) -ne $hash) {throw "校验失败 / Package hash mismatch  $source"}
        if ($before -eq $hash -and $Action -ne 'Reinstall') {Write-Host "  已是此版本 / Current  $target" -ForegroundColor Green;return}
        if ($before -and $Action -eq 'Reinstall') {$label='强制覆盖 / REPLACE'} elseif ($before) {$label='覆盖更新 / UPDATE'} else {$label='新增 / ADD'}
    } elseif ($Action -eq 'Uninstall') {$label='卸载 / REMOVE'} else {$label='归档旧版 / ARCHIVE'}
    $plan.Add([pscustomobject]@{Path=$target;Source=$source;Before=$before;Expected=$hash;Label=$label;Name=[IO.Path]::GetFileName($target)})
}
function Invoke-Setup {
    $meta=Get-Content -LiteralPath "$homeDir\package.json" -Raw -Encoding UTF8 | ConvertFrom-Json
    $v=$meta.version
    if ($v -notmatch '^\d+\.\d+\.\d+\.\d+$' -or $meta.variant -notin 'Full','Runtime_for_Workshop') {throw 'Invalid package.json'}
    $full=$meta.variant -eq 'Full'
    $dll='ETS2ReverseEntityRuntime.dll'
    $scs="ETS2_Reverse_Posture_Assistant_$v.scs"
    Write-Host '===============================================================' -ForegroundColor DarkCyan
    Write-Host "  yyysheng   /   ETS2 Reverse Posture Assistant   $v" -ForegroundColor White
    Write-Host "  $($meta.variant)    $Action    |    倒车姿态助手" -ForegroundColor Cyan
    Write-Host '===============================================================' -ForegroundColor DarkCyan
    Show-Step 1 '检查游戏和目录 / Checking game and folders'
    Assert-GameClosed
    if (!$GameRoot) { $GameRoot=Find-GameFolder }
    if (!$GameRoot -and !$ConfirmPlan -and !$Preview) { $GameRoot=(Read-Host '请输入游戏根目录 / Game root').Trim('"') }
    if (!$GameRoot -or !$DocumentsRoot) {throw '路径未找到 / Specify -GameRoot and -DocumentsRoot.'}
    $game=(Resolve-Path -LiteralPath $GameRoot).ProviderPath
    $docs=(Resolve-Path -LiteralPath $DocumentsRoot).ProviderPath
    $ets=Join-Path $docs 'Euro Truck Simulator 2'
    $mods=Join-Path $ets 'mod'
    $plugins=Join-Path $game 'bin\win_x64\plugins'
    $exe=Join-Path $game 'bin\win_x64\eurotrucks2.exe'
    Write-Host "  游戏 / Game     $game"
    Write-Host "  文档 / Docs     $ets"
    if (!(Test-Path -LiteralPath $exe -PathType Leaf)) {throw '找不到游戏主程序 / Missing eurotrucks2.exe'}
    Show-Step 2 '核对版本和 SHA-256 / Checking version and hashes'
    if ($Action -ne 'Uninstall' -and (Get-Digest $exe) -ne $meta.game_sha256) {throw "游戏版本不匹配，仅适配 $v / Unsupported game build. No changes."}
    Add-PlanItem (Join-Path $plugins $dll) (Join-Path $homeDir "runtime\$dll") $meta.dll_sha256
    if ($full) {
        Add-PlanItem (Join-Path $mods $scs) (Join-Path $homeDir "mod\$scs") $meta.scs_sha256
    }
    if ($Action -ne 'Uninstall' -and (Test-Path -LiteralPath $mods -PathType Container)) {
        foreach ($entry in Get-ChildItem -LiteralPath $mods -File) {
            if ($entry.Name -eq 'ETS2_DAF_Reverse_Assist_Screen_1.60.scs') {
                if ($full) { Add-PlanItem $entry.FullName '' '' }
                else { Write-Host "  请停用旧版 / Disable legacy copy  $($entry.Name)" -ForegroundColor Yellow }
                continue
            }
            if ($entry.Name -notmatch '^ETS2_Reverse_Posture_Assistant_v?(\d+(?:\.\d+){1,3})\.scs$') {continue}
            $other=[version]$Matches[1]
            if (!$full) {Write-Host "  请在模组管理器停用本地包 / Disable local copy  $($entry.Name)" -ForegroundColor Yellow;continue}
            if ($entry.Name -eq $scs) {continue}
            if ($other -gt [version]$v) {throw "发现更新版本 / Newer local mod found  $($entry.Name)"}
            Add-PlanItem $entry.FullName '' ''
        }
    }
    Show-Step 3 '操作预览 / Review changes'
    if ($Action -eq 'Reinstall') {Write-Host '  同版本也将备份后覆盖。 / Even identical files will be backed up and replaced.' -ForegroundColor Yellow}
    if ($plan.Count -eq 0) {
        Show-Step 4 '跳过写入 / Skipping writes'
        Show-Step 5 '无需改动 / Nothing to change'
        if ($Action -eq 'Uninstall') {Write-Host '文件已卸载 / Already removed. Check Workshop subscriptions.' -ForegroundColor Green}
        else {Write-Host '当前文件与此包一致 / Installed files match the package.' -ForegroundColor Green}
        return
    }
    foreach ($row in $plan) { Write-Host "  $($row.Label)  $($row.Path)" -ForegroundColor Yellow }
    $script:backup=Join-Path $ets ("ReverseAssist_Backups\"+$v+'_'+$Action+'_'+(Get-Date -Format 'yyyyMMdd_HHmmss_fff')+'_'+[guid]::NewGuid().ToString('N').Substring(0,6))
    Write-Host "  备份 / Backup   $backup"
    Write-Host '  不修改存档、游戏主程序或其他插件。 / Saves, game EXE and other plugins stay unchanged.'
    if ($Preview) { Write-Host '仅预览，未写入 / Preview only. No changes.' -ForegroundColor Cyan;return }
    if (!$ConfirmPlan -and (Read-Host '输入 Y 继续，其他键取消 / Type Y to proceed') -ne 'Y') {Write-Host '已取消 / Cancelled.' -ForegroundColor Yellow;return}
    Assert-GameClosed
    Show-Step 4 '备份及执行 / Backing up and applying changes'
    [IO.Directory]::CreateDirectory($backup) | Out-Null
    foreach ($row in $plan) {
        if ($row.Before) {
            [IO.File]::Copy($row.Path,(Join-Path $backup $row.Name),$false)
            if ((Get-Digest (Join-Path $backup $row.Name)) -ne $row.Before) {throw "备份校验失败 / Backup changed  $($row.Name)"}
        }
    }
    $plan | Select-Object Path,Name,Before,Expected,Label | ConvertTo-Json | Set-Content -LiteralPath "$backup\changes.json" -Encoding UTF8
    $i=0
    foreach ($row in $plan) {
        Assert-GameClosed
        $i++
        Write-Host "  $i/$($plan.Count)  $($row.Label)  $($row.Name)" -ForegroundColor Cyan
        if ($row.Before) {
            if ((Get-Digest $row.Path) -ne $row.Before) {throw '目标文件已变化 / Destination changed'}
        } elseif (Test-Path -LiteralPath $row.Path) {throw '发现新文件 / Destination appeared'}
        if ($row.Source) {
            [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($row.Path)) | Out-Null
            $temp=$row.Path+'.'+[guid]::NewGuid().ToString('N')+'.tmp'
            try {
                [IO.File]::Copy($row.Source,$temp,$false)
                if ((Get-Digest $temp) -ne $row.Expected) {throw '临时文件校验失败 / Staging mismatch'}
                if ($row.Before) {[IO.File]::Replace($temp,$row.Path,($temp+'.prev'));$changed.Add($row);[IO.File]::Delete($temp+'.prev')}
                else {[IO.File]::Move($temp,$row.Path);$changed.Add($row)}
            } finally {if ([IO.File]::Exists($temp)) {[IO.File]::Delete($temp)}}
        } else {
            [IO.File]::Delete($row.Path)
            $changed.Add($row)
        }
    }
    Show-Step 5 '验证结果 / Verifying installed state'
    foreach ($row in $plan) {
        if ($row.Source) {
            if ((Get-Digest $row.Path) -ne $row.Expected) {throw "校验不一致 / Changed file  $($row.Name)"}
        } elseif (Test-Path -LiteralPath $row.Path) {throw "文件仍存在 / Still exists  $($row.Name)"}
        Write-Host "  OK  $($row.Name)" -ForegroundColor Green
    }
    Write-Host "完成 / SUCCESS    $Action    $($changed.Count) 项 / files" -ForegroundColor Green
    Write-Host "备份和记录 / Backups and receipt  $backup"
    if ($Action -eq 'Uninstall') {
        Write-Host '请另行取消工坊订阅（如有）。 / Unsubscribe separately if subscribed.' -ForegroundColor Yellow
    } elseif ($full) {
        Write-Host '在游戏中仅启用本地版。 / Enable only the local mod in Mod Manager.' -ForegroundColor Cyan
    } else {
        Write-Host '请订阅并启用同版本工坊资源。 / Enable the matching Workshop item.' -ForegroundColor Cyan
    }
}
try { Invoke-Setup }
catch {
    $exitCode=1
    Write-Host "失败 / FAILED    $($_.Exception.Message)" -ForegroundColor Red
    for ($j=$changed.Count-1;$j -ge 0;$j--) {
        $row=$changed[$j]
        try {
            if (Test-Path -LiteralPath $row.Path) {
                if (!$row.Source -or (Get-Digest $row.Path) -ne $row.Expected) {throw '文件已被外部修改 / External change'}
            }
            if ($row.Before) {
                [IO.File]::Copy((Join-Path $backup $row.Name),$row.Path,$true)
                if ((Get-Digest $row.Path) -ne $row.Before) {throw '恢复校验失败 / Restore mismatch'}
            } else {[IO.File]::Delete($row.Path)}
            Write-Host "  已回滚 / Restored  $($row.Name)" -ForegroundColor Yellow
        } catch {
            $exitCode=2
            Write-Host "  需手动恢复 / Restore manually  $($row.Path)  $($_.Exception.Message)" -ForegroundColor Red
        }
    }
    if ($backup -and (Test-Path -LiteralPath $backup)) {Write-Host "备份 / Backup  $backup" -ForegroundColor Yellow}
    if (!$changed.Count) {Write-Host '目标文件未变更 / No target changes.' -ForegroundColor Yellow}
}
finally {
    if ($KeepOpen) { [void](Read-Host '按回车关闭 / Press Enter to close') }
}
exit $exitCode
