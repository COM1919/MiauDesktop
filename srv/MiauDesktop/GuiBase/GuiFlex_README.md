# GuiFlex：Yoga + ImGui 混合布局

## 1. 它解决什么问题

ImGui 是即时模式 UI：控件的尺寸和位置由当前光标、`SameLine`、`BeginChild` 等调用顺序决定，很难做“整行均分 / 空白推右 / 百分比宽度 / 换行”这类容器级布局。

`GuiFlex` 的做法是：

- **外层 Yoga**：只计算 FlexItem 与 FlexItem 之间的矩形。
- **内层 ImGui**：每个 FlexItem 内部仍然用原始 ImGui 光标绘制。
- FlexItem 只做两件事：`ImGui::SetCursorScreenPos(rect.min)` + `PushClipRect(rect)`。
  因此 item 内部的 `Button / SameLine / BeginChild / 自定义坐标计算` 全部照旧工作。

没有 HTML/CSS 文本解析，样式全部通过 C++ 结构体配置。

## 2. 最小示例

```cpp
GuiBase::FlexConfig cfg;
cfg.direction = GuiBase::FlexDirection::Row;
cfg.gap = 8.0f;
cfg.padding = GuiBase::FlexInsets(10.0f);
cfg.alignItems = GuiBase::FlexAlign::Center;
cfg.width = GuiBase::FlexLength::Percent(100.0f);
cfg.height = GuiBase::FlexLength::Px(52.0f);

if (GuiBase::BeginFlex("toolbar", cfg))
{
    GuiBase::FlexItemConfig item;
    item.width = GuiBase::FlexLength::Px(80.0f);
    item.height = GuiBase::FlexLength::Px(32.0f);
    GuiBase::FlexItem("new", item);

    // item 内部照常写原始 ImGui / GuiBase 控件
    GuiBase::GuiButton("新建", ImVec2(80.0f, 32.0f));

    GuiBase::EndFlexItem();

    // flexGrow 空白：把后续 item 推到右侧
    GuiBase::FlexItemConfig spacer;
    spacer.width = GuiBase::FlexLength::Auto();
    spacer.height = GuiBase::FlexLength::Px(1.0f);
    spacer.flexGrow = 1.0f;
    GuiBase::FlexItem("spacer", spacer);
    GuiBase::EndFlexItem();
}
GuiBase::EndFlex();

// EndFlex 之后光标已推进到容器底部，继续写原始 ImGui 不受影响
ImGui::Text("普通 ImGui 内容");
```

## 3. 坐标与测量语义

- `BeginFlex` 记录当前 `GetCursorScreenPos()` 作为容器左上角。
- `EndFlex` 构建 Yoga 树 → `YGNodeCalculateLayout` → 读取每个 child 的绝对矩形 →
  写入持久化快照 → `YGNodeFreeRecursive` 释放节点 → 光标推进到容器底部。
- **下一帧** `BeginFlex / FlexItem` 使用上一帧快照定位。
- item 的 `Auto / FitContent` 尺寸优先来自显式 `measure` 回调；没有 measure 时，
  默认用 item 内最后一个 ImGui item 的矩形 + 光标作为兜底测量（`autoMeasureContent`，
  默认开启），结果同样在下一帧作为 Yoga measure func 的内容尺寸使用。首帧使用
  `estimatedSize` / 兜底占位，允许短暂重叠。
- `AlwaysAutoResize` 窗口会用上一帧的固有宽度/内容高度兜底，避免“百分比宽度 →
  窗口尺寸 → 可用宽度”的逐帧反馈抖动；百分比高度在该类窗口中按内容高度处理。
- 百分比尺寸相对父容器内容区；百分比高度要求容器有确定高度（与 CSS 一致）。
- `margin` 支持 px / 百分比 / auto；`flexGrow / flexShrink / flexBasis /
  min/maxWidth / min/maxHeight / alignSelf / flexWrap / alignContent` 均已映射到 Yoga。

### 为什么不在 Yoga 回调里直接测量 ImGui 内容？

ImGui 控件是“调用时才绘制/提交 ID/推进光标”的，不能在 Yoga 的回调里再调用一遍。
`measure` 回调在 `EndFlexItem` 之后、`EndFlex` 之前执行，只做尺寸计算；`autoMeasureContent`
则读取 item 内已经提交的 ImGui 内容矩形。两者都不会在 Yoga 的计算过程中重入 ImGui 控件。

```cpp
// 显式 measure（推荐给文本、图片、复杂自绘）
item.measure = GuiBase::FlexMeasureSize(ImVec2(120, 32)); // 固定尺寸
item.measure = GuiBase::FlexMeasureText("一段会自动换行的文字", 240.0f); // 文本

// 普通 Button / Checkbox / GuiBase 控件：默认 autoMeasureContent 即可
// 复杂 DrawList 内容如果测量不稳，可关闭兜底并显式 measure：
item.autoMeasureContent = false;
item.measure = GuiBase::FlexMeasureSize(ImVec2(120, 32));
```

## 4. 嵌套

FlexItem 内部可以继续 `BeginFlex`。内层 Flex 使用当前 item 的矩形作为可用区域，
自身仍然只在 item 内部定位；外层 item 的尺寸由外层配置或 measure 决定。

item 内部如果需要 `BeginChild` / 自绘内容按 item 宽度布局，使用：

```cpp
const ImVec2 itemSize = GuiBase::FlexItemSize();
ImGui::BeginChild("##child", ImVec2(itemSize.x - 16.0f, 120.0f), true);
```

`FlexItemSize()` 返回当前打开 item 的矩形尺寸；不在 item 内时返回 `(0,0)`。
同一行里高度不同的控件（Button / Switch / Slider / Segmented 等），建议用
`FlexConfig{alignItems = FlexAlign::Center}` 的 Flex 行，并让 item 使用 Auto 高度
（默认 `autoMeasureContent` 会量出控件实际高度），不要用 `ImGui::SameLine`
手动拼接——那只会按行顶对齐，视觉上会高低不齐。

## 5. 限制与后续可补全

- `autoMeasureContent` 的兜底基于“最后一个 ImGui item 的矩形 + 当前光标”：
  多行内容中如果第一行明显比最后一行宽，宽度可能先被低估，下一帧再增长。
  对复杂自绘/多行文本，建议关闭兜底并显式 `measure`。
- `measure` 回调只拿到容器可用宽高与上一帧 item 尺寸；行内剩余宽度等更精细的约束
  需要调用方自行传入 `wrapWidth` 或扩展 `FlexMeasureInput`。
- 首帧使用顺序 fallback 布局；`RowReverse / ColumnReverse` 的首帧 fallback 未做
  反向起点优化（仅影响第一帧）。
- 容器自身不支持滚动；如需要滚动，可在 Flex 外层套 `BeginGuiScrollView` 或
  `BeginChild`，或后续增加 `FlexConfig::scroll`。
- Yoga 配置与静态快照为进程级；窗口关闭后的快照会在状态数超过阈值且 600 帧未使用时清理。

## 6. 控件 Options/Ex 迁移状态

所有面向用户交互/展示的 GuiBase 控件现在都具备 Options 或 Ex 入口，并通过
`GuiControlPlacement`（`position` + `usePosition`）支持绝对定位；已有尺寸字段的
控件同时支持通过 Options 调整尺寸。

迁移方式分为三类：

1. **原签名 → Ex 内部转发**：`GuiButton` / `GuiPillButton` / `CircularButton` /
   `GuiSliderFloat/Int` / `GuiSwitch` / `GuiCheckbox` / `GuiRadio` /
   `GuiSegmented` / `GuiTabs` / `GuiTimePicker` / `GuiDropdown` /
   `GuiColorPicker` / `GuiDatePicker` / `GuiContextMenu` / `GuiScrollBar` /
   `BeginGuiScrollView` / `GuiVirtualList` / `GuiVirtualMasonry` /
   `GuiProgress` / `GuiBarChart` / `GuiLineChart` / `GuiPieChart` /
   `GuiClock` / `GuiGauge` / `ProgressBarArc` / `GuiLayoutDebugOverlay`。
2. **Ex 增量封装（原函数仍是既有实现）**：`GuiText` / `GuiImage` / `GuiMarkdown` /
   `GuiTooltip` / `GuiTooltipFor` / `GuiMouseArea` / Workshop 控件 /
   `GuiNavbar` / `GuiSidebar` / `BeginGuiCard` / `BeginGuiPanel` /
   `BeginGuiTable` / `Settings*Row` / 文件对话框。
3. **语义不同，保留双入口**：`GuiCarousel`（纯文字项）与 `GuiCarouselEx`
   （图文卡片项）；`GuiDialog`/`GuiToast` 的原始纯文本入口与 Options/Ex 版本；
   `GuiStepper` 原尺寸 140×36 与 `GuiStepperEx` 的 180×34 视觉差异。

覆盖范围：

- 按钮类：`GuiButton` / `GuiPillButton` / `CircularButton` / `GuiButtonEx(Options)`
- 输入类：`GuiSliderFloat/Int` / `GuiSwitch` / `GuiCheckbox` / `GuiRadio` /
  `GuiSegmented` / `GuiStepper` / `GuiInputTextEx` / `GuiDropdown` /
  `GuiColorPicker` / `GuiDatePicker` / `GuiTimePicker`
- 导航/容器：`GuiTabs` / `GuiCarouselEx` / `GuiNavbarEx` / `GuiSidebarEx` /
  `BeginGuiCardEx` / `BeginGuiPanelEx` / `BeginGuiTableEx` / `GuiLayoutDebugOverlayEx`
- 数据/图表：`GuiDatatableEx` / `GuiTable*` / `GuiProgressEx` / `GuiBarChartEx` /
  `GuiLineChartEx` / `GuiPieChartEx` / `GuiClockEx` / `GuiGaugeEx`
- 文本/元素：`GuiTextEx` / `GuiImageEx` / `GuiMarkdownEx` / `GuiMouseAreaEx` /
  `GuiTooltipEx` / `GuiTooltipForEx`
- 滚动/虚拟化：`GuiScrollBarEx` / `BeginGuiScrollViewEx` / `GuiVirtualListEx` /
  `GuiVirtualMasonryEx`
- 浮层/杂项：`GuiContextMenuEx` / `GuiContextMenuTreeEx` / `GuiDialogEx` /
  `GuiToastEx` / `GuiSaveFileDialogEx` / `GuiSelectDirectoryDialogEx` /
  `GuiHeartSwitchEx` / `GuiNeumorphicButtonEx` / `GuiTiltCardEx` /
  `SettingsToggleRowEx` / `SettingsSliderRowEx` / `SettingsDropdownRowEx`

说明：

- `Settings*Row` 是“整行式”布局，`placement` 会被行内强制复位逻辑覆盖，
  仅保留参数以统一调用形式。
- 右键菜单/对话框/Toast 的锚点由鼠标或屏幕中心决定，`placement` 不参与其几何计算。
- 这些入口都保持旧调用兼容；需要位置/尺寸/更多参数时改用对应 Ex。
