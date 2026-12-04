#pragma once
#include "../Framework.h"
#include "../Component.h"
#include "../GuiBase/GuiBase.h"
#include "../AppSettings/AppSettings.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#pragma comment(lib, "winmm.lib")

// =============================================================================
// AlarmClock：桌面闹钟小组件
// 列表页只保留「时间 + 重复 + 开关」，点击行或齿轮才进入编辑页；
// 窗口紧凑尺寸（300 × 380），无多余标题与留白，字号保持中等大小。
// =============================================================================
class AlarmClock : public Component
{
public:
    struct Alarm
    {
        int id = 0;
        int hour = 7;
        int minute = 0;
        int repeatMode = 1;
        int weekdays = 0x7f;
        int lastTriggeredDay = 0;
        bool enabled = false;
    };

    AlarmClock() : Component("闹钟", ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar |
                                    ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoTitleBar |
                                    ImGuiWindowFlags_NoMove, true)
    {
        SetWindowSize(ImVec2(kWindowWidth, kWindowHeight));
        config.AddItem("Alarms", "[]");
        config.AddItem("Enabled", false);
        config.AddItem("Hour", 7);
        config.AddItem("Minute", 0);
        config.AddItem("FontSize", 32);
        config.AddItem("Format24Hour", false);
        config.AddItem("AccentColor", false);
        config.AddItem("SoundMode", 0);
        config.AddItem("SoundFile", "");
        m_scheduler = std::thread([this]() { SchedulerLoop(); });
    }

    ~AlarmClock() override
    {
        m_stopScheduler = true;
        if (m_scheduler.joinable())
            m_scheduler.join();
    }

    const char* GetIcon() const override { return ICON_FA_CLOCK; }
    const char* GetDescription() const override { return "在组件内管理多个闹钟，支持重复计划、贪睡与自定义铃声"; }

    void OnLoadConfig() override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_fontSize = std::clamp(config.Get<int>("FontSize"), 24, 48);
        m_format24Hour = config.Get<bool>("Format24Hour");
        m_accentColor = config.Get<bool>("AccentColor");
        m_soundMode = std::clamp(config.Get<int>("SoundMode"), 0, 1);
        m_soundFile = config.Get<std::string>("SoundFile");

        // 桌面小组件固定为紧凑尺寸，旧版本保存的大窗口不再沿用
        SetWindowSize(ImVec2(kWindowWidth, kWindowHeight));

        const std::string alarmJson = config.Get<std::string>("Alarms");
        const bool loaded = DeserializeAlarmsLocked(alarmJson);
        if (!loaded)
            m_alarms.clear();
        if (m_alarms.empty())
        {
            const int oldHour = std::clamp(config.Get<int>("Hour"), 0, 23);
            const int oldMinute = std::clamp(config.Get<int>("Minute"), 0, 59);
            const bool oldEnabled = config.Get<bool>("Enabled");
            if (oldEnabled || oldHour != 7 || oldMinute != 0)
            {
                Alarm oldAlarm;
                oldAlarm.id = m_nextId++;
                oldAlarm.hour = oldHour;
                oldAlarm.minute = oldMinute;
                oldAlarm.enabled = oldEnabled;
                oldAlarm.repeatMode = 1;
                m_alarms.push_back(oldAlarm);
                SaveAlarmsLocked();
            }
        }
    }

    void OnSaveConfig() override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        config.Set("FontSize", m_fontSize);
        config.Set("Format24Hour", m_format24Hour);
        config.Set("AccentColor", m_accentColor);
        config.Set("SoundMode", m_soundMode);
        config.Set("SoundFile", m_soundFile);
        SaveAlarmsLocked();
    }

protected:
    void CollectSettings(std::vector<Miau::Settings::SettingItem>& items) override
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        items.push_back(MakeSlider("FontSize", "闹钟时间字号", "外观", m_fontSize, 24, 48, 1, 0, " px"));
        items.push_back(MakeToggle("Format24Hour", "24 小时制", "外观", m_format24Hour));
        items.push_back(MakeToggle("AccentColor", "使用主题强调色", "外观", m_accentColor));
        items.push_back(MakeChoice("SoundMode", "提醒方式", "提醒", { "电子蜂鸣器", "自定义 WAV" }, m_soundMode,
                                   "默认使用 Beep 模拟传统电子闹钟；自定义铃声支持 WAV 文件"));
        Miau::Settings::SettingItem soundFile;
        soundFile.key = "SoundFile";
        soundFile.label = "铃声音频";
        soundFile.group = "提醒";
        soundFile.description = "选择用于闹钟提醒的 WAV 音频文件";
        soundFile.kind = Miau::Settings::ItemKind::FilePicker;
        soundFile.valueKind = Miau::Settings::ValueKind::String;
        soundFile.stringValue = m_soundFile;
        items.push_back(std::move(soundFile));
    }

    void AfterBegin() override
    {
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kPadding, kPadding));
    }

    void ComponentRender() override
    {
        ImGui::PopStyleVar(); // AfterBegin 推送的 WindowPadding

        std::unique_lock<std::mutex> lock(m_mutex);
        const GuiBase::GuiThemeTokens tokens = GuiBase::Theme::Current();
        bool changed = false;
        int deleteId = 0;

        if (m_ringing || m_snoozed)
            DrawReminder(tokens);

        Alarm* editing = FindAlarm(m_editingId);
        if (editing == nullptr)
        {
            m_editingId = 0;
            DrawList(tokens, changed);
        }
        else
        {
            DrawEditor(tokens, *editing, changed, deleteId);
        }

        if (deleteId != 0)
        {
            m_alarms.erase(std::remove_if(m_alarms.begin(), m_alarms.end(),
                                          [deleteId](const Alarm& alarm) { return alarm.id == deleteId; }),
                           m_alarms.end());
            if (m_editingId == deleteId)
                m_editingId = 0;
            changed = true;
        }
        if (changed)
            SaveAlarmsLocked();
        const bool persist = changed;
        lock.unlock();
        if (persist)
            PersistConfig();
    }

private:
    // =========================================================================
    // 列表页：顶部仅一个 + 按钮，其余全部是闹钟行
    // =========================================================================
    void DrawList(const GuiBase::GuiThemeTokens& tokens, bool& changed)
    {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;
        const float height = ImGui::GetContentRegionAvail().y;

        // 列表占满可用高度，添加按钮固定在列表底部
        const float addHeight = 30.0f;
        const float gap = tokens.spacing.compact;
        const float listHeight = std::max(0.0f, height - addHeight - gap);

        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        // 子窗口默认会画不透明背景，这里显式透明，保持组件的玻璃透出
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::SetCursorScreenPos(origin);
        if (ImGui::BeginChild("##alarm_list", ImVec2(width, listHeight), ImGuiChildFlags_None))
        {
            const float childWidth = ImGui::GetContentRegionAvail().x;
            if (m_alarms.empty())
                DrawEmptyState(tokens, childWidth);
            else
            {
                for (Alarm& alarm : m_alarms)
                    DrawRow(tokens, alarm, changed);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar();

        ImGui::SetCursorScreenPos(ImVec2(origin.x, origin.y + listHeight + gap));
        if (GuiBase::GuiButtonEx("添加闹钟##add_alarm", ImVec2(width, addHeight), ICON_FA_PLUS))
        {
            Alarm alarm;
            alarm.id = m_nextId++;
            alarm.enabled = true;
            alarm.repeatMode = 0;
            m_alarms.push_back(alarm);
            m_editingId = alarm.id;
            changed = true;
        }
    }

    void DrawEmptyState(const GuiBase::GuiThemeTokens& tokens, float width)
    {
        ImGui::Dummy(ImVec2(0.0f, ImGui::GetContentRegionAvail().y * 0.24f));
        GuiBase::GuiText("##empty_title", "还没有闹钟", tokens.typography.body, tokens.text, GuiBase::GuiTextAlign::Center, width);
        GuiBase::GuiText("##empty_hint", "点击下方 + 添加", tokens.typography.caption, GuiBase::WithAlpha(tokens.text, 0.42f), GuiBase::GuiTextAlign::Center, width);
    }

    void DrawRow(const GuiBase::GuiThemeTokens& tokens, Alarm& alarm, bool& changed)
    {
        ImGui::PushID(alarm.id);
        const float width = ImGui::GetContentRegionAvail().x;
        const float rowHeight = std::max(56.0f, static_cast<float>(m_fontSize) + 24.0f);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 maxPos(pos.x + width, pos.y + rowHeight);

        const float switchWidth = 52.0f;
        const float gearSize = 24.0f;
        const float switchX = maxPos.x - switchWidth;
        const float gearX = switchX - gearSize - 2.0f;
        const float openWidth = std::max(48.0f, gearX - pos.x - 2.0f);

        // 整块时间区域：点击进入编辑页
        GuiBase::GuiMouseAreaOptions openOptions;
        openOptions.cursor = ImGuiMouseCursor_Hand;
        openOptions.tooltip = "设置闹钟";
        const bool openClicked = GuiBase::GuiMouseArea("##open", ImVec2(openWidth, rowHeight), openOptions);
        const bool rowHovered = ImGui::IsItemHovered();

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        if (rowHovered)
            drawList->AddRectFilled(pos, maxPos, GuiBase::WithAlpha(tokens.surfaceHover, 0.35f).ToImU32(), tokens.radius.control);

        DrawClockBlock(tokens, alarm, pos.x + 4.0f, pos.y + rowHeight * 0.5f, openWidth - 8.0f, static_cast<float>(m_fontSize));

        // 设置按钮
        ImGui::SetCursorScreenPos(ImVec2(gearX, pos.y + (rowHeight - gearSize) * 0.5f));
        GuiBase::GuiMouseAreaOptions gearOptions;
        gearOptions.cursor = ImGuiMouseCursor_Hand;
        gearOptions.tooltip = "设置闹钟";
        const bool gearClicked = GuiBase::GuiMouseArea("##gear", ImVec2(gearSize, gearSize), gearOptions);
        const bool gearHovered = ImGui::IsItemHovered();
        ImFont* font = ImGui::GetFont();
        if (font != nullptr)
        {
            const float iconSize = 12.0f;
            const ImVec2 iconExtent = font->CalcTextSizeA(iconSize, FLT_MAX, 0.0f, ICON_FA_SLIDERS);
            const GuiBase::GuiColor iconColor = gearHovered
                                                    ? GuiBase::WithAlpha(tokens.text, 0.9f)
                                                    : GuiBase::WithAlpha(tokens.text, 0.3f);
            drawList->AddText(font, iconSize,
                              ImVec2(gearX + (gearSize - iconExtent.x) * 0.5f,
                                     pos.y + (rowHeight - iconExtent.y) * 0.5f),
                              iconColor.ToImU32(), ICON_FA_SLIDERS);
        }

        // 启用开关
        ImGui::SetCursorScreenPos(ImVec2(switchX, pos.y + (rowHeight - tokens.control.switchHeight) * 0.5f));
        if (GuiBase::GuiSwitch("##enabled", &alarm.enabled))
            changed = true;

        if (openClicked || gearClicked)
            m_editingId = alarm.id;

        // 归位光标，保证下一条从行底部开始
        ImGui::SetCursorScreenPos(ImVec2(pos.x, maxPos.y));
        ImGui::PopID();
    }

    // =========================================================================
    // 编辑页：返回 / 完成 + 滚筒时间选择 + 重复选择
    // =========================================================================
    void DrawEditor(const GuiBase::GuiThemeTokens& tokens, Alarm& alarm, bool& changed, int& deleteId)
    {
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const float width = ImGui::GetContentRegionAvail().x;

        if (GuiBase::GuiButtonEx("##back", ImVec2(26.0f, 26.0f), ICON_FA_CHEVRON_LEFT))
            m_editingId = 0;
        ImGui::SetCursorScreenPos(ImVec2(origin.x + width - 62.0f, origin.y));
        if (GuiBase::GuiButtonEx("完成##done", ImVec2(62.0f, 26.0f), ICON_FA_CHECK))
            m_editingId = 0;

        // 时间：两个手机同款滚筒
        const float y = origin.y + 26.0f + tokens.spacing.compact;
        const float wheelHeight = 150.0f;
        const float gap = 6.0f;
        const float colonWidth = 10.0f;
        const float wheelWidth = (width - colonWidth - gap * 2.0f) * 0.5f;
        const float minuteX = origin.x + wheelWidth + gap + colonWidth + gap;

        char hourId[32]{};
        char minuteId[32]{};
        std::snprintf(hourId, sizeof(hourId), "##hour_wheel_%d", alarm.id);
        std::snprintf(minuteId, sizeof(minuteId), "##minute_wheel_%d", alarm.id);

        // 两个滚筒共用一块玻璃底板，仅用半透明填充 + 细描边，无需遮罩
        DrawTimePanel(tokens, ImVec2(origin.x, y), width, wheelHeight);

        if (DrawTimeWheel(tokens, hourId, &alarm.hour, 24,
                          ImVec2(origin.x, y), wheelWidth, wheelHeight))
            changed = true;
        if (DrawTimeWheel(tokens, minuteId, &alarm.minute, 60,
                          ImVec2(minuteX, y), wheelWidth, wheelHeight))
            changed = true;

        ImGui::SetCursorScreenPos(ImVec2(origin.x + wheelWidth + gap, y + wheelHeight * 0.5f - 13.0f));
        GuiBase::GuiText("##colon", ":", tokens.typography.subtitle, GuiBase::WithAlpha(tokens.text, 0.35f));

        // 重复方式
        float nextY = y + wheelHeight + tokens.spacing.content;
        ImGui::SetCursorScreenPos(ImVec2(origin.x, nextY));
        DrawRepeatChips(tokens, alarm, width, changed);

        nextY += 26.0f + tokens.spacing.compact;
        if (alarm.repeatMode == 3)
        {
            ImGui::SetCursorScreenPos(ImVec2(origin.x, nextY));
            DrawWeekdayChips(tokens, alarm, width, changed);
            nextY += 30.0f + tokens.spacing.compact;
        }

        // 删除
        ImGui::SetCursorScreenPos(ImVec2(origin.x, nextY));
        if (GuiBase::GuiButtonEx("删除闹钟##delete", ImVec2(width, 30.0f), ICON_FA_TRASH))
            deleteId = alarm.id;
    }

    // 滚筒底板：玻璃质感（半透明填充 + 细描边 + 顶部高光），亮暗主题自适应
    void DrawTimePanel(const GuiBase::GuiThemeTokens& tokens, const ImVec2& pos, float width, float height)
    {
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const ImVec2 maxPos(pos.x + width, pos.y + height);
        const float radius = tokens.radius.section;
        const float fillAlpha = tokens.isDark ? 0.06f : 0.035f;
        const float borderAlpha = tokens.isDark ? 0.16f : 0.10f;
        drawList->AddRectFilled(pos, maxPos, GuiBase::WithAlpha(tokens.text, fillAlpha).ToImU32(), radius);
        drawList->AddRect(pos, maxPos, GuiBase::WithAlpha(tokens.text, borderAlpha).ToImU32(), radius, 1.0f);
        drawList->AddRectFilled(ImVec2(pos.x + radius, pos.y + 1.0f),
                                ImVec2(maxPos.x - radius, pos.y + 2.0f),
                                GuiBase::WithAlpha(GuiBase::GuiColor(1.0f, 1.0f, 1.0f, 1.0f),
                                                   tokens.isDark ? 0.10f : 0.55f).ToImU32(),
                                1.0f);
    }

    // 手机同款滚筒选择器：支持拖拽、鼠标滚轮、点击某一行选中
    bool DrawTimeWheel(const GuiBase::GuiThemeTokens& tokens, const char* label, int* value, int count, const ImVec2& pos, float width, float height)
    {
        ImGui::PushID(label);
        const float rowHeight = 30.0f;
        const ImVec2 maxPos(pos.x + width, pos.y + height);
        const float centerY = pos.y + height * 0.5f;
        *value = std::clamp(*value, 0, count - 1);

        ImGui::SetCursorScreenPos(pos);
        ImGui::InvisibleButton("##wheel", ImVec2(width, height));
        const bool hovered = ImGui::IsItemHovered();
        const bool active = ImGui::IsItemActive();
        const bool deactivated = ImGui::IsItemDeactivated();

        bool isChanged = false;
        ImGuiIO& io = ImGui::GetIO();

        // scroll：逻辑位置（行），display：绘制位置。滚轮/拖拽只改逻辑位置，
        // 绘制位置平滑跟上，避免跳变。
        float* scroll = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##scroll"), static_cast<float>(*value));
        float* display = ImGui::GetStateStorage()->GetFloatRef(ImGui::GetID("##display"), *scroll);
        {
            if (hovered && io.MouseWheel != 0.0f) // 滚轮每格对应滚筒一行，滚轮本身是卡槽步进，1:1
                *scroll -= io.MouseWheel;
            if (active)
                *scroll -= io.MouseDelta.y / rowHeight;
            if (deactivated && io.MouseDragMaxDistanceSqr[0] < 9.0f)
            {
                const int steps = static_cast<int>(std::lround((io.MousePos.y - centerY) / rowHeight));
                if (steps != 0)
                    *scroll = std::round(*scroll) + static_cast<float>(steps);
            }

            // 归一化到 [0, count)
            *scroll = std::fmod(*scroll, static_cast<float>(count));
            if (*scroll < 0.0f) *scroll += static_cast<float>(count);
            *display = std::fmod(*display, static_cast<float>(count));
            if (*display < 0.0f) *display += static_cast<float>(count);

            // 立即吸附到最近一行
            if (!active)
                *scroll = std::round(*scroll);
        }

        // 绘制位置环形逼近逻辑位置
        if (active)
            *display = *scroll;
        else
        {
            float diff = *scroll - *display;
            if (diff > count * 0.5f)
                diff -= static_cast<float>(count);
            else if (diff < -count * 0.5f)
                diff += static_cast<float>(count);
            const float dt = std::clamp(io.DeltaTime, 0.0f, 0.05f);
            *display += diff * (1.0f - std::exp(-30.0f * dt));
            if (std::fabs(diff) < 0.002f)
                *display = *scroll;
        }
        *display = std::fmod(*display, static_cast<float>(count));
        if (*display < 0.0f)
            *display += static_cast<float>(count);

        int selected = static_cast<int>(std::lround(*scroll)) % count;
        if (selected < 0) selected += count;
        if (selected != *value)
        {
            *value = selected;
            isChanged = true;
        }

        // 绘制
        ImDrawList* drawList = ImGui::GetWindowDrawList();
        // 选中行：主题色玻璃胶囊（内缩 + 描边），替代整块实色背景
        const ImVec2 bandMin(pos.x + 4.0f, centerY - rowHeight * 0.5f + 3.0f);
        const ImVec2 bandMax(maxPos.x - 4.0f, centerY + rowHeight * 0.5f - 3.0f);
        drawList->AddRectFilled(bandMin, bandMax,
            GuiBase::WithAlpha(tokens.primary, tokens.isDark ? 0.18f : 0.12f).ToImU32(), tokens.radius.control);
        drawList->AddRect(bandMin, bandMax,
            GuiBase::WithAlpha(tokens.primary, tokens.isDark ? 0.55f : 0.45f).ToImU32(), tokens.radius.control, 1.0f);

        drawList->PushClipRect(pos, maxPos, true);

        ImFont* font = ImGui::GetFont();
        if (font != nullptr)
        {
            const int base = static_cast<int>(std::floor(*display));
            const float frac = *display - static_cast<float>(base);
            const float halfRows = std::max(1.0f, height * 0.5f / rowHeight);
            for (int i = -3; i <= 3; ++i)
            {
                const float distance = std::fabs(static_cast<float>(i) - frac);
                if (distance >= halfRows)
                    continue;
                // 直接对文字做透明度/字号衰减，替代遮罩渐变，避免半透明背景出现色带
                const float t = std::clamp(distance / halfRows, 0.0f, 1.0f);
                const float alpha = (1.0f - t * t) * 0.95f;
                const float fontSize = 28.0f - t * 7.0f;
                const int itemValue = ((base + i) % count + count) % count;
                char buffer[8]{};
                std::snprintf(buffer, sizeof(buffer), "%02d", itemValue);
                const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, buffer);
                const float centerItemY = centerY + (static_cast<float>(i) - frac) * rowHeight;
                const ImVec2 textPos(pos.x + (width - textSize.x) * 0.5f, centerItemY - textSize.y * 0.5f);
                if (tokens.isDark)
                {
                    // 半透明背景上给白字加一层柔和暗影，保证可读性
                    drawList->AddText(font, fontSize, ImVec2(textPos.x + 1.0f, textPos.y + 1.0f),
                                      GuiBase::WithAlpha(GuiBase::GuiColor(0.0f, 0.0f, 0.0f, 1.0f), alpha * 0.45f).ToImU32(),
                                      buffer);
                }
                drawList->AddText(font, fontSize, textPos, GuiBase::WithAlpha(tokens.text, alpha).ToImU32(), buffer);
            }
        }

        drawList->PopClipRect();
        ImGui::PopID();
        // 拖拽过程中只更新数值，松手或滚轮/点击时才触发持久化
        return deactivated || (isChanged && !active);
    }

    // 重复方式：四枚等宽胶囊，宽度严格适配内容区
    void DrawRepeatChips(const GuiBase::GuiThemeTokens& tokens, Alarm& alarm, float contentWidth, bool& changed)
    {
        ImFont* font = ImGui::GetFont();
        if (font == nullptr)
            return;

        static const char* labels[] = { "仅一次", "每天", "工作日", "自定义" };
        const float gap = 4.0f;
        const float chipWidth = (contentWidth - gap * 3.0f) / 4.0f;
        const float chipHeight = 26.0f;
        const float fontSize = 12.0f;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (int i = 0; i < 4; ++i)
        {
            ImGui::PushID(i);
            const ImVec2 chipPos = ImGui::GetCursorScreenPos();
            GuiBase::GuiMouseAreaOptions options;
            options.cursor = ImGuiMouseCursor_Hand;
            if (GuiBase::GuiMouseArea("##repeat_chip", ImVec2(chipWidth, chipHeight), options))
            {
                alarm.repeatMode = i;
                changed = true;
            }
            const bool hovered = ImGui::IsItemHovered();
            const bool selected = alarm.repeatMode == i;

            const GuiBase::GuiColor background = selected
                                                     ? tokens.primary
                                                     : (hovered ? GuiBase::WithAlpha(tokens.surfaceActive, 0.75f)
                                                                : GuiBase::WithAlpha(tokens.surfaceHover, 0.5f));
            drawList->AddRectFilled(chipPos, ImVec2(chipPos.x + chipWidth, chipPos.y + chipHeight),
                                    background.ToImU32(), chipHeight * 0.5f);

            const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, labels[i]);
            const GuiBase::GuiColor textColor = selected
                                                    ? GuiBase::GuiColor(0.96f, 0.98f, 1.0f, 1.0f)
                                                    : GuiBase::WithAlpha(tokens.text, 0.7f);
            drawList->AddText(font, fontSize,
                              ImVec2(chipPos.x + (chipWidth - textSize.x) * 0.5f,
                                     chipPos.y + (chipHeight - textSize.y) * 0.5f),
                              textColor.ToImU32(), labels[i]);

            ImGui::PopID();
            if (i < 3)
                ImGui::SameLine(0.0f, gap);
        }
    }

    // 自定义星期：紧凑圆形多选
    void DrawWeekdayChips(const GuiBase::GuiThemeTokens& tokens, Alarm& alarm, float contentWidth, bool& changed)
    {
        ImFont* font = ImGui::GetFont();
        if (font == nullptr)
            return;

        static const char* labels[] = { "日", "一", "二", "三", "四", "五", "六" };
        const float gap = 4.0f;
        const float chipSize = std::min(30.0f, (contentWidth - gap * 6.0f) / 7.0f);
        const float fontSize = 12.0f;
        ImDrawList* drawList = ImGui::GetWindowDrawList();

        for (int day = 0; day < 7; ++day)
        {
            ImGui::PushID(day + 100);
            const ImVec2 chipPos = ImGui::GetCursorScreenPos();
            GuiBase::GuiMouseAreaOptions options;
            options.cursor = ImGuiMouseCursor_Hand;
            if (GuiBase::GuiMouseArea("##weekday_chip", ImVec2(chipSize, chipSize), options))
            {
                if (alarm.weekdays & WeekdayBit(day))
                    alarm.weekdays &= ~WeekdayBit(day);
                else
                    alarm.weekdays |= WeekdayBit(day);
                changed = true;
            }
            const bool hovered = ImGui::IsItemHovered();
            const bool selected = (alarm.weekdays & WeekdayBit(day)) != 0;

            const GuiBase::GuiColor background = selected
                                                     ? GuiBase::WithAlpha(tokens.primary, 0.9f)
                                                     : (hovered ? GuiBase::WithAlpha(tokens.surfaceActive, 0.8f)
                                                                : GuiBase::WithAlpha(tokens.surfaceHover, 0.5f));
            drawList->AddCircleFilled(ImVec2(chipPos.x + chipSize * 0.5f, chipPos.y + chipSize * 0.5f),
                                      chipSize * 0.5f, background.ToImU32(), 24);

            const ImVec2 textSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, labels[day]);
            const GuiBase::GuiColor textColor = selected
                                                    ? GuiBase::GuiColor(0.96f, 0.98f, 1.0f, 1.0f)
                                                    : GuiBase::WithAlpha(tokens.text, 0.7f);
            drawList->AddText(font, fontSize,
                              ImVec2(chipPos.x + (chipSize - textSize.x) * 0.5f,
                                     chipPos.y + (chipSize - textSize.y) * 0.5f),
                              textColor.ToImU32(), labels[day]);

            ImGui::PopID();
            if (day < 6)
                ImGui::SameLine(0.0f, gap);
        }
    }

    // 响铃 / 贪睡提示条
    void DrawReminder(const GuiBase::GuiThemeTokens& tokens)
    {
        const float width = ImGui::GetContentRegionAvail().x;
        GuiBase::GuiCardOptions options;
        options.padding = tokens.spacing.compact;
        options.radius = tokens.radius.control;
        options.color = GuiBase::WithAlpha(tokens.primary, 0.16f);
        options.shadow = false;
        options.borderWidth = 0.0f;
        if (GuiBase::BeginGuiCard("##reminder", ImVec2(width, 44.0f), options))
        {
            const ImVec2 content = ImGui::GetCursorScreenPos();
            const float contentW = ImGui::GetContentRegionAvail().x;

            if (m_ringing)
            {
                GuiBase::GuiText("##ringing_title", "闹钟正在响铃", tokens.typography.label, tokens.text);
                ImGui::SetCursorScreenPos(ImVec2(content.x + contentW - 112.0f, content.y));
                if (GuiBase::GuiButtonEx("贪睡##snooze", ImVec2(52.0f, 26.0f)))
                    m_snoozeRequested = true;
                ImGui::SameLine(0.0f, tokens.spacing.small);
                if (GuiBase::GuiButtonEx("停止##stop", ImVec2(52.0f, 26.0f)))
                    m_stopRequested = true;
            }
            else
            {
                const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                    m_snoozeUntil - std::chrono::steady_clock::now()).count();
                char text[64]{};
                std::snprintf(text, sizeof(text), "贪睡中 · %lld 秒", static_cast<long long>(std::max<int64_t>(0, seconds)));
                GuiBase::GuiText("##snooze_title", text, tokens.typography.label, tokens.text);
                ImGui::SetCursorScreenPos(ImVec2(content.x + contentW - 52.0f, content.y));
                if (GuiBase::GuiButtonEx("取消##cancel", ImVec2(52.0f, 26.0f)))
                    m_stopRequested = true;
            }
        }
        GuiBase::EndGuiCard();
        ImGui::Dummy(ImVec2(0.0f, tokens.spacing.small));
    }

    // 列表行：上午 / 时间 / 重复说明
    void DrawClockBlock(const GuiBase::GuiThemeTokens& tokens, const Alarm& alarm,
                        float left, float centerY, float maxWidth, float fontSize)
    {
        ImFont* font = ImGui::GetFont();
        if (font == nullptr)
            return;

        ImDrawList* drawList = ImGui::GetWindowDrawList();
        const bool enabled = alarm.enabled;
        const GuiBase::GuiColor timeColor = enabled
                                                ? (m_accentColor ? tokens.primary : tokens.text)
                                                : GuiBase::WithAlpha(tokens.text, 0.4f);
        const GuiBase::GuiColor subColor = GuiBase::WithAlpha(tokens.text, enabled ? 0.55f : 0.28f);

        const std::string period = PeriodText(alarm.hour, m_format24Hour);
        const std::string clock = ClockText(alarm.hour, alarm.minute, m_format24Hour);
        const std::string repeat = ElideText(font, 12.0f, RepeatDescription(alarm), maxWidth);

        const ImVec2 clockSize = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, clock.c_str());
        const ImVec2 periodSize = font->CalcTextSizeA(13.0f, FLT_MAX, 0.0f, period.c_str());
        const ImVec2 repeatSize = font->CalcTextSizeA(12.0f, FLT_MAX, 0.0f, repeat.c_str());

        const float gapY = 3.0f;
        const float blockHeight = clockSize.y + gapY + repeatSize.y;
        const float top = centerY - blockHeight * 0.5f;
        const float periodWidth = period.empty() ? 0.0f : periodSize.x + 6.0f;

        if (!period.empty())
        {
            drawList->AddText(font, 13.0f, ImVec2(left, top + clockSize.y - periodSize.y - 2.0f),
                              subColor.ToImU32(), period.c_str());
        }
        drawList->AddText(font, fontSize, ImVec2(left + periodWidth, top),
                          timeColor.ToImU32(), clock.c_str());
        drawList->AddText(font, 12.0f, ImVec2(left, top + clockSize.y + gapY),
                          subColor.ToImU32(), repeat.c_str());
    }

    // =========================================================================
    // 时间与文案
    // =========================================================================
    static int TodayKey(const std::tm& time)
    {
        return (time.tm_year + 1900) * 10000 + (time.tm_mon + 1) * 100 + time.tm_mday;
    }

    static int WeekdayBit(int weekday)
    {
        return 1 << weekday;
    }

    bool MatchesToday(const Alarm& alarm, const std::tm& localTime) const
    {
        switch (alarm.repeatMode)
        {
        case 0: return true;
        case 1: return true;
        case 2: return localTime.tm_wday >= 1 && localTime.tm_wday <= 5;
        case 3: return (alarm.weekdays & WeekdayBit(localTime.tm_wday)) != 0;
        default: return false;
        }
    }

    static std::string ClockText(int hour, int minute, bool format24Hour)
    {
        char buffer[16]{};
        if (format24Hour)
            std::snprintf(buffer, sizeof(buffer), "%02d:%02d", hour, minute);
        else
            std::snprintf(buffer, sizeof(buffer), "%d:%02d", hour % 12 == 0 ? 12 : hour % 12, minute);
        return buffer;
    }

    static std::string PeriodText(int hour, bool format24Hour)
    {
        if (format24Hour)
            return std::string();
        return hour < 12 ? "上午" : "下午";
    }

    // UTF-8 安全截断：超宽时去掉尾部字符并补省略号
    static std::string ElideText(ImFont* font, float fontSize, const std::string& text, float maxWidth)
    {
        if (font == nullptr || maxWidth <= 0.0f)
            return text;
        if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text.c_str()).x <= maxWidth)
            return text;

        std::string result = text;
        while (!result.empty())
        {
            size_t end = result.size();
            while (end > 0 && (static_cast<unsigned char>(result[end - 1]) & 0xC0) == 0x80)
                --end;
            if (end > 0)
                --end;
            result.erase(end);
            if (font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, (result + "…").c_str()).x <= maxWidth)
                return result + "…";
        }
        return "…";
    }

    static std::string RepeatDescription(const Alarm& alarm)
    {
        switch (alarm.repeatMode)
        {
        case 0: return "仅一次";
        case 1: return "每天";
        case 2: return "工作日";
        case 3:
        {
            static const char* dayNames[] = { "周日", "周一", "周二", "周三", "周四", "周五", "周六" };
            std::string result;
            for (int day = 0; day < 7; ++day)
            {
                if ((alarm.weekdays & WeekdayBit(day)) == 0) continue;
                if (!result.empty()) result += "、";
                result += dayNames[day];
            }
            return result.empty() ? "请选择日期" : result;
        }
        default: return "每天";
        }
    }

    Alarm* FindAlarm(int id)
    {
        if (id == 0)
            return nullptr;
        for (Alarm& alarm : m_alarms)
        {
            if (alarm.id == id)
                return &alarm;
        }
        return nullptr;
    }

    // =========================================================================
    // 调度与铃声
    // =========================================================================
    void SchedulerLoop()
    {
        while (!m_stopScheduler)
        {
            bool persist = false;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_stopRequested)
                {
                    m_ringing = false;
                    m_snoozed = false;
                    m_ringingIds.clear();
                    m_snoozedIds.clear();
                    m_stopRequested = false;
                    StopSoundLocked();
                }
                if (m_snoozeRequested && m_ringing)
                {
                    m_snoozedIds = m_ringingIds;
                    m_ringingIds.clear();
                    m_ringing = false;
                    m_snoozed = true;
                    m_snoozeUntil = std::chrono::steady_clock::now() + std::chrono::minutes(5);
                    m_snoozeRequested = false;
                    StopSoundLocked();
                }

                const auto steadyNow = std::chrono::steady_clock::now();
                if (m_snoozed && steadyNow >= m_snoozeUntil)
                {
                    m_ringingIds = std::move(m_snoozedIds);
                    m_snoozedIds.clear();
                    m_snoozed = false;
                    m_ringing = !m_ringingIds.empty();
                    if (m_ringing)
                        StartSoundLocked();
                }

                const auto now = std::time(nullptr);
                std::tm localTime{};
                localtime_s(&localTime, &now);
                const int today = TodayKey(localTime);
                bool due = false;
                for (Alarm& alarm : m_alarms)
                {
                    if (!alarm.enabled || alarm.lastTriggeredDay == today ||
                        alarm.hour != localTime.tm_hour || alarm.minute != localTime.tm_min ||
                        !MatchesToday(alarm, localTime))
                        continue;

                    alarm.lastTriggeredDay = today;
                    if (alarm.repeatMode == 0)
                        alarm.enabled = false;
                    if (std::find(m_ringingIds.begin(), m_ringingIds.end(), alarm.id) == m_ringingIds.end())
                        m_ringingIds.push_back(alarm.id);
                    m_ringing = true;
                    m_snoozed = false;
                    m_snoozedIds.clear();
                    due = true;
                }
                if (due)
                {
                    SaveAlarmsLocked();
                    persist = true;
                    StartSoundLocked();
                }
            }
            if (persist)
                PersistConfig();
            std::this_thread::sleep_for(std::chrono::milliseconds(200));
        }
        std::lock_guard<std::mutex> lock(m_mutex);
        StopSoundLocked();
    }

    void StartSoundLocked()
    {
        if (m_soundActive)
            return;
        if (m_soundThread.joinable())
            m_soundThread.join();
        m_soundStop = false;
        m_soundActive = true;
        const int soundMode = m_soundMode;
        const std::string soundFile = m_soundFile;
        m_soundThread = std::thread([this, soundMode, soundFile]()
        {
            if (soundMode == 1 && !soundFile.empty())
            {
                const int length = MultiByteToWideChar(CP_UTF8, 0, soundFile.c_str(), -1, nullptr, 0);
                std::wstring widePath(length > 0 ? static_cast<size_t>(length) : 0, L'\0');
                if (length > 0)
                {
                    MultiByteToWideChar(CP_UTF8, 0, soundFile.c_str(), -1, widePath.data(), length);
                    if (PlaySoundW(widePath.c_str(), nullptr, SND_FILENAME | SND_ASYNC | SND_LOOP))
                    {
                        while (!m_soundStop)
                            Sleep(100);
                        PlaySoundW(nullptr, nullptr, SND_PURGE);
                        return;
                    }
                }
            }
            while (!m_soundStop)
            {
                Beep(880, 120);
                if (m_soundStop) break;
                Sleep(100);
                if (m_soundStop) break;
                Beep(660, 120);
                Sleep(250);
            }
        });
    }

    void StopSoundLocked()
    {
        m_soundStop = true;
        if (m_soundThread.joinable())
            m_soundThread.join();
        m_soundActive = false;
    }

    void PersistConfig()
    {
        std::lock_guard<std::mutex> persistLock(m_persistMutex);
        AppSettings::SaveConfigNow();
    }

    // =========================================================================
    // 持久化
    // =========================================================================
    void SaveAlarmsLocked()
    {
        picojson::array entries;
        entries.reserve(m_alarms.size());
        for (const Alarm& alarm : m_alarms)
        {
            picojson::object entry;
            entry["id"] = picojson::value(static_cast<double>(alarm.id));
            entry["hour"] = picojson::value(static_cast<double>(alarm.hour));
            entry["minute"] = picojson::value(static_cast<double>(alarm.minute));
            entry["repeat"] = picojson::value(static_cast<double>(alarm.repeatMode));
            entry["weekdays"] = picojson::value(static_cast<double>(alarm.weekdays));
            entry["lastTriggeredDay"] = picojson::value(static_cast<double>(alarm.lastTriggeredDay));
            entry["enabled"] = picojson::value(alarm.enabled);
            entries.emplace_back(entry);
        }
        config.Set("Alarms", picojson::value(entries).serialize());
        config.Set("Enabled", false);
        config.Set("Hour", 7);
        config.Set("Minute", 0);
    }

    bool DeserializeAlarmsLocked(const std::string& json)
    {
        picojson::value root;
        if (!picojson::parse(root, json).empty() || !root.is<picojson::array>())
            return false;

        m_alarms.clear();
        m_nextId = 1;
        for (const picojson::value& entry : root.get<picojson::array>())
        {
            if (!entry.is<picojson::object>()) continue;
            Alarm alarm;
            if (entry.contains("id") && entry.get("id").is<double>())
                alarm.id = static_cast<int>(entry.get("id").get<double>());
            if (entry.contains("hour") && entry.get("hour").is<double>())
                alarm.hour = static_cast<int>(entry.get("hour").get<double>());
            if (entry.contains("minute") && entry.get("minute").is<double>())
                alarm.minute = static_cast<int>(entry.get("minute").get<double>());
            if (entry.contains("repeat") && entry.get("repeat").is<double>())
                alarm.repeatMode = static_cast<int>(entry.get("repeat").get<double>());
            if (entry.contains("weekdays") && entry.get("weekdays").is<double>())
                alarm.weekdays = static_cast<int>(entry.get("weekdays").get<double>());
            if (entry.contains("lastTriggeredDay") && entry.get("lastTriggeredDay").is<double>())
                alarm.lastTriggeredDay = static_cast<int>(entry.get("lastTriggeredDay").get<double>());
            if (entry.contains("enabled") && entry.get("enabled").is<bool>())
                alarm.enabled = entry.get("enabled").get<bool>();
            alarm.id = alarm.id > 0 ? alarm.id : m_nextId;
            alarm.hour = std::clamp(alarm.hour, 0, 23);
            alarm.minute = std::clamp(alarm.minute, 0, 59);
            alarm.repeatMode = std::clamp(alarm.repeatMode, 0, 3);
            alarm.weekdays &= 0x7f;
            m_nextId = std::max(m_nextId, alarm.id + 1);
            m_alarms.push_back(alarm);
        }
        return true;
    }

    // =========================================================================
    // 尺寸与状态
    // =========================================================================
    static constexpr float kWindowWidth = 300.0f;
    static constexpr float kWindowHeight = 350.0f;
    static constexpr float kPadding = 12.0f;

    bool m_format24Hour = false;
    bool m_accentColor = false;
    int m_fontSize = 32;
    int m_soundMode = 0;
    std::string m_soundFile;
    std::vector<Alarm> m_alarms;
    int m_nextId = 1;
    int m_editingId = 0;
    bool m_ringing = false;
    bool m_snoozed = false;
    bool m_stopRequested = false;
    bool m_snoozeRequested = false;
    bool m_soundActive = false;
    std::vector<int> m_ringingIds;
    std::vector<int> m_snoozedIds;
    std::chrono::steady_clock::time_point m_snoozeUntil{};
    std::atomic<bool> m_stopScheduler{ false };
    std::atomic<bool> m_soundStop{ true };
    std::mutex m_mutex;
    std::mutex m_persistMutex;
    std::thread m_scheduler;
    std::thread m_soundThread;
};
