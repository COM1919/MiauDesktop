// GuiFlexDemo.cpp
// “Flex 布局”演示页：由 GuiGallery 的标签页调用。
//
// 演示目标：
// 1. 横向工具栏 + 固定宽按钮；
// 2. flexGrow 空白把右侧按钮推到最右；
// 3. column 容器中 alignSelf=End 实现右对齐；
// 4. 嵌套 Flex 与 item 内原始 ImGui 调用；
// 5. EndFlex 之后原始 ImGui 光标继续正常工作。

#include "GuiFlex.h"
#include "GuiBase.h"

#include <algorithm>

namespace GuiBase
{
namespace
{
    FlexItemConfig FixedItem(float width, float height)
    {
        FlexItemConfig config;
        config.width = FlexLength::Px(width);
        config.height = FlexLength::Px(height);
        config.estimatedSize = ImVec2(width, height);
        return config;
    }

    // 文本 item 用 Auto 宽高，避免固定宽度/高度略小于字体实际尺寸时裁掉文字。
    FlexItemConfig TextItem(float estimatedWidth = 220.0f)
    {
        FlexItemConfig config;
        config.width = FlexLength::Auto();
        config.height = FlexLength::Auto();
        config.estimatedSize = ImVec2(estimatedWidth, ImGui::GetTextLineHeight() + 6.0f);
        return config;
    }

    FlexItemConfig GrowItem()
    {
        FlexItemConfig config;
        config.width = FlexLength::Auto();
        config.height = FlexLength::Px(1.0f);
        config.flexGrow = 1.0f;
        config.estimatedSize = ImVec2(0.0f, 1.0f);
        return config;
    }

    // 演示用：一行内不同高度的控件按垂直中心对齐。
    void BeginCenterRow(const char* id)
    {
        FlexConfig row;
        row.direction = FlexDirection::Row;
        row.gap = 8.0f;
        row.alignItems = FlexAlign::Center;
        row.width = FlexLength::Percent(100.0f);
        row.height = FlexLength::Auto();
        BeginFlex(id, row);
    }

    FlexItemConfig AutoItem()
    {
        return FlexItemConfig(); // Auto + autoMeasureContent
    }

    void DrawToolbarTab()
    {
        static bool bold = true;
        static bool grid = false;
        static float zoom = 1.0f;

        ImGui::TextDisabled("1) 横向工具栏：Yoga 负责 item 矩形，item 内部仍是原始 ImGui 光标");
        ImGui::TextDisabled("   固定宽按钮 + flexGrow 空白 + alignItems=Center + alignSelf=End");

        FlexConfig toolbar;
        toolbar.direction = FlexDirection::Row;
        toolbar.gap = 8.0f;
        toolbar.padding = FlexInsets(10.0f, 8.0f);
        toolbar.alignItems = FlexAlign::Center;
        toolbar.height = FlexLength::Px(52.0f);
        toolbar.width = FlexLength::Percent(100.0f);
        toolbar.estimatedSize = ImVec2(0.0f, 52.0f);

        if (BeginFlex("##flex_toolbar", toolbar))
        {
            FlexItem("##flex_new", FixedItem(78.0f, 32.0f));
            GuiButton("新建", ImVec2(78.0f, 32.0f));
            EndFlexItem();

            FlexItem("##flex_open", FixedItem(78.0f, 32.0f));
            GuiButton("打开", ImVec2(78.0f, 32.0f));
            EndFlexItem();

            FlexItem("##flex_save", FixedItem(78.0f, 32.0f));
            GuiButton("保存", ImVec2(78.0f, 32.0f));
            EndFlexItem();

            // flexGrow=1 的空白 item：把后面的按钮推到最右侧。
            FlexItem("##flex_spacer", GrowItem());
            EndFlexItem();

            {
                FlexItemConfig config = FixedItem(96.0f, 32.0f);
                config.alignSelf = FlexAlign::End; // 交叉轴（这里为纵向）靠底
                FlexItem("##flex_end", config);
                GuiButton("靠底按钮", ImVec2(96.0f, 32.0f));
                EndFlexItem();
            }

            FlexItem("##flex_settings", FixedItem(96.0f, 32.0f));
            GuiButton("设置", ImVec2(96.0f, 32.0f));
            EndFlexItem();
        }
        EndFlex();

        ImGui::Spacing();
        ImGui::TextDisabled("EndFlex 之后继续使用原始 ImGui 调用（光标已被推进到容器底部）：");
        BeginCenterRow("##flex_after_toolbar");
        FlexItem("##raw_bold", AutoItem());
        ImGui::Checkbox("粗体", &bold);
        EndFlexItem();
        FlexItem("##raw_grid", AutoItem());
        ImGui::Checkbox("显示网格", &grid);
        EndFlexItem();
        FlexItem("##raw_zoom", AutoItem());
        ImGui::SetNextItemWidth(180.0f);
        ImGui::SliderFloat("缩放", &zoom, 0.5f, 2.0f, "%.1fx");
        EndFlexItem();
        EndFlex();
        ImGui::Separator();

        ImGui::TextDisabled("2) column 容器 + alignSelf=End：横向右对齐");
        FlexConfig column;
        column.direction = FlexDirection::Column;
        column.gap = 6.0f;
        column.padding = FlexInsets(10.0f);
        column.alignItems = FlexAlign::Start;
        column.width = FlexLength::Percent(100.0f);
        column.height = FlexLength::Auto();
        column.estimatedSize = ImVec2(0.0f, 92.0f);

        if (BeginFlex("##flex_column", column))
        {
            FlexItem("##flex_col_left", TextItem(220.0f));
            ImGui::TextUnformatted("默认 alignSelf=Auto → 靠左");
            EndFlexItem();

            {
                FlexItemConfig config = TextItem(220.0f);
                config.alignSelf = FlexAlign::End;
                FlexItem("##flex_col_right", config);
                ImGui::TextUnformatted("alignSelf=End → 靠右");
                EndFlexItem();
            }
        }
        EndFlex();
    }

    void DrawMeasureTab()
    {
        ImGui::TextDisabled("3) 百分比 / Auto / measure：尺寸来自显式 measure 回调（上一帧缓存）");
        ImGui::TextDisabled("   文本用 FlexMeasureText；固定控件用 FlexMeasureSize 或显式 width/height。");

        FlexConfig panel;
        panel.direction = FlexDirection::Column;
        panel.gap = 10.0f;
        panel.padding = FlexInsets(12.0f);
        panel.width = FlexLength::Percent(100.0f);
        panel.height = FlexLength::Auto();
        panel.estimatedSize = ImVec2(0.0f, 150.0f);

        if (BeginFlex("##flex_measure", panel))
        {
            {
                FlexItemConfig config;
                config.width = FlexLength::Percent(100.0f);
                config.height = FlexLength::Auto();
                config.measure = FlexMeasureText(
                    "这是一段通过 FlexMeasureText 测量的说明文字。"
                    "Auto 高度由 measure 回调给出；布局结果在下一帧复用，首帧允许短暂重叠。",
                    0.0f, 0.0f);
                config.estimatedSize = ImVec2(0.0f, 38.0f);
                FlexItem("##flex_measure_text", config);
                ImGui::TextWrapped("%s",
                    "这是一段通过 FlexMeasureText 测量的说明文字。"
                    "Auto 高度由 measure 回调给出；布局结果在下一帧复用，首帧允许短暂重叠。");
                EndFlexItem();
            }

            {
                FlexItemConfig row;
                row.width = FlexLength::Percent(100.0f);
                row.height = FlexLength::Px(40.0f);
                row.flexBasis = FlexLength::Px(40.0f);
                FlexItem("##flex_measure_row", row);
                if (BeginFlex("##flex_measure_row_inner", FlexConfig()))
                {
                    FlexItem("##flex_pct_30", []()
                    {
                        FlexItemConfig config = FixedItem(0.0f, 32.0f);
                        config.width = FlexLength::Percent(30.0f);
                        return config;
                    }());
                    GuiButton("30%", ImVec2(0.0f, 32.0f));
                    EndFlexItem();

                    FlexItem("##flex_pct_40", []()
                    {
                        FlexItemConfig config = FixedItem(0.0f, 32.0f);
                        config.width = FlexLength::Percent(40.0f);
                        return config;
                    }());
                    GuiButton("40%", ImVec2(0.0f, 32.0f));
                    EndFlexItem();

                    FlexItem("##flex_grow_rest", []()
                    {
                        FlexItemConfig config = GrowItem();
                        config.height = FlexLength::Px(32.0f);
                        return config;
                    }());
                    GuiButton("剩余空间 flexGrow=1", ImVec2(0.0f, 32.0f));
                    EndFlexItem();
                }
                EndFlex();
                EndFlexItem();
            }

            {
                FlexItemConfig config;
                config.width = FlexLength::Px(140.0f);
                config.height = FlexLength::Auto();
                config.minWidth = FlexLength::Px(120.0f);
                config.maxWidth = FlexLength::Px(260.0f);
                config.measure = FlexMeasureSize(ImVec2(140.0f, ImGui::GetTextLineHeight() + 6.0f));
                config.estimatedSize = ImVec2(140.0f, ImGui::GetTextLineHeight() + 6.0f);
                FlexItem("##flex_fixed_measure", config);
                ImGui::TextUnformatted("文本自动高度");
                EndFlexItem();
            }
        }
        EndFlex();
    }

    void DrawNestedTab()
    {
        ImGui::TextDisabled("4) 嵌套 Flex + item 内原始 ImGui / BeginChild / 自定义坐标计算");

        FlexConfig outer;
        outer.direction = FlexDirection::Row;
        outer.gap = 12.0f;
        outer.padding = FlexInsets(10.0f);
        outer.alignItems = FlexAlign::Stretch;
        outer.height = FlexLength::Px(190.0f);
        outer.width = FlexLength::Percent(100.0f);
        outer.estimatedSize = ImVec2(0.0f, 190.0f);

        if (BeginFlex("##flex_outer", outer))
        {
            FlexItem("##flex_left", FixedItem(220.0f, 170.0f));
            {
                FlexConfig inner;
                inner.direction = FlexDirection::Column;
                inner.gap = 6.0f;
                inner.padding = FlexInsets(8.0f);
                inner.width = FlexLength::Percent(100.0f);
                inner.height = FlexLength::Percent(100.0f);
                inner.estimatedSize = ImVec2(204.0f, 154.0f);
                if (BeginFlex("##flex_inner", inner))
                {
                    FlexItem("##flex_inner_1", FixedItem(180.0f, 28.0f));
                    GuiButton("嵌套 Flex 按钮 1", ImVec2(180.0f, 28.0f));
                    EndFlexItem();
                    FlexItem("##flex_inner_2", FixedItem(180.0f, 28.0f));
                    GuiButton("嵌套 Flex 按钮 2", ImVec2(180.0f, 28.0f));
                    EndFlexItem();
                    FlexItem("##flex_inner_3", FixedItem(180.0f, 28.0f));
                    GuiButton("嵌套 Flex 按钮 3", ImVec2(180.0f, 28.0f));
                    EndFlexItem();
                }
                EndFlex();
            }
            EndFlexItem();

            FlexItem("##flex_right", []()
            {
                FlexItemConfig config;
                config.width = FlexLength::Auto();
                config.height = FlexLength::Px(170.0f);
                config.flexGrow = 1.0f;
                config.estimatedSize = ImVec2(200.0f, 170.0f);
                return config;
            }());
            ImGui::TextUnformatted("右侧 item：原始 ImGui 调用");
            ImGui::SameLine();
            ImGui::TextDisabled("（SameLine 正常工作）");
            const ImVec2 itemSize = FlexItemSize();
            const float childWidth = std::max(120.0f, itemSize.x - 16.0f);
            if (ImGui::BeginChild("##flex_raw_child", ImVec2(childWidth, 120.0f), true))
            {
                const ImVec2 origin = ImGui::GetCursorScreenPos();
                ImGui::GetWindowDrawList()->AddRectFilled(
                    origin, ImVec2(origin.x + 120.0f, origin.y + 24.0f),
                    IM_COL32(64, 128, 220, 120), 6.0f);
                ImGui::Dummy(ImVec2(120.0f, 24.0f));
                ImGui::SetCursorScreenPos(ImVec2(origin.x + 8.0f, origin.y + 4.0f));
                ImGui::TextUnformatted("自定义坐标绘制");
                ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + 34.0f));
                ImGui::TextWrapped("item 内的 BeginChild 仍按 ImGui 规则工作。");
            }
            ImGui::EndChild();
            EndFlexItem();
        }
        EndFlex();

        ImGui::SeparatorText("EndFlex 之后：原始 ImGui 继续流动");
        ImGui::Text("这里的光标位置由 EndFlex 推进到容器底部，不依赖 Yoga。");
        if (ImGui::Button("原始 ImGui 按钮（Flex 容器外）", ImVec2(240.0f, 30.0f)))
        {
            ImGui::OpenPopup("##flex_raw_popup");
        }
        if (ImGui::BeginPopup("##flex_raw_popup"))
        {
            ImGui::TextUnformatted("Flex 容器外的弹窗照常工作。");
            ImGui::EndPopup();
        }
    }
    void DrawCompatTab()
    {
        static bool enabled = true;
        static int segment = 1;
        static bool compatCheck = true;
        static float compatSlider = 0.42f;
        static int compatTab = 0;
        static std::string compatText = "Options/Ex 输入框";
        static const char* segments[] = { "左", "中", "右" };
        static const char* compatTabs[] = { "概览", "布局", "兼容" };

        ImGui::TextDisabled("5) 原 API 与 Options/Ex 共存：旧调用不需要修改");
        ImGui::TextDisabled("   全部 GuiBase 交互控件均已提供 Options/Ex；原签名保持可用。");

        ImGui::SeparatorText("原签名");
        BeginCenterRow("##compat_old_row");
        FlexItem("##compat_old_btn", AutoItem());
        GuiButton("原版按钮", ImVec2(120.0f, 32.0f));
        EndFlexItem();
        FlexItem("##compat_old_switch", AutoItem());
        GuiSwitch("原版开关", &enabled);
        EndFlexItem();
        FlexItem("##compat_old_seg", AutoItem());
        GuiSegmented("##compat_seg_old", segments, 3, &segment);
        EndFlexItem();
        EndFlex();

        ImGui::SeparatorText("Options / Ex（可调位置、尺寸等参数）");
        GuiButtonOptions buttonOptions;
        buttonOptions.size = ImVec2(150.0f, 36.0f);
        buttonOptions.icon = ICON_FA_GEAR;
        buttonOptions.pressScale = 0.97f;
        GuiSwitchOptions switchOptions;
        switchOptions.trackWidth = 56.0f;
        switchOptions.trackHeight = 28.0f;
        switchOptions.showLabel = true;
        GuiSegmentedOptions segmentOptions;
        segmentOptions.width = 240.0f;
        segmentOptions.height = 32.0f;

        BeginCenterRow("##compat_ex_row");
        FlexItem("##compat_ex_btn", AutoItem());
        GuiButtonEx("Ex 按钮", buttonOptions);
        EndFlexItem();
        FlexItem("##compat_ex_switch", AutoItem());
        GuiSwitchEx("Ex 开关", &enabled, switchOptions);
        EndFlexItem();
        FlexItem("##compat_ex_seg", AutoItem());
        GuiSegmentedEx("##compat_seg_ex", segments, 3, &segment, segmentOptions);
        EndFlexItem();
        EndFlex();

        ImGui::Spacing();
        GuiSliderOptions sliderOptions;
        sliderOptions.width = 240.0f;
        sliderOptions.height = 22.0f;
        BeginCenterRow("##compat_slider_row");
        FlexItem("##compat_slider", AutoItem());
        GuiSliderFloatEx("Ex 滑块", &compatSlider, 0.0f, 1.0f, "%.2f", sliderOptions);
        EndFlexItem();
        FlexItem("##compat_check", AutoItem());
        GuiCheckboxEx("Ex 复选", &compatCheck, GuiCheckboxOptions());
        EndFlexItem();
        FlexItem("##compat_text", AutoItem());
        GuiTextOptions inlineText;
        inlineText.fontSize = 15.0f;
        GuiTextEx("文本", inlineText);
        EndFlexItem();
        EndFlex();

        GuiInputOptions inputOptions;
        inputOptions.placeholder = "Ex 输入框";
        BeginCenterRow("##compat_input_row");
        FlexItem("##compat_input", AutoItem());
        GuiInputTextEx("##compat_input", &compatText, ImVec2(260.0f, 0.0f), inputOptions);
        EndFlexItem();
        EndFlex();

        GuiTabsOptions tabsOptions;
        tabsOptions.height = 32.0f;
        GuiTabsEx("##compat_tabs", compatTabs, 3, &compatTab, tabsOptions);

        ImGui::Spacing();
        GuiTextOptions textOptions;
        textOptions.fontSize = 15.0f;
        textOptions.align = GuiTextAlign::Center;
        textOptions.maxWidth = 360.0f;
        GuiTextEx("GuiTextEx：同一个文本控件，通过 Options 调整字号与对齐。", textOptions);

        ImGui::Text("开关值 = %s，分段值 = %d，复选 = %s，页签 = %d",
                    enabled ? "true" : "false", segment,
                    compatCheck ? "true" : "false", compatTab);
    }
} // namespace

    void FlexLayoutDemo()
    {
        ImGui::PushID("##gui_flex_demo");
        if (ImGui::BeginTabBar("##flex_demo_tabs"))
        {
            if (ImGui::BeginTabItem("工具栏"))
            {
                DrawToolbarTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("尺寸与测量"))
            {
                DrawMeasureTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("嵌套与原始 ImGui"))
            {
                DrawNestedTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Options/Ex 兼容"))
            {
                DrawCompatTab();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
        ImGui::PopID();
    }
} // namespace GuiBase
