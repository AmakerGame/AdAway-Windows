#include "app.h"
#include "resource.h"
#include <commctrl.h>
#include <stdlib.h>

AppState g_app;

static const WORD homeIconResources[HOME_ICON_COUNT] = {
    IDI_UI_BLOCKED, IDI_UI_ALLOWED, IDI_UI_REDIRECTED,
    IDI_UI_BOOKMARK, IDI_UI_SYNC, IDI_UI_DOWNLOAD,
    IDI_UI_LOG, IDI_UI_HELP, IDI_UI_FAVORITE,
    IDI_UI_GITHUB, IDI_UI_SETTINGS, IDI_UI_PLAYLIST_ADD, IDI_UI_MENU, IDI_UI_PAUSE
};

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int show)
{
    (void)previous; (void)commandLine;
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&controls);
    Settings_Load(&g_app.settings);
    wchar_t hostsPath[MAX_PATH];
    if (Hosts_GetPath(hostsPath, MAX_PATH)) g_app.protectionOn = Hosts_IsActive(hostsPath);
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
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (wc.hbrBackground) DeleteObject(wc.hbrBackground);
    return (int)msg.wParam;
}
