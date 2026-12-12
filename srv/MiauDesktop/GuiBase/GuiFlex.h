#pragma once

// GuiFlex.h
// Yoga + ImGui 混合布局：外层用 Yoga 计算 item 之间的矩形，内层继续使用 ImGui 光标。
//
// 使用方式（类似 ImGui 的 Begin/End）：
//   GuiBase::FlexConfig config;
//   config.direction = GuiBase::FlexDirection::Row;
//   config.gap = 8.0f;
//   if (GuiBase::BeginFlex("toolbar", config))
//   {
//       GuiBase::FlexItemConfig item;
//       item.width = GuiBase::FlexLength::Px(120.0f);
//       item.height = GuiBase::FlexLength::Px(32.0f);
//       GuiBase::FlexItem("save", item);
//       GuiBase::GuiButton("保存", ImVec2(120.0f, 32.0f));
//       GuiBase::EndFlexItem();
//   }
//   GuiBase::EndFlex();
//
// 关键约定：
// - Yoga 只负责“item 与 item 之间”的布局；item 内部仍然由 ImGui 光标控制。
// - FlexItem 只做 SetCursorScreenPos + PushClipRect，因此内部 Button / SameLine /
//   BeginChild / 自定义坐标计算保持原样。
// - EndFlex 调用 YGNodeCalculateLayout，把 Yoga 绝对矩形写入缓存，供下一帧
//   BeginFlex / FlexItem 使用，并把 ImGui 光标推进到容器底部。
// - item 的 Auto / FitContent 尺寸来自显式 measure 回调（上一帧测量结果缓存）。
//   没有 measure 时使用 estimatedSize；首帧允许短暂重叠。

#include "../Framework.h"

#include <functional>
#include <string>

namespace GuiBase
{
    // -------------------------------------------------------------------------
    // Flex 配置
    // -------------------------------------------------------------------------

    enum class FlexDirection
    {
        Row,
        Column,
        RowReverse,
        ColumnReverse,
    };

    enum class FlexJustify
    {
        Start,
        Center,
        End,
        SpaceBetween,
        SpaceAround,
        SpaceEvenly,
    };

    enum class FlexAlign
    {
        Auto,     // 仅 FlexItem 使用：继承容器 alignItems
        Start,
        Center,
        End,
        Stretch,
        Baseline,
    };

    enum class FlexWrap
    {
        NoWrap,
        Wrap,
        WrapReverse,
    };

    // CSS 风格长度。Auto / FitContent 的 item 通过 measure 回调得到内容尺寸；
    // 未提供 measure 时退回 estimatedSize。
    struct FlexLength
    {
        enum class Unit
        {
            Auto,
            FitContent,
            Point,
            Percent,
        };

        Unit unit = Unit::Auto;
        float value = 0.0f;

        static constexpr FlexLength Auto() { return FlexLength{ Unit::Auto, 0.0f }; }
        static constexpr FlexLength FitContent() { return FlexLength{ Unit::FitContent, 0.0f }; }
        static constexpr FlexLength Px(float px) { return FlexLength{ Unit::Point, px }; }
        static constexpr FlexLength Percent(float percent) { return FlexLength{ Unit::Percent, percent }; }

        constexpr bool IsAutoLike() const
        {
            return unit == Unit::Auto || unit == Unit::FitContent;
        }

        constexpr bool IsDefined() const
        {
            return unit == Unit::Point || unit == Unit::Percent;
        }
    };

    struct FlexInsets
    {
        float left = 0.0f;
        float top = 0.0f;
        float right = 0.0f;
        float bottom = 0.0f;

        FlexInsets() = default;
        explicit FlexInsets(float all)
            : left(all), top(all), right(all), bottom(all)
        {
        }
        FlexInsets(float horizontal, float vertical)
            : left(horizontal), top(vertical), right(horizontal), bottom(vertical)
        {
        }
        FlexInsets(float left_, float top_, float right_, float bottom_)
            : left(left_), top(top_), right(right_), bottom(bottom_)
        {
        }
    };

    struct FlexMargins
    {
        FlexLength left = FlexLength::Px(0.0f);
        FlexLength top = FlexLength::Px(0.0f);
        FlexLength right = FlexLength::Px(0.0f);
        FlexLength bottom = FlexLength::Px(0.0f);

        FlexMargins() = default;
        explicit FlexMargins(const FlexLength& all)
            : left(all), top(all), right(all), bottom(all)
        {
        }
        FlexMargins(const FlexLength& horizontal, const FlexLength& vertical)
            : left(horizontal), top(vertical), right(horizontal), bottom(vertical)
        {
        }
        FlexMargins(const FlexLength& left_, const FlexLength& top_,
                    const FlexLength& right_, const FlexLength& bottom_)
            : left(left_), top(top_), right(right_), bottom(bottom_)
        {
        }
    };

    // measure 回调输入：Yoga 的可用约束 + 上一帧该 item 的矩形。
    // availableWidth / availableHeight 为 0 表示该轴没有限制。
    struct FlexMeasureInput
    {
        float availableWidth = 0.0f;
        float availableHeight = 0.0f;
        float previousWidth = 0.0f;
        float previousHeight = 0.0f;
        int index = 0;
        const char* id = nullptr;
    };

    using FlexMeasureFn = std::function<ImVec2(const FlexMeasureInput&)>;

    struct FlexItemConfig
    {
        FlexLength width = FlexLength::Auto();
        FlexLength height = FlexLength::Auto();
        FlexLength minWidth = FlexLength::Auto();
        FlexLength maxWidth = FlexLength::Auto();
        FlexLength minHeight = FlexLength::Auto();
        FlexLength maxHeight = FlexLength::Auto();
        FlexLength flexBasis = FlexLength::Auto();

        float flexGrow = 0.0f;
        float flexShrink = 1.0f; // CSS 默认 1；Yoga 默认 0，这里按 CSS 处理

        FlexAlign alignSelf = FlexAlign::Auto;
        FlexMargins margin = FlexMargins();

        // Auto / FitContent 轴的显式测量。只在需要自适应尺寸时调用。
        FlexMeasureFn measure = nullptr;

        // 没有显式 measure 时，是否用 item 内 ImGui 内容的实际矩形作为兜底测量。
        // 适合 Button/Checkbox 等固定尺寸控件；复杂 DrawList / 自绘内容建议关闭并显式 measure。
        bool autoMeasureContent = true;

        // 首帧（还没有测量缓存）的占位尺寸，避免 0 尺寸或无穷大。
        ImVec2 estimatedSize = ImVec2(0.0f, 0.0f);

        // 是否把 item 内容裁剪到 Yoga 计算出的矩形。
        bool clip = true;
    };

    struct FlexConfig
    {
        FlexDirection direction = FlexDirection::Row;

        float gap = 0.0f;
        // < 0 表示复用 gap；>= 0 时分别覆盖 row / column gap。
        float rowGap = -1.0f;
        float columnGap = -1.0f;

        FlexInsets padding = FlexInsets();

        FlexJustify justifyContent = FlexJustify::Start;
        FlexAlign alignItems = FlexAlign::Stretch;
        FlexAlign alignContent = FlexAlign::Start;
        FlexWrap wrap = FlexWrap::NoWrap;

        // 容器尺寸。默认横向撑满当前可用宽度、纵向由内容决定（CSS block/flex 行为）。
        FlexLength width = FlexLength::Percent(100.0f);
        FlexLength height = FlexLength::Auto();
        FlexLength minWidth = FlexLength::Auto();
        FlexLength maxWidth = FlexLength::Auto();
        FlexLength minHeight = FlexLength::Auto();
        FlexLength maxHeight = FlexLength::Auto();

        // 内容区高度尚未测量时的首帧占位高度。
        ImVec2 estimatedSize = ImVec2(0.0f, 0.0f);

        // 调试描边：绘制每个 item 的 Yoga 矩形（下一帧生效）。
        bool debugDraw = false;
    };

    // -------------------------------------------------------------------------
    // Flex API
    // -------------------------------------------------------------------------

    // 开始一个 Flex 容器。返回 false 时仍必须调用 EndFlex()。
    bool BeginFlex(const char* id, const FlexConfig& config = FlexConfig());

    // 开始一个 Flex item。只移动 ImGui 光标并裁剪；内部照常写原始 ImGui 调用。
    // 返回 false 时仍必须调用 EndFlexItem()。
    bool FlexItem(const char* id, const FlexItemConfig& config = FlexItemConfig());

    // 结束当前 item：记录测量结果、恢复光标 / 裁剪。
    void EndFlexItem();

    // 结束当前容器：YGNodeCalculateLayout → 写下一帧缓存 → 推进光标到容器底部。
    void EndFlex();

    // -------------------------------------------------------------------------
    // 常用测量辅助
    // -------------------------------------------------------------------------

    // 固定尺寸（适合 Button 等已知大小的控件）。
    FlexMeasureFn FlexMeasureSize(const ImVec2& size);

    // 文本尺寸；wrapWidth <= 0 时使用 measure 输入的 availableWidth。
    FlexMeasureFn FlexMeasureText(std::string text, float wrapWidth = 0.0f, float fontSize = 0.0f);

    // 当前是否处于 Flex 容器内（可用于自定义控件判断是否接管尺寸）。
    bool IsInFlex();

    // 当前打开的 FlexItem 的矩形尺寸；不在 item 内时返回 (0,0)。
    // 用于 item 内部的 BeginChild / 自定义内容尺寸，避免使用整个窗口的可用宽度。
    ImVec2 FlexItemSize();

    // 完整演示页：由 GuiGallery 的“Flex 布局”标签页调用。
    void FlexLayoutDemo();
} // namespace GuiBase
