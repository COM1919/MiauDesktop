#pragma once

// GUIBase.h
// 本项目自定义 GUI 控件库的中心头文件
// 所有自定义控件（主题 / 动画 / Card / 图表 / 基础控件 / 组件）的声明集中于此，
// 具体实现按分类拆分到 BaseUI/ 下的不同 .cpp 文件：
//   GUIBase.cpp       基础控件 + 纹理系统
//   GuiTheme.cpp      主题令牌系统
//   GuiAnimation.cpp  动画系统
//   GuiCard.cpp       Card 渲染
//   GuiCharts.cpp     图表组件
//   GuiControls.cpp   通用控件
// 其他文件只需 #include "BaseUI/GUIBase.h" 即可使用全部自定义控件。

#include "../Framework.h"
#include "GuiFlex.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

// Windows.h 定义了 small 宏（展开为 char），与下方 GuiSpacingTokens 的
// small 字段名冲突，导致 "float 后面的 char 非法" 编译错误。取消该宏定义。
#ifdef small
#undef small
#endif

namespace RenderData
{
    inline ID3D11Device* g_pd3dDevice = nullptr;
    inline ID3D11DeviceContext* g_pd3dDeviceContext = nullptr;
    inline IDXGISwapChain* g_pSwapChain = nullptr;
    inline bool g_SwapChainOccluded = false;
    inline UINT g_ResizeWidth = 0;
    inline UINT g_ResizeHeight = 0;
    inline ID3D11RenderTargetView* g_mainRenderTargetView = nullptr;

    // DirectComposition 资源（用于 per-pixel 半透明窗口）
    inline IDCompositionDevice* g_pDCompDevice = nullptr;
    inline IDCompositionTarget* g_pDCompTarget = nullptr;
    inline IDCompositionVisual* g_pDCompVisual = nullptr;
}

namespace GuiBase
{
    // =========================================================================
    // 布局语法糖（inline，零函数调用开销）
    // 统一使用 EUI 间距令牌；SameLine 默认 spacing.small (6px)。
    // 命名参考 CSS：gap / padding / align / flex row / grid / hr。
    // =========================================================================
    inline constexpr float kGapHairline = 1.0f;
    inline constexpr float kGapMicro = 2.0f;
    inline constexpr float kGapTiny = 4.0f;
    inline constexpr float kGapSmall = 6.0f;
    inline constexpr float kGapCompact = 8.0f;
    inline constexpr float kGapControl = 10.0f;
    inline constexpr float kGapContent = 12.0f;
    inline constexpr float kGapSection = 16.0f;
    inline constexpr float kGapLarge = 20.0f;
    inline constexpr float kGapPanel = 24.0f;

    // ---- CSS: gap / flex row ----
    inline void SameLine(float offsetFromStartX = 0.0f, float spacing = kGapSmall)
    {
        ImGui::SameLine(offsetFromStartX, spacing);
    }
    inline void SameLineTight() { ImGui::SameLine(0.0f, 0.0f); }
    inline void SameLineMicro() { ImGui::SameLine(0.0f, kGapMicro); }
    inline void SameLineTiny() { ImGui::SameLine(0.0f, kGapTiny); }
    inline void SameLineCompact() { ImGui::SameLine(0.0f, kGapCompact); }
    inline void SameLineContent() { ImGui::SameLine(0.0f, kGapContent); }
    inline void SameLineSection() { ImGui::SameLine(0.0f, kGapSection); }
    inline void SameLineLarge() { ImGui::SameLine(0.0f, kGapLarge); }

    // ---- CSS: margin / gap 占位 ----
    inline void HSpace(float width = kGapSmall) { ImGui::Dummy(ImVec2(width, 0.0f)); }
    inline void VSpace(float height = kGapSmall) { ImGui::Dummy(ImVec2(0.0f, height)); }
    inline void Spacer(float width, float height) { ImGui::Dummy(ImVec2(width, height)); }

    // ---- CSS: padding-left / margin-left ----
    inline void Indent(float amount = kGapLarge) { ImGui::Indent(amount); }
    inline void Unindent(float amount = kGapLarge) { ImGui::Unindent(amount); }

    // ---- CSS: width: 100% / height: 100% ----
    inline void FillWidth()
    {
        const float right = std::min(ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x,
                                     ImGui::GetWindowDrawList()->GetClipRectMax().x);
        ImGui::SetNextItemWidth(std::max(0.0f, right - ImGui::GetCursorScreenPos().x));
    }
    inline void SetItemWidth(float width) { ImGui::SetNextItemWidth(width); }
    inline void FillHeight() { ImGui::Dummy(ImVec2(0.0f, ImGui::GetContentRegionAvail().y)); }
    inline float ContentWidth() { return ImGui::GetContentRegionAvail().x; }
    inline float ContentHeight() { return ImGui::GetContentRegionAvail().y; }

    // ---- CSS: align-self / margin-left: auto ----
    // 当前内容区与裁剪区交集的右 / 下边界（屏幕坐标）。
    // Card / Child 会 PushClipRect，取交集才能让对齐不越出容器内边距。
    inline float LayoutContentRight()
    {
        const float contentRight = ImGui::GetWindowPos().x + ImGui::GetContentRegionMax().x;
        const float clipRight = ImGui::GetWindowDrawList()->GetClipRectMax().x;
        return std::min(contentRight, clipRight);
    }
    inline float LayoutContentBottom()
    {
        const float contentBottom = ImGui::GetWindowPos().y + ImGui::GetContentRegionMax().y;
        const float clipBottom = ImGui::GetWindowDrawList()->GetClipRectMax().y;
        return std::min(contentBottom, clipBottom);
    }

    inline void AlignRight(float itemWidth)
    {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float target = LayoutContentRight() - itemWidth;
        if (target > cursor.x)
        {
            ImGui::SetCursorScreenPos(ImVec2(target, cursor.y));
        }
    }
    inline void AlignCenter(float itemWidth)
    {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float avail = LayoutContentRight() - cursor.x;
        if (avail > itemWidth)
        {
            ImGui::SetCursorScreenPos(ImVec2(cursor.x + (avail - itemWidth) * 0.5f, cursor.y));
        }
    }
    inline void AlignBottom(float itemHeight)
    {
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const float target = LayoutContentBottom() - itemHeight;
        if (target > cursor.y)
        {
            ImGui::SetCursorScreenPos(ImVec2(cursor.x, target));
        }
    }

    // ---- CSS: flex row / column ----
    inline void BeginRow() { ImGui::BeginGroup(); }
    inline void EndRow() { ImGui::EndGroup(); }
    inline void NextColumn(float spacing = kGapSmall) { ImGui::SameLine(0.0f, spacing); }
    inline void BeginColumn() { ImGui::BeginGroup(); }
    inline void EndColumn() { ImGui::EndGroup(); }

    // ---- CSS: grid（基于 ImGui table）----
    inline bool BeginGrid(const char* id, int columns,
                          const ImVec2& size = ImVec2(0.0f, 0.0f),
                          ImGuiTableFlags flags = ImGuiTableFlags_SizingStretchSame |
                                                  ImGuiTableFlags_NoSavedSettings)
    {
        return ImGui::BeginTable(id, columns, flags, size);
    }
    inline void EndGrid() { ImGui::EndTable(); }
    inline void GridNextRow() { ImGui::TableNextRow(); }
    inline void GridNextColumn() { ImGui::TableNextColumn(); }

    // ---- CSS: gap / padding / border-radius 样式栈 ----
    inline void PushItemSpacing(float x = kGapSmall, float y = kGapSmall)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(x, y));
    }
    inline void PopItemSpacing() { ImGui::PopStyleVar(); }
    inline void PushWindowPadding(float x, float y)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(x, y));
    }
    inline void PopWindowPadding() { ImGui::PopStyleVar(); }
    inline void PushFramePadding(float x, float y)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(x, y));
    }
    inline void PopFramePadding() { ImGui::PopStyleVar(); }
    inline void PushFrameRounding(float rounding)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, rounding);
    }
    inline void PopFrameRounding() { ImGui::PopStyleVar(); }
    inline void PushChildRounding(float rounding)
    {
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, rounding);
    }
    inline void PopChildRounding() { ImGui::PopStyleVar(); }

    // ---- CSS: hr ----
    inline void Divider() { ImGui::Separator(); }
    inline void DividerText(const char* text) { ImGui::SeparatorText(text); }

    // =========================================================================
    // 主题令牌系统（GuiTheme.cpp）
    // =========================================================================

    // 颜色结构体：归一化 RGBA 浮点表示
    struct GuiColor
    {
        float r = 1.0f;
        float g = 1.0f;
        float b = 1.0f;
        float a = 1.0f;

        GuiColor() = default;

        GuiColor(float r_, float g_, float b_, float a_ = 1.0f)
            : r(r_), g(g_), b(b_), a(a_)
        {
        }

        // 转换为 ImGui 渲染所需的 ImU32 格式
        ImU32 ToImU32() const
        {
            return IM_COL32(
                (int)(std::clamp(r, 0.0f, 1.0f) * 255.0f),
                (int)(std::clamp(g, 0.0f, 1.0f) * 255.0f),
                (int)(std::clamp(b, 0.0f, 1.0f) * 255.0f),
                (int)(std::clamp(a, 0.0f, 1.0f) * 255.0f));
        }

        // 转换为 ImVec4 格式（用于 TextColored / PushStyleColor 等）
        ImVec4 ToImVec4() const
        {
            return ImVec4(
                std::clamp(r, 0.0f, 1.0f),
                std::clamp(g, 0.0f, 1.0f),
                std::clamp(b, 0.0f, 1.0f),
                std::clamp(a, 0.0f, 1.0f));
        }
    };

    // 颜色线性混合：result = base + (overlay - base) * amount
    inline GuiColor MixColor(const GuiColor& base, const GuiColor& overlay, float amount)
    {
        float t = std::clamp(amount, 0.0f, 1.0f);
        return GuiColor(
            base.r + (overlay.r - base.r) * t,
            base.g + (overlay.g - base.g) * t,
            base.b + (overlay.b - base.b) * t,
            base.a + (overlay.a - base.a) * t);
    }

    // 修改颜色的 alpha 通道（替换而非叠加）
    inline GuiColor WithAlpha(GuiColor color, float alpha)
    {
        color.a = std::clamp(alpha, 0.0f, 1.0f);
        return color;
    }

    // 字号令牌：从微小标注到英雄标题的完整梯度
    struct GuiTypographyTokens
    {
        float micro = 11.0f;
        float caption = 12.0f;
        float hint = 13.0f;
        float label = 14.0f;
        float option = 15.0f;
        float body = 16.0f;
        float input = 17.0f;
        float control = 18.0f;
        float cardTitle = 19.0f;
        float subtitle = 20.0f;
        float title = 22.0f;
        float heading = 24.0f;
        float headline = 27.0f;
        float displayCompact = 30.0f;
        float display = 31.0f;
        float hero = 42.0f;

        // 行高附加量：行高 = 字号 + lineGap
        float lineGapTight = 3.0f;
        float lineGap = 4.0f;
        float lineGapRelaxed = 5.0f;
    };

    // 间距令牌：从发丝级到覆盖层的完整梯度
    struct GuiSpacingTokens
    {
        float hairline = 1.0f;
        float micro = 2.0f;
        float tiny = 4.0f;
        float small = 6.0f;
        float compact = 8.0f;
        float control = 10.0f;
        float content = 12.0f;
        float section = 16.0f;
        float large = 20.0f;
        float panel = 24.0f;
        float header = 30.0f;
        float page = 40.0f;
        float overlay = 48.0f;
    };

    // 圆角令牌：full 表示完全圆形（胶囊 / 圆形元素使用）
    struct GuiRadiusTokens
    {
        float micro = 2.0f;
        float tiny = 4.0f;
        float small = 6.0f;
        float control = 8.0f;
        float tooltip = 9.0f;
        float popup = 10.0f;
        float card = 12.0f;
        float elevated = 14.0f;
        float overlay = 16.0f;
        float section = 18.0f;
        float feature = 22.0f;
        float full = 999.0f;
    };

    // 控件尺寸令牌：与 EUI-NEO ControlSizeTokens 对齐
    struct GuiControlSizeTokens
    {
        float progress = 14.0f;
        float indicator = 22.0f;
        float switchHeight = 24.0f;
        float compact = 28.0f;
        float menuItem = 34.0f;
        float field = 35.0f;
        float segmented = 36.0f;
        float input = 40.0f;
        float control = 44.0f;
        float large = 44.0f;
        float switchWidth = 46.0f;
        float navigation = 50.0f;
        float scrollbar = 8.0f;
    };

    // 阴影分级：从轻量按钮到辉光的五级阴影体系
    enum class GuiShadowLevel
    {
        Button,
        Chart,
        Panel,
        Dialog,
        Glow
    };

    // 阴影样式：模糊半径、偏移量与颜色
    struct GuiShadowStyle
    {
        float blur = 0.0f;
        float offsetX = 0.0f;
        float offsetY = 0.0f;
        GuiColor color;
    };

    // 根据阴影分级与主题模式获取阴影样式（offsetX 始终为 0）
    GuiShadowStyle GetShadowStyle(GuiShadowLevel level, bool isDark);

    // 主题令牌聚合：颜色 + 子令牌（排版 / 间距 / 圆角）
    struct GuiThemeTokens
    {
        GuiColor background;
        GuiColor primary;
        GuiColor surface;
        GuiColor surfaceHover;
        GuiColor surfaceActive;
        GuiColor text;
        GuiColor border;
        bool isDark = false;
        GuiTypographyTokens typography;
        GuiSpacingTokens spacing;
        GuiRadiusTokens radius;
        GuiControlSizeTokens control;
    };

    // 主题工厂：暗色 / 亮色配色（主色 #3871E0）
    namespace Theme
    {
        GuiThemeTokens Dark();
        GuiThemeTokens Light();

        // 当前生效主题：由应用层根据"跟随系统 / 暗色 / 亮色"设置切换
        // 所有组件应优先使用 Current()，而不是硬编码 Dark()
        const GuiThemeTokens& Current();
        void SetCurrentDark(bool dark);
        bool IsCurrentDark();
    }

    // =========================================================================
    // 动画系统（GuiAnimation.cpp，模板部分在本头文件中定义）
    // =========================================================================

    // 缓动曲线枚举
    enum class GuiEase
    {
        Linear,
        InQuad,
        OutQuad,
        InOutQuad,
        OutCubic,
        InOutCubic,
        OutExpo,
        OutBack
    };

    // 应用缓动曲线（t 已 clamp 到 [0,1]）
    float ApplyEase(GuiEase ease, float t);

    // 动画属性位掩码
    enum class GuiAnimProperty : uint32_t
    {
        None = 0,
        Frame = 1u << 0,
        Color = 1u << 1,
        TextColor = 1u << 2,
        Opacity = 1u << 3,
        Radius = 1u << 4,
        Border = 1u << 5,
        Shadow = 1u << 6,
        Blur = 1u << 7,
        Transform = 1u << 8,
        All = 0xFFFFFFFFu
    };

    inline GuiAnimProperty operator|(GuiAnimProperty left, GuiAnimProperty right)
    {
        return static_cast<GuiAnimProperty>(static_cast<uint32_t>(left) | static_cast<uint32_t>(right));
    }

    inline GuiAnimProperty operator&(GuiAnimProperty left, GuiAnimProperty right)
    {
        return static_cast<GuiAnimProperty>(static_cast<uint32_t>(left) & static_cast<uint32_t>(right));
    }

    inline GuiAnimProperty& operator|=(GuiAnimProperty& left, GuiAnimProperty right)
    {
        left = left | right;
        return left;
    }

    // 判断掩码中是否包含指定属性
    inline bool HasAnimProperty(GuiAnimProperty mask, GuiAnimProperty property)
    {
        return (static_cast<uint32_t>(mask & property) != 0u);
    }

    // 过渡配置
    struct GuiTransition
    {
        bool enabled = false;
        float durationSeconds = 0.18f;
        float delaySeconds = 0.0f;
        GuiEase ease = GuiEase::OutCubic;
        GuiAnimProperty properties = GuiAnimProperty::All;

        // 返回默认过渡（不启用动画）
        static GuiTransition None()
        {
            return {};
        }

        // 返回启用的过渡
        static GuiTransition Make(float duration, GuiEase easing = GuiEase::OutCubic)
        {
            GuiTransition transition;
            transition.enabled = true;
            transition.durationSeconds = std::max(0.0f, duration);
            transition.ease = easing;
            return transition;
        }
    };

    // 全局过渡时长缩放（clamp 到 [0.05, 8.0]）
    float& GlobalTransitionDurationScaleStorage();
    void SetGlobalTransitionDurationScale(float value);
    float GetGlobalTransitionDurationScale();

    // 按全局缩放调整过渡的 duration 与 delay
    GuiTransition ScaledTransition(GuiTransition transition);

    // 插值与近似比较（重载在 GuiAnimation.cpp 中实现）
    float LerpValue(float from, float to, float amount);
    bool CloseEnough(float left, float right, float epsilon = 0.001f);
    ImVec2 LerpValue(const ImVec2& from, const ImVec2& to, float amount);
    bool CloseEnough(const ImVec2& left, const ImVec2& right, float epsilon = 0.001f);
    ImVec4 LerpValue(const ImVec4& from, const ImVec4& to, float amount);
    bool CloseEnough(const ImVec4& left, const ImVec4& right, float epsilon = 0.001f);

    // 平滑目标专用比较（float 版本 epsilon = 0.012）
    bool CloseEnoughSmoothTarget(float left, float right);

    // 平滑目标专用比较（非 float 类型委托给 CloseEnough）
    template <typename T>
    inline bool CloseEnoughSmoothTarget(const T& left, const T& right)
    {
        return CloseEnough(left, right);
    }

    // 基于 Transition 的属性动画
    template <typename T>
    class GuiAnimatedValue
    {
    public:
        // 设置目标值。返回 true 表示产生了状态变化。
        bool SetTarget(const T& target, const GuiTransition& transition, bool animateProperty = true)
        {
            // 首次初始化：直接吸附到目标
            if (!m_initialized)
            {
                m_initialized = true;
                m_start = target;
                m_current = target;
                m_target = target;
                m_active = false;
                return true;
            }

            // 目标与当前目标足够接近：无需变化
            if (CloseEnough(m_target, target))
            {
                return false;
            }

            m_target = target;

            // 过渡未启用 / 不动画该属性 / 时长非正：立即吸附
            if (!transition.enabled || !animateProperty || transition.durationSeconds <= 0.0f)
            {
                m_start = target;
                m_current = target;
                m_active = false;
                m_elapsedSeconds = 0.0f;
                return true;
            }

            // 启动动画
            m_start = m_current;
            m_spec = ScaledTransition(transition);
            m_elapsedSeconds = 0.0f;
            m_active = true;
            return true;
        }

        // 推进动画。返回 true 表示当前值发生了变化。
        bool Tick(float deltaSeconds)
        {
            if (!m_active)
            {
                return false;
            }

            const T previous = m_current;
            m_elapsedSeconds += std::max(0.0f, deltaSeconds);

            const float localTime = m_elapsedSeconds - m_spec.delaySeconds;
            if (localTime <= 0.0f)
            {
                return false;
            }

            const float duration = std::max(0.0001f, m_spec.durationSeconds);
            const float amount = ApplyEase(m_spec.ease, localTime / duration);
            m_current = LerpValue(m_start, m_target, amount);

            // 到达终点
            if (localTime >= duration || CloseEnough(m_current, m_target))
            {
                m_current = m_target;
                m_active = false;
            }

            return !CloseEnough(previous, m_current);
        }

        const T& Value() const
        {
            return m_current;
        }

        bool IsActive() const
        {
            return m_active;
        }

    private:
        bool m_initialized = false;
        bool m_active = false;
        float m_elapsedSeconds = 0.0f;
        GuiTransition m_spec;
        T m_start{};
        T m_current{};
        T m_target{};
    };

    // 基于指数平滑的跟随动画
    template <typename T>
    class GuiSmoothedValue
    {
    public:
        // 以指数平滑跟随目标。返回 true 表示当前值发生了变化。
        bool Update(const T& target, float speed, float deltaSeconds)
        {
            // 首次初始化：直接吸附到目标
            if (!m_initialized)
            {
                m_initialized = true;
                m_current = target;
                return true;
            }

            const T previous = m_current;

            // 已足够接近：吸附并返回比较结果
            if (CloseEnoughSmoothTarget(m_current, target))
            {
                m_current = target;
                return !CloseEnough(previous, m_current);
            }

            // 无时间或无速度：直接吸附
            if (deltaSeconds <= 0.0f || speed <= 0.0f)
            {
                m_current = target;
            }
            else
            {
                // 指数平滑：amount = 1 - exp(-min(speed, 32) * dt)
                const float amount = 1.0f - std::exp(-std::min(speed, 32.0f) * deltaSeconds);
                m_current = LerpValue(m_current, target, amount);
            }

            // 平滑后足够接近：吸附
            if (CloseEnoughSmoothTarget(m_current, target))
            {
                m_current = target;
            }

            return !CloseEnough(previous, m_current);
        }

        const T& Value() const
        {
            return m_current;
        }

        // 当前是否仍在向目标移动（未到达）
        bool IsMovingTo(const T& target) const
        {
            return !CloseEnoughSmoothTarget(m_current, target);
        }

    private:
        bool m_initialized = false;
        T m_current{};
    };

    // =========================================================================
    // 动画进度值（全局动画设置驱动，组件零配置）
    // 组件只需持有本类型一个成员，每帧调用 Advance(target) 得到动画进度：
    //   - 全局"启用动画"关闭 → 直接返回目标值（无动画）
    //   - 全局"优先公式" = Lerp → 指数平滑跟随
    //   - 否则 → GuiEase 缓动曲线（时长 = 0.6s / 全局速度）
    // 新组件扩展时无需关心动画实现细节，也无需写任何重复代码
    // =========================================================================
    class GuiAnimatedProgress
    {
    public:
        // 推进动画并返回当前动画值（每帧调用一次；target 为期望目标值）
        float Advance(float target)
        {
            if (!IsEnabled())
                return target;

            const float speed = GetSpeed();
            if (IsLerp())
            {
                m_smooth.Update(target, 12.0f * speed, ImGui::GetIO().DeltaTime);
                return m_smooth.Value();
            }

            GuiTransition tr = GuiTransition::Make(0.6f / std::max(0.1f, speed), GetEase());
            m_ease.SetTarget(target, tr);
            m_ease.Tick(ImGui::GetIO().DeltaTime);
            return m_ease.Value();
        }

        // 直接复位到指定值（不播放动画）
        // Update(speed=0, dt=0) 会让 GuiSmoothedValue 直接吸附到目标；GuiAnimatedValue 用 None 过渡立即吸附
        void Reset(float value)
        {
            m_smooth.Update(value, 0.0f, 0.0f);
            m_ease.SetTarget(value, GuiTransition::None());
            m_ease.Tick(1.0f);
        }

        // 注册全局动画设置的读取回调（应用层启动时调用一次）
        // 回调均来自 AppSettings（IsAnimationEnabled / GetAnimationSpeed / IsLerpPreferred / GetPreferredEase）
        using EnabledFn = bool(*)();
        using SpeedFn = float(*)();
        using LerpFn = bool(*)();
        using EaseFn = GuiEase(*)();
        static void SetAnimationSettingsProvider(EnabledFn enabledFn, SpeedFn speedFn, LerpFn lerpFn, EaseFn easeFn);

    private:
        // === 全局动画设置读取（来自 AppSettings）===
        // 通过函数指针间接调用，避免 GuiBase（基础库）反向依赖 AppSettings（应用层）
        static EnabledFn s_enabledFn;
        static SpeedFn s_speedFn;
        static LerpFn s_lerpFn;
        static EaseFn s_easeFn;

        static bool IsEnabled() { return s_enabledFn ? s_enabledFn() : true; }
        static float GetSpeed() { return s_speedFn ? s_speedFn() : 1.0f; }
        static bool IsLerp() { return s_lerpFn ? s_lerpFn() : false; }
        static GuiEase GetEase() { return s_easeFn ? s_easeFn() : GuiEase::OutCubic; }

        GuiSmoothedValue<float> m_smooth;
        GuiAnimatedValue<float> m_ease;
    };

    // =========================================================================
    // Card 渲染（GuiCard.cpp）
    // =========================================================================

    // Card 样式：圆角 / 内边距 / 背景色 / 边框 / 阴影 / 透明度
    struct GuiCardStyle
    {
        float radius = 18.0f;
        float padding = 20.0f;
        GuiColor backgroundColor;
        GuiColor borderColor;
        float borderWidth = 1.0f;
        float borderAlpha = 0.72f;
        GuiShadowStyle shadow;
        float opacity = 1.0f;

        GuiCardStyle();
        GuiCardStyle(const GuiThemeTokens& tokens);
    };

    // 绘制高斯软阴影：通过多层半透明圆角矩形叠加模拟高斯模糊
    void DrawGuiSoftShadow(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                           const GuiShadowStyle& shadow, float rounding);

    // 绘制 Card 背景：阴影 → 背景圆角矩形 → 边框描边（z-order 从底到顶）
    void DrawGuiCardBackground(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                               const GuiCardStyle& style);

    // 绘制渐变矩形：水平 / 垂直线性渐变（AddRectFilledMultiColor 不支持圆角）
    void DrawGuiGradientRect(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                             GuiColor colorStart, GuiColor colorEnd,
                             bool horizontal, float rounding);

    // 开始 Card 内容区：设置光标到内容区左上角，并裁剪到内容区内
    // 配合 EndGuiCardContent() 使用，在两者之间放置 ImGui 控件
    void BeginGuiCardContent(ImVec2 pos, ImVec2 size, float padding);

    // 结束 Card 内容区：恢复裁剪状态
    void EndGuiCardContent();

    // =========================================================================
    // 图表组件（GuiCharts.cpp）
    // =========================================================================

    // 图表统一样式：背景 / 文字 / 网格 / 圆角 / 阴影 / 调色板 / 字号
    struct GuiChartStyle
    {
        GuiColor backgroundColor;
        GuiColor textColor;
        GuiColor gridColor;
        float radius = 18.0f;
        GuiShadowStyle shadow;
        GuiColor palette[4];
        float titleFontSize = 22.0f;
        float labelFontSize = 14.0f;

        GuiChartStyle();
        GuiChartStyle(const GuiThemeTokens& tokens);
    };

    // 由图表样式构造 Card 样式：复用背景色 / 圆角 / 阴影
    GuiCardStyle ChartStyleToCardStyle(const GuiChartStyle& style);

    // 绘制柱状图：背景 + 标题 + 网格线 + 圆角柱子 + 标签
    void DrawGuiBarChart(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                         const float* values, int count,
                         const char* const* labels, const char* title,
                         const GuiChartStyle& style);

    // 折线线型
    enum class GuiLineStyle
    {
        Linear,
        Curve,
        Step
    };

    // 绘制折线图：背景 + 标题 + 网格线 + 折线 + 数据点
    void DrawGuiLineChart(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                          const float* values, int count,
                          const char* title,
                          const GuiChartStyle& style, GuiLineStyle lineStyle);

    // 实时折线图参数（对应 EUI-NEO v0.6.3 linechart.h 的实时采样模式）
    struct GuiLineChartLiveOptions
    {
        std::size_t first = 0;                           // 可见区间起点（含）
        std::size_t last = static_cast<std::size_t>(-1); // 可见区间终点（不含）
        float minimum = 0.0f;                            // 数值范围下限
        float maximum = 1.0f;                            // 数值范围上限
        bool autoRange = false;                          // true 时按可见区间实际值自适应
        float lineThickness = 2.0f;                      // 线宽（实时模式默认更细）
    };

    // 实时折线图：每个像素桶保留首/谷/峰/尾的降采样 + 分段批量 polyline
    // 不绘制逐点数据点与数值标签，适用于高频采样的监控曲线
    void DrawGuiLineChartLive(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                              const float* values, int count,
                              const char* title, const GuiChartStyle& style,
                              const GuiLineChartLiveOptions& options = GuiLineChartLiveOptions());

    // 绘制饼图：背景 + 扇形 + 外侧标签
    void DrawGuiPieChart(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                         const float* values, int count,
                         const char* const* labels,
                         const GuiChartStyle& style);

    // 绘制胶囊形进度条：track 底色 + fill 前景色
    void DrawGuiProgress(ImDrawList* drawList, ImVec2 pos, ImVec2 size,
                         float value, GuiColor fillColor, GuiColor trackColor);

    // 通用控件定位：position 为屏幕坐标；usePosition=false 时保持 ImGui 当前光标。
    // Options/Ex 版本统一使用该结构，便于在 FlexItem / 绝对坐标布局中摆放控件。
    struct GuiControlPlacement
    {
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };

    inline void ApplyGuiControlPlacement(const GuiControlPlacement& placement)
    {
        if (placement.usePosition)
        {
            ImGui::SetCursorScreenPos(placement.position);
        }
    }

    // 进度条控件参数（对应 EUI-NEO progress.h 的 ProgressBuilder）
    struct GuiProgressOptions
    {
        float width = 0.0f;          // 0 = 可用宽度
        float height = 14.0f;
        float radius = -1.0f;        // < 0 = 高度一半（胶囊）
        GuiColor trackColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);         // alpha = 0 时使用主题 surfaceHover
        GuiColor fillColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);          // alpha = 0 时使用主题 primary
        bool showLabel = false;      // 右侧显示百分比
        GuiTransition transition = GuiTransition::Make(0.18f, GuiEase::OutCubic);
        GuiControlPlacement placement;
    };

    // 进度条控件：轨道 + 填充 + 帧率无关的值过渡（0..1）
    void GuiProgress(const char* label, float value,
                     const GuiProgressOptions& options = GuiProgressOptions());
    void GuiProgressEx(const char* label, float value, const GuiProgressOptions& options);

    // 交互式图表控件参数（对应 EUI-NEO barchart/linechart/piechart 的 Builder：
    // 值过渡 / hover tooltip / 标签；尺寸 0 时取可用宽度）
    struct GuiChartOptions
    {
        float width = 0.0f;        // 0 = 可用宽度
        float height = 200.0f;
        bool showTooltip = true;
        bool animate = true;
        GuiTransition transition = GuiTransition::Make(0.24f, GuiEase::OutCubic);
        GuiControlPlacement placement;
    };

    // 在 DrawGui* 绘制之上叠加 hover tooltip 与值过渡
    void GuiBarChart(const char* label, const float* values, int count,
                     const char* const* labels, const char* title,
                     const GuiChartStyle& style = GuiChartStyle(),
                     const GuiChartOptions& options = GuiChartOptions());
    void GuiLineChart(const char* label, const float* values, int count,
                      const char* const* labels, const char* title,
                      GuiLineStyle lineStyle = GuiLineStyle::Linear,
                      const GuiChartStyle& style = GuiChartStyle(),
                      const GuiChartOptions& options = GuiChartOptions());
    void GuiPieChart(const char* label, const float* values, int count,
                     const char* const* labels,
                     const GuiChartStyle& style = GuiChartStyle(),
                     const GuiChartOptions& options = GuiChartOptions());

    void GuiBarChartEx(const char* label, const float* values, int count,
                       const char* const* labels, const char* title,
                       const GuiChartStyle& style, const GuiChartOptions& options);
    void GuiLineChartEx(const char* label, const float* values, int count,
                        const char* const* labels, const char* title,
                        GuiLineStyle lineStyle, const GuiChartStyle& style,
                        const GuiChartOptions& options);
    void GuiPieChartEx(const char* label, const float* values, int count,
                       const char* const* labels, const GuiChartStyle& style,
                       const GuiChartOptions& options);

    // =========================================================================
    // 时钟控件（对应 EUI-NEO apps/clock 的模拟表盘 + 数字时间 + 日期）
    // =========================================================================
    struct GuiClockOptions
    {
        bool showSeconds = true;
        bool use24Hour = true;
        bool useLocalTime = true;   // true = 本地时区；false = UTC
        int utcOffsetMinutes = 0;   // 在本地 / UTC 基础上的额外分钟偏移
        bool showDigitalTime = true;
        bool showDate = true;
        GuiColor faceColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);         // alpha = 0 时使用主题 surface
        GuiColor tickColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor handColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor accentColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor textColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiControlPlacement placement;
    };

    void GuiClock(const char* label, const ImVec2& size = ImVec2(180.0f, 220.0f),
                  const GuiClockOptions& options = GuiClockOptions());
    void GuiClockEx(const char* label, const ImVec2& size, const GuiClockOptions& options);

    // =========================================================================
    // 基础控件 + 纹理系统（GUIBase.cpp）
    // =========================================================================

    // 标题文本
    void TitleText(const char* label);

    // 发光描边
    void DrawGlowBorder(ImVec2 min, ImVec2 max, ImU32 color, float thickness = 3.0f);

    // 弧形进度条（带动画插值）
    struct GuiProgressArcOptions
    {
        ImVec4 color = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        ImVec4 bgColor = ImVec4(0.0f, 0.0f, 0.0f, 0.0f);
        float thickness = 5.0f;
        GuiControlPlacement placement;
    };
    void ProgressBarArc(const char* label, float progress, ImVec2 size,
                        ImVec4 Color, ImVec4 bgColor, float thickness = 5.0f);
    void ProgressBarArcEx(const char* label, float progress, ImVec2 size,
                          const GuiProgressArcOptions& options);

    // 环形仪表盘参数（整圆，顶部起始顺时针）
    // 动画由调用方的 GuiAnimatedProgress 提供，本控件不做二次平滑
    struct GuiGaugeOptions
    {
        float thickness = 8.0f;
        float outerRadius = 48.0f;
        float centerYOffset = 58.0f;     // 圆心相对控件顶部的偏移
        float percentFontSize = 22.0f;
        float labelFontSize = 14.0f;
        float labelGap = 12.0f;          // 标签与圆环底部的间距
        GuiColor trackColor = GuiColor(0.20f, 0.20f, 0.24f, 1.0f);
        GuiColor textColor = GuiColor(1.0f, 1.0f, 1.0f, 1.0f);
        GuiColor labelColor = GuiColor(0.55f, 0.55f, 0.60f, 1.0f);
        GuiControlPlacement placement;
    };

    // 环形仪表盘：整圆轨道 + 顶部顺时针进度弧 + 中心百分比 + 底部标签
    // 以 Dummy 推进布局，可连续排列多个仪表盘（配合 SameLine）
    void GuiGauge(const char* label, float progress, const ImVec2& size,
                  GuiColor fillColor, const GuiGaugeOptions& options = GuiGaugeOptions());
    void GuiGaugeEx(const char* label, float progress, const ImVec2& size,
                    GuiColor fillColor, const GuiGaugeOptions& options);

    // 圆形按钮（圆角大按钮）
    struct GuiCircularButtonOptions
    {
        ImVec2 size = ImVec2(40.0f, 40.0f);
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool CircularButton(const char* label, ImVec2 size);
    bool CircularButtonEx(const char* label, const GuiCircularButtonOptions& options);

    // 纹理加载与缓存
    Texture2D LoadTexture(unsigned char* data, int& image_width, int& image_height,
                          int* w, int* h, const char* id);
    Texture2D LoadTextureFromFile(const std::string& filename, bool CacheDisabled = false,
                                  int* w = NULL, int* h = NULL);
    Texture2D LoadTextureFromMemory(const unsigned char* buffer, int len, const char* id,
                                    bool CacheDisabled = false, int* w = NULL, int* h = NULL);
    void ClearAllTextureCache();
    void UnloadTexture(const std::string& id);

    // =========================================================================
    // 通用控件（GuiControls.cpp）
    // 移植自 EUI-NEO components/button.h / slider.h / switch.h / checkbox.h /
    //           radio.h / segmented.h / stepper.h
    // =========================================================================

    // 按钮：EUI 三态色 + 阴影
    // 原签名保留；Options / Ex 版本支持位置、尺寸、图标、禁用与按压缩放。
    struct GuiButtonOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
        const char* icon = nullptr;
        bool disabled = false;
        float pressScale = 1.0f; // 1.0 = 保持原 GuiButton 行为
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    bool GuiButtonEx(const char* label, const GuiButtonOptions& options);

    // 胶囊按钮（EUI pill 风格，full 圆角）
    struct GuiPillButtonOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiPillButton(const char* label, const ImVec2& size = ImVec2(0, 0));
    bool GuiPillButtonEx(const char* label, const GuiPillButtonOptions& options);

    // 滑块（浮点）
    // 滑块（浮点）
    bool GuiSliderFloat(const char* label, float* value, float vMin, float vMax,
                        const char* format = "%.2f");

    // 滑块（整数）
    bool GuiSliderInt(const char* label, int* value, int vMin, int vMax,
                      const char* format = "%d");

    // 滑块扩展参数（对应 EUI-NEO slider.h：disabled / 自定义尺寸与配色 / 键盘步进）
    struct GuiSliderOptions
    {
        float width = 220.0f;
        float height = 24.0f;
        bool disabled = false;
        float trackHeight = 0.0f;   // 0 = 按高度自动
        float knobSize = 0.0f;      // 0 = 按高度自动
        GuiColor trackColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);        // alpha = 0 时使用主题色
        GuiColor fillColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor knobColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor textColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        std::function<void()> onChange;
        GuiControlPlacement placement;
    };

    // 键盘：方向键 ±1%，PageUp/PageDown ±10%，Home/End 到两端
    bool GuiSliderFloatEx(const char* label, float* value, float vMin, float vMax,
                          const char* format = "%.2f",
                          const GuiSliderOptions& options = GuiSliderOptions());
    bool GuiSliderIntEx(const char* label, int* value, int vMin, int vMax,
                        const char* format = "%d",
                        const GuiSliderOptions& options = GuiSliderOptions());

    // 开关
    struct GuiSwitchOptions
    {
        float trackWidth = 44.0f;
        float trackHeight = 24.0f;
        float gap = -1.0f; // < 0 使用主题 spacing.compact
        bool showLabel = true;
        bool disabled = false;
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
        std::function<void(bool)> onChange;
    };
    bool GuiSwitch(const char* label, bool* value);
    bool GuiSwitchEx(const char* label, bool* value, const GuiSwitchOptions& options);

    // 复选框
    bool GuiCheckbox(const char* label, bool* value);

    // 单选
    bool GuiRadio(const char* label, bool* value);

    // 复选 / 单选扩展参数（对应 EUI-NEO checkbox.h / radio.h 的
    // disabled / fontSize / boxSize / dotSize / transition / onChange）
    struct GuiCheckboxOptions
    {
        bool disabled = false;
        float fontSize = 0.0f;   // 0 = 主题 control 字号
        float boxSize = 0.0f;    // 0 = 主题 indicator 尺寸
        GuiColor boxColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);       // alpha = 0 时使用主题色
        GuiColor checkedColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor markColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor textColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiTransition transition = GuiTransition::Make(0.16f, GuiEase::OutCubic);
        std::function<void(bool)> onChange;
        GuiControlPlacement placement;
    };

    struct GuiRadioOptions
    {
        bool disabled = false;
        float fontSize = 0.0f;
        float dotSize = 0.0f;
        GuiColor outerColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor selectedColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiColor textColor = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiTransition transition = GuiTransition::Make(0.16f, GuiEase::OutCubic);
        std::function<void(bool)> onChange;
        GuiControlPlacement placement;
    };

    bool GuiCheckboxEx(const char* label, bool* value,
                       const GuiCheckboxOptions& options = GuiCheckboxOptions());
    bool GuiRadioEx(const char* label, bool* value,
                    const GuiRadioOptions& options = GuiRadioOptions());

    // 分段控件（返回 true 表示选中项变化）
    struct GuiSegmentedOptions
    {
        float width = 0.0f;  // 0 = 按文本自适应
        float height = 36.0f;
        bool disabled = false;
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiSegmented(const char* label, const char* const* items, int itemCount,
                      int* selectedIndex);
    bool GuiSegmentedEx(const char* label, const char* const* items, int itemCount,
                        int* selectedIndex, const GuiSegmentedOptions& options);

    // 步进器（加减按钮 + 数值显示）
    bool GuiStepper(const char* label, int* value, int step = 1,
                    int minValue = 0, int maxValue = 100);

    // =========================================================================
    // 设置界面"行式"样式（GuiControls.cpp）
    // 设置窗口与组件 SettingsRender 共用：一行 = 左侧文字 + 右侧控件
    //（Toggle / 滑块 / 下拉），行背景 hover 平滑过渡，左右内边距 = style.padding × 2
    // =========================================================================

    // 设置行：Toggle 开关
    struct GuiSettingsRowOptions
    {
        GuiControlPlacement placement;
    };
    bool SettingsToggleRow(const char* label, bool* value);
    bool SettingsToggleRowEx(const char* label, bool* value, const GuiSettingsRowOptions& options);
    // 设置行：滑块
    bool SettingsSliderRow(const char* label, float* value, float vMin, float vMax,
                           const char* format = "%.2f");
    bool SettingsSliderRowEx(const char* label, float* value, float vMin, float vMax,
                             const char* format, const GuiSettingsRowOptions& options);
    // 设置行：下拉选择
    bool SettingsDropdownRow(const char* label, const char* const* items, int itemCount,
                             int* selectedIndex);
    bool SettingsDropdownRowEx(const char* label, const char* const* items, int itemCount,
                               int* selectedIndex, const GuiSettingsRowOptions& options);

    // =========================================================================
    // 导航与容器（GuiNavigation.cpp）
    // 移植自 EUI-NEO components/tabs.h / carousel.h / datatable.h
    // =========================================================================

    // 标签页（返回 true 表示选中页变化）
    struct GuiTabsOptions
    {
        float height = 40.0f;
        bool disabled = false;
        GuiControlPlacement placement;
    };
    bool GuiTabs(const char* label, const char* const* tabs, int tabCount,
                 int* selectedIndex);
    bool GuiTabsEx(const char* label, const char* const* tabs, int tabCount,
                   int* selectedIndex, const GuiTabsOptions& options);

    // 轮播（左右箭头切换，返回 true 表示选中项变化）
    bool GuiCarousel(const char* label, const char* const* items, int itemCount,
                     int* selectedIndex, float width, float height);

    // 数据表格参数（对应 EUI-NEO v0.6.3 datatable.h 的虚拟化 / 排序 / 筛选 / 列宽）
    struct GuiDatatableOptions
    {
        float rowHeight = 36.0f;             // 固定行高（虚拟化的行距）
        std::string filter;                  // 全列关键词筛选（空串表示不过滤）
        int sortColumn = -1;                 // 受控排序列；< 0 时使用控件内部排序状态
        bool sortDescending = false;         // sortColumn >= 0 时的排序方向
        bool numericSort = false;            // 数值排序（整格可解析为数字时按大小比较）
        bool sortable = true;                // 点击表头切换排序
        bool resizable = true;               // 拖动列边界调整相邻两列宽度
        std::vector<float> columnWidths;     // 初始列宽（空 = 均分；拖动后保留内部状态）
        float minColumnWidth = 60.0f;        // 拖动时的最小列宽
        std::uint64_t revision = 0;          // rows 原地修改后递增，触发筛选/排序索引重建

        // 点击表头时回调 (column, descending)，由外部决定是否受控
        std::function<void(int, bool)> onSort;
        // 列宽变化时回调（拖动期间每次变化都会触发）
        std::function<void(const std::vector<float>&)> onColumnWidthsChange;
        // 行点击回调，参数为原始数据行号（排序 / 筛选不会改变其含义）
        std::function<void(std::size_t)> onRowClick;
        GuiControlPlacement placement;
    };

    // 数据表格（EUI datatable 风格：表头 + 行 + 交替行背景，无交互的兼容入口）
    void GuiDatatable(const char* label,
                      const char* const* headers, int headerCount,
                      const std::vector<std::vector<std::string>>& rows);

    // 增强版数据表格：固定行高虚拟化 + 稳定排序 + 全列筛选 + 列宽拖拽
    // size.x <= 0 时取可用宽度；size.y <= 0 时自适应全部行（不虚拟化）
    void GuiDatatableEx(const char* label,
                        const char* const* headers, int headerCount,
                        const std::vector<std::vector<std::string>>& rows,
                        const ImVec2& size = ImVec2(0.0f, 0.0f),
                        const GuiDatatableOptions& options = GuiDatatableOptions());

    // =========================================================================
    // 可定制数据表格（GuiNavigation.cpp）
    // GuiDatatableEx 面向纯字符串单元格；本组封装保留 ImGui 表格的排序 / 列宽 /
    // 虚拟滚动 / 列显示开关能力，同时允许调用方逐格自定义绘制
    // （图标、迷你进度条、着色文字等）
    // =========================================================================

    struct GuiTableColumn
    {
        const char* header = nullptr;      // 表头文字（"##id" 形式可隐藏显示）
        float width = 0.0f;                // >0 固定宽度；<=0 弹性拉伸
        ImGuiTableColumnFlags flags = 0;   // 追加列 flags（如 DefaultSort / NoResize）
        bool visible = true;               // false 时本帧不创建该列（列显示开关）
    };

    struct GuiTableOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);  // size.x/y <= 0 时取可用宽/高
        bool sortable = false;             // 点击表头排序（配合 GuiTableConsumeSort）
        bool resizable = true;             // 拖动列边界
        bool rowBackground = true;         // 交替行背景
        bool bordersInnerV = false;        // 列间竖线
        bool scrollY = true;               // 垂直滚动
        bool padOuterX = true;             // 表格左右内边距
        GuiControlPlacement placement;
    };

    // 开始表格；返回 false 时无需调用 EndGuiTable
    bool BeginGuiTable(const char* label, const GuiTableColumn* columns, int columnCount,
                       const GuiTableOptions& options = GuiTableOptions());
    bool BeginGuiTableEx(const char* label, const GuiTableColumn* columns, int columnCount,
                         const GuiTableOptions& options);
    void EndGuiTable();

    // 表头行（在 BeginGuiTable 之后、数据行之前调用）
    void GuiTableHeadersRow();

    // 读取用户点击表头产生的排序请求；返回 true 表示本帧排序发生变化。
    // column 为可见列序号（0 起，按 BeginGuiTable 中 visible 列的顺序）
    bool GuiTableConsumeSort(int* column, bool* ascending);

    // 行与单元格
    void GuiTableNextRow();
    void GuiTableCell(int column, bool alignTextToFramePadding = true);

    // 单元格内的迷你进度条（自动垂直居中，并把光标右移以便同行显示文字）
    void GuiTableCellProgress(float value, float width, const GuiColor& fill,
                              const GuiColor& track = GuiColor(0.25f, 0.25f, 0.28f, 1.0f));

    // 虚拟化行遍历：仅对可见行调用 rowCallback（内部使用 ImGuiListClipper），
    // 回调内应调用 GuiTableNextRow / GuiTableCell 提交单元格
    void GuiTableRows(int rowCount, const std::function<void(int)>& rowCallback);

    // 表头右键列显示菜单：紧跟在 GuiTableHeadersRow 之后调用；
    // items 为「显示名 + 绑定到调用方的开关」，勾选后下一帧列集合随之变化
    struct GuiTableColumnToggle
    {
        const char* label = nullptr;
        bool* value = nullptr;
    };
    void GuiTableHeaderColumnMenu(const char* label,
                                  const GuiTableColumnToggle* items, int itemCount);

    // =========================================================================
    // 输入与选择（GuiInput.cpp）
    // 移植自 EUI-NEO components/input.h / dropdown.h / colorpicker.h /
    //           datepicker.h / timepicker.h
    // =========================================================================

    // 文本输入框
    bool GuiInputText(const char* label, std::string* value,
                      const ImVec2& size = ImVec2(0, 0));

    // 下拉选择（返回 true 表示选中项变化）
    bool GuiDropdown(const char* label, const char* const* items, int itemCount,
                     int* selectedIndex);

    // 下拉扩展参数（对应 EUI-NEO dropdown.h：placeholder / open / openUp /
    // itemHeight / disabled / onOpenChange）
    struct GuiDropdownOptions
    {
        const char* placeholder = "请选择";
        bool open = false;              // 受控为 true 时打开；配合 onOpenChange 使用
        bool openUp = false;            // 向上弹出
        float itemHeight = 30.0f;
        bool disabled = false;
        std::function<void(bool)> onOpenChange;
        GuiControlPlacement placement;
    };

    bool GuiDropdownEx(const char* label, const char* const* items, int itemCount,
                       int* selectedIndex, const GuiDropdownOptions& options = GuiDropdownOptions());

    // 颜色选择器（RGBA 浮点数组，返回 true 表示颜色变化）
    bool GuiColorPicker(const char* label, float color[4]);

    // 颜色选择器扩展参数（对应 EUI-NEO colorpicker.h：弹层色板 / 预设色 / 受控 open）
    struct GuiColorPickerOptions
    {
        bool open = false;
        bool showAlpha = true;
        std::vector<GuiColor> swatches;   // 空 = 默认 8 色预设
        std::function<void(bool)> onOpenChange;
        std::function<void(const float*)> onChange;
        GuiControlPlacement placement;
    };

    bool GuiColorPickerEx(const char* label, float color[4],
                          const GuiColorPickerOptions& options = GuiColorPickerOptions());

    // 日期选择器（返回 true 表示日期变化）
    bool GuiDatePicker(const char* label, int* year, int* month, int* day);

    // 日期选择器扩展参数（对应 EUI-NEO datepicker.h：弹层三列滚轮 / 受控 open）
    struct GuiDatePickerOptions
    {
        bool open = false;
        bool openUp = false;
        std::function<void(bool)> onOpenChange;
        GuiControlPlacement placement;
    };

    bool GuiDatePickerEx(const char* label, int* year, int* month, int* day,
                         const GuiDatePickerOptions& options = GuiDatePickerOptions());

    // 时间选择器（返回 true 表示时间变化；minuteStep 为分钟步进，clamp 到 [1, 30]）
    struct GuiTimePickerOptions
    {
        int minuteStep = 1;
        GuiControlPlacement placement;
    };
    bool GuiTimePicker(const char* label, int* hour, int* minute, int minuteStep = 1);
    bool GuiTimePickerEx(const char* label, int* hour, int* minute,
                         const GuiTimePickerOptions& options);

    // =========================================================================
    // 浮层与反馈（GuiOverlay.cpp）
    // 移植自 EUI-NEO components/tooltip.h / dialog.h / contextmenu.h / toast.h
    // =========================================================================

    // 悬浮提示（在当前鼠标位置附近显示）
    void GuiTooltip(const char* text, const ImVec2& position = ImVec2(-1, -1));

    struct GuiTooltipOptions
    {
        ImVec2 position = ImVec2(-1.0f, -1.0f);
    };
    void GuiTooltipEx(const char* text, const GuiTooltipOptions& options);

    // 模态对话框（返回 true 表示被关闭）
    bool GuiDialog(const char* title, bool* open, const char* content);

    // 右键菜单（返回 true 表示选中某项）
    struct GuiContextMenuOptions
    {
        GuiControlPlacement placement; // 仅用于调用方显式定位（菜单仍以鼠标位置为准）
    };
    bool GuiContextMenu(const char* label, const char* const* items, int itemCount,
                        int* selectedIndex);
    bool GuiContextMenuEx(const char* label, const char* const* items, int itemCount,
                          int* selectedIndex, const GuiContextMenuOptions& options);

    // 轻提示（短暂显示后自动消失）
    void GuiToast(const char* text, float duration = 2.0f);

    // =========================================================================
    // 原生系统对话框（GUIBase.cpp，Windows IFileDialog）
    // 移植自 EUI-NEO v0.6.3 core/platform 的 saveFileDialog / selectDirectoryDialog。
    // 只负责选择路径，实际文件读写由调用方完成；字符串入参统一为 UTF-8。
    // =========================================================================

    enum class GuiFileDialogStatus
    {
        Selected,   // 用户确认
        Cancelled,  // 用户取消
        Failed      // COM / 系统调用失败（error 字段给出原因）
    };

    struct GuiFileDialogFilter
    {
        const char* name = nullptr;     // 显示名（UTF-8），如 "图片"
        const char* patterns = nullptr; // 分号分隔的通配符（UTF-8），如 "*.png;*.jpg"
    };

    struct GuiFileDialogOptions
    {
        const char* title = nullptr;            // 对话框标题（UTF-8）
        const char* suggestedName = nullptr;    // 建议文件名（保存对话框，UTF-8）
        const char* defaultExtension = nullptr; // 默认扩展名（不含点，UTF-8）
        const GuiFileDialogFilter* filters = nullptr;
        int filterCount = 0;
        HWND owner = nullptr;                   // 父窗口；nullptr 时使用 ImGui 主视口窗口
    };

    struct GuiFileDialogResult
    {
        GuiFileDialogStatus status = GuiFileDialogStatus::Cancelled;
        std::string path;       // 选中路径（UTF-8，Selected 时有效）
        std::wstring widePath;  // 选中路径（UTF-16，可直接传给 Win32）
        std::string error;      // 失败原因（UTF-8，Failed 时有效）
    };

    // 系统保存文件对话框（支持建议文件名 / 默认扩展名 / 过滤器）
    GuiFileDialogResult GuiSaveFileDialog(const GuiFileDialogOptions& options = GuiFileDialogOptions());
    GuiFileDialogResult GuiSaveFileDialogEx(const GuiFileDialogOptions& options);

    // 系统目录选择对话框（仅返回已存在的目录）
    GuiFileDialogResult GuiSelectDirectoryDialog(const GuiFileDialogOptions& options = GuiFileDialogOptions());
    GuiFileDialogResult GuiSelectDirectoryDialogEx(const GuiFileDialogOptions& options);

    // =========================================================================
    // 滚动与虚拟化（GuiScroll.cpp）
    // 移植自 EUI-NEO components/scroll.h / scrollview.h / virtuallist.h /
    //           virtualmasonry.h
    // =========================================================================

    // 滚动条样式：轨道 / 滑块三态色 / 圆角 / 粗细
    struct GuiScrollStyle
    {
        GuiColor track;
        GuiColor thumb;
        GuiColor thumbHover;
        GuiColor thumbPressed;
        float radius = 999.0f;
        float thickness = 8.0f;

        GuiScrollStyle();
        GuiScrollStyle(const GuiThemeTokens& tokens);
    };

    // 滚动 / 虚拟化行为参数（对应 scrollview.h:38-40 / virtuallist.h:42-45 /
    // virtualmasonry.h:47,70 的开关）
    struct GuiVirtualScrollOptions
    {
        float wheelStep = 48.0f;      // 滚轮单格步进（0 表示用默认 48）
        float scrollbarWidth = 0.0f;  // 滚动条宽度（0 表示用 GuiScrollStyle.thickness）
        float scrollbarGap = 4.0f;    // 滚动条与内容之间的间隙
        std::function<void()> onEndReached; // 触底回调（virtualmasonry.h:47）
        float endReachedThreshold = 1.0f;   // 距底部多少个视口高度时触发
        GuiControlPlacement placement;
    };

    // 独立滚动条：offset 为滚动偏移（自动 clamp 到 [0, contentSize - viewportSize]）
    // size 为滚动条自身占位尺寸（宽/高其一为 0 时取 style.thickness）
    // 返回 true 表示 offset 本帧发生了变化
    struct GuiScrollBarOptions
    {
        GuiScrollStyle style = GuiScrollStyle();
        bool horizontal = false;
        GuiControlPlacement placement;
    };
    bool GuiScrollBar(const char* label, float* offset, float viewportSize, float contentSize,
                      const ImVec2& size, bool horizontal = false,
                      const GuiScrollStyle& style = GuiScrollStyle());
    bool GuiScrollBarEx(const char* label, float* offset, float viewportSize, float contentSize,
                        const ImVec2& size, const GuiScrollBarOptions& options);

    // 滚动视图：Begin 内可放任意 ImGui 控件，End 时按内容高度绘制滚动条并 clamp offset
    // offset 为调用方持有的滚动偏移；返回 false 表示内容不可见，此时仍需调用 End
    struct GuiScrollViewOptions
    {
        GuiScrollStyle style = GuiScrollStyle();
        ImGuiWindowFlags flags = 0;
        GuiVirtualScrollOptions scrollOptions = GuiVirtualScrollOptions();
        GuiControlPlacement placement;
    };
    bool BeginGuiScrollView(const char* label, const ImVec2& size, float* offset,
                            const GuiScrollStyle& style = GuiScrollStyle(),
                            ImGuiWindowFlags flags = 0,
                            const GuiVirtualScrollOptions& scrollOptions = GuiVirtualScrollOptions());
    bool BeginGuiScrollViewEx(const char* label, const ImVec2& size, float* offset,
                              const GuiScrollViewOptions& options);
    void EndGuiScrollView();

    // 虚拟列表可见区间：first/last 为闭区间行索引，min/max 为视口屏幕矩形
    struct GuiVirtualRange
    {
        int first = 0;
        int last = -1;
        float offset = 0.0f;
        ImVec2 min;
        ImVec2 max;
    };

    // 固定行高虚拟列表：提交滚动/滚轮交互并返回可见区间（last < first 表示无可见行）
    struct GuiVirtualListOptions
    {
        float overscanRows = 2.0f;
        GuiScrollStyle style = GuiScrollStyle();
        GuiVirtualScrollOptions scrollOptions = GuiVirtualScrollOptions();
        GuiControlPlacement placement;
    };
    GuiVirtualRange GuiVirtualList(const char* label, const ImVec2& size, int itemCount,
                                   float rowHeight, float* offset, float overscanRows = 2.0f,
                                   const GuiScrollStyle& style = GuiScrollStyle(),
                                   const GuiVirtualScrollOptions& scrollOptions = GuiVirtualScrollOptions());
    GuiVirtualRange GuiVirtualListEx(const char* label, const ImVec2& size, int itemCount,
                                     float rowHeight, float* offset,
                                     const GuiVirtualListOptions& options);

    // 虚拟列表行：绘制行背景 + 命中检测，返回是否被点击
    bool GuiVirtualListRow(const char* label, const GuiVirtualRange& range, int index,
                           float rowHeight, bool selected = false);

    // 瀑布流可见区间
    struct GuiMasonryRange
    {
        int first = 0;
        int last = -1;
        float offset = 0.0f;
        ImVec2 min;
        ImVec2 max;
    };

    // 多列虚拟瀑布流：heightOf(index, columnWidth) 返回该 cell 的高度
    // 列高前缀在 itemCount / columns / gap 变化时才重算，其余帧 O(可见项)
    struct GuiVirtualMasonryOptions
    {
        float overscanRows = 1.0f;
        GuiScrollStyle style = GuiScrollStyle();
        GuiVirtualScrollOptions scrollOptions = GuiVirtualScrollOptions();
        GuiControlPlacement placement;
    };
    GuiMasonryRange GuiVirtualMasonry(const char* label, const ImVec2& size, int itemCount,
                                      int columns, float gap, float* offset,
                                      const std::function<float(int, float)>& heightOf,
                                      float overscanRows = 1.0f,
                                      const GuiScrollStyle& style = GuiScrollStyle(),
                                      const GuiVirtualScrollOptions& scrollOptions = GuiVirtualScrollOptions());
    GuiMasonryRange GuiVirtualMasonryEx(const char* label, const ImVec2& size, int itemCount,
                                        int columns, float gap, float* offset,
                                        const std::function<float(int, float)>& heightOf,
                                        const GuiVirtualMasonryOptions& options);

    // 瀑布流 cell：矩形取自上一次 GuiVirtualMasonry 的布局缓存，返回是否被点击
    bool GuiVirtualMasonryCell(const char* label, int index, bool selected = false);

    // =========================================================================
    // 容器与布局（GuiContainer.cpp）
    // 移植自 EUI-NEO components/navbar.h / sidebar.h / panel.h / layout_debug.h
    // =========================================================================

    // 导航项：图标 + 文字 + 值
    struct GuiNavbarItem
    {
        const char* label = nullptr;
        const char* icon = nullptr;
        int value = 0;
    };

    // 导航栏配置
    struct GuiNavbarOptions
    {
        float width = 0.0f;   // <=0 时取可用宽度
        float height = 64.0f;
        bool compact = false; // 紧凑模式：只显示图标
        const char* brandTitle = nullptr;
        const char* brandIcon = nullptr;
        const char* subtitle = nullptr;
        const char* footerText = nullptr;
        const char* footerIcon = nullptr;
        bool* footerClicked = nullptr; // 输出：footer 按钮本帧是否被点击
        bool dark = true;              // 取暗色 / 亮色主题令牌
        GuiControlPlacement placement;
    };

    // 顶部导航栏：返回 true 表示选中项变化（*selectedIndex 同步更新）
    bool GuiNavbar(const char* label, const GuiNavbarItem* items, int itemCount,
                   int* selectedIndex, const GuiNavbarOptions& options = GuiNavbarOptions());
    bool GuiNavbarEx(const char* label, const GuiNavbarItem* items, int itemCount,
                     int* selectedIndex, const GuiNavbarOptions& options);

    // 右侧抽屉配置
    struct GuiSidebarOptions
    {
        float width = 0.0f;  // <=0 时取可用宽度
        float height = 0.0f; // <=0 时取可用高度
        float drawerWidth = 320.0f;
        const char* title = nullptr;
        const char* eyebrow = nullptr;
        float duration = 0.24f; // 滑入/滑出时长（秒）
        bool dark = true;
        GuiControlPlacement placement;
    };

    // 右侧抽屉：content 为抽屉内部内容回调，返回 true 表示 open 被本帧改变
    bool GuiSidebar(const char* label, bool* open, const GuiSidebarOptions& options = GuiSidebarOptions(),
                    const std::function<void()>& content = nullptr);
    bool GuiSidebarEx(const char* label, bool* open, const GuiSidebarOptions& options,
                      const std::function<void()>& content);

    // 面板容器：绘制 Card 背景并把光标/裁剪推进到内容区（与 EndGuiPanel 配对）
    struct GuiPanelOptions
    {
        GuiCardStyle style = GuiCardStyle();
        GuiControlPlacement placement;
    };
    bool BeginGuiPanel(const char* label, const ImVec2& size,
                       const GuiCardStyle& style = GuiCardStyle());
    bool BeginGuiPanelEx(const char* label, const ImVec2& size, const GuiPanelOptions& options);
    void EndGuiPanel();

    // =========================================================================
    // Card 容器（对应 EUI-NEO components/card.h 的 CardBuilder）
    // 与 BeginGuiPanel 的区别：支持尺寸 / 透明度过渡、内容高度自适应，
    // 圆角 / 阴影 / 边框 / 内边距可配置；zIndex 参数在立即模式下不参与排序。
    // =========================================================================
    struct GuiCardOptions
    {
        float padding = 20.0f;
        float radius = -1.0f;                    // < 0 时使用主题 section 圆角
        GuiColor color = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);                          // alpha = 0 时使用主题 surface
        float borderWidth = 1.0f;
        float borderAlpha = 0.72f;
        bool shadow = true;
        float opacity = 1.0f;
        bool wrapContentHeight = false;          // true 时忽略 size.y，按内容高度
        float estimatedHeight = 0.0f;            // 自适应高度首帧的占位高度（0 = 自动估计）
        bool clipContent = true;
        GuiTransition transition = GuiTransition::Make(0.18f, GuiEase::OutCubic);
        GuiControlPlacement placement;
    };

    // 开始 Card；返回 false 表示内容区不可见（仍需调用 EndGuiCard）
    // size.y <= 0 或 wrapContentHeight 时，Card 高度由上一帧测得的内容高度决定
    bool BeginGuiCard(const char* label, const ImVec2& size,
                      const GuiCardOptions& options = GuiCardOptions());
    bool BeginGuiCardEx(const char* label, const ImVec2& size, const GuiCardOptions& options);
    void EndGuiCard();

    // 布局调试样式：外框 / 内边距 / 内容区 / 标签
    struct GuiLayoutDebugStyle
    {
        GuiColor frame;
        GuiColor padding;
        GuiColor content;
        GuiColor label;
        float stroke = 1.0f;
        float labelFontSize = 12.0f;
        float labelLineHeight = 16.0f;
        float labelX = 8.0f;
        float labelY = 6.0f;
        float labelHeight = 18.0f;

        GuiLayoutDebugStyle();
        GuiLayoutDebugStyle(const GuiThemeTokens& tokens);
    };

    // 布局调试覆盖层：外框 + inset 内边距 + 内容区描边 + 尺寸标签
    struct GuiLayoutDebugOptions
    {
        GuiLayoutDebugStyle style = GuiLayoutDebugStyle();
        GuiControlPlacement placement;
    };
    void GuiLayoutDebugOverlay(const char* label, const ImVec2& size, float inset,
                               const char* text = nullptr,
                               const GuiLayoutDebugStyle& style = GuiLayoutDebugStyle());
    void GuiLayoutDebugOverlayEx(const char* label, const ImVec2& size, float inset,
                                 const char* text, const GuiLayoutDebugOptions& options);

    // =========================================================================
    // 基础元素（GuiElement.cpp）
    // 移植自 EUI-NEO components/text.h / image.h / mousearea.h
    // =========================================================================

    // 水平对齐
    enum class GuiTextAlign
    {
        Left,
        Center,
        Right
    };

    // 文本绘制：fontSize<=0 用 ImGui 当前字号；maxWidth>0 时按像素换行
    // color.a<=0 时取主题 text 色；返回实际占用尺寸，光标推进到其下方
    // fontSize = 0 时使用主题 label 字号；color 透明时使用主题 text 色
    ImVec2 GuiText(const char* text, float fontSize = 0.0f,
                   GuiColor color = GuiColor(0.0f, 0.0f, 0.0f, 0.0f),
                   GuiTextAlign align = GuiTextAlign::Left,
                   float maxWidth = 0.0f, float lineHeight = 0.0f);

    struct GuiTextOptions
    {
        float fontSize = 0.0f;
        GuiColor color = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
        GuiTextAlign align = GuiTextAlign::Left;
        float maxWidth = 0.0f;
        float lineHeight = 0.0f;
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    ImVec2 GuiTextEx(const char* text, const GuiTextOptions& options);

    // 文本测量（不绘制）：maxWidth>0 时返回换行后的实际宽高
    ImVec2 GuiTextMeasure(const char* text, float fontSize = 0.0f,
                          float maxWidth = 0.0f, float lineHeight = 0.0f);

    // 图片：纹理 + UV + tint + 透明度 + 圆角裁剪（texture 为空时不绘制）
    void GuiImage(const char* label, Texture2D texture, const ImVec2& size,
                  GuiColor tint = GuiColor(), float rounding = 0.0f, float opacity = 1.0f,
                  const ImVec2& uv0 = ImVec2(0.0f, 0.0f), const ImVec2& uv1 = ImVec2(1.0f, 1.0f));

    struct GuiImageOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
        GuiColor tint = GuiColor();
        float rounding = 0.0f;
        float opacity = 1.0f;
        ImVec2 uv0 = ImVec2(0.0f, 0.0f);
        ImVec2 uv1 = ImVec2(1.0f, 1.0f);
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    void GuiImageEx(const char* label, Texture2D texture, const GuiImageOptions& options);

    // Markdown 文档控件（对应 EUI-NEO components/markdown.h 的「带滚动视口的 Markdown 控件」语义）
    // 基于项目内置 imgui_md（md4c 解析）+ Card 背景 + 滚动视口；
    // 字号层级由 imgui_md::get_font_size 提供 —— 单一字体文件 + ImGui 1.92 动态字号烘焙，
    // 不加载多份字号字体，因此不会产生成倍的内存占用
    // offset 为调用方持有的滚动偏移；返回 true 表示渲染成功
    bool GuiMarkdown(const char* label, const char* markdownText, float* offset,
                     const ImVec2& size, const GuiCardStyle& style = GuiCardStyle());

    struct GuiMarkdownOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
        GuiCardStyle style = GuiCardStyle();
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiMarkdownEx(const char* label, const char* markdownText, float* offset,
                       const GuiMarkdownOptions& options);

    // 鼠标区域配置（事件族对应 mousearea.h:58-81）
    struct GuiMouseAreaOptions
    {
        bool disabled = false;
        float rounding = 0.0f;
        GuiColor color = GuiColor(0.0f, 0.0f, 0.0f, 0.0f); // alpha<=0 时不绘制背景
        ImGuiMouseCursor cursor = ImGuiMouseCursor_Arrow;
        const char* tooltip = nullptr;

        // 事件族（未设置的回调不触发）
        std::function<void()> onPress;                 // 按下
        std::function<void()> onRelease;               // 抬起
        std::function<void()> onHover;                 // 每帧悬浮时
        std::function<void(float, float)> onDrag;      // 拖拽（累计位移 dx, dy）
        std::function<void(float)> onScroll;           // 滚轮（单位：格）
        bool acceptRightButton = false;                // 是否接受右键（acceptedButtons）
        GuiControlPlacement placement;
    };

    // 鼠标区域原语：hover 时设置鼠标指针，可选背景与 tooltip，返回是否被点击
    bool GuiMouseArea(const char* label, const ImVec2& size,
                      const GuiMouseAreaOptions& options = GuiMouseAreaOptions(),
                      const std::function<void()>& onClick = nullptr);
    bool GuiMouseAreaEx(const char* label, const ImVec2& size,
                        const GuiMouseAreaOptions& options,
                        const std::function<void()>& onClick);

    // =========================================================================
    // workshop 实验组件（GuiWorkshop.cpp）
    // 移植自 EUI-NEO components/workshop/heart_switch.h / neumorphic_button.h /
    //           tilt_card.h / card_slider.h
    // =========================================================================

    // 心形点赞开关：点击切换，按下缩放回弹 + 颜色过渡，返回 true 表示状态变化
    struct GuiHeartSwitchOptions
    {
        ImVec2 size = ImVec2(36.0f, 36.0f);
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiHeartSwitch(const char* label, bool* value, const ImVec2& size = ImVec2(36.0f, 36.0f));
    bool GuiHeartSwitchEx(const char* label, bool* value, const GuiHeartSwitchOptions& options);

    // 新拟态按钮：亮/暗双阴影凸起，按下转为双内阴影并缩放
    struct GuiNeumorphicButtonOptions
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiNeumorphicButton(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f));
    bool GuiNeumorphicButtonEx(const char* label, const GuiNeumorphicButtonOptions& options);

    // 3D 倾斜卡片：鼠标在卡片上移动时按透视偏移四角并叠加高光
    struct GuiTiltCardOptions
    {
        ImVec2 size = ImVec2(240.0f, 150.0f);
        const char* subtitle = nullptr;
        std::function<void()> content = nullptr;
        ImVec2 position = ImVec2(0.0f, 0.0f);
        bool usePosition = false;
    };
    bool GuiTiltCard(const char* label, const ImVec2& size, const char* title,
                     const char* subtitle = nullptr,
                     const std::function<void()>& content = nullptr);
    bool GuiTiltCardEx(const char* label, const char* title, const GuiTiltCardOptions& options);

    // 卡片轮播：textures 可为 nullptr 项（无图时用 surface 底色），返回选中项是否变化
    bool GuiCardSlider(const char* label, const Texture2D* textures, const char* const* titles,
                       const char* const* subtitles, int count, int* selectedIndex,
                       const ImVec2& size);

    // =========================================================================
    // EUI-NEO 参数级变体（按上游 Builder 开关补齐，实现在各自分组的 .cpp 中）
    // =========================================================================

    // --- 按钮变体（GuiControls.cpp，对应 button.h:51-52/65/70）---
    // icon 为 FontAwesome 图标字符串（绘制在文字左侧）；disabled 时变灰且不响应
    // 标签为 "文字##id" 时图标与文字并排，标签为空时只显示图标
    bool GuiButtonEx(const char* label, const ImVec2& size = ImVec2(0.0f, 0.0f),
                     const char* icon = nullptr, bool disabled = false,
                     float pressScale = 0.985f);

    // --- 步进器变体（GuiControls.cpp，对应 stepper.h:61-66）---
    struct GuiStepperOptions
    {
        int step = 1;
        int minValue = 0;
        int maxValue = 100;
        int base = 10;               // 2 / 8 / 10 / 16
        int digits = 0;              // >0：补零到固定位数
        int bitWidth = 0;            // >0：按位宽补零（2/8/16 进制）
        bool showBasePrefix = false; // 0b / 0o / 0x 前缀
        bool uppercase = false;      // 十六进制大写
        GuiControlPlacement placement;
    };
    bool GuiStepperEx(const char* label, int* value, const GuiStepperOptions& options);

    // --- 输入框变体（GuiInput.cpp，对应 input.h:58-61/81-85）---
    struct GuiInputOptions
    {
        bool multiline = false;
        bool scrollbar = true;
        const char* placeholder = nullptr;
        int visibleLines = 3;                  // 多行时的可见行数
        float fontSize = 0.0f;                 // 0 = 使用当前字号
        ImFont* font = nullptr;                // 可选字体（对应 EUI fontFamily）
        float inset = 8.0f;                    // 内容内边距
        bool disabled = false;
        bool password = false;
        bool readOnly = false;
        int maxLength = 0;                     // 0 = 不限制
        std::function<void()> onEnter;         // 单行：回车提交
        std::function<void(bool)> onFocus;     // 焦点变化
        std::function<void(const std::string&)> onChange; // 每次编辑后回调
        GuiControlPlacement placement;
    };
    bool GuiInputTextEx(const char* label, std::string* value, const ImVec2& size = ImVec2(0.0f, 0.0f),
                        const GuiInputOptions& options = GuiInputOptions());

    // --- 对话框变体（GuiOverlay.cpp，对应 dialog.h:64-65/75-77）---
    struct GuiDialogOptions
    {
        const char* primaryText = nullptr;   // 主按钮文字（空则用"确定"）
        const char* secondaryText = nullptr; // 次按钮文字（空则不显示）
        std::function<void()> content;       // 自定义内容（替代纯文本消息）
        std::function<void()> onPrimary;
        std::function<void()> onSecondary;
        GuiControlPlacement placement;
    };
    bool GuiDialogEx(const char* title, bool* open, const char* message,
                     const GuiDialogOptions& options = GuiDialogOptions());

    // --- 多级右键菜单（GuiOverlay.cpp，对应 contextmenu.h:98/108）---
    struct GuiMenuItem
    {
        const char* label = nullptr;
        const GuiMenuItem* children = nullptr; // 子菜单数组（空表示叶子项）
        int childCount = 0;
        int value = -1;                        // 叶子项返回值
    };
    // 返回 true 表示选中了某个叶子项；*selectedValue 为其 value
    struct GuiContextMenuTreeOptions
    {
        GuiControlPlacement placement;
    };
    bool GuiContextMenuTree(const char* label, const GuiMenuItem* items, int itemCount,
                            int* selectedValue);
    bool GuiContextMenuTreeEx(const char* label, const GuiMenuItem* items, int itemCount,
                              int* selectedValue, const GuiContextMenuTreeOptions& options);

    // --- Toast 变体（GuiOverlay.cpp，对应 toast.h:52-55/65-66）---
    struct GuiToastOptions
    {
        const char* title = nullptr;
        const char* icon = nullptr;
        float width = 380.0f;                    // 最大宽度
        float height = 0.0f;                     // 0 = 按内容自适应
        ImVec2 screen = ImVec2(0.0f, 0.0f);      // (0,0) = 当前视口尺寸
        float margin = 16.0f;                    // 距屏幕边缘
        float fadeInSeconds = 0.16f;
        float fadeOutSeconds = 0.24f;
        std::function<void()> onDismiss;         // 手动关闭
        std::function<void()> onAutoDismiss;     // 到时自动关闭
    };
    void GuiToastEx(const char* text, float duration, const GuiToastOptions& options);

    // --- Tooltip 绑定（GuiOverlay.cpp，对应 tooltip.h:37-40）---
    // 必须紧跟目标控件之后调用：内部用 IsItemHovered 判定，sourceId 仅用于 ID 隔离
    void GuiTooltipFor(const char* sourceId, const char* text,
                       const ImVec2& anchor = ImVec2(-1.0f, -1.0f),
                       const ImVec2& bounds = ImVec2(0.0f, 0.0f));
    struct GuiTooltipForOptions
    {
        ImVec2 anchor = ImVec2(-1.0f, -1.0f);
        ImVec2 bounds = ImVec2(0.0f, 0.0f);
    };
    void GuiTooltipForEx(const char* sourceId, const char* text,
                         const GuiTooltipForOptions& options);

    // --- 轮播图文项（GuiNavigation.cpp，对应 carousel.h:58/65-67）---
    struct GuiCarouselItem
    {
        const char* title = nullptr;
        const char* subtitle = nullptr;
        Texture2D texture = nullptr; // 为空时用表面色占位
    };
    struct GuiCarouselOptions
    {
        float cardWidthRatio = 0.62f; // 卡片宽 / 视口宽（clamp 到 0.32~1.0）
        float overlap = 0.26f;        // 相邻卡片重叠比例（clamp 到 0~0.6）
        float parallax = 0.35f;       // 左右卡片的缩小比例（0 表示不缩）
        float duration = 0.24f;       // 切页动画时长（秒），越小收敛越快
        GuiControlPlacement placement;
    };
    bool GuiCarouselEx(const char* label, const GuiCarouselItem* items, int itemCount,
                       int* selectedIndex, float width, float height,
                       const GuiCarouselOptions& options = GuiCarouselOptions());

    // --- 文本层级（GuiElement.cpp，对应 text.h:13/21/29 的三档样式）---
    void GuiTextBody(const char* text, float maxWidth = 0.0f);
    void GuiTextTitle(const char* text, float maxWidth = 0.0f);
    void GuiTextSubtitle(const char* text, float maxWidth = 0.0f);

    // --- 语义化主题组合（GuiTheme.cpp，对应 theme.h:181-270）---
    struct GuiPageVisualTokens
    {
        GuiColor titleColor;
        GuiColor subtitleColor;
        GuiColor bodyColor;
        GuiColor cardColor;
        GuiColor mutedCardColor;
        GuiColor softAccentColor;
        float headerTopInset = 24.0f;
        float headerTitleGap = 30.0f;
        float headerContentGap = 40.0f;
        float headerTitleSize = 31.0f;
        float headerSubtitleSize = 20.0f;
        float sectionGap = 16.0f;
        float sectionInset = 20.0f;
        float sectionRounding = 18.0f;
        float labelSize = 17.0f;
        float fieldHeight = 35.0f;
    };

    struct GuiFieldVisualTokens
    {
        float rounding = 6.0f;
        float horizontalInset = 10.0f;
        float focusLineHeight = 2.0f;
        float borderLineHeight = 1.0f;
        float popupRounding = 10.0f;
        float popupOverlap = 1.0f;
        GuiColor popupShadowColor;
        float popupShadowBlur = 0.0f;
        float popupShadowOffsetY = 0.0f;
    };

    GuiPageVisualTokens GuiPageVisuals(const GuiThemeTokens& tokens);
    GuiFieldVisualTokens GuiFieldVisuals(const GuiThemeTokens& tokens);
    GuiColor GuiButtonHoverColor(const GuiThemeTokens& tokens, const GuiColor& base);
    GuiColor GuiButtonPressedColor(const GuiThemeTokens& tokens, const GuiColor& base);
    GuiShadowStyle GuiPopupShadow(const GuiThemeTokens& tokens);

    // --- 主题派生工具（对应 EUI theme.h 的 border / buttonBorder / shadow /
    //     resolveFieldFill，供 Card / 弹层 / 表单控件复用）---
    struct GuiBorderStyle
    {
        float width = 1.0f;
        GuiColor color = GuiColor(0.0f, 0.0f, 0.0f, 0.0f);
    };

    GuiBorderStyle GuiThemeBorder(const GuiThemeTokens& tokens, float width = 1.0f,
                                  float opacity = 1.0f);
    GuiBorderStyle GuiButtonBorder(const GuiThemeTokens& tokens, bool primary = true);
    GuiColor GuiResolveFieldFill(const GuiThemeTokens& tokens, const GuiColor& baseColor,
                                 float hoverAmount, float activeAmount);
    GuiShadowStyle GuiButtonShadow(const GuiThemeTokens& tokens);
    GuiShadowStyle GuiPanelShadow(const GuiThemeTokens& tokens);

    // --- 卡片轮播参数（GuiWorkshop.cpp，对应 card_slider.h:62-66）---
    struct GuiCardSliderOptions
    {
        float duration = 0.28f;   // 切页动画时长（秒）
        float interval = 3.0f;    // 自动播放间隔（秒）
        float cardSpacing = 0.0f; // 额外卡片间距（像素，叠加在基准位距上）
        bool autoPlay = false;
        bool background = true;   // 是否绘制背景遮罩
        bool tilt = false;        // 侧边卡片是否带轻微倾斜
        GuiControlPlacement placement;
    };
    bool GuiCardSliderEx(const char* label, const Texture2D* textures, const char* const* titles,
                         const char* const* subtitles, int count, int* selectedIndex,
                         const ImVec2& size, const GuiCardSliderOptions& options = GuiCardSliderOptions());
}

// =============================================================================
// D3D11 + DirectComposition 初始化（GUIBase.cpp）
// =============================================================================

bool CreateDeviceD3D(HWND hWnd);
void CleanupDeviceD3D();
void CreateRenderTarget();
void CleanupRenderTarget();
bool InitDirectComposition(IDXGIDevice* dxgiDevice, HWND hWnd);

// =============================================================================
// 扩展模块：组件玻璃背景（GuiGlass.cpp / GuiGlass.h）
// =============================================================================
#include "GuiGlass.h"
