#pragma once
#include "../Framework.h"
#include "../Component.h"
#include "../GuiBase/GuiBase.h"

// GuiGallery：GuiBase 自定义控件的演示画廊
// 逐个展示本轮从 EUI-NEO 移植的控件（导航栏 / 抽屉 / 面板 / 布局调试 /
// 滚动视图 / 虚拟列表 / 瀑布流 / 文本 / 图片 / 鼠标区域 / workshop 组件），
// 便于运行 exe 直接验收视觉效果与交互。
class GuiGallery : public Component
{
public:
    GuiGallery() : Component("控件画廊", 0, true)
    {
        SetWindowSize(ImVec2(760.0f, 780.0f));
    }

    const char* GetIcon() const override { return ICON_FA_LAYER_GROUP; }
    const char* GetDescription() const override { return "GuiBase 全部自定义控件的演示画廊"; }

protected:
    void ComponentRender() override
    {
        if (ImGui::BeginTabBar("##gallery_tabs"))
        {
            if (ImGui::BeginTabItem("控件总览"))
            {
                RenderControlsTab();
                ImGui::EndTabItem();
            }
            if (ImGui::BeginTabItem("Flex 布局"))
            {
                GuiBase::FlexLayoutDemo();
                ImGui::EndTabItem();
            }
            ImGui::EndTabBar();
        }
    }

    void RenderControlsTab()
    {
        // 记录窗口内容起点：抽屉需要从窗口顶部铺开，而不是从当前光标处
        const ImVec2 contentOrigin = ImGui::GetCursorScreenPos();
        const float fullWidth = std::max(320.0f, ImGui::GetContentRegionAvail().x);

        // =========================================================================
        // 容器与布局
        // =========================================================================
        ImGui::TextDisabled("容器与布局（GuiNavbar / BeginGuiPanel / GuiLayoutDebugOverlay）");

        if (GuiBase::GuiButton("切换抽屉##gallery_toggle", ImVec2(120.0f, 32.0f)))
        {
            m_sidebarOpen = !m_sidebarOpen;
        }
        GuiBase::SameLine();
        ImGui::Text("GuNavbar 选中项：value = %d", m_navIndex);

        // 导航栏（竖向）
        ImGui::BeginGroup();
        GuiBase::GuiNavbarOptions navOptions;
        navOptions.width = 190.0f;
        navOptions.height = 300.0f;
        navOptions.brandTitle = "Miau";
        navOptions.brandIcon = ICON_FA_LAYER_GROUP;
        navOptions.subtitle = "控件画廊";
        navOptions.footerText = "退出";
        navOptions.footerIcon = ICON_FA_XMARK;
        navOptions.footerClicked = &m_footerClicked;

        static const GuiBase::GuiNavbarItem navItems[] = {
            { "总览", ICON_FA_HOUSE, 1 },
            { "图库", ICON_FA_IMAGE, 2 },
            { "设置", ICON_FA_GEAR, 3 },
            { "调色", ICON_FA_PALETTE, 4 },
        };
        GuiBase::GuiNavbar("##gallery_nav", navItems, 4, &m_navIndex, navOptions);
        ImGui::EndGroup();
        GuiBase::SameLine();

        ImGui::BeginGroup();
        // 面板容器
        if (GuiBase::BeginGuiPanel("##gallery_panel", ImVec2(320.0f, 92.0f)))
        {
            ImGui::Text("GuiPanel 内容区");
            ImGui::TextDisabled("Card 背景 + padding + 裁剪 + 软阴影");
        }
        GuiBase::EndGuiPanel();

        // 布局调试覆盖层
        GuiBase::GuiLayoutDebugOverlay("##gallery_layout_debug", ImVec2(320.0f, 70.0f), 10.0f, "inset 10");

        // 文本（左 / 右 / 居中，带换行）
        GuiBase::GuiText("GuiText：左对齐、超宽自动换行的一段说明文字。",
                         16.0f, GuiBase::GuiColor(0.0f, 0.0f, 0.0f, 0.0f),
                         GuiBase::GuiTextAlign::Left, 300.0f);
        GuiBase::GuiText("居中对齐 · subtitle", 20.0f,
                         GuiBase::GuiColor(0.0f, 0.0f, 0.0f, 0.0f),
                         GuiBase::GuiTextAlign::Center, 300.0f);
        GuiBase::GuiText("右对齐 · caption", 13.0f,
                         GuiBase::GuiColor(0.0f, 0.0f, 0.0f, 0.0f),
                         GuiBase::GuiTextAlign::Right, 300.0f);
        ImGui::EndGroup();

        // 图片占位 + 鼠标区域
        ImGui::BeginGroup();
        GuiBase::GuiImage("##gallery_image", nullptr, ImVec2(84.0f, 84.0f), GuiBase::GuiColor(), 12.0f);
        ImGui::EndGroup();
        GuiBase::SameLine();
        ImGui::BeginGroup();
        GuiBase::GuiMouseAreaOptions mouseOptions;
        mouseOptions.rounding = 10.0f;
        mouseOptions.color = GuiBase::GuiColor(0.22f, 0.44f, 0.88f, 1.0f);
        mouseOptions.cursor = ImGuiMouseCursor_Hand;
        mouseOptions.tooltip = "GuiMouseArea 悬浮提示";
        if (GuiBase::GuiMouseArea("##gallery_mouse_area", ImVec2(200.0f, 40.0f), mouseOptions))
        {
            ++m_mouseClicks;
        }
        ImGui::Text("GuiMouseArea 点击次数：%d", m_mouseClicks);
        ImGui::TextDisabled("GuiImage：无纹理时显示占位图标");
        ImGui::EndGroup();

        // =========================================================================
        // 滚动与虚拟化
        // =========================================================================
        ImGui::TextDisabled("滚动与虚拟化（GuiScrollView / GuiVirtualList / GuiVirtualMasonry）");

        // 滚动视图：滚动条绘在右侧，内容由 BeginChild 裁剪
        ImGui::BeginGroup();
        if (GuiBase::BeginGuiScrollView("##gallery_scroll", ImVec2(320.0f, 140.0f), &m_scrollOffset))
        {
            for (int index = 0; index < 16; ++index)
            {
                ImGui::Text("滚动内容行 #%d", index);
            }
        }
        GuiBase::EndGuiScrollView();
        ImGui::EndGroup();
        GuiBase::SameLine();
        ImGui::BeginGroup();
        ImGui::Text("offset = %.1f", m_scrollOffset);
        ImGui::TextDisabled("滚轮 / 拖拽滚动条");
        ImGui::EndGroup();

        // 虚拟列表：5000 行，只绘制可见区间
        const GuiBase::GuiVirtualRange listRange =
            GuiBase::GuiVirtualList("##gallery_list", ImVec2(fullWidth, 150.0f), 5000, 28.0f, &m_listOffset);
        for (int index = listRange.first; index <= listRange.last; ++index)
        {
            if (GuiBase::GuiVirtualListRow("##gallery_list", listRange, index, 28.0f, index == m_selectedRow))
            {
                m_selectedRow = index;
            }
        }
        ImGui::Text("虚拟列表：5000 行，可见 %d..%d，选中 %d", listRange.first, listRange.last, m_selectedRow);

        // 虚拟瀑布流：3 列，cell 高度按索引变化
        const std::function<float(int, float)> masonryHeight = [](int index, float width)
        {
            (void)width;
            return 40.0f + static_cast<float>(index % 4) * 16.0f;
        };
        const GuiBase::GuiMasonryRange masonryRange = GuiBase::GuiVirtualMasonry(
            "##gallery_masonry", ImVec2(fullWidth, 170.0f), 240, 3, 8.0f, &m_masonryOffset, masonryHeight);
        for (int index = masonryRange.first; index <= masonryRange.last; ++index)
        {
            if (GuiBase::GuiVirtualMasonryCell("##gallery_masonry", index, index == m_selectedCell))
            {
                m_selectedCell = index;
            }
        }
        ImGui::Text("瀑布流：240 项 / 3 列，可见 %d..%d，选中 %d",
                    masonryRange.first, masonryRange.last, m_selectedCell);

        // =========================================================================
        // workshop 组件
        // =========================================================================
        ImGui::TextDisabled("workshop（GuiHeartSwitch / GuiNeumorphicButton / GuiTiltCard / GuiCardSlider）");

        GuiBase::GuiHeartSwitch("##gallery_heart", &m_heartLiked, ImVec2(40.0f, 40.0f));
        GuiBase::SameLine();
        GuiBase::GuiNeumorphicButton("Neumorphic", ImVec2(170.0f, 44.0f));
        GuiBase::SameLine();
        ImGui::Text("心形开关：%s", m_heartLiked ? "已点赞" : "未点赞");

        GuiBase::GuiTiltCard("##gallery_tilt", ImVec2(240.0f, 150.0f), "Tilt Card", "移动鼠标查看倾斜");
        GuiBase::SameLine();

        static const char* slideTitles[] = { "晨光", "午后", "黄昏", "夜色" };
        static const char* slideSubtitles[] = { "Morning", "Noon", "Dusk", "Night" };
        GuiBase::GuiCardSlider("##gallery_slider", nullptr, slideTitles, slideSubtitles, 4,
                               &m_slideIndex, ImVec2(std::max(300.0f, fullWidth - 250.0f), 240.0f));

        // =========================================================================
        // 参数级变体（EUI Builder 开关：图标/禁用、进制步进、多行输入、
        // 多级菜单、Toast 标题、Tooltip 绑定、图文轮播、卡片轮播参数、Markdown）
        // =========================================================================
        ImGui::TextDisabled("参数级变体（GuiButtonEx / GuiStepperEx / GuiInputTextEx / GuiContextMenuTree…）");

        GuiBase::GuiButtonEx("保存##variant_save", ImVec2(116.0f, 34.0f), ICON_FA_CIRCLE_CHECK, false);
        GuiBase::SameLine();
        GuiBase::GuiButtonEx("禁用##variant_disabled", ImVec2(116.0f, 34.0f), ICON_FA_XMARK, true);
        GuiBase::SameLine();
        GuiBase::GuiButtonEx(ICON_FA_GEAR, ImVec2(40.0f, 34.0f), ICON_FA_GEAR, false);

        // 十六进制步进器（base / bitWidth / 前缀 / 大写）
        GuiBase::GuiStepperOptions stepperOptions;
        stepperOptions.step = 16;
        stepperOptions.minValue = 0;
        stepperOptions.maxValue = 0xFFFF;
        stepperOptions.base = 16;
        stepperOptions.bitWidth = 16;
        stepperOptions.showBasePrefix = true;
        stepperOptions.uppercase = true;
        GuiBase::GuiStepperEx("##variant_stepper", &m_stepperValue, stepperOptions);
        GuiBase::SameLine();
        ImGui::Text("步进器值 = %d", m_stepperValue);

        // 多行输入 + 占位符
        GuiBase::GuiInputOptions inputOptions;
        inputOptions.multiline = true;
        inputOptions.visibleLines = 3;
        inputOptions.placeholder = "多行输入，支持滚轮滚动（GuiInputTextEx）";
        GuiBase::GuiInputTextEx("##variant_input", &m_inputText, ImVec2(fullWidth, 0.0f), inputOptions);

        // 时间选择器：5 分钟步进
        GuiBase::GuiTimePicker("##variant_time", &m_hour, &m_minute, 5);
        GuiBase::SameLine();
        ImGui::Text("%02d:%02d（5 分钟步进）", m_hour, m_minute);

        // 对话框变体（次级按钮 + 内容回调）
        if (GuiBase::GuiButton("打开对话框##variant_dialog", ImVec2(150.0f, 34.0f)))
        {
            m_dialogOpen = true;
        }
        GuiBase::SameLine();
        if (GuiBase::GuiButton("弹出 Toast##variant_toast", ImVec2(150.0f, 34.0f)))
        {
            m_toastUntil = ImGui::GetTime() + 2.6;
        }
        GuiBase::SameLine();
        ImGui::Text("多级菜单选中值：%d", m_menuValue);

        // 多级右键菜单（在下方按钮区域右键）
        GuiBase::GuiButton("在此按钮上右键##variant_ctx", ImVec2(200.0f, 34.0f));
        GuiBase::GuiTooltipFor("##variant_tip", "GuiTooltipFor：绑定到上一个控件");
        {
            static const GuiBase::GuiMenuItem exportItems[] = {
                { "导出 PNG", nullptr, 0, 101 },
                { "导出 SVG", nullptr, 0, 102 },
            };
            static const GuiBase::GuiMenuItem menuItems[] = {
                { "新建", nullptr, 0, 1 },
                { "导出", exportItems, 2, -1 },
                { "删除", nullptr, 0, 3 },
            };
            GuiBase::GuiContextMenuTree("##variant_menu", menuItems, 3, &m_menuValue);
        }

        // 图文轮播（堆叠参数）
        {
            static const GuiBase::GuiCarouselItem carouselItems[] = {
                { "晨光", "Morning", nullptr },
                { "午后", "Noon", nullptr },
                { "黄昏", "Dusk", nullptr },
            };
            GuiBase::GuiCarouselEx("##variant_carousel", carouselItems, 3, &m_carouselIndex, fullWidth, 200.0f);
        }

        // 文本层级
        GuiBase::GuiTextTitle("GuiTextTitle 标题层级");
        GuiBase::GuiTextSubtitle("GuiTextSubtitle 副标题层级");
        GuiBase::GuiTextBody("GuiTextBody 正文层级：超宽自动换行，字号与颜色取自主题令牌。", fullWidth);

        // Markdown 文档控件（单一字体 + 动态字号）
        static const char* kMarkdownSample =
            "# 一级标题\n"
            "## 二级标题\n"
            "### 三级标题\n\n"
            "正文段落：单一字体文件 + ImGui 动态字号烘焙，不需要为每个字号加载字体。\n\n"
            "- 列表项一\n"
            "- 列表项二\n\n"
            "| 列 A | 列 B |\n"
            "| --- | --- |\n"
            "| 1 | 2 |\n\n"
            "```cpp\nint main() { return 0; }\n```\n";
        GuiBase::GuiMarkdown("##variant_markdown", kMarkdownSample, &m_markdownOffset,
                             ImVec2(fullWidth, 220.0f));

        // 卡片轮播变体（间距 / 倾斜 / 背景开关）
        {
            GuiBase::GuiCardSliderOptions sliderOptions;
            sliderOptions.cardSpacing = 8.0f;
            sliderOptions.tilt = true;
            sliderOptions.background = true;
            static const char* variantTitles[] = { "晨光", "午后", "黄昏", "夜色" };
            static const char* variantSubtitles[] = { "Morning", "Noon", "Dusk", "Night" };
            GuiBase::GuiCardSliderEx("##variant_slider", nullptr, variantTitles, variantSubtitles, 4,
                                     &m_slideIndex, ImVec2(fullWidth, 240.0f), sliderOptions);
        }

        // Toast 变体：按时间窗口显示
        if (ImGui::GetTime() < m_toastUntil)
        {
            GuiBase::GuiToastOptions toastOptions;
            toastOptions.title = "已保存";
            toastOptions.icon = ICON_FA_CIRCLE_CHECK;
            GuiBase::GuiToastEx("变体 Toast：带标题、图标与关闭按钮", 2.5f, toastOptions);
        }

        // 对话框变体：次级按钮 + 内容回调
        {
            GuiBase::GuiDialogOptions dialogOptions;
            dialogOptions.primaryText = "确认";
            dialogOptions.secondaryText = "取消";
            dialogOptions.content = []()
            {
                static const size_t kItemCount = 3;
                const char* items[kItemCount] = { "保留组件配置", "清理缓存", "重启设置服务" };
                for (size_t index = 0; index < kItemCount; ++index)
                {
                    ImGui::Text("- %s", items[index]);
                }
            };
            GuiBase::GuiDialogEx("变体对话框", &m_dialogOpen, "带次级按钮与自定义内容的对话框。",
                                 dialogOptions);
        }

        // =========================================================================
        // EUI-NEO v0.6.3 同步能力：虚拟化表格 / 原生对话框 / 实时曲线
        // =========================================================================
        ImGui::TextDisabled("v0.6.3 同步（GuiDatatableEx / GuiSaveFileDialog / DrawGuiLineChartLive）");

        // 惰性构造 500 行演示数据（排序 / 筛选 / 虚拟化都在控件内部完成）
        if (m_tableRows.empty())
        {
            static const char* kNames[] = { "同步器", "渲染器", "调度中心", "音频管线", "网络任务" };
            m_tableRows.reserve(500);
            for (int index = 0; index < 500; ++index)
            {
                m_tableRows.push_back({
                    std::to_string(index + 1),
                    kNames[index % (sizeof(kNames) / sizeof(kNames[0]))],
                    std::to_string(1000 - index * 3),
                    std::to_string(index % 100),
                });
            }
        }

        GuiBase::GuiInputText("##gallery_table_filter", &m_tableFilter, ImVec2(240.0f, 0.0f));
        GuiBase::SameLine();
        ImGui::Text("全列筛选：%s", m_tableFilter.empty() ? "（空）" : m_tableFilter.c_str());
        GuiBase::SameLine();
        if (GuiBase::GuiButton("保存文件##gallery_save", ImVec2(110.0f, 30.0f)))
        {
            GuiBase::GuiFileDialogOptions dialogOptions;
            dialogOptions.title = "导出表格数据";
            dialogOptions.suggestedName = "table.csv";
            dialogOptions.defaultExtension = "csv";
            static const GuiBase::GuiFileDialogFilter kFilters[] = {
                { "CSV 文件", "*.csv" },
                { "所有文件", "*.*" },
            };
            dialogOptions.filters = kFilters;
            dialogOptions.filterCount = 2;
            const GuiBase::GuiFileDialogResult result = GuiBase::GuiSaveFileDialog(dialogOptions);
            if (result.status == GuiBase::GuiFileDialogStatus::Selected)
            {
                m_lastDialogPath = result.path;
            }
            else if (result.status == GuiBase::GuiFileDialogStatus::Failed)
            {
                m_lastDialogPath = "保存对话框失败：" + result.error;
            }
        }
        GuiBase::SameLine();
        if (GuiBase::GuiButton("选择目录##gallery_directory", ImVec2(110.0f, 30.0f)))
        {
            GuiBase::GuiFileDialogOptions dialogOptions;
            dialogOptions.title = "选择导出目录";
            const GuiBase::GuiFileDialogResult result = GuiBase::GuiSelectDirectoryDialog(dialogOptions);
            if (result.status == GuiBase::GuiFileDialogStatus::Selected)
            {
                m_lastDialogPath = result.path;
            }
            else if (result.status == GuiBase::GuiFileDialogStatus::Failed)
            {
                m_lastDialogPath = "目录对话框失败：" + result.error;
            }
        }
        if (!m_lastDialogPath.empty())
        {
            ImGui::Text("上次选择：%s", m_lastDialogPath.c_str());
        }

        {
            static const char* kTableHeaders[] = { "序号", "名称", "大小 (KB)", "队列" };
            GuiBase::GuiDatatableOptions tableOptions;
            tableOptions.rowHeight = 30.0f;
            tableOptions.filter = m_tableFilter;
            tableOptions.numericSort = true;
            tableOptions.onRowClick = [this](std::size_t row)
            {
                m_selectedTableRow = static_cast<int>(row);
            };
            GuiBase::GuiDatatableEx("##gallery_table", kTableHeaders, 4, m_tableRows,
                                    ImVec2(0.0f, 260.0f), tableOptions);
            ImGui::Text("点击表头排序 / 拖动列边界调宽 / 行点击：%d（共 500 行，虚拟化滚动）",
                        m_selectedTableRow);
        }

        // 4000 个采样点的实时曲线：每帧按控件宽度降采样到约 4 个点/像素
        if (m_liveValues.empty())
        {
            m_liveValues.assign(4000, 0.5f);
        }
        const double now = ImGui::GetTime();
        if (now - m_liveSampleTime >= 1.0 / 60.0)
        {
            m_liveSampleTime = now;
            for (std::size_t index = 0; index < m_liveValues.size(); ++index)
            {
                const float t = static_cast<float>(now) + static_cast<float>(index) * 0.002f;
                m_liveValues[index] = 0.5f + 0.30f * std::sin(t * 2.3f) + 0.10f * std::sin(t * 19.0f);
            }
        }
        {
            const ImVec2 livePos = ImGui::GetCursorScreenPos();
            const ImVec2 liveSize(fullWidth, 170.0f);
            GuiBase::GuiLineChartLiveOptions liveOptions;
            liveOptions.last = m_liveValues.size();
            liveOptions.minimum = 0.0f;
            liveOptions.maximum = 1.0f;
            liveOptions.lineThickness = 2.0f;
            GuiBase::DrawGuiLineChartLive(ImGui::GetWindowDrawList(), livePos, liveSize,
                                          m_liveValues.data(),
                                          static_cast<int>(m_liveValues.size()),
                                          "实时曲线（4000 采样点 · 像素桶降采样）",
                                          GuiBase::GuiChartStyle(), liveOptions);
            ImGui::Dummy(liveSize);
        }

        // =========================================================================
        // 高级 UI（本轮补全）：Card / Progress / 图表 / 时钟 / 增强控件
        // =========================================================================
        ImGui::TextDisabled("高级 UI（GuiCard / GuiProgress / GuiBarChart / GuiLineChart / GuiPieChart / GuiClock）");

        // Card 容器 + 进度条
        {
            GuiBase::GuiCardOptions cardOptions;
            cardOptions.padding = 16.0f;
            cardOptions.estimatedHeight = 92.0f;
            GuiBase::BeginGuiCard("##gallery_advanced_card", ImVec2(fullWidth, 0.0f), cardOptions);
            ImGui::Text("GuiCard 容器（内容高度自适应）");
            ImGui::TextDisabled("软阴影 + 圆角 + 内边距 + 尺寸 / 透明度过渡");
            m_demoProgress = 0.5f + 0.45f * std::sin(static_cast<float>(ImGui::GetTime()) * 0.8f);
            GuiBase::GuiProgressOptions progressOptions;
            progressOptions.width = fullWidth - 32.0f; // Card padding 16 * 2
            progressOptions.height = 16.0f;
            progressOptions.showLabel = true;
            GuiBase::GuiProgress("##gallery_advanced_progress", m_demoProgress, progressOptions);
            GuiBase::EndGuiCard();
        }

        // 图表：柱状 + 折线并排，饼图独立
        ImGui::TextDisabled("图表（hover 显示 tooltip，值变化带过渡）");
        for (int index = 0; index < 7; ++index)
        {
            m_chartValues[index] = 0.5f + 0.35f * std::sin(
                static_cast<float>(ImGui::GetTime()) * 0.6f + static_cast<float>(index) * 0.8f);
        }
        static const char* kChartLabels[] = { "一", "二", "三", "四", "五", "六", "日" };
        GuiBase::GuiChartOptions chartOptions;
        chartOptions.width = fullWidth * 0.5f - 6.0f;
        chartOptions.height = 180.0f;
        GuiBase::GuiBarChart("##gallery_advanced_bar", m_chartValues, 7, kChartLabels, "柱状图",
                             GuiBase::GuiChartStyle(), chartOptions);
        GuiBase::SameLine();
        GuiBase::GuiLineChart("##gallery_advanced_line", m_chartValues, 7, kChartLabels, "折线图",
                              GuiBase::GuiLineStyle::Curve, GuiBase::GuiChartStyle(), chartOptions);

        static const char* kPieLabels[] = { "桌面", "网页", "移动", "其他" };
        static const float kPieValues[] = { 0.42f, 0.28f, 0.20f, 0.10f };
        chartOptions.width = fullWidth;
        chartOptions.height = 200.0f;
        GuiBase::GuiPieChart("##gallery_advanced_pie", kPieValues, 4, kPieLabels,
                             GuiBase::GuiChartStyle(), chartOptions);

        // 时钟（模拟表盘 + 数字时间 + 日期）
        ImGui::TextDisabled("时钟（模拟表盘 + 数字时间）");
        GuiBase::GuiClockOptions clockOptions;
        clockOptions.showSeconds = m_clockSeconds;
        clockOptions.use24Hour = m_clock24h;
        clockOptions.utcOffsetMinutes = m_clockOffset;
        GuiBase::GuiClock("##gallery_advanced_clock", ImVec2(190.0f, 230.0f), clockOptions);
        GuiBase::SameLine();
        ImGui::BeginGroup();
        GuiBase::GuiCheckboxEx("24 小时制##gallery_clock_24", &m_clock24h,
                               GuiBase::GuiCheckboxOptions());
        GuiBase::GuiCheckboxEx("显示秒针##gallery_clock_sec", &m_clockSeconds,
                               GuiBase::GuiCheckboxOptions());
        GuiBase::GuiSliderInt("时区（分钟）##gallery_clock_tz", &m_clockOffset,
                              -12 * 60, 14 * 60, "%d");
        ImGui::EndGroup();

        // 增强控件
        ImGui::TextDisabled("增强控件（Dropdown / ColorPicker / DatePicker / Input / Slider / Checkbox / Radio）");
        static const char* kDropdownItems[] = { "标准模式", "紧凑模式", "演示模式" };
        GuiBase::GuiDropdownOptions dropdownOptions;
        dropdownOptions.placeholder = "请选择模式";
        GuiBase::GuiDropdownEx("##gallery_advanced_dropdown", kDropdownItems, 3,
                               &m_demoDropdown, dropdownOptions);
        GuiBase::GuiColorPickerEx("##gallery_advanced_color", m_demoColor);
        GuiBase::GuiDatePickerEx("##gallery_advanced_date", &m_demoYear, &m_demoMonth, &m_demoDay);
        {
            GuiBase::GuiInputOptions inputOptions;
            inputOptions.placeholder = "增强输入框（字号 / 内边距）";
            inputOptions.fontSize = 15.0f;
            inputOptions.inset = 10.0f;
            GuiBase::GuiInputTextEx("##gallery_advanced_input", &m_demoInput,
                                    ImVec2(260.0f, 0.0f), inputOptions);
        }
        GuiBase::GuiSliderIntEx("增强滑块##gallery_advanced_slider", &m_demoSliderValue,
                                0, 100, "%d", GuiBase::GuiSliderOptions());
        GuiBase::GuiCheckboxEx("复选（过渡动画）##gallery_advanced_check", &m_demoCheckbox,
                               GuiBase::GuiCheckboxOptions());
        GuiBase::GuiRadioEx("单选（过渡动画）##gallery_advanced_radio", &m_demoRadio,
                            GuiBase::GuiRadioOptions());

        // =========================================================================
        // 抽屉（最后绘制，保证处于最上层）
        // =========================================================================
        const ImVec2 savedCursor = ImGui::GetCursorScreenPos();
        ImGui::SetCursorScreenPos(contentOrigin);

        GuiBase::GuiSidebarOptions sidebarOptions;
        sidebarOptions.width = fullWidth;
        sidebarOptions.height = ImGui::GetWindowSize().y;
        sidebarOptions.title = "控件抽屉";
        sidebarOptions.eyebrow = "GALLERY";
        GuiBase::GuiSidebar("##gallery_sidebar", &m_sidebarOpen, sidebarOptions, []()
        {
            ImGui::Text("这是 GuiSidebar 的内容区");
            ImGui::TextDisabled("点击左侧遮罩或右上角 X 关闭");
        });

        ImGui::SetCursorScreenPos(savedCursor);
    }

private:
    int m_navIndex = 0;
    bool m_footerClicked = false;
    bool m_sidebarOpen = false;
    float m_scrollOffset = 0.0f;
    float m_listOffset = 0.0f;
    float m_masonryOffset = 0.0f;
    int m_selectedRow = -1;
    int m_selectedCell = -1;
    int m_mouseClicks = 0;
    bool m_heartLiked = true;
    int m_slideIndex = 0;

    // 参数级变体演示状态
    std::string m_inputText;
    int m_stepperValue = 255;
    int m_hour = 9;
    int m_minute = 30;
    bool m_dialogOpen = false;
    int m_menuValue = -1;
    double m_toastUntil = 0.0;
    int m_carouselIndex = 0;
    float m_markdownOffset = 0.0f;

    // EUI-NEO v0.6.3 同步演示状态
    std::string m_tableFilter;
    std::vector<std::vector<std::string>> m_tableRows;
    int m_selectedTableRow = -1;
    std::string m_lastDialogPath;
    std::vector<float> m_liveValues;
    double m_liveSampleTime = 0.0;

    // 高级 UI 演示状态（Card / Progress / 图表 / 时钟 / 增强控件）
    float m_demoProgress = 0.35f;
    float m_chartValues[7] = { 0.42f, 0.68f, 0.51f, 0.86f, 0.64f, 0.73f, 0.58f };
    float m_demoColor[4] = { 0.22f, 0.44f, 0.88f, 1.0f };
    int m_demoYear = 2026;
    int m_demoMonth = 11;
    int m_demoDay = 28;
    std::string m_demoInput = "EUI-NEO";
    int m_demoDropdown = 0;
    bool m_demoCheckbox = true;
    bool m_demoRadio = false;
    bool m_clock24h = true;
    bool m_clockSeconds = true;
    int m_clockOffset = 8 * 60;
    int m_demoSliderValue = 42;
};
