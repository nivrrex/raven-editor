Raven Editor - Windows x86_64

运行：
  raven-editor.exe [文件...]

本目录文件：
  raven-editor.exe          主程序（内嵌图标与版本信息）
  vulkan-1.dll              Vulkan loader（Khronos Vulkan-Loader，Apache-2.0）
  vulkan_lvp.dll            Mesa lavapipe 软件 Vulkan 驱动（MIT）
  lvp_icd.x86_64.json       lavapipe 驱动清单
  LICENSES/                 第三方许可证

默认渲染（CPU 软件渲染）：
  程序默认使用 Win32 GDI 软件渲染，不需要显卡、Vulkan 驱动或随包 DLL，
  启动与常驻内存开销远低于 Vulkan 路径，适合普通桌面与远程桌面。

可选 Vulkan 渲染：
  在设置面板“渲染后端（重启生效）”选择 Vulkan，或在配置文件中写 renderer=vulkan，
  或设置环境变量 RAVEN_BACKEND=vulkan 后使用 Vulkan（环境变量优先）；无独立显卡/无 Vulkan
  驱动的机器会自动使用随包的软件 Vulkan 驱动（lavapipe）：
  1) 检测到 exe 同目录存在上述驱动文件且系统没有其它 Vulkan 驱动时，
     自动注册到 HKLM\SOFTWARE\Khronos\Vulkan\Drivers（需要管理员权限）
     并设置 VK_ICD_FILENAMES/VK_DRIVER_FILES；
  2) 若系统有 Vulkan 驱动但初始化失败，则自动回退到随包 lavapipe 重试。
  无图形环境可用：set RAVEN_BACKEND=null 后运行（无窗口，用于脚本/测试）。

配置文件：%APPDATA%\raven-editor\config.ini
