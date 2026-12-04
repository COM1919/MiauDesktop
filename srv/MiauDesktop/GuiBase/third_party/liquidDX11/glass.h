// 来自 liquidDX11 (MIT)，见 NOTICE.md。
// 这里只保留玻璃渲染所需的部分，演示程序的图标/控件代码未引入。
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <d3d11.h>
#include <cstdint>
#include <vector>

#include "imgui.h"
#include "spring.h"

namespace LiquidDX11
{
enum class Material : uint8_t
{
    Thin,
    Regular,
    Thick,
    Accent,
    Knob,
    Clear,
};

struct MaterialParams
{
    float blur_mix, saturation, brightness, contrast;
    float tint_rgb[3], tint_opacity, grain, refr_strength;
    float refr_band, highlight, inner_shadow, border_intensity;
    float border_width, shadow_strength, shadow_radius, shadow_off_x;
    float shadow_off_y, sheen, chroma;
};

const MaterialParams& Params(Material m);
MaterialParams& EditParams(Material m);
void SetAppearance(int mode); // 0 暗色，1 亮色
int  Appearance();

struct Primitive
{
    float cx = 0, cy = 0;
    float hw = 0, hh = 0;
    float corner_radius = 0;
    float fade = 0;
    float elevate = 1.0f;
    float clip[4] = { -1e6f, -1e6f, 1e6f, 1e6f };
    Material material = Material::Regular;
    float b1x = 0, b1y = 0, b1w = 0, b1h = 0;
    float b2x = 0, b2y = 0, b2w = 0, b2h = 0;
    float blob_k = 0;
};

struct GlassEdgeConfig
{
    // 取自上游 glass.cfg 的出厂默认值
    float fresnel_exp = 2.551f;
    float bevel_scale = 1.0f;
    float lip = 0.6f;
    float specular_exp = 62.42f;
    float specular_amt = 1.071f;
    float front_amt = 1.332f;
    float back_amt = 2.281f;
    float sat_pop = 1.439f;
    float bevel_tilt = 0.5f;
    float light_height = 0.2f;
    float edge_shadow = 2.0f;
    float cursor_size = 40.0f;
    float cursor_glow = 0.0f;
    float sheen_amt = 1.056f;
    float grain_amt = 4.0f;
    float ambient_rim = 2.0f;
    float front_spread = 4.305f;
    float back_spread = 3.417f;
    float panel_br_spread = 4.377f;
    float panel_br_smooth = 4.0f;
    float panel_rim_angle = 330.6f;
    float tbl_fill = 2.0f;
    float adapt_strength = 0.0f;
    float adapt_pivot = 0.60f;
    float adapt_soft = 0.30f;
    float smooth_refraction = 0.0f;
    float squircle_power = 2.0f;
    float lens_amount = 1.0f;
    float lens_power = 4.0f;
    float lens_a = 1.505f, lens_b = 2.020f, lens_c = 2.143f, lens_d = 3.214f;
    float glow_weight = 0.388f;
    float glow_phase = 1.089f;
    float glow_edge0 = 0.102f;
    float glow_edge1 = -0.571f;
    float glow_bias = 0.0f;
    float glow_anim = 0.857f;
};

class Renderer
{
public:
    bool Init(ID3D11Device* device, ID3D11DeviceContext* ctx);
    void Shutdown();

    void SetEdgeConfig(const GlassEdgeConfig& c) { edge_cfg_ = c; }
    void SetLights(float angle1, float amt1, float angle2, float amt2)
    {
        light_angle_deg_ = angle1;
        light1_amt_ = amt1;
        light2_angle_deg_ = angle2;
        light2_amt_ = amt2;
    }

    void BeginFrame(int window_w, int window_h,
                    int window_origin_x, int window_origin_y,
                    int desktop_w, int desktop_h,
                    ImVec2 cursor_pos_in_window);
    void SetTilt(float tx, float ty) { tilt_x_ = tx; tilt_y_ = ty; }
    void SetSubmitFade(float f) { submit_fade_ = f; }
    float SubmitFadeValue() const { return submit_fade_; }
    void SetClipRect(float x0, float y0, float x1, float y1)
    {
        clip_[0] = x0; clip_[1] = y0; clip_[2] = x1; clip_[3] = y1;
    }
    void ClearClipRect()
    {
        clip_[0] = -1e6f; clip_[1] = -1e6f; clip_[2] = 1e6f; clip_[3] = 1e6f;
    }

    size_t Submit(const Primitive& p);
    Primitive& At(size_t i);
    void SubmitOverlay(const Primitive& p);
    void Render(ID3D11ShaderResourceView* backdrop_heavy,
                ID3D11ShaderResourceView* backdrop_soft);

    SpringCache& springs() { return springs_; }
    float Entrance() const { return entrance_; }
    void SetRenderScale(float s) { render_scale_ = s < 1.0f ? 1.0f : s; }

private:
    bool CompileShaders();
    ID3D11Device*        device_ = nullptr;
    ID3D11DeviceContext* ctx_ = nullptr;
    ID3D11VertexShader*  vs_ = nullptr;
    ID3D11PixelShader*   ps_ = nullptr;
    ID3D11Buffer*        cb_ = nullptr;
    ID3D11SamplerState*  sampler_ = nullptr;
    ID3D11BlendState*    blend_ = nullptr;
    ID3D11RasterizerState* raster_ = nullptr;
    ID3D11DepthStencilState* depth_ = nullptr;

    int win_w_ = 0, win_h_ = 0, win_x_ = 0, win_y_ = 0, desk_w_ = 0, desk_h_ = 0;
    float render_scale_ = 1.0f;
    float cursor_x_ = 0.0f, cursor_y_ = 0.0f;
    float light_x_ = 0.0f, light_y_ = -1.0f;
    float light2_x_ = 0.0f, light2_y_ = -1.0f;
    float light_angle_deg_ = 308.6f;
    float light2_angle_deg_ = 130.4f;
    float light1_amt_ = 0.474f;
    float light2_amt_ = 0.490f;
    float time_ = 0.0f;
    float entrance_ = 0.0f;
    float tilt_x_ = 0.0f, tilt_y_ = 0.0f;
    float submit_fade_ = 1.0f;
    float clip_[4] = { -1e6f, -1e6f, 1e6f, 1e6f };
    std::vector<Primitive> queue_;
    std::vector<Primitive> overlay_;
    SpringCache springs_;
    GlassEdgeConfig edge_cfg_;
};
}
