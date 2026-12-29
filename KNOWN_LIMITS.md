# 已知限制与未解决问题

按影响排序；每条给出原因与当前行为，均不伪造为已完成。

## 功能限制

1. **缩进参考线无视觉效果**：Raven 无 indent guides API（Raven 无对应 API）。设置项 `indent_guides` 会持久化并在设置面板显示，但不绘制参考线。
2. **列选区视觉**：
   - 使用 Raven 原生多选区高亮，不是独立矩形框（无编辑器行高/字符宽/滚动偏移查询 API）。
   - 选区超过 512 行时不再创建逐行原生光标（10k 行原生多光标实测约 3.8s），改为单光标 + 状态栏 `[COL left:right]`；编辑/剪贴板/撤销语义不变。
   - 短行在原生选区视觉上截断到行尾；列模型保留目标列用于插入/粘贴补齐。
   - 列边界落在 Tab 内部时按 Tab 边界取整（删除/替换会涉及整个 Tab）。
3. **UTF-8 宽字符列宽（P2 未完成）**：UTF-8 按 Unicode 码点计 1 列，东亚宽字符（如中文）未按 2 列计算；组合字符/零宽字符也未特殊处理。
4. **CRLF/LF 混合行尾**：可检测并在状态栏显示 `Mixed (CRLF/LF)`；保存时 `EOL_MIXED` 与 `EOL_LF` 均按 LF 写出（CRLF 文件保持 CRLF）。Raven 内部只保存 `\n`，无法逐行保留混合行尾。
5. **缩进宽度与 Tab 宽度**：`indent_type=spaces` 时 Raven `tab_size=indent_width`（Enter/Tab 缩进按 indent_width，已有 Tab 字符显示也按 indent_width）；`indent_type=tabs` 时 `tab_size=tab_width`。两者无法在 spaces 模式下同时独立生效。
6. **编辑器原生键优先于窗口快捷键**：Ctrl+C/X/V/A/Z/Y/F/H/G/D/Slash/Space、F3/Shift+F3、Ctrl+Shift+L、Ctrl+Alt+Up/Down、Ctrl+Shift+[ / ] 由 Raven 编辑器先处理；重绑这些键不会改变编辑器内行为（设置面板有提示）。行编辑动作与 Ctrl+G 通过事件前置钩子按 keymap 消费，重绑后生效。
7. **Alt+左键拖拽的实现依赖**：事件前置钩子修改 `REvent.modifiers`（Raven `src/widget/events.c` 传入非 const 事件对象）以复用原生 Alt+Shift 拖拽。上游若改为只读拷贝则此路径失效，需退回仅 Alt+Shift+拖拽。
8. **自动缩进关闭**：仅拦截无修饰 Enter 插入纯换行；列模式 Enter 仍退出列模式。开启时走 Raven 原生缩进（仅在有语言时缩进）。
10. **Find in Files**：仅扫描单层目录（不递归）、跳过隐藏文件与 >64MB 文件；StringZilla 仅用于此预扫描，未实现高亮关键词预扫描；不替代编辑器内查找。
11. **多光标（非列模式）**：行编辑动作只作用于主光标。
12. **混合行尾/大文件性能**：10MB 文本在默认软件后端下实测首窗约 0.06s、CPU 结束约 0.15s、RSS 约 42MiB；行文本采用连续 arena 批量加载，100MB 未重新测量。

## DPI 与菜单

- **右键菜单**：右键菜单仅绑定在文本编辑区（撤销/重做/剪切/复制/粘贴/全选/查找/替换）；标签栏、状态栏等其它区域没有右键菜单。
- **界面动画**：为避免远程桌面/低配环境逐帧重绘，界面弹簧动画与光标闪烁关闭，光标移动/切换为即时定位且保持常亮，空闲时不触发定时重绘；没有动画/闪烁开关。
- **窗口大小**：设置项 `window_width`（400–7680）、`window_height`（300–4320）与 `remember_window_size`（默认开启）；开启时关闭/退出保存当前窗口大小并在下次启动恢复，关闭时手动调整大小不写入配置；窗口最终尺寸仍受窗口管理器与屏幕可用区域限制。
- **窗口模式**：设置项 `window_mode=tabs|single`（默认 `tabs` 多标签页）；单窗口模式只保留一个文档，新建/打开会替换当前文档并走未保存确认，从多标签页切到单窗口会关闭未修改的其它标签，若其它标签有未保存修改则拒绝切换并提示先保存或关闭。
- **系统 DPI**：Linux X11 由 `Xft.dpi` 决定缩放（如 144 → 1.5×；缺失时尝试 `GDK_SCALE`、`QT_SCALE_FACTOR`、`xdpyinfo` 分辨率）；Windows 通过 manifest 声明 PerMonitorV2，由 Raven 随显示器 DPI 缩放。设置项 `ui_scale` 可在系统 DPI 之上追加 100%–200% 缩放。
- **菜单高度**：Raven 的弹出菜单限制在窗口范围内且不支持滚动；为适配高 DPI/小窗口，编辑菜单的行操作放入“行操作”子菜单，查找文件与设置放入“工具”菜单，避免菜单底部被裁剪。
- **字体大小只作用于编辑器**，界面字号保持平台外观默认；界面字体族随“字体”设置变化。

## 字体 / 主题 / 编码

- **主题**：默认跟随系统（Windows 读取 `AppsUseLightTheme` 注册表；Linux 检查 `GTK_THEME` 与 `~/.config/gtk-3.0/settings.ini`，其它桌面环境无法检测时按亮色）。可在设置中强制亮色/暗色。界面使用平台原生外观（Windows 为 Windows look / Segoe UI，Linux 为 GNOME look 及系统字体），菜单字体随系统/所选字体。
- **字体**：可设置字体族（Linux 通过 fontconfig 解析，Windows 内置常用字体表并支持字体文件路径）与字号（6–48，作用于编辑器文本）；界面控件字体随字体族变化。字体无效时回退默认字体并在状态栏提示。字体大小只作用于编辑器，界面字号保持平台外观默认。
- **Windows 软件 Vulkan（可选回退）**：默认使用 Win32 GDI CPU 软件渲染，不依赖 Vulkan/显卡；仅在 `RAVEN_BACKEND=vulkan` 时使用 Vulkan，发布 zip 随包附带 `vulkan-1.dll`、`vulkan_lvp.dll`、`lvp_icd.x86_64.json` 供无显卡机器自动回退。源码构建需自行将上述文件放到 exe 同目录（可用 `scripts/fetch-lavapipe.sh` 获取）。

## 多语言 / 主题 / 编码（阶段 9）

- **语言切换需重启**：`language` 设置保存后提示“重启编辑器后生效”，运行中不重建菜单/文档；默认 `auto` 按系统 locale 检测（仅 `zh*` 判为中文，`C`/`POSIX`/空均英文）。
- **Raven 内置文件对话框**：Raven 自带的文件选择/保存对话框内部文案由 Raven 提供，不在本应用 i18n 范围内；应用自有的消息框、查找条、设置/跳转/在文件中查找对话框均已本地化。
- **主题仅亮色/暗色**：未提供玻璃/高对比度等其它 Raven 主题选项。
- **编码边界**：
  - 不做 BOM 识别（UTF-8 BOM 会作为 U+FEFF 保留在文本开头，保存时原样写回）。
  - 默认 `utf8` 模式下合法 UTF-8 优先；二进制或非 UTF-8 文本会依次尝试 GBK、ANSI，若内容恰为合法 GBK 字节则按 GBK 解码（可能不是原意）。
  - ANSI 兜底在 Linux 按 Latin-1 处理（中文 Windows 的 ANSI=GBK 已优先由 GBK 路径覆盖；纯 ANSI 非 GBK 字节按 Latin-1 映射）。
  - GBK/ANSI 保存时无法表示的字符替换为 `?`（有损）。
  - 已打开文档保留其检测/创建时的编码；修改 `encoding` 设置只影响之后打开/新建的文档。
  - Windows 编码分支使用 `MultiByteToWideChar`，已在 Windows 10 LTSC 虚拟机验证打开 GBK 文件。
  - UTF-16 或含 NUL 字节的二进制文件：编辑器文本以 NUL 结尾，遇到 NUL 会被截断；仅支持 UTF-8/GBK/ANSI 文本。

## 平台与验证范围

13. **验证平台**：Linux/X11（Devuan 5）与 Windows 10 LTSC 虚拟机均已实机验证；默认分别使用 X11 CPU 软件渲染（MIT-SHM/XPutImage）与 Win32 GDI CPU 软件渲染，`RAVEN_BACKEND=vulkan` 保留 Vulkan 路径。
14. **系统保留键清单固定**：仅拒绝内置列表（Alt+F4、Alt+Tab、Alt+Shift+Tab、Super+Tab/L/L+Shift/D、Ctrl+Alt+Delete、Ctrl+Alt+Backspace、PrintScreen）；桌面环境自定义快捷键不在检测范围。
15. **设置面板快捷键捕获**：仅支持键盘和弦；列模式固定手势只展示不可重绑；捕获期间焦点移到对话框根，Esc 取消。
16. **无自动保存/崩溃恢复/会话恢复**（不属需求范围）；关闭未保存标签或退出时有确认对话框。
17. **文件对话框**：GUI 使用 Raven `Rfile_dialog_open/save`（依赖桌面环境/平台实现）；headless 测试通过直接路径 API 验证。

## 已实测失败/修正记录（保留证据）

- 10k 行逐行原生多光标视觉同步初版耗时 3,834 ms（目标 <100ms），已按 D-003a 加 512 行上限，现列操作 3.5–5.5 ms。
- StringZilla 首次接入未在消费方定义 `SZ_DYNAMIC_DISPATCH=1`，头文件退回内联串行实现，100MB 扫描 20.4 ms（慢于 memmem 11.2 ms）；修正后 7.1–7.7 ms。
- 窗口有效性误用 `Rwidget_is_valid` 导致窗口快捷键未注册（registered=0），修正为 `Rwindow_is_valid` 并加入 `test_keymap` 回归。
- 阶段 5 遗漏 `Raction_bind` 导致窗口快捷键无动作，已补 `app_bind_actions` 并回归。
- ASan/UBSan 测试在系统预加载 `libgtk3-nocsd.so.0` 时需 `LD_PRELOAD=$(gcc -print-file-name=libasan.so)`；测试本身 0 失败。

- **软件渲染后端（默认）**：默认使用 CPU 软件光栅化（RECT/GLYPH/SHADOW/LINE/TRIANGLE/CURVE）；GLASS/BLUR/SHADER 退化为圆角矩形填充、不绘制 viewport 回调；本应用不使用这些特性，界面与 Vulkan 后端一致。可通过 `RAVEN_BACKEND=vulkan` 切回 Vulkan。
- **可访问性文本截断**：文本编辑器的 AT-SPI 描述最多 64KB（按行读取），超大文档的可访问性文本被截断到 64KB；编辑、保存与显示行为不受影响。
- **mimalloc 默认关闭**：`ENABLE_MIMALLOC` 默认 OFF（开启会增加常驻内存并拖慢启动），仅作为可选构建开关保留。

- **渲染后端切换**：设置项 `renderer=software|vulkan`（默认 `software`）重启生效，不支持运行中热切换；选择 `vulkan` 失败会自动回退软件渲染并在状态栏提示；`RAVEN_BACKEND=software|vulkan|null` 环境变量优先于配置。

- **旧 CPU 兼容版**：标准版含 StringZilla（AVX/AVX2/AVX-512 内核），不支持 AVX 的旧 x86-64 CPU（如 HP ProBook 4421s / Arrandale）请使用 `_compat.deb`：x86-64 SSE2 基线构建，无 AVX/SSE4/BMI/AES 指令，StringZilla 关闭（Find in Files 回退 libc `memmem`）。
