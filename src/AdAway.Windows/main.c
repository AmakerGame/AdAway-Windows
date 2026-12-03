#include "app.h"
#include "resource.h"
#include <commctrl.h>
#include <shellapi.h>
#include <stdlib.h>

AppState g_app;

/* Headless run used by the scheduled task: check sources, and update the hosts file only if one is outdated. */
static int RunSilentUpdate(void)
{
    Settings *s = &g_app.settings;
    if (s->method != METHOD_HOSTS) return 2;
    ApplyResult check = {0};
    if (!Blocklist_CheckSources(s, &check)) return 3;
    if (!check.outdatedSources || !s->syncOnUpdate) { Settings_Save(s); return 0; }
    RuleSet blocked, allowed, redirected, sourceBlocked, sourceAllowed, sourceRedirected;
    RuleSet_Init(&blocked); RuleSet_Init(&allowed); RuleSet_Init(&redirected);
    RuleSet_Init(&sourceBlocked); RuleSet_Init(&sourceAllowed); RuleSet_Init(&sourceRedirected);
    ApplyResult build = {0};
    int code = 4;
    if (Blocklist_Build(s, &blocked, &allowed, &redirected, &sourceBlocked, &sourceAllowed, &sourceRedirected, &build) &&
        Hosts_Apply(s, &blocked, &allowed, &redirected)) {
        Blocklist_SaveSourceRules(s, &sourceBlocked, &sourceAllowed, &sourceRedirected);
        s->savedBlockedCount = build.blockedCount;
        s->savedAllowedCount = build.allowedCount;
        s->savedRedirectedCount = build.redirectedCount;
        s->configurationDirty = FALSE;
        code = 0;
    }
    Settings_Save(s);
    RuleSet_Free(&blocked); RuleSet_Free(&allowed); RuleSet_Free(&redirected);
    RuleSet_Free(&sourceBlocked); RuleSet_Free(&sourceAllowed); RuleSet_Free(&sourceRedirected);
    return code;
}

static const WORD homeIconResources[HOME_ICON_COUNT] = {
    IDI_UI_BLOCKED, IDI_UI_ALLOWED, IDI_UI_REDIRECTED,
    IDI_UI_BOOKMARK, IDI_UI_SYNC, IDI_UI_DOWNLOAD,
    IDI_UI_LOG, IDI_UI_HELP, IDI_UI_FAVORITE,
    IDI_UI_GITHUB, IDI_UI_SETTINGS, IDI_UI_PLAYLIST_ADD, IDI_UI_MENU, IDI_UI_PAUSE
};

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int show)
{
    (void)previous;
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&controls);
    int argumentCount = 0;
    LPWSTR *arguments = CommandLineToArgvW(GetCommandLineW(), &argumentCount);
    const wchar_t *settingsFolder = NULL;
    BOOL silentUpdate = FALSE;
    for (int i = 1; arguments && i < argumentCount; ++i) {
        if (_wcsicmp(arguments[i], L"--apply") == 0) g_app.runElevatedApply = TRUE;
        else if (_wcsicmp(arguments[i], L"--restore") == 0) g_app.runElevatedRestore = TRUE;
        else if (_wcsicmp(arguments[i], L"--silent-update") == 0) silentUpdate = TRUE;
        else if (_wcsicmp(arguments[i], L"--settings-dir") == 0 && i + 1 < argumentCount) settingsFolder = arguments[++i];
    }
    if (settingsFolder) Settings_LoadFromFolder(&g_app.settings, settingsFolder);
    else Settings_Load(&g_app.settings);
    if (arguments) LocalFree(arguments);
    if (silentUpdate) return RunSilentUpdate();
    g_app.blockedCount = g_app.settings.savedBlockedCount;
    g_app.allowedCount = g_app.settings.savedAllowedCount;
    g_app.redirectedCount = g_app.settings.savedRedirectedCount;
    g_app.configurationDirty = g_app.settings.configurationDirty;
    g_app.includeSourceRules = TRUE;
    g_app.sourceRulesAvailable = GetFileAttributesW(g_app.settings.sourceBlockedPath) != INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(g_app.settings.sourceAllowedPath) != INVALID_FILE_ATTRIBUTES &&
        GetFileAttributesW(g_app.settings.sourceRedirectedPath) != INVALID_FILE_ATTRIBUTES;
    (void)commandLine;
    wchar_t hostsPath[MAX_PATH];
    if (Hosts_GetPath(hostsPath, MAX_PATH)) g_app.protectionOn = Hosts_IsActive(hostsPath);
    if (!g_app.protectionOn) g_app.blockedCount = g_app.allowedCount = g_app.redirectedCount = 0;
    UI_InitDpi();
    g_app.logo = LoadImageW(instance, MAKEINTRESOURCEW(IDI_ADAWAY), IMAGE_ICON, 192, 192, LR_DEFAULTCOLOR);
    static const int iconSizes[HOME_ICON_COUNT] = {256,256,256,256,256,256,256,256,256,256,256,256,256,256};
    for (int i = 0; i < HOME_ICON_COUNT; i++) {
        g_app.homeIcons[i] = LoadImageW(instance, MAKEINTRESOURCEW(homeIconResources[i]),
            IMAGE_ICON, iconSizes[i], iconSizes[i], LR_DEFAULTCOLOR);
    }
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc); wc.hInstance = instance; wc.lpfnWndProc = MainWndProc;
    wc.lpszClassName = L"AdAwayWindowsMain"; wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = g_app.logo ? g_app.logo : LoadIconW(NULL, IDI_APPLICATION);
    wc.hbrBackground = CreateSolidBrush(RGB(18,18,18));
    if (!RegisterClassExW(&wc)) return 1;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, APP_TITLE, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, UI_Scale(1000), UI_Scale(760), NULL, NULL, instance, NULL);
    if (!hwnd) return 1;
    g_app.window = hwnd;
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    if(!g_app.runElevatedApply&&!g_app.runElevatedRestore)PostMessageW(hwnd,WM_APP_STARTUP_CHECK,0,0);
    if (g_app.runElevatedApply) UI_StartApply(hwnd);
    if (g_app.runElevatedRestore) UI_StartRestore(hwnd);
    ACCEL shortcutTable[] = {
        { FVIRTKEY | FCONTROL, '1', ID_HOME },
        { FVIRTKEY | FCONTROL, '2', ID_SOURCES },
        { FVIRTKEY | FCONTROL, '3', ID_RULES },
        { FVIRTKEY | FCONTROL, '4', ID_PREFERENCES },
        { FVIRTKEY | FCONTROL, 'R', ID_APPLY },
        { FVIRTKEY | FCONTROL, 'S', ID_SAVE }
    };
    HACCEL shortcuts = CreateAcceleratorTableW(shortcutTable, (int)(sizeof(shortcutTable) / sizeof(shortcutTable[0])));
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (!shortcuts || !TranslateAcceleratorW(hwnd, shortcuts, &msg)) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    }
    if (shortcuts) DestroyAcceleratorTable(shortcuts);
    UnregisterClassW(wc.lpszClassName, instance);
    if (g_app.logo) DestroyIcon(g_app.logo);
    for (int i = 0; i < HOME_ICON_COUNT; i++) if (g_app.homeIcons[i]) DestroyIcon(g_app.homeIcons[i]);
    if (g_app.font) DeleteObject(g_app.font);
    if (wc.hbrBackground) DeleteObject(wc.hbrBackground);
    return (int)msg.wParam;
}
