# Raven Editor

基于 [Raven](https://github.com/oscar-soirey/Raven) 的 C11 桌面文本编辑器，支持 Linux 与 Windows。

## 下载与运行

从 Releases 下载对应平台的安装包：

- **Linux（.deb）**：提供两个版本（安装方式相同，二选一）：
  - 性能版：`raven-editor_0.1.0-99_amd64.deb`（含 StringZilla，面向支持 AVX 的新机器）
  - 兼容版：`raven-editor_0.1.0-99_amd64_compat.deb`（x86-64 SSE2 基线，无 AVX/SSE4/BMI，关闭 StringZilla；适用于 HP ProBook 4421s 等不支持 AVX 的旧机器）
  ```sh
  # 旧机器请把文件名换成兼容版
  sudo apt install ./raven-editor_0.1.0-99_amd64_compat.deb
  ```
  安装后：
  - 可执行文件：`/usr/bin/raven-editor`（命令行 `raven-editor [文件...]`）
  - 桌面入口：`/usr/share/applications/raven-editor.desktop`（菜单中显示为 **Raven Editor / Raven 编辑器**，支持用 `%F` 打开文本文件，关联常见文本/代码 MIME 类型）
  - 图标：`/usr/share/icons/hicolor/256x256/apps/raven-editor.png` 与 `scalable/apps/raven-editor.svg`
  - 依赖：`libc6`、`libx11-6`、`libxext6`
  - 卸载：`sudo apt remove raven-editor`
- **Windows**：`raven-editor-windows-x86_64.zip`，解压后运行 `raven-editor.exe`

Linux 需要 X11 与 libXext（MIT-SHM；不可用时自动回退 XPutImage）；Windows 默认使用 Win32 GDI 软件渲染。默认后端为内置 CPU 软件渲染器，不加载 Vulkan/LLVM、不需要显卡或 GPU 驱动；可在设置面板“渲染后端（重启生效）”选择软件渲染或 Vulkan（GPU），或设 `RAVEN_BACKEND=software|vulkan` 覆盖配置；Vulkan 初始化失败会自动回退软件渲染（Windows 包内仍附 lavapipe 作为 Vulkan 回退）。无图形环境可设 `RAVEN_BACKEND=null` 运行无头模式。

## 功能

- 文档模式：多标签页（默认）或单窗口（一次显示一个文档，新建/打开替换当前文档并提示保存未保存修改）；新建/打开/保存/另存/关闭，未保存提示，原子写盘；支持从文件管理器拖放文件或文本到窗口
- 语法高亮、撤销/重做、查找替换（Ctrl+F / Ctrl+H）、跳转行（Ctrl+G）
- 行编辑：Ctrl+K 删除行、Ctrl+D 复制行、Alt+PageUp/PageDown 移动行、Ctrl+Shift+Delete/Backspace 删到行尾/行首、Ctrl+/ 切换注释
- 列编辑：Alt+左键拖拽或 Shift+Alt+方向键矩形选择，列插入/删除/复制/粘贴，Esc 退出
- 高效 CPU 软件渲染：启动约 0.06s 到首窗、小文件常驻约 22MiB、10MB 文本约 42MiB；关闭界面弹簧动画与光标闪烁，光标即时定位并保持常亮，空闲时不重绘（低配机/远程桌面更省资源）；亮色主题编辑区纯白背景
- 右键菜单：编辑区右键提供撤销/重做、剪切/复制/粘贴/全选、查找/替换（含快捷键提示）
- 窗口大小：设置面板可设置窗口宽高（400–7680 × 300–4320），勾选“Remember window size”时关闭窗口自动保存当前大小并在下次启动恢复
- 设置面板：渲染后端（软件渲染/Vulkan，重启生效）、字体/字号、窗口模式（多标签页/单窗口）、界面缩放（在系统 DPI 之上，自动/100%–200%）、主题（跟随系统/亮色/暗色）、语言（中/英）、编码、缩进等，即时生效并保存到 INI
- 系统 DPI：Linux 跟随 X11 `Xft.dpi`（缺失时回退 GDK_SCALE/QT_SCALE_FACTOR/屏幕分辨率），Windows 为 PerMonitorV2 DPI 感知
- 可重绑快捷键
- 中/英双语（默认跟随系统），主题跟随系统亮/暗（也可在设置中强制亮色或暗色），字体与字号可设置
- 文件编码：UTF-8（默认）、GBK、ANSI 兜底；状态栏显示当前编码
- 大文件 mmap 加载 + 连续行文本 arena 紧凑存储；可选 StringZilla Find in Files 预扫描加速（mimalloc 默认关闭）

## 默认快捷键

| 操作 | 快捷键 |
|---|---|
| 新建 / 打开 / 保存 / 另存 / 关闭标签 | Ctrl+N / Ctrl+O / Ctrl+S / Ctrl+Shift+S / Ctrl+W |
| 撤销 / 重做 / 剪切 / 复制 / 粘贴 / 全选 | Ctrl+Z / Ctrl+Y / Ctrl+X / Ctrl+C / Ctrl+V / Ctrl+A |
| 查找 / 替换 / 跳转行 | Ctrl+F / Ctrl+H / Ctrl+G |
| 删除行 / 复制行 / 上移行 / 下移行 | Ctrl+K / Ctrl+D / Alt+PageUp / Alt+PageDown |
| 删到行尾 / 删到行首 / 切换注释 | Ctrl+Shift+Delete / Ctrl+Shift+Backspace / Ctrl+/ |
| 下一标签 / 上一标签 | Ctrl+Tab / Ctrl+Shift+Tab |

## 配置

- Linux：`$XDG_CONFIG_HOME/raven-editor/config.ini`（未设置时为 `~/.config/raven-editor/config.ini`）
- Windows：`%APPDATA%\raven-editor\config.ini`
- 示例：`docs/config.example.ini`

## 从源码构建

Linux（需要 `libx11-dev`、`libxext-dev`）：

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

Windows：使用 CMake + MinGW-w64 或 MSVC，构建时加 `-DENABLE_STRINGZILLA=OFF`（Windows 构建不含 StringZilla，回退到 memmem）；默认使用 GDI 软件渲染，`RAVEN_BACKEND=vulkan` 时回退到 Vulkan/随包 lavapipe。测试与基准仅 POSIX 构建启用。

依赖已随仓库提供：Raven 0.3.1、可选 mimalloc 3.7.3、StringZilla 5.3.2（见 `third_party/`；`ENABLE_MIMALLOC` 默认 OFF）。兼容旧 CPU 可加 `-DRAVEN_COMPAT_X86=ON`（强制关闭 StringZilla 并使用 x86-64 SSE2 基线编译）。

## 已知限制

见 `KNOWN_LIMITS.md`。

## 第三方与许可

见 `THIRD_PARTY.md` 与 `third_party/` 下的许可证文件。
