# Weasel Fluent (小狼毫 Fluent UI 现代输入法前端)

[![Language](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.cppreference.com/w/cpp/17)
[![GUI](https://img.shields.io/badge/Qt-6.8%2B-green.svg)](https://www.qt.io/)
[![Build](https://img.shields.io/badge/Build-xmake-red.svg)](https://xmake.io/)
[![Platform](https://img.shields.io/badge/Platform-Windows%2011%20x64-0078D7.svg)](https://www.microsoft.com/windows)
[![License](https://img.shields.io/badge/License-MIT-brightgreen.svg)](LICENSE)

Weasel Fluent 是面向 Windows 11 x64 的 Rime 输入法前端。它通过 Windows 文本服务框架（TSF）提供独立的「小狼毫 (Fluent)」输入法，支持横排、竖排、展开候选和托盘设置。

## 安装与切换

1. 从 [Releases](https://github.com/bpmstall/weasel-fluent/releases) 下载 v1.1.0 的 Windows x64 ZIP，完整解压到一个新文件夹。升级前先退出旧版 Fluent，保留原版小狼毫。不要直接覆盖 v1.0.0 目录。
2. 在日常使用的 Windows 账户下双击 `install_and_run.bat`。首次安装会请求 UAC 授权，将 x64 TSF 组件注册到 `Program Files\WeaselFluent`。只在系统弹窗中授权，避免以其他账户启动整个输入法。
3. 等待首次部署完成。看到就绪提示后，在记事本中按 **Win + 空格**，确认选中「小狼毫 (Fluent)」。用托盘菜单或 `settings.bat` 打开「词库与维护」，核对方案与用户目录。
4. 下次登录后再次运行 `install_and_run.bat`。本版本不修改系统默认输入法、登录启动项或官方小狼毫的 COM 注册。

**停止与恢复**　使用托盘「退出」或 `stop.bat`。若 Fluent 在启动时暂停了本会话中的官方服务，正常退出或启动失败时会尝试重启它。若之前的键盘仍可用且你没有手动切换，Fluent 会尝试切回原键盘。完全卸载请运行 `uninstall_restore.bat`，该操作会注销本机的 Fluent 组件。若有应用仍占用 DLL，请注销 Windows 后再清理残留文件。多用户电脑请先确认其他用户已退出 Fluent。

## 方案和数据

- [#1](https://github.com/bpmstall/weasel-fluent/issues/1) 涉及的 v1.0.0 优先使用压缩包里的 `user_dicts`。v1.1.0 改为读取 `HKCU\Software\Rime\Weasel\RimeUserDir`。未设置时使用 `%APPDATA%\Rime`。自定义目录不可用时会报错。请检查盘符和目录权限。
- 方案列表和当前方案取自 librime 的实际会话。设置中心和候选菜单共用该会话。安装新方案后，请在「词库与维护」中重新部署。Fluent 与官方小狼毫使用同一份数据，请先备份，不要同时运行两个服务写入用户词库。
- 包内只含基础共享数据。需要雾凇拼音等方案时请先在自己的 Rime 目录部署。只在 v1.0.0 的 `user_dicts` 中改过配置的用户，请备份后手动合并需要的方案，不要覆盖整个用户目录。

## 排查启动失败

| 现象或退出码 | 处理方式 |
| --- | --- |
| 缺少 DLL 或数据文件 | 解压完整 ZIP。可用下方只读检查核对文件 |
| 注册失败或已有不同版本 | 检查 UAC 授权，先从旧版目录卸载 Fluent。旧的实验版若有同名注册，脚本会停止，避免覆盖 |
| 4 | 未能确认或正常退出官方服务。先从原版托盘退出再重试 |
| 5 | 检查用户目录和已部署方案。未加载有效方案时，服务不会使用模拟候选 |
| 8 / 9 | 通信管道或 TSF 激活失败。确认系统启用了中文（简体，中国）并使用 64 位应用，查看提示中的启动日志 |
| 异常退出后无法使用原版 | 从原版小狼毫安装目录运行 `start_service.bat`，再按 Win + 空格选回原版 |

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\service.ps1 -Action Check
```

仅提供 x64 TSF 组件。32 位应用及受策略限制的桌面环境尚未验证。报告问题时请提供 Windows 版本、退出码和已脱敏的错误信息，避免上传用户词库。

## 视觉展示 (Showcase)

| 核心界面 | 预览截图 |
| :--- | :--- |
| **经典横排胶囊模式**<br>· 动态高对比度 Accent 强调色药丸<br>· 原生 ClearType 次像素渲染<br>· 翻页箭头与设置快捷入口 | ![横排候选条](assets/screenshots/cand_win.png) |
| **4 行多候选网格大矩阵**<br>· 单击展开按钮或按 `Tab` 平滑展开<br>· 单屏同时呈现多达 20 个候选词<br>· 自动自适应行高，底部居中翻页 | ![多行大矩阵](assets/screenshots/cand_matrix_expanded.png) |
| **经典纵向瀑布流模式**<br>· 纵向无多余展开栏，紧凑清晰<br>· 极简底栏翻页与设置滑块按钮 | ![纵向候选条](assets/screenshots/cand_win_vertical.png) |
| **WinUI Gallery 独立设置中心**<br>· 5 大分类（外观、排版、按键、方案维护、关于）<br>· 平滑弹性导航滑块，配置即时原子落盘 | ![设置中心](assets/screenshots/settings_win.png) |
| **Fluent 质感表情选择器**<br>· Emoji、颜文字（Kaomoji）、特殊符号三合一<br>· 24 键自适应网格，点击秒上屏 | ![表情选择器](assets/screenshots/emoji_picker.png) |
| **扩展面板抽屉**<br>· 文本工具、常用短语、大小写命名转换<br>· 16 位强密码生成器与大写金额转换 | ![扩展工具抽屉](assets/screenshots/cand_extension_panel.png) |

---

## 构建与回归测试

需要 Visual Studio C++ x64 工具链、Qt 6.8、xmake、Python 3 与一份干净的官方小狼毫 x64 安装。请在 Visual Studio Developer PowerShell 中运行，按实际安装位置调整 Qt 路径。

```powershell
$env:QTDIR = 'C:\Qt\6.8.2\msvc2022_64'
$env:Path = "$env:QTDIR\bin;$env:Path"
xmake f -a x64 -m release --qt="$env:QTDIR"
xmake build -a
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\installer.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\package_dist.ps1
$zip = Get-Item .\dist\weasel-fluent-v1.1.0-windows-x64.zip
python .\tests\release.py $zip.FullName
$bundle = Join-Path $zip.DirectoryName 'verify'
Expand-Archive -LiteralPath $zip.FullName -DestinationPath $bundle
.\build\windows\x64\release\rime-integration.exe $bundle
(Start-Process "$bundle\weasel-fluent-cpp-qt.exe" -ArgumentList '--verify' -Wait -PassThru).ExitCode
```

打包脚本按需接受 `-BuildDir`、`-RimeRoot`、`-RuntimeDir`（Visual Studio x64 CRT 目录）和 `-OutputDir`。脚本以全新目录暂存文件，拒绝覆盖同名 ZIP。请用干净的共享资源打包，勿把个人配置放进共享数据目录。自动化测试使用临时 Rime 用户目录，安装流程测试使用模拟系统操作。实机验收还需检查 UAC、Win + 空格、实际输入、停止与卸载。

## 命令行

| 参数 | 功能 |
| --- | --- |
| 无参数 | 启动 TSF 服务，需要先注册组件 |
| `--settings` / `--stop` | 打开运行中服务的设置窗口或请求退出 |
| `--demo` / `--capture` | 使用模拟数据预览或截图 |
| `--verify` / `--benchmark` | 运行自检或性能测试 |
| `--hook` | 显式使用旧式全局键盘钩子，供兼容性调试 |

## 开源组件

项目代码按 [MIT](LICENSE) 许可。发行包包含 [librime](https://github.com/rime/librime)、[小狼毫共享数据](https://github.com/rime/weasel/tree/0.17.4)、[OpenCC](https://github.com/BYVoid/OpenCC)、[Fluent-Qt](https://github.com/CalvinHxx/Fluent-Qt) 和动态链接的 [Qt 6.8.2](https://download.qt.io/archive/qt/6.8/6.8.2/single/)。第三方许可见包内的 `licenses` 目录和许可文件。
