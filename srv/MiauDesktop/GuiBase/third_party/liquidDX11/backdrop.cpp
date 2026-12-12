// 来自 liquidDX11 (MIT)，见 NOTICE.md。
// 桌面捕获 + Dual Kawase 模糊。
#include "backdrop.h"
#include "shaders.h"

#include <d3dcompiler.h>
#include <algorithm>
#include <cstring>

#pragma comment(lib, "d3d11.lib")
#pragma comment(lib, "dxgi.lib")
#pragma comment(lib, "d3dcompiler.lib")
#pragma comment(lib, "user32.lib")

#ifndef WDA_EXCLUDEFROMCAPTURE
#define WDA_EXCLUDEFROMCAPTURE 0x00000011
#endif

namespace LiquidDX11
{
bool Backdrop::Init(ID3D11Device* device, ID3D11DeviceContext* ctx, HWND overlay_hwnd)
{
    dev_ = device;
    ctx_ = ctx;
    hwnd_ = overlay_hwnd;

    // 让窗口自身不出现在桌面捕获里，避免"玻璃拍到玻璃"
    TryExcludeCapture();

    if (!CompileBlurShaders()) { Shutdown(); return false; }
    if (!CompilePatchShaders()) { Shutdown(); return false; }

    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 16;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    if (FAILED(dev_->CreateBuffer(&bd, nullptr, &blur_cb_))) { Shutdown(); return false; }

    D3D11_SAMPLER_DESC sd = {};
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
    sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
    sd.MaxLOD = D3D11_FLOAT32_MAX;
    if (FAILED(dev_->CreateSamplerState(&sd, &sampler_))) { Shutdown(); return false; }

    D3D11_BLEND_DESC bdesc = {};
    bdesc.RenderTarget[0].BlendEnable = FALSE;
    bdesc.RenderTarget[0].RenderTargetWriteMask = D3D11_COLOR_WRITE_ENABLE_ALL;
    if (FAILED(dev_->CreateBlendState(&bdesc, &blend_opaque_))) { Shutdown(); return false; }

    D3D11_RASTERIZER_DESC rd = {};
    rd.FillMode = D3D11_FILL_SOLID;
    rd.CullMode = D3D11_CULL_NONE;
    rd.DepthClipEnable = TRUE;
    if (FAILED(dev_->CreateRasterizerState(&rd, &raster_))) { Shutdown(); return false; }

    D3D11_DEPTH_STENCIL_DESC dd = {};
    dd.DepthEnable = FALSE;
    dd.StencilEnable = FALSE;
    if (FAILED(dev_->CreateDepthStencilState(&dd, &depth_off_))) { Shutdown(); return false; }

    CreateDuplication();
    if (!up_[0].srv)
    {
        int W = ::GetSystemMetrics(SM_CXSCREEN);
        int H = ::GetSystemMetrics(SM_CYSCREEN);
        if (W <= 0) W = 1920;
        if (H <= 0) H = 1080;
        out_x_ = 0;
        out_y_ = 0;
        CreateChain(W, H);
    }

    // 首帧可能需要多试几次，Duplication 刚创建时不一定马上有图
    for (int i = 0; i < 8 && !have_first_; ++i)
        Capture();
    return true;
}

void Backdrop::Shutdown()
{
    ReleaseDuplication();
    ReleaseChain();
    ReleaseRT(patch_src_);
    occlusions_.clear();
    captured_once_ = false;
    have_first_ = false;
    if (patch_cb_)     { patch_cb_->Release();     patch_cb_ = nullptr; }
    if (patch_ps_)     { patch_ps_->Release();     patch_ps_ = nullptr; }
    if (patch_vs_)     { patch_vs_->Release();     patch_vs_ = nullptr; }
    if (depth_off_)    { depth_off_->Release();    depth_off_ = nullptr; }
    if (raster_)       { raster_->Release();       raster_ = nullptr; }
    if (blend_opaque_) { blend_opaque_->Release(); blend_opaque_ = nullptr; }
    if (sampler_)      { sampler_->Release();      sampler_ = nullptr; }
    if (blur_cb_)      { blur_cb_->Release();      blur_cb_ = nullptr; }
    if (ps_up_)        { ps_up_->Release();        ps_up_ = nullptr; }
    if (ps_down_)      { ps_down_->Release();      ps_down_ = nullptr; }
    if (vs_full_)      { vs_full_->Release();      vs_full_ = nullptr; }
}

bool Backdrop::TryExcludeCapture()
{
    capture_excluded_ = ::SetWindowDisplayAffinity(hwnd_, WDA_EXCLUDEFROMCAPTURE) != FALSE;
    return capture_excluded_;
}

bool Backdrop::SetStaticImage(const unsigned char* rgba, int w, int h)
{
    if (dev_ == nullptr || rgba == nullptr || w <= 0 || h <= 0)
        return false;

    ReleaseDuplication();

    // 静态图也要带 RTV：之后恢复实时捕获时遮挡修补仍可写回这张纹理
    if (!CreateRT(desktop_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, true, true))
        return false;
    desktop_fmt_ = DXGI_FORMAT_R8G8B8A8_UNORM;
    ctx_->UpdateSubresource(desktop_.tex, 0, nullptr, rgba, (UINT)w * 4u, 0);

    if (down_[0].tex == nullptr || w != out_w_ || h != out_h_)
    {
        if (!CreateChain(w, h))
            return false;
    }

    out_w_ = w;
    out_h_ = h;
    out_x_ = 0;
    out_y_ = 0;
    RunBlur();
    have_first_ = true;
    return true;
}

bool Backdrop::SetPatcherImage(const unsigned char* rgba, int w, int h)
{
    if (dev_ == nullptr || rgba == nullptr || w <= 0 || h <= 0)
        return false;

    if (!CreateRT(patch_src_, w, h, DXGI_FORMAT_R8G8B8A8_UNORM, false, true))
        return false;
    ctx_->UpdateSubresource(patch_src_.tex, 0, nullptr, rgba, (UINT)w * 4u, 0);
    return true;
}

void Backdrop::SetOcclusionRects(const RECT* rects, int count)
{
    occlusions_.clear();
    if (rects == nullptr || count <= 0) return;
    occlusions_.assign(rects, rects + count);
}

bool Backdrop::CompileBlurShaders()
{
    ID3DBlob *vb = nullptr, *db = nullptr, *ub = nullptr, *err = nullptr;
    HRESULT hr;
    const size_t len = std::strlen(kBlurHLSL);

    hr = D3DCompile(kBlurHLSL, len, "BlurVS", nullptr, nullptr, "VSFull", "vs_5_0", 0, 0, &vb, &err);
    if (FAILED(hr)) { if (err) err->Release(); return false; }

    hr = D3DCompile(kBlurHLSL, len, "BlurDown", nullptr, nullptr, "PSDown", "ps_5_0", 0, 0, &db, &err);
    if (FAILED(hr)) { if (err) err->Release(); vb->Release(); return false; }

    hr = D3DCompile(kBlurHLSL, len, "BlurUp", nullptr, nullptr, "PSUp", "ps_5_0", 0, 0, &ub, &err);
    if (FAILED(hr)) { if (err) err->Release(); vb->Release(); db->Release(); return false; }

    bool ok = true;
    ok &= SUCCEEDED(dev_->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &vs_full_));
    ok &= SUCCEEDED(dev_->CreatePixelShader(db->GetBufferPointer(), db->GetBufferSize(), nullptr, &ps_down_));
    ok &= SUCCEEDED(dev_->CreatePixelShader(ub->GetBufferPointer(), ub->GetBufferSize(), nullptr, &ps_up_));
    vb->Release();
    db->Release();
    ub->Release();
    return ok;
}

bool Backdrop::CompilePatchShaders()
{
    ID3DBlob *vb = nullptr, *pb = nullptr, *err = nullptr;
    const size_t len = std::strlen(kPatchHLSL);

    HRESULT hr = D3DCompile(kPatchHLSL, len, "PatchVS", nullptr, nullptr, "VSPatch", "vs_5_0", 0, 0, &vb, &err);
    if (FAILED(hr)) { if (err) err->Release(); return false; }

    hr = D3DCompile(kPatchHLSL, len, "PatchPS", nullptr, nullptr, "PSPatch", "ps_5_0", 0, 0, &pb, &err);
    if (FAILED(hr)) { if (err) err->Release(); vb->Release(); return false; }

    bool ok = true;
    ok &= SUCCEEDED(dev_->CreateVertexShader(vb->GetBufferPointer(), vb->GetBufferSize(), nullptr, &patch_vs_));
    ok &= SUCCEEDED(dev_->CreatePixelShader(pb->GetBufferPointer(), pb->GetBufferSize(), nullptr, &patch_ps_));
    vb->Release();
    pb->Release();
    if (!ok) return false;

    D3D11_BUFFER_DESC bd = {};
    bd.ByteWidth = 32;
    bd.Usage = D3D11_USAGE_DYNAMIC;
    bd.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    bd.CPUAccessFlags = D3D11_CPU_ACCESS_WRITE;
    return SUCCEEDED(dev_->CreateBuffer(&bd, nullptr, &patch_cb_));
}

bool Backdrop::CreateRT(RT& rt, int w, int h, DXGI_FORMAT fmt, bool want_rtv, bool want_srv)
{
    ReleaseRT(rt);
    rt.w = w;
    rt.h = h;
    D3D11_TEXTURE2D_DESC td = {};
    td.Width = w;
    td.Height = h;
    td.MipLevels = 1;
    td.ArraySize = 1;
    td.Format = fmt;
    td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_DEFAULT;
    td.BindFlags = (want_rtv ? D3D11_BIND_RENDER_TARGET : 0) | (want_srv ? D3D11_BIND_SHADER_RESOURCE : 0);
    if (FAILED(dev_->CreateTexture2D(&td, nullptr, &rt.tex))) return false;
    if (want_rtv && FAILED(dev_->CreateRenderTargetView(rt.tex, nullptr, &rt.rtv))) return false;
    if (want_srv && FAILED(dev_->CreateShaderResourceView(rt.tex, nullptr, &rt.srv))) return false;
    return true;
}

void Backdrop::ReleaseRT(RT& rt)
{
    if (rt.srv) { rt.srv->Release(); rt.srv = nullptr; }
    if (rt.rtv) { rt.rtv->Release(); rt.rtv = nullptr; }
    if (rt.tex) { rt.tex->Release(); rt.tex = nullptr; }
    rt.w = rt.h = 0;
}

bool Backdrop::CreateChain(int W, int H)
{
    out_w_ = W;
    out_h_ = H;
    const DXGI_FORMAT F = DXGI_FORMAT_R8G8B8A8_UNORM;

    for (int k = 0; k < 6; ++k)
    {
        int w = std::max(1, W >> (k + 1));
        int h = std::max(1, H >> (k + 1));
        if (!CreateRT(down_[k], w, h, F, true, true)) return false;
    }
    for (int k = 0; k < 5; ++k)
    {
        if (!CreateRT(up_[k], down_[k].w, down_[k].h, F, true, true)) return false;
    }
    if (!CreateRT(soft_, W, H, F, true, true)) return false;
    if (!CreateRT(heavy_, W, H, F, true, true)) return false;

    const float grey[4] = { 0.5f, 0.5f, 0.5f, 1.0f };
    ctx_->ClearRenderTargetView(up_[0].rtv, grey);
    ctx_->ClearRenderTargetView(soft_.rtv, grey);
    ctx_->ClearRenderTargetView(heavy_.rtv, grey);
    return true;
}

void Backdrop::ReleaseChain()
{
    ReleaseRT(desktop_);
    for (auto& r : down_) ReleaseRT(r);
    for (auto& r : up_) ReleaseRT(r);
    ReleaseRT(soft_);
    ReleaseRT(heavy_);
}

bool Backdrop::CreateDuplication()
{
    ReleaseDuplication();

    IDXGIDevice* dxgi = nullptr;
    if (FAILED(dev_->QueryInterface(__uuidof(IDXGIDevice), (void**)&dxgi))) return false;
    IDXGIAdapter* adapter = nullptr;
    if (FAILED(dxgi->GetAdapter(&adapter))) { dxgi->Release(); return false; }
    dxgi->Release();

    RECT wr = {};
    ::GetWindowRect(hwnd_, &wr);
    POINT c = { (wr.left + wr.right) / 2, (wr.top + wr.bottom) / 2 };

    IDXGIOutput* chosen = nullptr;
    DXGI_OUTPUT_DESC chosen_desc = {};
    for (UINT i = 0; ; ++i)
    {
        IDXGIOutput* o = nullptr;
        if (adapter->EnumOutputs(i, &o) == DXGI_ERROR_NOT_FOUND) break;
        DXGI_OUTPUT_DESC od = {};
        o->GetDesc(&od);
        const RECT& dc = od.DesktopCoordinates;
        const bool inside = c.x >= dc.left && c.x < dc.right && c.y >= dc.top && c.y < dc.bottom;
        if (inside || chosen == nullptr)
        {
            if (chosen) chosen->Release();
            chosen = o;
            chosen_desc = od;
            if (inside) break;
        }
        else
        {
            o->Release();
        }
    }
    adapter->Release();
    if (chosen == nullptr) return false;

    const RECT& dc = chosen_desc.DesktopCoordinates;
    out_x_ = dc.left;
    out_y_ = dc.top;
    int W = dc.right - dc.left;
    int H = dc.bottom - dc.top;

    if (FAILED(chosen->QueryInterface(__uuidof(IDXGIOutput1), (void**)&output1_)))
    {
        chosen->Release();
        return false;
    }
    chosen->Release();

    if (FAILED(output1_->DuplicateOutput(dev_, &dupl_)))
        return false;

    if (down_[0].tex == nullptr || W != out_w_ || H != out_h_)
    {
        if (!CreateChain(W, H)) return false;
    }
    out_w_ = W;
    out_h_ = H;
    return true;
}

void Backdrop::ReleaseDuplication()
{
    if (dupl_)    { dupl_->Release();    dupl_ = nullptr; }
    if (output1_) { output1_->Release(); output1_ = nullptr; }
}

void Backdrop::BlurPass(ID3D11PixelShader* ps, ID3D11ShaderResourceView* src,
                        const RT& dst, int src_w, int src_h)
{
    ID3D11ShaderResourceView* nullsrv[2] = { nullptr, nullptr };
    ctx_->PSSetShaderResources(0, 2, nullsrv);
    ctx_->OMSetRenderTargets(1, &dst.rtv, nullptr);

    D3D11_VIEWPORT vp = {};
    vp.Width = (float)dst.w;
    vp.Height = (float)dst.h;
    vp.MaxDepth = 1.0f;
    ctx_->RSSetViewports(1, &vp);

    D3D11_MAPPED_SUBRESOURCE m;
    if (SUCCEEDED(ctx_->Map(blur_cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
    {
        float* f = (float*)m.pData;
        f[0] = 1.0f / (float)src_w;
        f[1] = 1.0f / (float)src_h;
        f[2] = 1.0f;
        f[3] = 0.0f;
        ctx_->Unmap(blur_cb_, 0);
    }
    ctx_->VSSetShader(vs_full_, nullptr, 0);
    ctx_->PSSetShader(ps, nullptr, 0);
    ctx_->PSSetConstantBuffers(0, 1, &blur_cb_);
    ctx_->PSSetSamplers(0, 1, &sampler_);
    ctx_->PSSetShaderResources(0, 1, &src);
    ctx_->Draw(3, 0);
}

// 把位于本窗口上方的窗口区域填回壁纸，避免它们成为玻璃纹理
void Backdrop::PatchOcclusions()
{
    if (patch_src_.srv == nullptr || occlusions_.empty() || desktop_.rtv == nullptr)
        return;

    ctx_->IASetInputLayout(nullptr);
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const float bf[4] = { 0, 0, 0, 0 };
    ctx_->OMSetBlendState(blend_opaque_, bf, 0xffffffff);
    ctx_->OMSetDepthStencilState(depth_off_, 0);
    ctx_->RSSetState(raster_);
    ctx_->OMSetRenderTargets(1, &desktop_.rtv, nullptr);

    D3D11_VIEWPORT vp = {};
    vp.Width = (float)desktop_.w;
    vp.Height = (float)desktop_.h;
    vp.MaxDepth = 1.0f;
    ctx_->RSSetViewports(1, &vp);

    ctx_->VSSetShader(patch_vs_, nullptr, 0);
    ctx_->PSSetShader(patch_ps_, nullptr, 0);
    ctx_->PSSetConstantBuffers(0, 1, &patch_cb_);
    ctx_->PSSetSamplers(0, 1, &sampler_);
    ctx_->PSSetShaderResources(0, 1, &patch_src_.srv);

    for (const RECT& src : occlusions_)
    {
        // 屏幕坐标 → 捕获纹理坐标（相对当前显示器左上角）
        RECT r = src;
        r.left -= out_x_;
        r.right -= out_x_;
        r.top -= out_y_;
        r.bottom -= out_y_;
        if (r.right <= 0 || r.bottom <= 0 || r.left >= desktop_.w || r.top >= desktop_.h)
            continue;
        r.left = std::max(r.left, 0L);
        r.top = std::max(r.top, 0L);
        r.right = std::min(r.right, (LONG)desktop_.w);
        r.bottom = std::min(r.bottom, (LONG)desktop_.h);
        if (r.right <= r.left || r.bottom <= r.top)
            continue;

        D3D11_MAPPED_SUBRESOURCE m;
        if (FAILED(ctx_->Map(patch_cb_, 0, D3D11_MAP_WRITE_DISCARD, 0, &m)))
            break;
        float* f = (float*)m.pData;
        f[0] = (float)desktop_.w;
        f[1] = (float)desktop_.h;
        f[2] = (float)r.left;
        f[3] = (float)r.top;
        f[4] = (float)r.right;
        f[5] = (float)r.bottom;
        f[6] = f[7] = 0.0f;
        ctx_->Unmap(patch_cb_, 0);
        ctx_->Draw(6, 0);
    }

    ID3D11ShaderResourceView* nullsrv = nullptr;
    ctx_->PSSetShaderResources(0, 1, &nullsrv);
    ID3D11RenderTargetView* nullrtv = nullptr;
    ctx_->OMSetRenderTargets(1, &nullrtv, nullptr);
}

void Backdrop::RunBlur()
{
    if (!desktop_.srv || !down_[0].rtv) return;

    ctx_->IASetInputLayout(nullptr);
    ctx_->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    const float bf[4] = { 0, 0, 0, 0 };
    ctx_->OMSetBlendState(blend_opaque_, bf, 0xffffffff);
    ctx_->OMSetDepthStencilState(depth_off_, 0);
    ctx_->RSSetState(raster_);

    BlurPass(ps_down_, desktop_.srv, down_[0], desktop_.w, desktop_.h);
    for (int k = 1; k < 6; ++k)
        BlurPass(ps_down_, down_[k - 1].srv, down_[k], down_[k - 1].w, down_[k - 1].h);

    BlurPass(ps_up_, down_[5].srv, up_[4], down_[5].w, down_[5].h);
    BlurPass(ps_up_, up_[4].srv,   up_[3], up_[4].w,   up_[4].h);
    BlurPass(ps_up_, up_[3].srv,   up_[2], up_[3].w,   up_[3].h);
    BlurPass(ps_up_, up_[2].srv,   up_[1], up_[2].w,   up_[2].h);
    BlurPass(ps_up_, up_[1].srv,   up_[0], up_[1].w,   up_[1].h);
    BlurPass(ps_up_, up_[0].srv,   heavy_, up_[0].w,   up_[0].h);
    BlurPass(ps_up_, desktop_.srv, soft_,  desktop_.w, desktop_.h);

    ID3D11ShaderResourceView* nullsrv[2] = { nullptr, nullptr };
    ctx_->PSSetShaderResources(0, 2, nullsrv);
    ID3D11RenderTargetView* nullrtv = nullptr;
    ctx_->OMSetRenderTargets(1, &nullrtv, nullptr);
}

bool Backdrop::Capture()
{
    if (dupl_ == nullptr)
    {
        // ACCESS_LOST 后立刻重建往往还会失败，稍微错开一点再试
        const ULONGLONG now = GetTickCount64();
        if (now - last_dup_attempt_ < 200)
            return false;
        last_dup_attempt_ = now;
        if (!CreateDuplication())
            return false;
    }

    IDXGIResource* res = nullptr;
    DXGI_OUTDUPL_FRAME_INFO info = {};
    const HRESULT hr = dupl_->AcquireNextFrame(have_first_ ? 0 : 250, &info, &res);
    if (hr == DXGI_ERROR_WAIT_TIMEOUT) return true;
    if (FAILED(hr))
    {
        // 任何失败都丢弃 duplication，下次重新创建。
        // 只处理 ACCESS_LOST 的话，其它错误会让 dupl_ 卡在坏状态，永远恢复不了。
        ReleaseDuplication();
        return false;
    }

    const bool new_image = (info.LastPresentTime.QuadPart != 0) || !have_first_;
    if (new_image)
    {
        ID3D11Texture2D* frame = nullptr;
        if (SUCCEEDED(res->QueryInterface(__uuidof(ID3D11Texture2D), (void**)&frame)))
        {
            D3D11_TEXTURE2D_DESC fd = {};
            frame->GetDesc(&fd);
            if (!desktop_.tex || (int)fd.Width != desktop_.w ||
                (int)fd.Height != desktop_.h || fd.Format != desktop_fmt_)
            {
                desktop_fmt_ = fd.Format;
                // 需要 RTV 才能把上方窗口区域补回壁纸；个别格式不支持就退回只读
                if (!CreateRT(desktop_, (int)fd.Width, (int)fd.Height, fd.Format, true, true))
                    CreateRT(desktop_, (int)fd.Width, (int)fd.Height, fd.Format, false, true);
            }
            ctx_->CopyResource(desktop_.tex, frame);
            frame->Release();
            PatchOcclusions();
            RunBlur();
            have_first_ = true;
            captured_once_ = true;
        }
    }
    res->Release();
    dupl_->ReleaseFrame();
    return true;
}
}
