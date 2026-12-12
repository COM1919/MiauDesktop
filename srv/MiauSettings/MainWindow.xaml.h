#pragma once
#include "pch.h"
#include "MainWindow.g.h"
#include "SettingsClient.h"

namespace winrt::MiauSettings::implementation
{
    struct MainWindow : MainWindowT<MainWindow>
    {
        MainWindow();
        ~MainWindow();

    private:
        // ---- 事件 ----
        void OnNavSelectionChanged(
            winrt::Microsoft::UI::Xaml::Controls::NavigationView const& sender,
            winrt::Microsoft::UI::Xaml::Controls::NavigationViewSelectionChangedEventArgs const& args);

        // ---- 数据 ----
        // 连接/同步：断开期间累积的修改会在恢复连接后统一推送给主程序
        void SyncNow();
        void QueueCommand(const Miau::Settings::Command& command);
        void ApplyCommandToState(const Miau::Settings::Command& command);
        void SendCommand(const Miau::Settings::Command& command);
        void RebuildContent();
        void BuildComponentsPage();
        void BuildGlobalPage();
        void BuildLayoutPage();
        void BuildAboutPage();

        // ---- 控件构造辅助 ----
        void AddPageHeader(winrt::hstring const& title, winrt::hstring const& subtitle);
        void AddGroupHeader(std::string const& group);
        winrt::Microsoft::UI::Xaml::Controls::Border CreateSettingRow(
            Miau::Settings::SettingItem const& item,
            std::string const& componentName);
        winrt::Windows::Foundation::IAsyncAction PickAudioFile(
            Miau::Settings::SettingItem item,
            std::string componentName);

        // 监听"再次启动设置程序"事件（已运行实例被唤起）
        void StartShowEventWatcher();

        std::unique_ptr<SettingsClient> m_client;
        Miau::Settings::AppState m_state;
        std::vector<Miau::Settings::Command> m_pendingCommands;
        winrt::Microsoft::UI::Dispatching::DispatcherQueueTimer m_syncTimer{ nullptr };
        std::wstring m_currentTag{ L"components" };

        HANDLE m_showEvent = nullptr;
        std::atomic<bool> m_showWatcherStop{ false };
        std::thread m_showWatcher;
    };
}

namespace winrt::MiauSettings::factory_implementation
{
    struct MainWindow : MainWindowT<MainWindow, implementation::MainWindow>
    {
    };
}
