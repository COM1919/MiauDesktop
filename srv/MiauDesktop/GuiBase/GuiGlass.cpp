// GuiBase 扩展：组件背景（适配 liquidDX11）
#include "GuiGlass.h"

#include "third_party/liquidDX11/backdrop.h"
#include "third_party/liquidDX11/glass.h"
#include "../Stb/stb_image.h"

#include <algorithm>
#include <climits>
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
    bool g_captureFallback = false; // 捕获连续失败：保持最后一帧，后台重试
    int g_captureFailures = 0;
    ULONGLONG g_lastCaptureRetry = 0;
    ULONGLONG g_lastExcludeTry = 0;

    // 上一帧各组件的可见矩形（窗口客户端坐标），用于收紧遮挡修补范围
    std::vector<ImVec4> g_componentRects;

    std::vector<unsigned char> g_staticPixels;
    int g_staticW = 0;
    int g_staticH = 0;
    bool g_staticUploaded = false;
    bool g_patcherUploaded = false;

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

    void UploadPatcher();

    bool EnsureStaticUploaded()
    {
        if (g_staticUploaded) return true;
        if (g_staticPixels.empty() && !BuildStaticPixels(g_staticPixels, g_staticW, g_staticH))
            return false;
        UploadPatcher();
        if (!g_backdrop.SetStaticImage(g_staticPixels.data(), g_staticW, g_staticH))
            return false;
        g_staticUploaded = true;
        return true;
    }

    // 把静态壁纸/桌面快照上传为"遮挡修补"底图
    void UploadPatcher()
    {
        if (g_staticPixels.empty() || g_patcherUploaded) return;
        if (g_backdrop.SetPatcherImage(g_staticPixels.data(), g_staticW, g_staticH))
            g_patcherUploaded = true;
    }

    // 这些是系统 Shell 的宿主/覆盖层，看起来存在但并不会真的遮挡桌面
    bool IsGhostWindowClass(const wchar_t* cls)
    {
        static const wchar_t* kSkip[] = {
            L"Progman", L"WorkerW",
            L"XamlExplorerHostIslandWindow", L"Windows.UI.Core.CoreWindow",
            L"MultitaskingViewFrame", L"ForegroundStaging",
            L"TaskListThumbnailWnd", L"Shell_InputSwitchTopLevelWindow",
            L"Windows.Internal.Shell.TabProxyWindow", L"NotifyIconOverflowWindow",
            L"DWM", L"Dwm"
        };
        for (const wchar_t* s : kSkip)
        {
            if (_wcsicmp(cls, s) == 0)
                return true;
        }
        return false;
    }

    // 收集所有位于本窗口上方（z-order 更高）的窗口矩形。
    // 这里全部用廉价的 Win32 查询，避免每帧的 DWM 往返拖慢主线程。
    void CollectOcclusionRects(HWND self, std::vector<RECT>& out)
    {
        out.clear();
        if (self == nullptr) return;

        for (HWND w = GetWindow(self, GW_HWNDPREV); w != nullptr; w = GetWindow(w, GW_HWNDPREV))
        {
            if (w == self || !IsWindowVisible(w) || IsIconic(w))
                continue;

            // 鼠标穿透的覆盖层并不是真正的视觉遮挡
            if (GetWindowLongW(w, GWL_EXSTYLE) & WS_EX_TRANSPARENT)
                continue;

            wchar_t cls[64] = {};
            GetClassNameW(w, cls, 64);
            if (IsGhostWindowClass(cls))
                continue;

            RECT r = {};
            if (!GetWindowRect(w, &r))
                continue;
            if (r.right <= r.left || r.bottom <= r.top)
                continue;

            // 外扩一点，把窗口阴影也抹掉，避免模糊把边缘颜色带进玻璃
            InflateRect(&r, 20, 20);
            out.push_back(r);
        }
    }

    // 把上层窗口矩形裁剪到"组件可见区域 + 模糊余量"内，避免影响无关区域
    void UpdateOcclusions(const POINT& origin)
    {
        static std::vector<RECT> windows;
        static std::vector<RECT> clipped;
        CollectOcclusionRects(g_hwnd, windows);
        clipped.clear();

        if (!g_componentRects.empty())
        {
            const LONG margin = 96;
            LONG left = LONG_MAX, top = LONG_MAX, right = LONG_MIN, bottom = LONG_MIN;
            for (const ImVec4& c : g_componentRects)
            {
                left   = std::min(left,   (LONG)c.x + origin.x);
                top    = std::min(top,    (LONG)c.y + origin.y);
                right  = std::max(right,  (LONG)(c.x + c.z) + origin.x);
                bottom = std::max(bottom, (LONG)(c.y + c.w) + origin.y);
            }
            left -= margin; top -= margin; right += margin; bottom += margin;

            for (const RECT& r : windows)
            {
                RECT i = {
                    std::max(r.left, left),
                    std::max(r.top, top),
                    std::min(r.right, right),
                    std::min(r.bottom, bottom)
                };
                if (i.right > i.left && i.bottom > i.top)
                    clipped.push_back(i);
            }
        }

        g_backdrop.SetOcclusionRects(clipped.data(), (int)clipped.size());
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

        // 遮挡修补底图（壁纸），用于把上层窗口从捕获中抹掉
        if (backdropOk)
            UploadPatcher();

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

        // 静态源：直接把壁纸作为背景（实时源会等窗口显示后再尝试自我排除）
        if (g_source == BackdropSource::Static)
            EnsureStaticUploaded();
    }

    void Shutdown()
    {
        g_backdrop.Shutdown();
        g_renderer.Shutdown();
        g_ready = false;
        g_hwnd = nullptr;
        g_staticUploaded = false;
        g_patcherUploaded = false;
        g_captureFallback = false;
        g_captureFailures = 0;
        g_lastExcludeTry = 0;
        g_componentRects.clear();
    }

    void SetBackdropSource(BackdropSource source)
    {
        g_source = source;
        if (!g_ready) return;

        if (source == BackdropSource::Static)
        {
            EnsureStaticUploaded();
        }
        else
        {
            g_staticUploaded = false;
            g_captureFallback = false;
            g_captureFailures = 0;
            g_lastExcludeTry = 0; // 重新尝试自我排除
        }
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
        g_patcherUploaded = false;
        UploadPatcher();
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

        RECT rc = {};
        GetClientRect(g_hwnd, &rc);
        POINT origin = { 0, 0 };
        ClientToScreen(g_hwnd, &origin);

        const int winW = rc.right - rc.left;
        const int winH = rc.bottom - rc.top;

        const ULONGLONG now = GetTickCount64();

        // 窗口显示后再尝试让自身从捕获中消失；隐藏状态下调用可能失败，
        // 以前这里失败一次就会永久走壁纸，现在每秒重试直到成功。
        if (!g_backdrop.captureExcluded() && now - g_lastExcludeTry >= 1000)
        {
            g_lastExcludeTry = now;
            g_backdrop.TryExcludeCapture();
        }

        if (g_source == BackdropSource::Static || !g_backdrop.captureExcluded())
        {
            // 静态源，或实在无法隐藏自身（会拍到镜子）时才用壁纸
            EnsureStaticUploaded();
        }
        else
        {
            UploadPatcher();

            // 还没成功抓到过任何画面时，先用壁纸垫着，避免出现灰块
            if (!g_backdrop.hasCaptured())
                EnsureStaticUploaded();

            if (g_captureFallback)
            {
                // 捕获停摆：保持最后一帧实时画面，后台重试重建，
                // 绝不把背景换成静态壁纸。
                if (now - g_lastCaptureRetry >= 500)
                {
                    g_lastCaptureRetry = now;
                    UpdateOcclusions(origin);
                    if (g_backdrop.Capture())
                    {
                        g_captureFallback = false;
                        g_captureFailures = 0;
                        g_lastCapture = now;
                    }
                }
            }
            else if (now - g_lastCapture >= 16)
            {
                // 遮挡收集放在捕获节拍里做：拖动窗口时 DWM 查询很贵，不能每帧跑
                UpdateOcclusions(origin);
                if (g_backdrop.Capture())
                {
                    g_captureFailures = 0;
                    g_staticUploaded = false; // desktop_ 已是实时画面
                }
                else if (++g_captureFailures >= 60) // 连续失败进入后台重试
                {
                    g_captureFallback = true;
                    g_lastCaptureRetry = now;
                }
                g_lastCapture = now;
            }
        }

        ImVec2 cursor = ImGui::GetIO().MousePos;
        cursor.x -= (float)origin.x;
        cursor.y -= (float)origin.y;

        g_renderer.BeginFrame(winW, winH,
                             origin.x - g_backdrop.originX(),
                             origin.y - g_backdrop.originY(),
                             g_backdrop.width(), g_backdrop.height(), cursor);

        // 本帧绘制组件时再重新登记，这里先清空（读取的是上一帧的矩形）
        g_componentRects.clear();
    }

    void DrawComponentBackground(ImDrawList* drawList, ImVec2 pos, ImVec2 size, float radius)
    {
        if (drawList == nullptr || size.x <= 0.0f || size.y <= 0.0f) return;

        // 记录组件区域，供下一帧把遮挡修补限制在玻璃附近
        g_componentRects.emplace_back(pos.x, pos.y, size.x, size.y);

        const GuiThemeTokens tokens = Theme::Current();
        const ImVec2 max(pos.x + size.x, pos.y + size.y);

        if (UsesGpuGlass(g_style) && HasBackdrop())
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
