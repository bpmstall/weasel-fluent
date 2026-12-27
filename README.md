<div align="center">

# Weasel Fluent
### 小狼毫的 Windows 11 Fluent 风格输入法前端

[![Windows 11 x64](https://img.shields.io/badge/Windows%2011-x64-0078D4)](https://www.microsoft.com/windows)
[![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C)](https://en.cppreference.com/w/cpp/17)
[![Qt 6.8](https://img.shields.io/badge/Qt-6.8-41CD52)](https://www.qt.io/)
[![GitHub release](https://img.shields.io/github/v/release/bpmstall/weasel-fluent)](https://github.com/bpmstall/weasel-fluent/releases/latest)
[![Windows x64 CI](https://github.com/bpmstall/weasel-fluent/actions/workflows/windows-x64.yml/badge.svg?branch=main)](https://github.com/bpmstall/weasel-fluent/actions/workflows/windows-x64.yml)
[![MIT License](https://img.shields.io/badge/License-MIT-brightgreen)](LICENSE)

保留 Rime 的方案、词库和输入习惯，换一套更贴合 Windows 11 的交互界面。

[**下载 Windows x64**](https://github.com/bpmstall/weasel-fluent/releases/latest) · [安装指南](#快速开始) · [反馈问题](https://github.com/bpmstall/weasel-fluent/issues)

</div>

## 界面预览

Weasel Fluent 将 Rime 候选窗口、设置中心和随手可用的扩展工具放在一个独立的 Windows TSF（文本服务框架）输入法中。支持横排、竖排及展开候选，界面可跟随系统深浅色与强调色。

### 候选窗口

**浅色**

![浅色横排候选窗口](assets/screenshots/v1.1.0/candidate-light.png)

**深色**

![深色横排候选窗口](assets/screenshots/v1.1.0/candidate-dark.png)

### 设置中心

![深色模式设置中心](assets/screenshots/v1.1.0/settings-dark.png)

<details>
<summary>查看浅色设置中心、竖排候选与扩展工具</summary>

![浅色模式设置中心](assets/screenshots/v1.1.0/settings-light.png)

| 竖排候选 | 表情、颜文字与符号 |
| :---: | :---: |
| <img src="assets/screenshots/v1.1.0/candidate-vertical.png" width="240" alt="竖排候选窗口"> | <img src="assets/screenshots/v1.1.0/emoji-dark.png" width="480" alt="深色表情选择器"> |

**扩展工具与快捷短语**

![扩展工具抽屉](assets/screenshots/v1.1.0/extension-light.png)

</details>

> 截图来自 v1.1.0 的实际 Windows 程序，使用内置演示输入，不包含个人词库。演示截图用于展示界面，不等同于各应用中的实机兼容性验证。

## 快速开始

**环境要求：** Windows 11 x64；建议已安装官方小狼毫并部署好常用 Rime 方案（如雾凇拼音）。发行包内含基础 Rime 共享数据，但不含个人词库。

1. 先备份自己的 Rime 用户目录。从 [Releases](https://github.com/bpmstall/weasel-fluent/releases/latest) 下载最新的 `weasel-fluent-*-windows-x64.zip`，完整解压到一个新目录。升级前先退出并按需要卸载旧版 Fluent，不要覆盖旧版目录。
2. 在日常使用的 Windows 账户下双击 `install_and_run.bat`。首次安装只需在系统 UAC 窗口中授权 TSF 组件注册，不要以其他账号启动整个输入法。
3. 等待程序提示就绪，在记事本中按 **Win + 空格**，选择 **小狼毫 (Fluent)**。输入拼音并选词上屏。
4. 在系统托盘打开设置，或运行 `settings.bat`，进入「词库与维护」检查已加载的方案和用户目录；安装新方案后可重新部署。

Fluent 不修改系统默认输入法、登录启动项或官方小狼毫的 COM 注册。下次登录后需再次运行 `install_and_run.bat`。仅提供 x64 TSF 组件；32 位应用、受策略限制的桌面环境尚未验证。

### 保留原版小狼毫与 Rime 数据

v1.1.0 针对 [#1](https://github.com/bpmstall/weasel-fluent/issues/1) 调整了旧服务交接和已有方案发现逻辑：

- **单独的输入法配置。** Fluent 注册为独立的 TSF 输入法；启动时尝试正常停止当前登录会话中的官方小狼毫服务，避免同时写入 Rime 用户数据库。
- **复用已部署的方案和用户词库。** 优先读取 `HKCU\Software\Rime\Weasel\RimeUserDir`，未配置时使用 `%APPDATA%\Rime`。若自定义目录不可用，会明确报错，不会悄悄换成另一份用户数据。
- **真实 Rime 会话。** 方案列表和当前方案来自 librime，候选窗口与设置中心共用同一会话。请勿同时运行两个服务写入同一用户词库。

若此前只在 v1.0.0 压缩包的 `user_dicts` 中修改过配置，请先备份，再按需合并至自己的 Rime 用户目录；不要直接覆盖原目录。

### 停止、恢复和卸载

| 操作 | 入口 |
| --- | --- |
| 停止 Fluent | 托盘「退出」或 `stop.bat` |
| 打开设置中心 | 托盘「输入法设置」或 `settings.bat` |
| 完全卸载 Fluent | `uninstall_restore.bat`（可能需 UAC 授权） |

正常退出或启动失败时，若 Fluent 暂停过官方服务，将尝试重启它；若原键盘仍可用且你未手动切换，将尝试切回原键盘。异常退出后，可从官方小狼毫安装目录运行 `start_service.bat` 并按 Win + 空格选回原版。若卸载时 DLL 仍被应用占用，请注销 Windows 后清理残留文件。多用户电脑请先确认其他用户已退出 Fluent。

## 常见问题

| 现象或退出码 | 处理方式 |
| --- | --- |
| 缺少 DLL 或数据文件 | 完整解压 ZIP，并运行下方只读检查 |
| 注册失败 / 已有不同版本 | 检查 UAC 授权；先从旧版目录卸载 Fluent。实验版的同名注册会触发保护，避免直接覆盖 |
| 4：旧服务未停止 | 从官方小狼毫托盘正常退出再重试 |
| 5：Rime 数据不可用 | 检查用户目录、盘符及权限，确认已有可用且已部署的方案 |
| 8 / 9：IPC / TSF 激活失败 | 检查中文（简体，中国）输入语言是否启用、确认使用 x64 应用，查看提示中的启动日志 |
| 无法回到原版 | 运行官方小狼毫的 `start_service.bat`，再按 Win + 空格 |

检查 ZIP 解压的内容（不会注册组件或启动输入服务）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\service.ps1 -Action Check
```

校验下载文件，可与 Release 附带的 `.sha256` 对照：

```powershell
Get-FileHash .\weasel-fluent-v1.1.0-windows-x64.zip -Algorithm SHA256
```

反馈时请附 Windows 版本、应用架构、复现步骤、退出码，以及脱敏的报错。**不要上传个人用户词库或同步数据。**

## 从源码构建

需要 Visual Studio C++ x64 工具链、Qt 6.8.2（MSVC x64）、xmake、Python 3，以及一份干净的官方小狼毫 x64 安装（0.17.4）。在 Visual Studio Developer PowerShell 中，按实际路径调整 Qt：

```powershell
git clone https://github.com/bpmstall/weasel-fluent.git
cd weasel-fluent
$env:QTDIR = 'C:\Qt\6.8.2\msvc2022_64'
$env:Path = "$env:QTDIR\bin;$env:Path"
xmake f -a x64 -m release --qt="$env:QTDIR"
xmake build -a
```

### 测试与打包

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tests\installer.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File .\scripts\package_dist.ps1
$zip = Get-Item .\dist\weasel-fluent-v1.1.0-windows-x64.zip
python .\tests\release.py $zip.FullName
$bundle = Join-Path $zip.DirectoryName 'verify'
Expand-Archive -LiteralPath $zip.FullName -DestinationPath $bundle
.\build\windows\x64\release\rime-integration.exe $bundle
(Start-Process "$bundle\weasel-fluent-cpp-qt.exe" -ArgumentList '--verify' -Wait -PassThru).ExitCode
```

打包脚本支持 `-BuildDir`、`-RimeRoot`、`-QtDir`、`-RuntimeDir`（Visual Studio x64 CRT 目录）及 `-OutputDir`，使用空暂存目录，拒绝覆盖同名 ZIP。请从干净的官方资源目录打包，不要把个人数据放进共享目录。安装流程测试采用模拟系统操作，Rime 集成测试使用临时用户目录；实际 UAC、输入法切换、输入上屏、停止及卸载仍需 Windows 实机验收。

### 自动构建与发版

[Windows x64 CI](https://github.com/bpmstall/weasel-fluent/actions/workflows/windows-x64.yml) 在发往 `main` 的 PR、`main` / `ci/**` 分支推送和版本标签推送时自动构建。它运行安装流程模拟、ZIP 与 SHA256 校验、TSF COM 所有权检查、librime 集成测试及程序自检，并在 Actions 的运行详情中保留通过测试的 ZIP 与校验文件 14 天。CI 不注册输入法或修改系统设置；UAC、Win + 空格、实际输入和恢复原版仍需实机验收。

发版时先同步更新 `xmake.lua` 和 `CMakeLists.txt` 中的版本号，将改动提交到 `main`，确认 CI 通过后再创建并推送对应标签（下例仅演示版本 1.2.0）：

```powershell
git tag -a v1.2.0 -m "Weasel Fluent v1.2.0"
git push origin v1.2.0
```

流水线仅为与源码版本一致、且指向 `main` 历史的正式 `vX.Y.Z` 标签发布测试过的 ZIP 和 SHA256；已有 Release 不会被覆盖。

### 调试入口

| 参数 | 功能 |
| --- | --- |
| 无参数 | 启动 TSF 服务（需先注册组件） |
| `--settings` / `--stop` | 打开运行中的设置中心 / 请求正常退出 |
| `--demo` / `--capture` | 以模拟数据运行界面 / 导出界面截图 |
| `--theme light` / `--theme dark` / `--theme system` | 指定主题 |
| `--verify` / `--benchmark` | 自检 / 性能测试 |
| `--hook` | 旧式全局键盘钩子兼容性调试，不是默认输入模式 |

## 技术栈与开源许可

- **输入引擎：** [librime](https://github.com/rime/librime)，复用 [小狼毫](https://github.com/rime/weasel) 的 Rime 方案与共享数据。
- **Windows 输入：** TSF COM 组件与本地 IPC。
- **界面：** C++17、[Qt 6.8.2](https://download.qt.io/archive/qt/6.8/6.8.2/single/)、[Fluent-Qt](https://github.com/CalvinHxx/Fluent-Qt)。
- **构建：** [xmake](https://xmake.io/)。

项目源码遵循 [MIT License](LICENSE)。发行包还包含 [OpenCC](https://github.com/BYVoid/OpenCC) 等第三方组件，许可见包内 `licenses` 目录及相应许可文件。
