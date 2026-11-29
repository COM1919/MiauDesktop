#pragma once
#include "../Framework.h"
#include "../Component.h"
#include "../GuiBase/GuiBase.h"
#include "../AppSettings/AppSettings.h"

#include <atomic>
#include <ctime>
#include <mutex>

#pragma comment(lib, "winmm.lib")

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
        SetWindowSize(ImVec2(460.0f, 580.0f));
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

    void ComponentRender() override
    {
        std::unique_lock<std::mutex> lock(m_mutex);
        const GuiBase::GuiThemeTokens tokens = GuiBase::Theme::Dark();
        bool changed = false;
        int deleteId = 0;
        const float width = ImGui::GetContentRegionAvail().x;

        ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(tokens.spacing.content, tokens.spacing.content));
        DrawHeader(tokens, width, changed);

        if (m_ringing || m_snoozed)
            DrawReminderCard(tokens, width);

        const float listHeight = ImGui::GetContentRegionAvail().y;
        if (ImGui::BeginChild("##alarm_list", ImVec2(0.0f, listHeight), ImGuiChildFlags_None))
        {
            if (m_alarms.empty())
                DrawEmptyState(tokens, width);
            else
            {
                for (Alarm& alarm : m_alarms)
                {
                    DrawAlarmCard(tokens, alarm, width, changed, deleteId);
                    ImGui::Dummy(ImVec2(0.0f, tokens.spacing.compact));
                }
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleVar();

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

    void DrawHeader(const GuiBase::GuiThemeTokens& tokens, float width, bool& changed)
    {
        GuiBase::GuiCardOptions options;
        options.padding = tokens.spacing.section;
        options.radius = tokens.radius.card;
        options.shadow = false;
        if (GuiBase::BeginGuiCard("##alarm_header", ImVec2(width, 76.0f), options))
        {
            GuiBase::GuiText("##alarm_title", "闹钟", tokens.typography.title, tokens.text);
            ImGui::SameLine();
            GuiBase::GuiText("##alarm_count", std::to_string(m_alarms.size()).append(" 个").c_str(),
                             tokens.typography.caption, GuiBase::WithAlpha(tokens.text, 0.55f));
            ImGui::SameLine(ImGui::GetContentRegionMax().x - 116.0f);
            if (GuiBase::GuiButtonEx("添加闹钟##add_alarm", ImVec2(100.0f, tokens.control.menuItem), ICON_FA_PLUS))
            {
                Alarm alarm;
                alarm.id = m_nextId++;
                alarm.enabled = false;
                alarm.repeatMode = 0;
                m_alarms.push_back(alarm);
                m_editingId = alarm.id;
                changed = true;
            }
        }
        GuiBase::EndGuiCard();
    }

    void DrawEmptyState(const GuiBase::GuiThemeTokens& tokens, float width)
    {
        GuiBase::GuiCardOptions options;
        options.padding = tokens.spacing.panel;
        options.radius = tokens.radius.card;
        options.shadow = false;
        if (GuiBase::BeginGuiCard("##alarm_empty", ImVec2(width, 170.0f), options))
        {
            GuiBase::GuiText("##alarm_empty_icon", ICON_FA_CLOCK, 30.0f,
                             GuiBase::WithAlpha(tokens.primary, 0.82f), GuiBase::GuiTextAlign::Center, width - 40.0f);
            GuiBase::GuiText("##alarm_empty_title", "还没有闹钟", tokens.typography.cardTitle, tokens.text,
                             GuiBase::GuiTextAlign::Center, width - 40.0f);
            GuiBase::GuiText("##alarm_empty_hint", "添加一个闹钟，时间和重复计划都可以随时调整.",
                             tokens.typography.caption, GuiBase::WithAlpha(tokens.text, 0.58f),
                             GuiBase::GuiTextAlign::Center, width - 40.0f);
        }
        GuiBase::EndGuiCard();
    }

    void DrawReminderCard(const GuiBase::GuiThemeTokens& tokens, float width)
    {
        GuiBase::GuiCardOptions options;
        options.padding = tokens.spacing.content;
        options.radius = tokens.radius.card;
        options.color = GuiBase::WithAlpha(tokens.primary, 0.18f);
        options.shadow = false;
        if (GuiBase::BeginGuiCard("##alarm_reminder", ImVec2(width, 68.0f), options))
        {
            GuiBase::GuiText("##ringing_title", m_ringing ? "闹钟正在响铃" : "贪睡中 · 5 分钟后再次提醒",
                             tokens.typography.body, tokens.text);
            ImGui::SameLine();
            if (m_ringing)
            {
                if (GuiBase::GuiButtonEx("贪睡##snooze", ImVec2(70.0f, tokens.control.menuItem)))
                    m_snoozeRequested = true;
                ImGui::SameLine();
                if (GuiBase::GuiButtonEx("停止##stop_alarm", ImVec2(70.0f, tokens.control.menuItem), ICON_FA_XMARK))
                    m_stopRequested = true;
            }
            else if (m_snoozed)
            {
                const auto seconds = std::chrono::duration_cast<std::chrono::seconds>(
                    m_snoozeUntil - std::chrono::steady_clock::now()).count();
                ImGui::Text("%lld 秒", static_cast<long long>(std::max<int64_t>(0, seconds)));
                ImGui::SameLine();
                if (GuiBase::GuiButtonEx("取消贪睡##cancel_snooze", ImVec2(100.0f, tokens.control.menuItem)))
                    m_stopRequested = true;
            }
        }
        GuiBase::EndGuiCard();
    }

    void DrawAlarmCard(const GuiBase::GuiThemeTokens& tokens, Alarm& alarm, float width,
                       bool& changed, int& deleteId)
    {
        ImGui::PushID(alarm.id);
        const bool editing = m_editingId == alarm.id;
        GuiBase::GuiCardOptions options;
        options.padding = tokens.spacing.section;
        options.radius = tokens.radius.card;
        options.shadow = false;
        if (GuiBase::BeginGuiCard("##alarm_card", ImVec2(width, editing ? 300.0f : 96.0f), options))
        {
            const std::string timeText = FormatTime(alarm.hour, alarm.minute, m_format24Hour);
            GuiBase::GuiText("##alarm_time", timeText.c_str(), static_cast<float>(m_fontSize),
                             alarm.enabled ? (m_accentColor ? tokens.primary : tokens.text)
                                           : GuiBase::WithAlpha(tokens.text, 0.52f));
            ImGui::SameLine();
            if (GuiBase::GuiSwitch("##alarm_enabled", &alarm.enabled))
                changed = true;
            ImGui::SameLine();
            if (GuiBase::GuiButtonEx("##alarm_edit", ImVec2(tokens.control.menuItem, tokens.control.menuItem), ICON_FA_PEN))
                m_editingId = editing ? 0 : alarm.id;
            ImGui::SameLine();
            if (GuiBase::GuiButtonEx("##alarm_delete", ImVec2(tokens.control.menuItem, tokens.control.menuItem), ICON_FA_TRASH))
                deleteId = alarm.id;

            const std::string repeat = RepeatDescription(alarm);
            GuiBase::GuiText("##alarm_repeat", repeat.c_str(), tokens.typography.label,
                             GuiBase::WithAlpha(tokens.text, alarm.enabled ? 0.68f : 0.42f));

            if (editing)
            {
                ImGui::Dummy(ImVec2(0.0f, tokens.spacing.tiny));
                ImGui::Separator();
                GuiBase::GuiText("##edit_time_label", "时间", tokens.typography.caption,
                                 GuiBase::WithAlpha(tokens.text, 0.66f));
                ImGui::SameLine();
                GuiBase::GuiStepperOptions hourOptions;
                hourOptions.minValue = 0;
                hourOptions.maxValue = 23;
                hourOptions.digits = 2;
                if (GuiBase::GuiStepperEx("##edit_hour", &alarm.hour, hourOptions)) changed = true;
                ImGui::SameLine();
                GuiBase::GuiText("##time_colon", ":", tokens.typography.body, tokens.text);
                ImGui::SameLine();
                GuiBase::GuiStepperOptions minuteOptions;
                minuteOptions.minValue = 0;
                minuteOptions.maxValue = 59;
                minuteOptions.digits = 2;
                if (GuiBase::GuiStepperEx("##edit_minute", &alarm.minute, minuteOptions)) changed = true;

                static const char* repeatOptions[] = { "仅一次", "每天", "工作日", "自定义" };
                if (GuiBase::GuiSegmented("##repeat_mode", repeatOptions, 4, &alarm.repeatMode))
                    changed = true;
                if (alarm.repeatMode == 3)
                {
                    static const char* dayNames[] = { "日", "一", "二", "三", "四", "五", "六" };
                    for (int day = 0; day < 7; ++day)
                    {
                        bool selected = (alarm.weekdays & WeekdayBit(day)) != 0;
                        if (GuiBase::GuiCheckbox(dayNames[day], &selected))
                        {
                            if (selected) alarm.weekdays |= WeekdayBit(day);
                            else alarm.weekdays &= ~WeekdayBit(day);
                            changed = true;
                        }
                        if (day < 6) ImGui::SameLine();
                    }
                }
                ImGui::Dummy(ImVec2(0.0f, tokens.spacing.tiny));
                if (GuiBase::GuiButtonEx("完成##finish_edit", ImVec2(88.0f, tokens.control.menuItem), ICON_FA_CHECK))
                    m_editingId = 0;
            }
        }
        GuiBase::EndGuiCard();
        ImGui::PopID();
    }

    static std::string FormatTime(int hour, int minute, bool format24Hour)
    {
        char buffer[32]{};
        if (format24Hour)
            std::snprintf(buffer, sizeof(buffer), "%02d:%02d", hour, minute);
        else
        {
            const int hour12 = hour % 12 == 0 ? 12 : hour % 12;
            std::snprintf(buffer, sizeof(buffer), "%s %d:%02d", hour < 12 ? "上午" : "下午", hour12, minute);
        }
        return buffer;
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
