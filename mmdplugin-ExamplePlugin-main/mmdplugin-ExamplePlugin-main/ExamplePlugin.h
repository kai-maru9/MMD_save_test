#pragma once
#include "stdafx.h"
#include <thread>
#include <atomic>

// MMDPlugin.h が提供する mmp 名前空間を利用する
using namespace mmp;

class CPlugin : public MMDPluginDLL3 {
public:
    CPlugin(HMODULE hModule);
    ~CPlugin();

    const char* getPluginTitle() const override { return "AutoBackup Plugin"; }
    void start() override;
    void stop() override;

    // クラス外の関数から呼び出すため public 領域に移動
    void triggerSave();
    UINT getBackupMenuId() const;
    UINT getAboutMenuId() const;

private:
    void createMenu();

    HMODULE m_hModule; // プラグイン自身の情報
    UINT m_nBackupNowMenuId;
    UINT m_nAboutMenuId;

    // バックグラウンド処理用
    std::thread m_thread;
    std::atomic<bool> m_isThreadRunning;
    void backupWorker();
};