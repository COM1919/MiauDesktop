#pragma once
#include "../Framework.h"
#include "../Component.h"

// 托盘图标自定义消息
#define WM_TRAYICON (WM_USER + 100)

namespace AppSettings
{
    inline NOTIFYICONDATAW g_nid = {};    // 托盘图标数据
    inline HWND g_hWnd = nullptr;         // 托盘句柄

    // === 全局动画设置（缓存，启动时从配置加载，设置程序修改时写回配置并触发保存）===
    // 配置路径：Settings.Animations.*（挂在配置根节点，非组件名下）
    inline bool g_animEnabled = true;    // 是否启用组件动画
    inline float g_animSpeed = 1.0f;     // 动画速度倍速
    inline int g_animEaseIndex = 5;      // 优先动画公式索引：0 = Lerp（指数平滑），1..8 = GuiEase(索引-1)，默认 OutCubic

    // === 外观设置（缓存，启动时从配置加载）===
    // 配置路径：Settings.Theme.Mode / Settings.Background.Style（挂在配置根节点）
    inline int g_themeMode = 0;          // 主题模式：0 = 跟随系统，1 = 暗色，2 = 亮色
    inline int g_backgroundStyle = 3;    // 背景样式：0 = 不透明，1 = 液体玻璃，2 = 毛玻璃，3 = 半透明
    inline int g_backdropSource = 0;     // 玻璃背景数据源：0 = 实时桌面，1 = 静态壁纸
    inline bool g_effectiveDark = true;  // 当前实际生效的主题（由模式计算得出）
    inline bool g_themeChanged = false;  // 主题是否刚变化（主循环据此刷新 ImGui 样式）

    // === 启动设置 ===
    inline bool g_autoStart = false;     // 开机自动启动 MiauDesktop（默认关闭）

    // 主循环钩子
    void PostDraw();                 // 每帧绘制结束后调用（编辑模式辅助线与按钮）
    void PreDraw();                  // 每帧绘制开始前调用（编辑模式拖拽/缩放处理）
    void ResetToDefaultLayout();     // 恢复组件默认布局

    // 托盘
    void ShowTrayMenu();
    void RemoveTrayIcon();
    void InitTrayIcon(HWND hWnd);

    // 启动（或激活）独立的 WinUI3 设置程序
    void OpenSettingsApp();
    // 创建子进程作业对象，并清理上次残留的 MiauSettings（应在启动时调用一次）
    void InitChildProcessControl();
    // 写入/移除开机自启动注册表项
    void ApplyAutoStart(bool enabled);

    // 动画设置读取 API（供组件按需取用："优先"而非强制）
    bool IsAnimationEnabled();
    float GetAnimationSpeed();
    bool IsLerpPreferred();
    GuiBase::GuiEase GetPreferredEase();
    // 从配置加载全局设置（启动时调用）
    void LoadGlobalSettings();
    // 实时保存配置（各组件配置写回 + 全局配置写盘）
    void SaveConfigNow();

    // === 外观 / 主题 ===
    // 读取系统是否使用暗色应用主题（跟随系统时使用）
    bool IsSystemDarkMode();
    // 根据 g_themeMode / g_backgroundStyle 计算实际主题并同步到 GuiBase
    void ApplyThemeSettings();
    // 主循环每帧调用：跟随系统时轮询系统主题变化
    void UpdateTheme();
    // 取走"主题已变化"标记（返回 true 表示需要刷新 ImGui 样式）
    bool ConsumeThemeChanged();
}
