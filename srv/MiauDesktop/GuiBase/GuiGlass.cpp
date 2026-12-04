// GuiBase 扩展：组件背景（适配 liquidDX11）
#include "GuiGlass.h"

#include "third_party/liquidDX11/backdrop.h"
#include "third_party/liquidDX11/glass.h"
#include "../Stb/stb_image.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace
{
    GuiBase::Glass::BackdropStyle g_style = GuiBase::Glass::BackdropStyle::Translucent;
    GuiBase::Glass::BackdropSource g_source = GuiBase::Glass::BackdropSource::Realtime;

    LiquidDX11::Backdrop g_backdrop;
    LiquidDX11::Renderer g_renderer;

    HWND g_hwnd = nullptr;
    bool g_ready = false;
    bool g_forceStatic = false; // 无法从捕获中隐藏自身时，强制走静态壁纸

    std::vector<unsigned char> g_staticPixels;
    int g_staticW = 0;
    int g_staticH = 0;
    bool g_staticUploaded = false;

    ULONGLONG g_lastCapture = 0;
    bool g_lastDark = true;

    ImU32 White(float alpha)
    {
        return IM_COL32(255, 255, 255, (int)(std::clamp(alpha, 0.0f, 1.0f) * 255.0f));
    }

    void DrawBorder(ImDrawList* dl, const ImVec2& pos, const ImVec2& max, float radius,
                    const GuiBase::GuiThemeTokens& t)
    {
        const ImU32 border = GuiBase::WithAlpha(t.border, t.isDark ? 0.50f : 0.70f).ToImU32();
        dl->AddRect(pos, max, border, radius, ImDrawFlags_RoundCornersAll, 1.0f);
    }

    bool LoadWallpaper(std::vector<unsigned char>& rgba, int& w, int& h)
    {
        wchar_t path[MAX_PATH] = {};
        if (!SystemParametersInfoW(SPI_GETDESKWALLPAPER, MAX_PATH, path, 0) || path[0] == L'\0')
            return false;

        HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (file == INVALID_HANDLE_VALUE) return false;

        LARGE_INTEGER size = {};
        if (!GetFileSizeEx(file, &size) || size.QuadPart <= 0 || size.QuadPart > 128ll * 1024ll * 1024ll)
        {
            CloseHandle(file);
            return false;
        }

        std::vector<unsigned char> buf((size_t)size.QuadPart);
        DWORD read = 0;
        const BOOL ok = ReadFile(file, buf.data(), (DWORD)buf.size(), &read, nullptr);
        CloseHandle(file);
        if (!ok || read == 0) return false;

        int comp = 0;
        unsigned char* data = stbi_load_from_memory(buf.data(), (int)read, &w, &h, &comp, 4);
        if (data == nullptr) return false;
        rgba.assign(data, data + (size_t)w * h * 4);
        stbi_image_free(data);
        return true;
    }

    // 窗口隐藏时抓桌面，作为壁纸读取失败时的兜底
    bool CaptureDesktop(std::vector<unsigned char>& rgba, int& w, int& h)
    {
        w = GetSystemMetrics(SM_CXSCREEN);
        h = GetSystemMetrics(SM_CYSCREEN);
        if (w <= 0 || h <= 0) return false;

        HDC screen = GetDC(nullptr);
        if (screen == nullptr) return false;
        HDC mem = CreateCompatibleDC(screen);

        BITMAPINFO bi = {};
        bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth = w;
        bi.bmiHeader.biHeight = -h;
        bi.bmiHeader.biPlanes = 1;
        bi.bmiHeader.biBitCount = 32;
        bi.bmiHeader.biCompression = BI_RGB;

        void* bits = nullptr;
        HBITMAP bmp = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
        if (bmp == nullptr || bits == nullptr)
        {
            DeleteDC(mem);
            ReleaseDC(nullptr, screen);
            return false;
        }

        HGDIOBJ old = SelectObject(mem, bmp);
        const BOOL copied = BitBlt(mem, 0, 0, w, h, screen, 0, 0, SRCCOPY | CAPTUREBLT);
        SelectObject(mem, old);

        if (copied)
        {
            const unsigned char* src = static_cast<const unsigned char*>(bits);
            rgba.resize((size_t)w * h * 4);
            for (size_t i = 0; i + 3 < rgba.size(); i += 4)
            {
                rgba[i + 0] = src[i + 2];
                rgba[i + 1] = src[i + 1];
                rgba[i + 2] = src[i + 0];
                rgba[i + 3] = 255;
            }
        }

        DeleteObject(bmp);
        DeleteDC(mem);
        ReleaseDC(nullptr, screen);
        return copied != FALSE;
    }

    // 把壁纸按"覆盖"方式缩放到屏幕，得到玻璃 shader 需要的全屏底图
    bool BuildStaticPixels(std::vector<unsigned char>& out, int& outW, int& outH)
    {
        std::vector<unsigned char> src;
        int sw = 0, sh = 0;
        if (!LoadWallpaper(src, sw, sh))
        {
            if (!g_hwnd || IsWindowVisible(g_hwnd)) return false; // 别把自身拍进去
            if (!CaptureDesktop(src, sw, sh)) return false;
        }

        outW = GetSystemMetrics(SM_CXSCREEN);
        outH = GetSystemMetrics(SM_CYSCREEN);
        if (outW <= 0 || outH <= 0 || sw <= 0 || sh <= 0) return false;

        const float scale = std::max((float)outW / sw, (float)outH / sh);
        const float cropW = outW / scale;
        const float cropH = outH / scale;
        const float offX = (sw - cropW) * 0.5f;
        const float offY = (sh - cropH) * 0.5f;

        out.resize((size_t)outW * outH * 4);
        for (int y = 0; y < outH; ++y)
        {
            const float fy = offY + (y + 0.5f) / scale - 0.5f;
            const int y0 = std::clamp((int)std::floor(fy), 0, sh - 1);
            const int y1 = std::min(y0 + 1, sh - 1);
            const float ty = std::clamp(fy - y0, 0.0f, 1.0f);
            for (int x = 0; x < outW; ++x)
            {
                const float fx = offX + (x + 0.5f) / scale - 0.5f;
                const int x0 = std::clamp((int)std::floor(fx), 0, sw - 1);
                const int x1 = std::min(x0 + 1, sw - 1);
                const float tx = std::clamp(fx - x0, 0.0f, 1.0f);

                const unsigned char* a = &src[((size_t)y0 * sw + x0) * 4];
                const unsigned char* b = &src[((size_t)y0 * sw + x1) * 4];
                const unsigned char* c = &src[((size_t)y1 * sw + x0) * 4];
                const unsigned char* d = &src[((size_t)y1 * sw + x1) * 4];
                unsigned char* o = &out[((size_t)y * outW + x) * 4];
                for (int k = 0; k < 4; ++k)
                {
                    const float top = a[k] + (b[k] - a[k]) * tx;
                    const float bot = c[k] + (d[k] - c[k]) * tx;
                    o[k] = (unsigned char)(top + (bot - top) * ty);
                }
                o[3] = 255;
            }
        }
        return true;
    }

    bool EnsureStaticUploaded()
    {
        if (g_staticUploaded) return true;
        if (g_staticPixels.empty() && !BuildStaticPixels(g_staticPixels, g_staticW, g_staticH))
            return false;
        if (!g_backdrop.SetStaticImage(g_staticPixels.data(), g_staticW, g_staticH))
            return false;
        g_staticUploaded = true;
        return true;
    }

    void ConfigureMaterials(bool dark)
    {
        LiquidDX11::SetAppearance(dark ? 0 : 1);

        // 液体玻璃：尽量透明，让底下的实时画面自己透出来；投影交给着色器画
        LiquidDX11::MaterialParams& liquid = LiquidDX11::EditParams(LiquidDX11::Material::Regular);
        liquid.tint_rgb[0] = dark ? 0.16f : 0.97f;
        liquid.tint_rgb[1] = dark ? 0.16f : 0.98f;
        liquid.tint_rgb[2] = dark ? 0.20f : 1.00f;
        liquid.tint_opacity = dark ? 0.0f : 0.06f;
        liquid.brightness   = dark ? 0.12f : 0.62f;
        liquid.highlight    = 1.15f;
        liquid.shadow_strength = 0.55f;
        liquid.shadow_radius   = 46.0f;

        // 毛玻璃：重模糊 + 少量底色，亮色下必须真正提亮而不是只有一点灰
        LiquidDX11::MaterialParams& frosted = LiquidDX11::EditParams(LiquidDX11::Material::Thick);
        frosted.blur_mix = 1.0f;
        frosted.saturation = 1.15f;
        frosted.tint_rgb[0] = dark ? 0.14f : 0.97f;
        frosted.tint_rgb[1] = dark ? 0.14f : 0.98f;
        frosted.tint_rgb[2] = dark ? 0.18f : 1.00f;
        frosted.brightness = dark ? 0.12f : 0.58f;
        frosted.refr_strength = 8.0f;
        frosted.refr_band = 20.0f;
        frosted.tint_opacity = dark ? 0.30f : 0.28f;
        frosted.highlight = 0.75f;
        frosted.shadow_strength = 0.50f;
        frosted.shadow_radius   = 52.0f;
    }
}

namespace GuiBase
{
namespace Glass
{
    void SetBackdropStyle(BackdropStyle style)
    {
        g_style = style;
    }

    BackdropStyle GetBackdropStyle()
    {
        return g_style;
    }

    bool UsesGpuGlass(BackdropStyle style)
    {
        return style == BackdropStyle::LiquidGlass || style == BackdropStyle::Frosted;
    }

    bool UsesGpuBackground()
    {
        return g_ready && UsesGpuGlass(g_style);
    }

    void Initialize(HWND hwnd)
    {
        if (g_ready) return;
        g_hwnd = hwnd;

        ID3D11Device* device = RenderData::g_pd3dDevice;
        ID3D11DeviceContext* ctx = RenderData::g_pd3dDeviceContext;
        if (device == nullptr || ctx == nullptr) return;

        // 趁窗口还没显示，先缓存一张干净的桌面图给静态模式用
        BuildStaticPixels(g_staticPixels, g_staticW, g_staticH);

        const bool rendererOk = g_renderer.Init(device, ctx);
        const bool backdropOk = g_backdrop.Init(device, ctx, hwnd);
        g_ready = rendererOk && backdropOk;

        g_renderer.SetLights(308.6f, 0.474f, 130.4f, 0.490f);

        // 默认边缘参数偏保守，这里把高光/边缘反光提一点，玻璃感更明显
        LiquidDX11::GlassEdgeConfig ec;
        ec.specular_amt = 1.45f;
        ec.sheen_amt    = 1.35f;
        ec.ambient_rim  = 2.40f;
        ec.glow_weight  = 0.45f;
        g_renderer.SetEdgeConfig(ec);

        g_lastDark = Theme::IsCurrentDark();
        ConfigureMaterials(g_lastDark);

        // 无法把自身从捕获中排除时，直接退回静态模式，避免"照镜子"
        if (!g_backdrop.captureExcluded())
            g_forceStatic = true;

        if (g_source == BackdropSource::Static || g_forceStatic)
            EnsureStaticUploaded();
    }

    void Shutdown()
    {
        g_backdrop.Shutdown();
        g_renderer.Shutdown();
        g_ready = false;
        g_hwnd = nullptr;
        g_staticUploaded = false;
    }

    void SetBackdropSource(BackdropSource source)
    {
        g_source = source;
        if (!g_ready) return;

        if (source == BackdropSource::Static || g_forceStatic)
            EnsureStaticUploaded();
        else
            g_staticUploaded = false;
    }

    BackdropSource GetBackdropSource()
    {
        return g_source;
    }

    void RefreshStaticBackdrop()
    {
        g_staticUploaded = false;
        g_staticPixels.clear();
        if (!g_ready) return;
        BuildStaticPixels(g_staticPixels, g_staticW, g_staticH);
        EnsureStaticUploaded();
    }

    bool HasBackdrop()
    {
        return g_ready && g_backdrop.ok();
    }

    void NewFrame()
    {
        if (!g_ready) return;

        const bool dark = Theme::IsCurrentDark();
        if (dark != g_lastDark)
        {
            g_lastDark = dark;
            ConfigureMaterials(dark);
        }

        if (!UsesGpuGlass(g_style)) return;

        if (g_source == BackdropSource::Static || g_forceStatic)
        {
            EnsureStaticUploaded();
        }
        else
        {
            // 30Hz 捕获足够，省点 GPU
            const ULONGLONG now = GetTickCount64();
            if (now - g_lastCapture >= 33)
            {
                g_backdrop.Capture();
                g_lastCapture = now;
            }
            if (!g_backdrop.ok())
            {
                g_forceStatic = true;
                EnsureStaticUploaded();
            }
        }

        RECT rc = {};
        GetClientRect(g_hwnd, &rc);
        POINT origin = { 0, 0 };
        ClientToScreen(g_hwnd, &origin);

        const int winW = rc.right - rc.left;
        const int winH = rc.bottom - rc.top;
        ImVec2 cursor = ImGui::GetIO().MousePos;
        cursor.x -= (float)origin.x;
        cursor.y -= (float)origin.y;

        g_renderer.BeginFrame(winW, winH,
                             origin.x - g_backdrop.originX(),
                             origin.y - g_backdrop.originY(),
                             g_backdrop.width(), g_backdrop.height(), cursor);
    }

    void DrawComponentBackground(ImDrawList* drawList, ImVec2 pos, ImVec2 size, float radius)
    {
        if (drawList == nullptr || size.x <= 0.0f || size.y <= 0.0f) return;

        const GuiThemeTokens tokens = Theme::Current();
        const ImVec2 max(pos.x + size.x, pos.y + size.y);

        if (UsesGpuGlass(g_style) && g_ready)
        {
            LiquidDX11::Primitive p;
            p.cx = pos.x + size.x * 0.5f;
            p.cy = pos.y + size.y * 0.5f;
            p.hw = size.x * 0.5f;
            p.hh = size.y * 0.5f;
            p.corner_radius = radius;
            p.fade = 1.0f;
            p.elevate = 1.0f;
            p.material = (g_style == BackdropStyle::Frosted)
                             ? LiquidDX11::Material::Thick
                             : LiquidDX11::Material::Regular;
            g_renderer.Submit(p);
            return;
        }

        if (g_style == BackdropStyle::Opaque)
        {
            drawList->AddRectFilled(pos, max, tokens.surface.ToImU32(), radius,
                                    ImDrawFlags_RoundCornersAll);
            DrawBorder(drawList, pos, max, radius, tokens);
            return;
        }

        // 半透明（以及玻璃未就绪时的兜底）
        drawList->AddRectFilled(pos, max,
                                WithAlpha(tokens.surface, tokens.isDark ? 0.86f : 0.82f).ToImU32(),
                                radius, ImDrawFlags_RoundCornersAll);
        DrawBorder(drawList, pos, max, radius, tokens);
    }

    void RenderToTarget(ID3D11DeviceContext* ctx, ID3D11RenderTargetView* rtv, int width, int height)
    {
        if (!g_ready || ctx == nullptr || rtv == nullptr) return;
        if (!UsesGpuGlass(g_style) || !g_backdrop.ok()) return;

        ctx->OMSetRenderTargets(1, &rtv, nullptr);
        D3D11_VIEWPORT vp = {};
        vp.Width = (float)width;
        vp.Height = (float)height;
        vp.MaxDepth = 1.0f;
        ctx->RSSetViewports(1, &vp);

        g_renderer.Render(g_backdrop.heavySRV(), g_backdrop.softSRV());
    }
}
}
