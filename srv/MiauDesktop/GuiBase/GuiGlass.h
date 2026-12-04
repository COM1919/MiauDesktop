#pragma once

// GuiBase 扩展：组件背景
// 不透明 / 半透明由 ImGui 直接绘制；液体玻璃 / 毛玻璃使用第三方 liquidDX11
//（MIT，D3D11 + HLSL）渲染。背景数据源可选实时桌面或静态壁纸。

#include "GuiBase.h"

namespace GuiBase
{
namespace Glass
{
    enum class BackdropStyle
    {
        Opaque = 0,       // 不透明
        LiquidGlass = 1,  // 液体玻璃
        Frosted = 2,      // 毛玻璃
        Translucent = 3,  // 半透明
    };

    enum class BackdropSource
    {
        Realtime = 0,  // DXGI 桌面捕获（实时）
        Static = 1,    // 静态壁纸快照（低开销）
    };

    void SetBackdropStyle(BackdropStyle style);
    BackdropStyle GetBackdropStyle();
    bool UsesGpuGlass(BackdropStyle style);
    // 当前样式是否真的由 GPU 玻璃通道绘制（已初始化且不是不透明/半透明）
    bool UsesGpuBackground();

    // 需在 D3D 设备 / SwapChain 创建之后调用（窗口显示之前最好）
    void Initialize(HWND hwnd);
    void Shutdown();

    void SetBackdropSource(BackdropSource source);
    BackdropSource GetBackdropSource();
    // 重新读取壁纸并重建静态快照
    void RefreshStaticBackdrop();
    bool HasBackdrop();

    // 每帧在 ImGui::NewFrame() 之后调用：按需捕获桌面并开启玻璃帧
    void NewFrame();
    // 在 ImGui 绘制阶段调用：半透明/不透明画出来，玻璃样式提交面板
    void DrawComponentBackground(ImDrawList* drawList, ImVec2 pos, ImVec2 size, float radius);
    // ImGui::Render() 之后、ImGui_ImplDX11_RenderDrawData() 之前调用
    void RenderToTarget(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, int width, int height);
}
}
