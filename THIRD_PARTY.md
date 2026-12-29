# THIRD_PARTY

所有第三方组件均记录来源、版本/commit、许可、引入方式与编译开关。

| 组件 | 来源 | 版本 / commit | 许可 | 引入方式 | 编译开关 | 默认 |
|---|---|---|---|---|---|---|
| Raven | https://github.com/oscar-soirey/Raven | `c12d822baee176d777be0b3c2d5134bd2d7f1c61`（0.3.1） | Apache-2.0 | vendored 源码 `third_party/raven` | 必需（`add_subdirectory`） | 开启（必需） |
| mimalloc | https://github.com/microsoft/mimalloc | v3.7.3（commit `b6d7aea7fb5715860553ed358d8beccab6de7902`） | MIT | vendored 源码 `third_party/mimalloc`（CMake `add_subdirectory`，`MI_OVERRIDE=ON` 链接替换 malloc/free） | `ENABLE_MIMALLOC` | OFF（默认关闭以降低常驻内存与启动耗时；ASan/UBSan 构建自动关闭） |
| StringZilla | https://github.com/ashvardanian/StringZilla | v5.3.2（commit `3cd0f9bcab97912dd36ca4ca4253f1f46b33ef8e`） | Apache-2.0 | vendored 纯 C 部分 `third_party/stringzilla`（`include/stringzilla` + `c/stringzilla/*.c`，编译为静态库 `stringzilla_c`，仅用于 Find in Files 预扫描） | `ENABLE_STRINGZILLA` | ON |

## Raven 内置第三方组件（随 `third_party/raven/third_party` 一起 vendored）

| 组件 | 目录 | 许可文件 |
|---|---|---|
| lucide 图标 | `third_party/raven/third_party/lucide` | 见上游目录 |
| nanosvg | `third_party/raven/third_party/nanosvg` | 见上游目录 |
| roboto / roboto-mono 字体 | `third_party/raven/third_party/roboto*` | OFL |
| stb | `third_party/raven/third_party/stb` | 见上游目录 |
| wayland-protocols | `third_party/raven/third_party/wayland-protocols` | 见上游目录 |

Raven 自身的 `THIRD_PARTY.md`、`LICENSE`、`NOTICE` 已随 vendored 目录保留在 `third_party/raven/`。

## 本地修改（vendored Raven）

- `third_party/raven/src/widgets/text_editor.c`、`rich_text.c`、`textedit.c`：当 `Rset_animations_enabled(R_FALSE)` 时不再创建 0.5s 光标闪烁定时器，光标保持常亮且不产生定时重绘；用于降低远程桌面/低配环境开销。
- `third_party/raven/src/widgets/text_editor.c`：`Rtext_editor_set_text` 批量加载快路径使用连续行文本 arena 与精确行数组（不再为每行单独分配/倍增容量），外部文本不重复 `strdup`，CRLF 仍走原路径；编辑时按行惰性脱离 arena。
- `third_party/raven/src/core/accessibility.c`：文本编辑器的可访问性描述最多生成 64KB 并按行读取，避免大文件每帧生成/哈希整篇文本（AT-SPI 对超大文档的描述被截断到 64KB）。
- `third_party/raven/src/render/font.c`：`rvn_text_width` 增加 ASCII 直接 advance 表快路径，降低长文档布局/测量开销。

## 系统库

- 文件编码转换使用 glibc 的 `iconv`（POSIX，系统自带）做 GBK ⇄ UTF-8；ANSI 兜底为内置 Latin-1 映射；Windows 分支使用系统 `MultiByteToWideChar`。
- `src/sw_backend.c` 仅使用系统 Xlib/Xext（Linux MIT-SHM，缺失时退回 XPutImage）与 Win32 GDI，不引入新第三方库。

## 本仓库自有代码

- 仅 C11（不引入 C++、GTK、Qt、Scintilla、Tree-sitter、Electron、WebView）。
- 第三方库全部通过 CMake 开关引入；关闭开关后代码路径回退到标准库实现（allocator 回退 libc malloc/free，find-in-files 回退 glibc `memmem`）。
- `ENABLE_MIMALLOC=ON` 时 `bench` 通过 `mi_is_in_heap_region(malloc(...))` 验证 malloc 确实被替换（`mimalloc_override=1`）。
- `ENABLE_STRINGZILLA=ON` 时消费方（`editor_core`）必须定义 `SZ_DYNAMIC_DISPATCH=1`，否则头文件会退回内联串行实现（阶段 7 实测并修正）。
- `RAVEN_COMPAT_X86=ON` 用于旧 CPU 兼容构建：强制 `ENABLE_STRINGZILLA=OFF` 并添加 `-march=x86-64 -mtune=generic -mno-avx -mno-avx2 -mno-bmi -mno-bmi2 -mno-sse4.2 -mno-sse4.1 -mno-ssse3 -mno-popcnt -mno-fma -mno-aes -mno-pclmul`；发布包另提供 `_compat.deb`。
