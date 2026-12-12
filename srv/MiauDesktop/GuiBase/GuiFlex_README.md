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
- item 的 `Auto / FitContent` 尺寸来自显式 `measure` 回调；回调结果在下一帧作为
  Yoga measure func 的内容尺寸使用。首帧没有缓存时使用 `estimatedSize` 占位，
  允许短暂重叠。
- 百分比尺寸相对父容器内容区；百分比高度要求容器有确定高度（与 CSS 一致）。
- `margin` 支持 px / 百分比 / auto；`flexGrow / flexShrink / flexBasis /
  min/maxWidth / min/maxHeight / alignSelf / flexWrap / alignContent` 均已映射到 Yoga。

### 为什么不在 EndFlexItem 里直接测量 ImGui 内容？

ImGui 控件是“调用时才绘制/提交 ID/推进光标”的，不能在 Yoga 的回调里再调用一遍。
因此 Auto/FitContent 使用显式 `measure`，不依赖上一帧 ImGui 矩形。这样对复杂
DrawList 控件更可控。

常用辅助：

```cpp
item.measure = GuiBase::FlexMeasureSize(ImVec2(120, 32)); // 固定尺寸
item.measure = GuiBase::FlexMeasureText("一段会自动换行的文字", 240.0f); // 文本
```

## 4. 嵌套

FlexItem 内部可以继续 `BeginFlex`。内层 Flex 使用当前 item 的矩形作为可用区域，
自身仍然只在 item 内部定位；外层 item 的尺寸由外层配置或 measure 决定。

## 5. 限制与后续可补全

- `Auto` 但没有 `measure` 的 item 宽度/高度为 0（或 `estimatedSize`），不会自动探测内容。
  这是刻意的：避免首帧/复杂 DrawList 测量不稳定。
- `measure` 回调只拿到容器可用宽高与上一帧 item 尺寸；行内剩余宽度等更精细的约束
  需要调用方自行传入 `wrapWidth` 或扩展 `FlexMeasureInput`。
- 首帧使用顺序 fallback 布局；`RowReverse / ColumnReverse` 的首帧 fallback 未做
  反向起点优化（仅影响第一帧）。
- 容器自身不支持滚动；如需要滚动，可在 Flex 外层套 `BeginGuiScrollView` 或
  `BeginChild`，或后续增加 `FlexConfig::scroll`。
- Yoga 配置与静态快照为进程级；窗口关闭后的快照会在状态数超过阈值且 600 帧未使用时清理。
- 控件 Options/Ex 迁移为分阶段进行：本阶段已完成 Button / PillButton / Switch /
  Segmented / CircularButton / Text / Image / Markdown / Tooltip / Workshop 控件；
  其余控件（Slider / Checkbox / Radio / Input / Dropdown / ColorPicker / DatePicker /
  TimePicker / Tabs / Carousel / Table / Datatable / Navbar / Sidebar / Card / Charts /
  Clock / Scroll / VirtualList / Masonry / Dialog / Toast / ContextMenu 等）
  保留原 API，部分已有 Options/Ex，但尚未统一为“原签名 → Ex”的内部转发。
