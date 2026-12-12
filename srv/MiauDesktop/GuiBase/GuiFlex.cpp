// GuiFlex.cpp
// Yoga + ImGui 混合布局实现。
//
// 设计要点：
// - 每个容器维护一份“上一帧布局快照”（item 矩形 + 容器尺寸）。
// - BeginFlex / FlexItem 使用快照定位；EndFlex 重新构建 Yoga 树并计算下一帧快照。
// - Yoga 节点只在 EndFlex 内短暂存在，计算完立即 YGNodeFreeRecursive。
// - item 的 Auto / FitContent 尺寸由显式 measure 回调得到，并作为“上一帧测量缓存”
//   在下一帧通过 Yoga measure func 提供给布局引擎。

#include "GuiFlex.h"

#include <yoga/Yoga.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <deque>
#include <unordered_map>
#include <vector>

namespace GuiBase
{
namespace
{
    // ---------------------------------------------------------------------
    // Yoga 枚举映射
    // ---------------------------------------------------------------------

    YGFlexDirection ToYoga(FlexDirection value)
    {
        switch (value)
        {
        case FlexDirection::Row: return YGFlexDirectionRow;
        case FlexDirection::Column: return YGFlexDirectionColumn;
        case FlexDirection::RowReverse: return YGFlexDirectionRowReverse;
        case FlexDirection::ColumnReverse: return YGFlexDirectionColumnReverse;
        }
        return YGFlexDirectionRow;
    }

    YGJustify ToYoga(FlexJustify value)
    {
        switch (value)
        {
        case FlexJustify::Start: return YGJustifyFlexStart;
        case FlexJustify::Center: return YGJustifyCenter;
        case FlexJustify::End: return YGJustifyFlexEnd;
        case FlexJustify::SpaceBetween: return YGJustifySpaceBetween;
        case FlexJustify::SpaceAround: return YGJustifySpaceAround;
        case FlexJustify::SpaceEvenly: return YGJustifySpaceEvenly;
        }
        return YGJustifyFlexStart;
    }

    YGAlign ToYoga(FlexAlign value)
    {
        switch (value)
        {
        case FlexAlign::Auto: return YGAlignAuto;
        case FlexAlign::Start: return YGAlignFlexStart;
        case FlexAlign::Center: return YGAlignCenter;
        case FlexAlign::End: return YGAlignFlexEnd;
        case FlexAlign::Stretch: return YGAlignStretch;
        case FlexAlign::Baseline: return YGAlignBaseline;
        }
        return YGAlignAuto;
    }

    YGWrap ToYoga(FlexWrap value)
    {
        switch (value)
        {
        case FlexWrap::NoWrap: return YGWrapNoWrap;
        case FlexWrap::Wrap: return YGWrapWrap;
        case FlexWrap::WrapReverse: return YGWrapWrapReverse;
        }
        return YGWrapNoWrap;
    }

    YGEdge ToYogaEdge(int edge)
    {
        switch (edge)
        {
        case 0: return YGEdgeLeft;
        case 1: return YGEdgeTop;
        case 2: return YGEdgeRight;
        default: return YGEdgeBottom;
        }
    }

    // ---------------------------------------------------------------------
    // 全局 Yoga 配置
    // ---------------------------------------------------------------------

    YGConfigRef FlexYogaConfig()
    {
        static YGConfigRef config = []()
        {
            YGConfigRef result = YGConfigNew();
            // 使用 CSS 直觉：row 默认、shrink=1、align-content=stretch。
            YGConfigSetUseWebDefaults(result, true);
            YGConfigSetPointScaleFactor(result, 1.0f);
            return result;
        }();
        return config;
    }

    bool IsFinitePositive(float value)
    {
        return std::isfinite(value) && value > 0.0f;
    }

    float SanitizeSize(float value)
    {
        if (!std::isfinite(value) || value < 0.0f)
        {
            return 0.0f;
        }
        return value;
    }

    // ---------------------------------------------------------------------
    // 持久化布局快照
    // ---------------------------------------------------------------------

    struct FlexRect
    {
        ImVec2 min = ImVec2(0.0f, 0.0f);
        ImVec2 max = ImVec2(0.0f, 0.0f);

        ImVec2 Size() const
        {
            return ImVec2(std::max(0.0f, max.x - min.x), std::max(0.0f, max.y - min.y));
        }
    };

    struct FlexState
    {
        ImGuiID key = 0;
        int lastFrame = -1;
        bool hasLayout = false;
        ImVec2 containerPos = ImVec2(0.0f, 0.0f);
        ImVec2 containerSize = ImVec2(0.0f, 0.0f);
        float intrinsicWidth = 0.0f; // 内容固有宽度，用于 AlwaysAutoResize 窗口稳定布局
        std::vector<FlexRect> rects;
    };

    struct FlexItemRecord
    {
        ImGuiID id = 0;
        FlexItemConfig config;
        FlexRect rect;              // 本帧绘制使用的矩形（上一帧 Yoga 结果 / 首帧 fallback）
        ImVec2 measuredSize = ImVec2(0.0f, 0.0f); // 本帧 measure 回调结果，供 EndFlex 使用
        bool hasMeasured = false;
        int index = 0;
    };

    struct FlexContext
    {
        bool valid = false;
        ImGuiID stateKey = 0;
        FlexConfig config;

        ImVec2 containerPos = ImVec2(0.0f, 0.0f);
        ImVec2 containerSize = ImVec2(0.0f, 0.0f);
        ImVec2 innerAvail = ImVec2(0.0f, 0.0f);

        bool hasCachedLayout = false;
        std::vector<FlexRect> cachedRects;

        std::vector<FlexItemRecord> items;
        int nextItemIndex = 0;
        int openItemIndex = -1;

        ImVec2 savedCursor = ImVec2(0.0f, 0.0f);
        ImVec2 fallbackCursor = ImVec2(0.0f, 0.0f);
    };

    std::unordered_map<ImGuiID, FlexState> g_flexStates;
    std::vector<FlexContext> g_flexStack;

    // Yoga measure 回调只读取该缓存，不在此回调中调用 ImGui 控件。
    struct FlexMeasureCache
    {
        ImVec2 size = ImVec2(0.0f, 0.0f);
    };

    YGSize FlexMeasureCallback(YGNodeConstRef node, float width, YGMeasureMode widthMode,
                               float height, YGMeasureMode heightMode)
    {
        const FlexMeasureCache* cache =
            static_cast<const FlexMeasureCache*>(YGNodeGetContext(node));
        ImVec2 result = cache != nullptr ? cache->size : ImVec2(0.0f, 0.0f);

        if (widthMode == YGMeasureModeExactly)
        {
            result.x = width;
        }
        else if (widthMode == YGMeasureModeAtMost && std::isfinite(width) && width >= 0.0f)
        {
            result.x = std::min(result.x, width);
        }
        if (heightMode == YGMeasureModeExactly)
        {
            result.y = height;
        }
        else if (heightMode == YGMeasureModeAtMost && std::isfinite(height) && height >= 0.0f)
        {
            result.y = std::min(result.y, height);
        }

        return YGSize{ SanitizeSize(result.x), SanitizeSize(result.y) };
    }

    // ---------------------------------------------------------------------
    // 尺寸 / 样式应用
    // ---------------------------------------------------------------------

    void ApplyWidth(YGNodeRef node, const FlexLength& length)
    {
        switch (length.unit)
        {
        case FlexLength::Unit::Point:
            YGNodeStyleSetWidth(node, std::max(0.0f, length.value));
            break;
        case FlexLength::Unit::Percent:
            YGNodeStyleSetWidthPercent(node, std::max(0.0f, length.value));
            break;
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            // 交给 measure func（Auto/FitContent 的叶子节点）。
            break;
        }
    }

    void ApplyHeight(YGNodeRef node, const FlexLength& length)
    {
        switch (length.unit)
        {
        case FlexLength::Unit::Point:
            YGNodeStyleSetHeight(node, std::max(0.0f, length.value));
            break;
        case FlexLength::Unit::Percent:
            YGNodeStyleSetHeightPercent(node, std::max(0.0f, length.value));
            break;
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            break;
        }
    }

    void ApplyMinMax(YGNodeRef node, const FlexItemConfig& config)
    {
        switch (config.minWidth.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMinWidth(node, std::max(0.0f, config.minWidth.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMinWidthPercent(node, std::max(0.0f, config.minWidth.value)); break;
        default: break;
        }
        switch (config.maxWidth.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMaxWidth(node, std::max(0.0f, config.maxWidth.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMaxWidthPercent(node, std::max(0.0f, config.maxWidth.value)); break;
        default: break;
        }
        switch (config.minHeight.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMinHeight(node, std::max(0.0f, config.minHeight.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMinHeightPercent(node, std::max(0.0f, config.minHeight.value)); break;
        default: break;
        }
        switch (config.maxHeight.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMaxHeight(node, std::max(0.0f, config.maxHeight.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMaxHeightPercent(node, std::max(0.0f, config.maxHeight.value)); break;
        default: break;
        }
    }

    void ApplyMargin(YGNodeRef node, const FlexLength& length, int edge)
    {
        const YGEdge yogaEdge = ToYogaEdge(edge);
        switch (length.unit)
        {
        case FlexLength::Unit::Point:
            YGNodeStyleSetMargin(node, yogaEdge, length.value);
            break;
        case FlexLength::Unit::Percent:
            YGNodeStyleSetMarginPercent(node, yogaEdge, length.value);
            break;
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            YGNodeStyleSetMarginAuto(node, yogaEdge);
            break;
        }
    }

    void ApplyContainerStyle(YGNodeRef root, const FlexConfig& config,
                             float containerWidth, float containerHeight, bool autoHeight)
    {
        YGNodeStyleSetFlexDirection(root, ToYoga(config.direction));
        YGNodeStyleSetJustifyContent(root, ToYoga(config.justifyContent));
        YGNodeStyleSetAlignItems(root, ToYoga(config.alignItems));
        YGNodeStyleSetAlignContent(root, ToYoga(config.alignContent));
        YGNodeStyleSetFlexWrap(root, ToYoga(config.wrap));

        YGNodeStyleSetPadding(root, YGEdgeLeft, std::max(0.0f, config.padding.left));
        YGNodeStyleSetPadding(root, YGEdgeTop, std::max(0.0f, config.padding.top));
        YGNodeStyleSetPadding(root, YGEdgeRight, std::max(0.0f, config.padding.right));
        YGNodeStyleSetPadding(root, YGEdgeBottom, std::max(0.0f, config.padding.bottom));

        const float rowGap = config.rowGap >= 0.0f ? config.rowGap : config.gap;
        const float columnGap = config.columnGap >= 0.0f ? config.columnGap : config.gap;
        YGNodeStyleSetGap(root, YGGutterRow, std::max(0.0f, rowGap));
        YGNodeStyleSetGap(root, YGGutterColumn, std::max(0.0f, columnGap));

        // 容器宽度：Auto 时撑满可用宽度（CSS block/flex 行为）。
        switch (config.width.unit)
        {
        case FlexLength::Unit::Point:
            YGNodeStyleSetWidth(root, std::max(0.0f, config.width.value));
            break;
        case FlexLength::Unit::Percent:
            YGNodeStyleSetWidthPercent(root, std::max(0.0f, config.width.value));
            break;
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            YGNodeStyleSetWidth(root, std::max(0.0f, containerWidth));
            break;
        }

        if (!autoHeight)
        {
            switch (config.height.unit)
            {
            case FlexLength::Unit::Point:
                YGNodeStyleSetHeight(root, std::max(0.0f, config.height.value));
                break;
            case FlexLength::Unit::Percent:
                YGNodeStyleSetHeightPercent(root, std::max(0.0f, config.height.value));
                break;
            case FlexLength::Unit::Auto:
            case FlexLength::Unit::FitContent:
                YGNodeStyleSetHeight(root, std::max(0.0f, containerHeight));
                break;
            }
        }

        switch (config.minWidth.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMinWidth(root, std::max(0.0f, config.minWidth.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMinWidthPercent(root, std::max(0.0f, config.minWidth.value)); break;
        default: break;
        }
        switch (config.maxWidth.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMaxWidth(root, std::max(0.0f, config.maxWidth.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMaxWidthPercent(root, std::max(0.0f, config.maxWidth.value)); break;
        default: break;
        }
        switch (config.minHeight.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMinHeight(root, std::max(0.0f, config.minHeight.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMinHeightPercent(root, std::max(0.0f, config.minHeight.value)); break;
        default: break;
        }
        switch (config.maxHeight.unit)
        {
        case FlexLength::Unit::Point: YGNodeStyleSetMaxHeight(root, std::max(0.0f, config.maxHeight.value)); break;
        case FlexLength::Unit::Percent: YGNodeStyleSetMaxHeightPercent(root, std::max(0.0f, config.maxHeight.value)); break;
        default: break;
        }
    }

    float ResolveContainerWidth(const FlexLength& length, float availableWidth, float fallbackWidth)
    {
        switch (length.unit)
        {
        case FlexLength::Unit::Point:
            return std::max(1.0f, length.value);
        case FlexLength::Unit::Percent:
            return std::max(1.0f, availableWidth * std::max(0.0f, length.value) * 0.01f);
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            return std::max(1.0f, availableWidth > 0.0f ? availableWidth : fallbackWidth);
        }
        return std::max(1.0f, availableWidth);
    }

    float ResolveContainerHeight(const FlexConfig& config, float availableHeight, float cachedHeight,
                                 bool autoResize)
    {
        // AlwaysAutoResize 窗口没有稳定的“可用高度”；百分比高度会形成反馈环，
        // 这里按内容高度处理，避免 EndFlex 把后续控件推来推去。
        if (autoResize && config.height.unit == FlexLength::Unit::Percent)
        {
            if (cachedHeight > 0.0f) return cachedHeight;
            if (config.estimatedSize.y > 0.0f) return std::max(1.0f, config.estimatedSize.y);
            return std::max(1.0f, ImGui::GetTextLineHeight() + config.padding.top + config.padding.bottom);
        }

        switch (config.height.unit)
        {
        case FlexLength::Unit::Point:
            return std::max(1.0f, config.height.value);
        case FlexLength::Unit::Percent:
            if (availableHeight > 0.0f)
            {
                return std::max(1.0f, availableHeight * std::max(0.0f, config.height.value) * 0.01f);
            }
            return std::max(1.0f, cachedHeight);
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            if (cachedHeight > 0.0f)
            {
                return cachedHeight;
            }
            if (config.estimatedSize.y > 0.0f)
            {
                return std::max(1.0f, config.estimatedSize.y);
            }
            return std::max(1.0f, ImGui::GetTextLineHeight() + config.padding.top + config.padding.bottom);
        }
        return 1.0f;
    }

    bool IsAutoResizeWindow()
    {
        ImGuiWindow* window = ImGui::GetCurrentWindow();
        return window != nullptr &&
               (window->Flags & ImGuiWindowFlags_AlwaysAutoResize) != 0;
    }

    float IntrinsicMarginPx(const FlexLength& length)
    {
        return length.unit == FlexLength::Unit::Point ? std::max(0.0f, length.value) : 0.0f;
    }

    float IntrinsicItemWidth(const FlexItemRecord& item)
    {
        float width = 0.0f;
        switch (item.config.width.unit)
        {
        case FlexLength::Unit::Point:
            width = std::max(0.0f, item.config.width.value);
            break;
        case FlexLength::Unit::Percent:
            width = 0.0f; // 百分比在自动尺寸窗口中没有稳定基准
            break;
        case FlexLength::Unit::Auto:
        case FlexLength::Unit::FitContent:
            width = item.config.estimatedSize.x;
            break;
        }

        if (width <= 0.0f && item.config.flexBasis.unit == FlexLength::Unit::Point)
        {
            width = std::max(0.0f, item.config.flexBasis.value);
        }
        if (item.config.minWidth.unit == FlexLength::Unit::Point)
        {
            width = std::max(width, item.config.minWidth.value);
        }
        if (item.config.maxWidth.unit == FlexLength::Unit::Point)
        {
            width = std::min(width, item.config.maxWidth.value);
        }

        width += IntrinsicMarginPx(item.config.margin.left);
        width += IntrinsicMarginPx(item.config.margin.right);
        return std::max(0.0f, width);
    }

    // 固有宽度：用于 AlwaysAutoResize 窗口，避免“百分比宽度 -> 窗口尺寸 -> 可用宽度”
    // 的帧间反馈。row 取 item 宽度和 + gap；column 取最宽 item。
    float ComputeIntrinsicWidth(const FlexConfig& config, const std::vector<FlexItemRecord>& items)
    {
        float width = std::max(0.0f, config.padding.left) + std::max(0.0f, config.padding.right);
        const bool row = config.direction == FlexDirection::Row ||
                         config.direction == FlexDirection::RowReverse;
        const float mainGap = row
                                  ? (config.columnGap >= 0.0f ? config.columnGap : config.gap)
                                  : (config.rowGap >= 0.0f ? config.rowGap : config.gap);

        if (row)
        {
            for (std::size_t index = 0; index < items.size(); ++index)
            {
                if (index > 0)
                {
                    width += std::max(0.0f, mainGap);
                }
                width += IntrinsicItemWidth(items[index]);
            }
        }
        else
        {
            float widest = 0.0f;
            for (const FlexItemRecord& item : items)
            {
                widest = std::max(widest, IntrinsicItemWidth(item));
            }
            width += widest;
        }
        return std::max(1.0f, width);
    }

    // 首帧 fallback：按 direction / gap / estimatedSize 顺序摆放，避免全部叠在原点。
    ImVec2 ResolveEstimatedSize(const FlexItemConfig& config)
    {
        ImVec2 size = config.estimatedSize;
        if (size.x <= 0.0f && config.width.unit == FlexLength::Unit::Point)
        {
            size.x = config.width.value;
        }
        if (size.y <= 0.0f && config.height.unit == FlexLength::Unit::Point)
        {
            size.y = config.height.value;
        }
        if (size.x < 0.0f)
        {
            size.x = 0.0f;
        }
        if (size.y < 0.0f)
        {
            size.y = 0.0f;
        }
        return size;
    }

    void AdvanceFallbackCursor(FlexContext& context, const FlexItemConfig& config, const ImVec2& size)
    {
        const float itemWidth = size.x;
        const float itemHeight = size.y;
        switch (context.config.direction)
        {
        case FlexDirection::Row:
            context.fallbackCursor.x += itemWidth + context.config.gap;
            break;
        case FlexDirection::Column:
            context.fallbackCursor.y += itemHeight + context.config.gap;
            break;
        case FlexDirection::RowReverse:
            context.fallbackCursor.x -= itemWidth + context.config.gap;
            break;
        case FlexDirection::ColumnReverse:
            context.fallbackCursor.y -= itemHeight + context.config.gap;
            break;
        }
    }

    FlexContext* CurrentFlexContext()
    {
        if (g_flexStack.empty())
        {
            return nullptr;
        }
        return &g_flexStack.back();
    }

    ImVec2 CurrentAvailableSize()
    {
        FlexContext* context = CurrentFlexContext();
        if (context != nullptr && context->openItemIndex >= 0 &&
            context->openItemIndex < static_cast<int>(context->items.size()))
        {
            return context->items[static_cast<std::size_t>(context->openItemIndex)].rect.Size();
        }

        ImVec2 available = ImGui::GetContentRegionAvail();
        available.x = std::max(0.0f, available.x);
        available.y = std::max(0.0f, available.y);
        return available;
    }

    // 清理长时间未使用的快照，避免窗口关闭后状态无限增长。
    void PruneFlexStates(ImGuiID currentKey)
    {
        if (g_flexStates.size() <= 256)
        {
            return;
        }
        const int frame = ImGui::GetFrameCount();
        for (auto it = g_flexStates.begin(); it != g_flexStates.end();)
        {
            if (it->first != currentKey && frame - it->second.lastFrame > 600)
            {
                it = g_flexStates.erase(it);
            }
            else
            {
                ++it;
            }
        }
    }
} // namespace

    // -------------------------------------------------------------------------
    // 公共 API
    // -------------------------------------------------------------------------

    bool BeginFlex(const char* id, const FlexConfig& config)
    {
        FlexContext context;
        context.valid = true;
        context.config = config;
        context.savedCursor = ImGui::GetCursorScreenPos();
        context.containerPos = context.savedCursor;
        context.fallbackCursor = ImVec2(context.containerPos.x + config.padding.left,
                                         context.containerPos.y + config.padding.top);

        ImGui::PushID(id != nullptr ? id : "##gui_flex");
        context.stateKey = ImGui::GetID("##flex_state");

        PruneFlexStates(context.stateKey);

        const ImVec2 available = CurrentAvailableSize();
        context.innerAvail = available;

        // 读取上一帧快照（拷贝，避免嵌套 BeginFlex 导致 unordered_map rehash 失效）。
        FlexState* state = nullptr;
        auto found = g_flexStates.find(context.stateKey);
        if (found != g_flexStates.end())
        {
            state = &found->second;
            if (state->hasLayout)
            {
                context.hasCachedLayout = true;
                context.cachedRects = state->rects;

                // 快照存的是屏幕坐标；容器位置变化（滚动 / 上方内容增删）时
                // 必须整体平移，否则 item 会停留在旧位置，而 EndFlex 已从新位置推进光标。
                const ImVec2 delta(context.containerPos.x - state->containerPos.x,
                                   context.containerPos.y - state->containerPos.y);
                if (std::fabs(delta.x) > 0.5f || std::fabs(delta.y) > 0.5f)
                {
                    for (FlexRect& rect : context.cachedRects)
                    {
                        rect.min.x += delta.x;
                        rect.min.y += delta.y;
                        rect.max.x += delta.x;
                        rect.max.y += delta.y;
                    }
                }
            }
        }
        const float cachedHeight = (context.hasCachedLayout) ? state->containerSize.y : 0.0f;
        const float cachedWidth = (context.hasCachedLayout) ? state->containerSize.x : available.x;
        const bool autoResize = IsAutoResizeWindow();

        float stableAvailableWidth = available.x;
        if (autoResize)
        {
            // 自动尺寸窗口的可用宽度来自上一帧内容宽度；用固有宽度 / 缓存宽度兜底，
            // 避免 100% 宽度把窗口撑大后又收缩，形成逐帧抖动。
            const float cachedIntrinsic = (state != nullptr) ? state->intrinsicWidth : 0.0f;
            stableAvailableWidth = std::max(stableAvailableWidth,
                                            std::max(cachedIntrinsic, cachedWidth));
            context.innerAvail.x = stableAvailableWidth;
        }

        context.containerSize.x = ResolveContainerWidth(config.width, stableAvailableWidth, cachedWidth);
        context.containerSize.y = ResolveContainerHeight(config, available.y, cachedHeight, autoResize);

        if (state != nullptr)
        {
            state->lastFrame = ImGui::GetFrameCount();
        }

        // 光标从容器左上角开始；容器内部的 item 由 FlexItem 再次定位。
        ImGui::SetCursorScreenPos(context.containerPos);
        g_flexStack.push_back(std::move(context));
        return true;
    }

    bool FlexItem(const char* id, const FlexItemConfig& config)
    {
        FlexContext* context = CurrentFlexContext();
        if (context == nullptr || !context->valid)
        {
            return false;
        }
        if (context->openItemIndex >= 0)
        {
            return false; // 不支持 item 未结束就嵌套 item
        }

        FlexItemRecord record;
        record.id = ImGui::GetID(id != nullptr ? id : "##gui_flex_item");
        record.config = config;
        record.index = context->nextItemIndex++;

        // 优先使用上一帧 Yoga 矩形；没有快照时使用 fallback 顺序布局。
        if (context->hasCachedLayout &&
            record.index < static_cast<int>(context->cachedRects.size()))
        {
            record.rect = context->cachedRects[static_cast<std::size_t>(record.index)];
        }
        else
        {
            ImVec2 estimated = ResolveEstimatedSize(config);
            if (config.autoMeasureContent)
            {
                // 首帧给 Auto 轴一个可绘制的内容区域，便于 EndFlexItem 测量；
                // 下一帧会换成真实内容尺寸。
                const bool row = context->config.direction == FlexDirection::Row ||
                                 context->config.direction == FlexDirection::RowReverse;
                if (config.flexGrow <= 0.0f && config.width.IsAutoLike() && estimated.x <= 0.0f)
                {
                    const float available = context->innerAvail.x;
                    estimated.x = row
                                      ? std::clamp(available > 0.0f ? available : 160.0f, 80.0f, 240.0f)
                                      : std::max(80.0f, available > 0.0f ? available : 160.0f);
                }
                if (config.height.IsAutoLike() && estimated.y <= 0.0f)
                {
                    estimated.y = std::max(20.0f, ImGui::GetTextLineHeight());
                }
            }
            record.rect.min = context->fallbackCursor;
            record.rect.max = ImVec2(record.rect.min.x + estimated.x,
                                     record.rect.min.y + estimated.y);
            AdvanceFallbackCursor(*context, config, estimated);
        }

        context->items.push_back(record);
        context->openItemIndex = static_cast<int>(context->items.size()) - 1;
        context->savedCursor = ImGui::GetCursorScreenPos();

        ImGui::PushID(id != nullptr ? id : "##gui_flex_item");
        ImGui::SetCursorScreenPos(record.rect.min);
        if (config.clip)
        {
            // 文本/图标在抗锯齿边缘可能超出矩形 1px；稍微外扩裁剪区，避免字形被切边。
            ImGui::PushClipRect(ImVec2(record.rect.min.x - 1.0f, record.rect.min.y - 1.0f),
                                 ImVec2(record.rect.max.x + 1.0f, record.rect.max.y + 1.0f),
                                 true);
        }
        return true;
    }

    void EndFlexItem()
    {
        FlexContext* context = CurrentFlexContext();
        if (context == nullptr || context->openItemIndex < 0)
        {
            return;
        }

        FlexItemRecord& record = context->items[static_cast<std::size_t>(context->openItemIndex)];
        const bool needsMeasure = record.config.measure != nullptr &&
                                  (record.config.width.IsAutoLike() || record.config.height.IsAutoLike());
        if (needsMeasure)
        {
            FlexMeasureInput input;
            input.availableWidth = context->innerAvail.x;
            input.availableHeight = context->innerAvail.y;
            input.previousWidth = record.rect.Size().x;
            input.previousHeight = record.rect.Size().y;
            input.index = record.index;
            input.id = nullptr;

            const ImVec2 measured = record.config.measure(input);
            if (std::isfinite(measured.x) && std::isfinite(measured.y) &&
                measured.x >= 0.0f && measured.y >= 0.0f)
            {
                record.measuredSize = measured;
                record.hasMeasured = true;
            }
        }
        else if (record.config.autoMeasureContent &&
                 (record.config.width.IsAutoLike() || record.config.height.IsAutoLike()))
        {
            // 兜底：读取 item 内最后一个 ImGui item 的矩形 + 当前光标，作为下一帧内容尺寸。
            // 只在 Auto 轴且没有显式 measure 时使用；复杂自绘可关闭 autoMeasureContent。
            const ImVec2 cursor = ImGui::GetCursorScreenPos();
            const ImVec2 lastMin = ImGui::GetItemRectMin();
            const ImVec2 lastMax = ImGui::GetItemRectMax();
            ImVec2 contentMax = cursor;
            if (lastMax.x >= lastMin.x && lastMax.y >= lastMin.y &&
                lastMin.x >= record.rect.min.x - 0.5f && lastMin.y >= record.rect.min.y - 0.5f &&
                lastMin.x <= record.rect.max.x + 0.5f && lastMin.y <= record.rect.max.y + 0.5f)
            {
                contentMax.x = std::max(contentMax.x, lastMax.x);
                contentMax.y = std::max(contentMax.y, lastMax.y);
            }
            const ImVec2 contentSize(std::max(0.0f, contentMax.x - record.rect.min.x),
                                     std::max(0.0f, contentMax.y - record.rect.min.y));
            if (contentSize.x > 0.0f || contentSize.y > 0.0f)
            {
                record.measuredSize = contentSize;
                record.hasMeasured = true;
            }
        }

        if (record.config.clip)
        {
            ImGui::PopClipRect();
        }
        ImGui::PopID();
        // 恢复 item 开始前的光标；容器底部由 EndFlex 统一推进。
        ImGui::SetCursorScreenPos(context->savedCursor);
        context->openItemIndex = -1;
    }

    void EndFlex()
    {
        if (g_flexStack.empty())
        {
            return;
        }

        // 容错：调用方忘记 EndFlexItem 时，先把当前 item 收尾。
        while (!g_flexStack.empty() && g_flexStack.back().openItemIndex >= 0)
        {
            EndFlexItem();
        }
        if (g_flexStack.empty())
        {
            return;
        }

        FlexContext context = std::move(g_flexStack.back());
        g_flexStack.pop_back();

        const FlexConfig& config = context.config;
        const bool autoResize = IsAutoResizeWindow();
        const bool autoHeight = config.height.IsAutoLike() ||
                                (autoResize && config.height.unit == FlexLength::Unit::Percent);
        const float intrinsicWidth = ComputeIntrinsicWidth(config, context.items);

        // 自动尺寸窗口的首帧可用宽度为 0；EndFlex 用 item 固有宽度兜底，
        // 否则会用 1px 宽度生成快照，下一帧再把窗口撑开，造成一次明显跳变。
        float layoutWidth = context.containerSize.x;
        if (autoResize && (config.width.IsAutoLike() || config.width.unit == FlexLength::Unit::Percent))
        {
            layoutWidth = std::max(layoutWidth, intrinsicWidth);
        }

        YGNodeRef root = YGNodeNewWithConfig(FlexYogaConfig());
        ApplyContainerStyle(root, config, layoutWidth, context.containerSize.y, autoHeight);

        // 每个 item 的测量缓存必须活到 YGNodeCalculateLayout 结束。
        // 用 deque 保证 push_back 不会使已保存的 context 指针失效。
        std::deque<FlexMeasureCache> measureCaches;

        for (FlexItemRecord& item : context.items)
        {
            YGNodeRef child = YGNodeNewWithConfig(FlexYogaConfig());

            ApplyWidth(child, item.config.width);
            ApplyHeight(child, item.config.height);
            ApplyMinMax(child, item.config);

            if (item.config.flexBasis.unit == FlexLength::Unit::Point)
            {
                YGNodeStyleSetFlexBasis(child, std::max(0.0f, item.config.flexBasis.value));
            }
            else if (item.config.flexBasis.unit == FlexLength::Unit::Percent)
            {
                YGNodeStyleSetFlexBasisPercent(child, std::max(0.0f, item.config.flexBasis.value));
            }

            YGNodeStyleSetFlexGrow(child, std::max(0.0f, item.config.flexGrow));
            YGNodeStyleSetFlexShrink(child, std::max(0.0f, item.config.flexShrink));
            YGNodeStyleSetAlignSelf(child, ToYoga(item.config.alignSelf));

            ApplyMargin(child, item.config.margin.left, 0);
            ApplyMargin(child, item.config.margin.top, 1);
            ApplyMargin(child, item.config.margin.right, 2);
            ApplyMargin(child, item.config.margin.bottom, 3);

            // Auto / FitContent：用上一帧显式测量结果（或首帧 estimate）作为内容尺寸。
            // 通过 measure func 提供，保留 Yoga 的 stretch / grow / min-max 语义。
            FlexMeasureCache cache;
            if (item.config.width.IsAutoLike() || item.config.height.IsAutoLike())
            {
                const ImVec2 estimated = ResolveEstimatedSize(item.config);
                if (item.hasMeasured)
                {
                    cache.size = item.measuredSize;
                }
                else
                {
                    cache.size = estimated;
                }

                // 只对仍为 Auto 的轴使用测量值；显式轴由样式覆盖。
                if (!item.config.width.IsAutoLike())
                {
                    cache.size.x = 0.0f;
                }
                if (!item.config.height.IsAutoLike())
                {
                    cache.size.y = 0.0f;
                }

                measureCaches.push_back(cache);
                YGNodeSetContext(child, &measureCaches.back());
                YGNodeSetMeasureFunc(child, FlexMeasureCallback);
            }

            YGNodeInsertChild(root, child, static_cast<std::size_t>(item.index));
        }

        const float availableWidth = std::max(0.0f, layoutWidth);
        const float availableHeight = autoHeight ? YGUndefined : std::max(0.0f, context.containerSize.y);
        YGNodeCalculateLayout(root, availableWidth, availableHeight, YGDirectionLTR);

        const float rootWidth = SanitizeSize(YGNodeLayoutGetWidth(root));
        const float rootHeight = SanitizeSize(YGNodeLayoutGetHeight(root));

        std::vector<FlexRect> nextRects;
        nextRects.reserve(context.items.size());
        for (std::size_t index = 0; index < context.items.size(); ++index)
        {
            YGNodeRef child = YGNodeGetChild(root, index);
            FlexRect rect;
            rect.min = ImVec2(context.containerPos.x + YGNodeLayoutGetLeft(child),
                              context.containerPos.y + YGNodeLayoutGetTop(child));
            rect.max = ImVec2(rect.min.x + SanitizeSize(YGNodeLayoutGetWidth(child)),
                              rect.min.y + SanitizeSize(YGNodeLayoutGetHeight(child)));
            nextRects.push_back(rect);
        }

        // 写下一帧快照。
        FlexState& state = g_flexStates[context.stateKey];
        state.key = context.stateKey;
        state.lastFrame = ImGui::GetFrameCount();
        state.hasLayout = true;
        state.containerPos = context.containerPos;
        state.containerSize = ImVec2(rootWidth, rootHeight);
        state.intrinsicWidth = intrinsicWidth;
        state.rects = std::move(nextRects);

        // 调试描边绘制的是“本帧实际使用”的矩形。
        if (config.debugDraw)
        {
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            const ImU32 color = IM_COL32(64, 160, 255, 180);
            const ImU32 itemColor = IM_COL32(255, 180, 64, 160);
            drawList->AddRect(context.containerPos,
                              ImVec2(context.containerPos.x + context.containerSize.x,
                                     context.containerPos.y + context.containerSize.y),
                              color, 0.0f, 0, 1.0f);
            for (const FlexRect& rect : context.cachedRects)
            {
                drawList->AddRect(rect.min, rect.max, itemColor, 0.0f, 0, 1.0f);
            }
        }

        // 推进 ImGui 光标到容器底部。
        // 显式高度以配置值为准；自动高度以 item 实际底部为准，避免 Yoga 根节点
        // 高度异常时把后续控件推到窗口底部（并在下一帧固化）。
        float advanceHeight = context.containerSize.y;
        if (autoHeight)
        {
            if (context.items.empty())
            {
                advanceHeight = rootHeight;
            }
            else
            {
                float itemBottom = 0.0f;
                for (const FlexRect& rect : state.rects)
                {
                    itemBottom = std::max(itemBottom, rect.max.y - context.containerPos.y);
                }
                advanceHeight = itemBottom + std::max(0.0f, config.padding.bottom);
            }
        }
        advanceHeight = std::max(1.0f, advanceHeight);
        ImGui::SetCursorScreenPos(ImVec2(context.containerPos.x,
                                          context.containerPos.y + advanceHeight));

        YGNodeFreeRecursive(root);
        ImGui::PopID();
    }

    FlexMeasureFn FlexMeasureSize(const ImVec2& size)
    {
        const ImVec2 fixedSize(std::max(0.0f, size.x), std::max(0.0f, size.y));
        return [fixedSize](const FlexMeasureInput&) { return fixedSize; };
    }

    FlexMeasureFn FlexMeasureText(std::string text, float wrapWidth, float fontSize)
    {
        return [text = std::move(text), wrapWidth, fontSize](const FlexMeasureInput& input)
        {
            float wrap = wrapWidth;
            if (wrap <= 0.0f && input.availableWidth > 0.0f)
            {
                wrap = input.availableWidth;
            }
            const ImVec2 measured = ImGui::CalcTextSize(
                text.c_str(), nullptr, false, wrap > 0.0f ? wrap : -1.0f);
            if (fontSize > 0.0f)
            {
                const float base = ImGui::GetFontSize();
                if (base > 0.0f)
                {
                    const float scale = fontSize / base;
                    return ImVec2(measured.x * scale, measured.y * scale);
                }
            }
            return measured;
        };
    }

    bool IsInFlex()
    {
        return !g_flexStack.empty();
    }

    ImVec2 FlexItemSize()
    {
        FlexContext* context = CurrentFlexContext();
        if (context == nullptr || context->openItemIndex < 0 ||
            context->openItemIndex >= static_cast<int>(context->items.size()))
        {
            return ImVec2(0.0f, 0.0f);
        }
        return context->items[static_cast<std::size_t>(context->openItemIndex)].rect.Size();
    }
} // namespace GuiBase
