#include "stdafx.h"
#include "ExamplePlugin.h"
#include <experimental/filesystem>
#include <shlwapi.h>
#include <chrono>
#include <iomanip>
#include <sstream>
#include <string>
#include <future>

#pragma comment(lib, "shlwapi.lib")
namespace fs = std::experimental::filesystem;

// MMDの内部関数や変数のアドレス
namespace MMDAddress {
    // ユーザーのデバッグにより特定された、ファイル保存ダイアログを呼び出す直前の大元のアドレス
    auto SavePmmFile = (void(__cdecl*)(const wchar_t*))((uintptr_t)GetModuleHandleW(nullptr) + 0x4E15C);
}

// --- グローバルなプラグインインスタンス管理 ---
static CPlugin* g_pPlugin = nullptr;
static LONG_PTR g_pOriginWndProc = NULL;

// メニュークリックなどを処理するための新しいウィンドウプロシージャ
static LRESULT CALLBACK pluginWndProc(HWND hWnd, UINT uMsg, WPARAM wParam, LPARAM lParam) {
    if (g_pPlugin) {
        if (uMsg == WM_COMMAND) {
            if (LOWORD(wParam) == g_pPlugin->getBackupMenuId()) {
                g_pPlugin->triggerSave();
                return 0;
            }
            if (LOWORD(wParam) == g_pPlugin->getAboutMenuId()) {
                MessageBoxW(getHWND(), L"自動バックアップ プラグイン (最終テスト版)", L"情報", MB_OK);
                return 0;
            }
        }
    }
    return CallWindowProc((WNDPROC)g_pOriginWndProc, hWnd, uMsg, wParam, lParam);
}


void CreateInstance(HMODULE hModule) {
    if (g_pPlugin == nullptr) {
        g_pPlugin = new CPlugin(hModule);
    }
}
void DeleteInstance() {
    if (g_pPlugin) {
        delete g_pPlugin;
        g_pPlugin = nullptr;
    }
}
// ---------------------------------------------

CPlugin::CPlugin(HMODULE hModule) : m_hModule(hModule), m_isThreadRunning(false) {}
CPlugin::~CPlugin() {}

void CPlugin::start() {
    createMenu();
    HWND hWnd = getHWND();
    g_pOriginWndProc = GetWindowLongPtr(hWnd, GWLP_WNDPROC);
    SetWindowLongPtr(hWnd, GWLP_WNDPROC, (LONG_PTR)pluginWndProc);
    m_isThreadRunning = true;
    m_thread = std::thread(&CPlugin::backupWorker, this);
}

void CPlugin::stop() {
    if (g_pOriginWndProc) {
        SetWindowLongPtr(getHWND(), GWLP_WNDPROC, g_pOriginWndProc);
        g_pOriginWndProc = NULL;
    }
    m_isThreadRunning = false;
    if (m_thread.joinable()) {
        m_thread.join();
    }
}

void CPlugin::createMenu() {
    HMENU menu = GetMenu(getHWND());
    HMENU newMenu = CreatePopupMenu();
    m_nBackupNowMenuId = createWM_APP_ID();
    m_nAboutMenuId = createWM_APP_ID();

    AppendMenuW(newMenu, MF_STRING, m_nBackupNowMenuId, L"今すぐバックアップ");
    AppendMenuW(newMenu, MF_SEPARATOR, 0, NULL);
    AppendMenuW(newMenu, MF_STRING, m_nAboutMenuId, L"このプラグインについて");

    InsertMenuW(menu, GetMenuItemCount(menu) - 1, MF_POPUP | MF_BYPOSITION, (UINT_PTR)newMenu, L"自動バックアップ");
    DrawMenuBar(getHWND());
}

UINT CPlugin::getBackupMenuId() const { return m_nBackupNowMenuId; }
UINT CPlugin::getAboutMenuId() const { return m_nAboutMenuId; }

void CPlugin::triggerSave() {
    wchar_t windowTitle[MAX_PATH];
    GetWindowTextW(getHWND(), windowTitle, MAX_PATH);

    std::wstring titleStr(windowTitle);
    size_t startPos = titleStr.find(L'[');
    size_t endPos = titleStr.find(L']');

    if (startPos == std::wstring::npos || endPos == std::wstring::npos || startPos >= endPos) {
        MessageBoxW(getHWND(), L"PMMファイルが一度も保存されていません。\n名前を付けて保存してから再度お試しください。", L"バックアップ失敗", MB_OK | MB_ICONWARNING);
        return;
    }

    std::wstring pmmPathStr = titleStr.substr(startPos + 1, endPos - startPos - 1);
    fs::path currentPmmPath(pmmPathStr);

    wchar_t dllPath[MAX_PATH];
    GetModuleFileNameW(m_hModule, dllPath, MAX_PATH);
    PathRemoveFileSpecW(dllPath);
    fs::path backupDir = fs::path(dllPath) / "Backup";

    try {
        if (!fs::exists(backupDir)) {
            fs::create_directories(backupDir);
        }

        auto now = std::chrono::system_clock::now();
        time_t now_c = std::chrono::system_clock::to_time_t(now);
        tm now_tm;
        localtime_s(&now_tm, &now_c);
        std::wstringstream ss;
        ss << currentPmmPath.stem().wstring()
            << L"_"
            << std::put_time(&now_tm, L"%Y%m%d_%H%M%S")
            << L".pmm";

        fs::path backupPath = backupDir / ss.str();

        // MMD本体の保存機能を呼び出す
        MMDAddress::SavePmmFile(backupPath.c_str());

        // 念のため、完了メッセージは少し遅れて出す
        std::this_thread::sleep_for(std::chrono::milliseconds(100));

        MessageBoxW(NULL, (L"バックアップを作成しました:\n" + backupPath.wstring()).c_str(), L"バックアップ成功", MB_OK | MB_ICONINFORMATION);

    }
    catch (const fs::filesystem_error& e) {
        MessageBoxA(getHWND(), e.what(), "バックアップエラー", MB_OK | MB_ICONERROR);
    }
}

void CPlugin::backupWorker() {
    while (m_isThreadRunning) {
        std::this_thread::sleep_for(std::chrono::minutes(5));
        if (!m_isThreadRunning) break;

        if (GetForegroundWindow() == getHWND()) {
            triggerSave();
        }
    }
}

// --- プラグインのエクスポート ---
MMD_PLUGIN_API int version() {
    return 3;
}
MMD_PLUGIN_API MMDPluginDLL3* create3(IDirect3DDevice9*) {
    return g_pPlugin;
}
MMD_PLUGIN_API void destroy3(MMDPluginDLL3*) {}