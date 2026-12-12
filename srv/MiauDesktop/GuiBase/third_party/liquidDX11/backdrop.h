// 来自 liquidDX11 (MIT)，见 NOTICE.md。
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <dxgi1_2.h>
#include <windows.h>

#include <vector>

namespace LiquidDX11
{
class Backdrop
{
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx, HWND overlay_hwnd);
    void Shutdown();

    // 实时模式：每帧调用；返回 false 表示这次没拿到画面（需要重建/重试）
    bool Capture();

    // 静态模式：用一张 RGBA 图像（屏幕尺寸）替换桌面源并立即模糊
    bool SetStaticImage(const unsigned char* rgba, int w, int h);

    // 覆盖用底图（壁纸）。用于把"位于本窗口上方"的其他窗口从捕获里抹掉，
    // 保证玻璃只透出本窗口下面的内容。
    bool SetPatcherImage(const unsigned char* rgba, int w, int h);
    // 设置屏幕坐标系下、位于本窗口上方的窗口矩形
    void SetOcclusionRects(const RECT* rects, int count);
    // 让本窗口从桌面捕获中消失；窗口显示之后再调用一次通常才能成功
    bool TryExcludeCapture();

    ID3D11ShaderResourceView* heavySRV() const { return heavy_.srv; }
    ID3D11ShaderResourceView* softSRV()  const { return soft_.srv;  }
    int width()   const { return out_w_; }
    int height()  const { return out_h_; }
    int originX() const { return out_x_; }
    int originY() const { return out_y_; }
    bool ok()     const { return heavy_.srv != nullptr && soft_.srv != nullptr; }
    bool hasCaptured() const { return captured_once_; }
    bool captureExcluded() const { return capture_excluded_; }

private:
    struct RT
    {
        ID3D11Texture2D* tex = nullptr;
        ID3D11RenderTargetView* rtv = nullptr;
        ID3D11ShaderResourceView* srv = nullptr;
        int w = 0, h = 0;
    };

    bool CreateRT(RT& rt, int w, int h, DXGI_FORMAT fmt, bool want_rtv, bool want_srv);
    void ReleaseRT(RT& rt);
    bool CreateChain(int W, int H);
    void ReleaseChain();
    bool CreateDuplication();
    void ReleaseDuplication();
    bool CompileBlurShaders();
    bool CompilePatchShaders();
    void BlurPass(ID3D11PixelShader* ps, ID3D11ShaderResourceView* src,
                  const RT& dst, int src_w, int src_h);
    void RunBlur();
    void PatchOcclusions();

    ID3D11Device*        dev_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    HWND                 hwnd_ = nullptr;
    IDXGIOutputDuplication* dupl_ = nullptr;
    IDXGIOutput1*           output1_ = nullptr;

    int out_w_ = 0, out_h_ = 0, out_x_ = 0, out_y_ = 0;
    RT  desktop_;
    DXGI_FORMAT desktop_fmt_ = DXGI_FORMAT_B8G8R8A8_UNORM;
    RT  down_[6];
    RT  up_[5];
    RT  soft_;
    RT  heavy_;

    ID3D11VertexShader*    vs_full_ = nullptr;
    ID3D11PixelShader*     ps_down_ = nullptr;
    ID3D11PixelShader*     ps_up_ = nullptr;
    ID3D11Buffer*          blur_cb_ = nullptr;

    // 遮挡修补（把上方窗口区域填回壁纸）
    ID3D11VertexShader*    patch_vs_ = nullptr;
    ID3D11PixelShader*     patch_ps_ = nullptr;
    ID3D11Buffer*          patch_cb_ = nullptr;
    RT                     patch_src_;
    std::vector<RECT>      occlusions_;

    ID3D11SamplerState*    sampler_ = nullptr;
    ID3D11BlendState*      blend_opaque_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11DepthStencilState* depth_off_ = nullptr;

    bool have_first_ = false;
    bool captured_once_ = false;
    bool capture_excluded_ = false;
    ULONGLONG last_dup_attempt_ = 0;
};
}
