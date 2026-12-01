// ============================================================================
// Mod entry points
//
// The mod loads into explorer.exe (File Explorer, taskbar, window frames) and
// StartMenuExperienceHost.exe (Start menu) and SearchHost.exe (Search). Each
// process runs only its parts.
// ============================================================================

enum class Process { Explorer, StartMenu, Search, Shell };
Process g_process = Process::Explorer;
bool g_trayEnabled;

Process DetectProcess() {
    WCHAR path[MAX_PATH];
    DWORD n = GetModuleFileName(nullptr, path, ARRAYSIZE(path));
    PCWSTR name = (n && n < ARRAYSIZE(path)) ? wcsrchr(path, L'\\') : nullptr;
    if (name && _wcsicmp(name + 1, L"StartMenuExperienceHost.exe") == 0) {
        return Process::StartMenu;
    }
    if (name && _wcsicmp(name + 1, L"SearchHost.exe") == 0) {
        return Process::Search;
    }
    // Quick Settings, the notification centre/calendar and toasts.
    if (name && (_wcsicmp(name + 1, L"ShellExperienceHost.exe") == 0 || _wcsicmp(name + 1, L"ShellHost.exe") == 0)) {
        return Process::Shell;
    }
    return Process::Explorer;
}

BOOL Wh_ModInit() {
    g_process = DetectProcess();

    if (g_process == Process::Search) {
        bool noBorder = Wh_GetIntSetting(L"noSearchBorder");
        tbui::g_isSearchProcess = true;
        tbui::g_hideTopLine = noBorder;
        tbui::g_noFlyoutBorders = noBorder;
        exui::g_enabled = false;
        exui::g_noMenuBorder = false;
        xamlglue::Init();
        return TRUE;
    }

    if (g_process == Process::Shell) {
        bool noBorder = Wh_GetIntSetting(L"noTaskbarFlyoutBorders");
        tbui::g_isShellProcess = true;
        tbui::g_hideTopLine = false;
        tbui::g_noFlyoutBorders = noBorder;
        exui::g_enabled = false;
        exui::g_noMenuBorder = false;
        xamlglue::Init();
        return TRUE;
    }

    if (g_process == Process::StartMenu) {
        bool noBorder = Wh_GetIntSetting(L"noStartMenuBorder");
        tbui::g_isStartMenuProcess = true;
        tbui::g_hideTopLine = noBorder;
        tbui::g_noFlyoutBorders = noBorder;
        tbui::g_evenStartBackground = Wh_GetIntSetting(L"evenStartMenuBackground");
        exui::g_enabled = false;
        exui::g_noMenuBorder = false;
        xamlglue::Init();
        return TRUE;
    }

    xamlglue::g_explorerProcess = true;
    dimchrome::LoadSettings();
    exui::g_enabled = Wh_GetIntSetting(L"styleExplorerHeader");
    exui::g_noMenuBorder = Wh_GetIntSetting(L"noContextMenuBorder");
    tbui::g_hideTopLine = Wh_GetIntSetting(L"hideTaskbarTopLine");
    tbui::g_noFlyoutBorders = Wh_GetIntSetting(L"noTaskbarFlyoutBorders");
    g_trayEnabled = Wh_GetIntSetting(L"trayLayout");

    dimchrome::Init();
    xamlglue::Init();

    // A failure here (e.g. symbols not found after a Windows update) only
    // disables the tray layout: tray::Init queues no hooks unless it succeeds.
    if (g_trayEnabled && !tray::Init()) {
        Wh_Log(L"Tray layout unavailable");
        g_trayEnabled = false;
    }
    return TRUE;
}

void Wh_ModAfterInit() {
    tbui::AfterInit();
    if (g_process != Process::Explorer) {
        return;
    }
    exui::AfterInit();
    dimchrome::AfterInit();
    if (g_trayEnabled) {
        tray::AfterInit();
    }
}

void Wh_ModBeforeUninit() {
    if (g_process == Process::Explorer && tray::g_hooksQueued) {
        tray::BeforeUninit();
    }
}

void Wh_ModUninit() {
    tbui::Uninit();
    if (g_process != Process::Explorer) {
        return;
    }
    dimchrome::Uninit();
    exui::Uninit();
}

// Settings changes reload the mod: every part starts clean.
BOOL Wh_ModSettingsChanged(BOOL* bReload) {
    *bReload = TRUE;
    return TRUE;
}
