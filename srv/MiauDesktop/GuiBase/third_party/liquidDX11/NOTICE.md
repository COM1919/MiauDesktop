# LiquidDX11（第三方组件）

- 上游：https://github.com/poncippg-spec/liquidDX11
- 许可：MIT（见 `LICENSE.txt`）
- 使用范围：`glass.h/.cpp`、`backdrop.h/.cpp`、`shaders.h`、`spring.h`

本目录代码来自上述开源项目，仅做了以下最小改动：

1. 命名空间 `Glass` → `LiquidDX11`，避免与本项目 `GuiBase::Glass` 冲突；
2. 去掉演示程序里的图标、控件、音效等 UI 代码，只保留玻璃渲染与桌面模糊管线；
3. `Backdrop` 增加 `SetStaticImage()`，用于"静态壁纸"低性能模式；
4. 暴露 `captureExcluded()`，便于上层在无法隐藏自身捕获时回退到静态模式；
5. `Backdrop` 增加 `SetPatcherImage()` / `SetOcclusionRects()`：模糊前把位于本窗口"上方"的
   其他窗口区域填回壁纸，保证玻璃只透出窗口下面的内容。
