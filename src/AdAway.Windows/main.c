#include "app.h"
#include "resource.h"
#include <commctrl.h>
#include <stdlib.h>

AppState g_app;

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE previous, PWSTR commandLine, int show)
{
    (void)previous; (void)commandLine;
    INITCOMMONCONTROLSEX controls = { sizeof(controls), ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&controls);
    Settings_Load(&g_app.settings);
    wchar_t hostsPath[MAX_PATH];
    if (Hosts_GetPath(hostsPath, MAX_PATH)) g_app.protectionOn = Hosts_IsActive(hostsPath);
    g_app.logo = LoadImageW(instance, MAKEINTRESOURCEW(IDI_ADAWAY), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
    WNDCLASSEXW wc = {0};
    wc.cbSize = sizeof(wc); wc.hInstance = instance; wc.lpfnWndProc = MainWndProc;
    wc.lpszClassName = L"AdAwayWindowsMain"; wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = g_app.logo ? g_app.logo : LoadIconW(NULL, IDI_APPLICATION);
    wc.hbrBackground = CreateSolidBrush(RGB(18,18,18));
    if (!RegisterClassExW(&wc)) return 1;
    DWORD windowStyle = WS_OVERLAPPEDWINDOW & ~WS_MAXIMIZEBOX & ~WS_THICKFRAME;
    HWND hwnd = CreateWindowExW(0, wc.lpszClassName, APP_TITLE, windowStyle,
        CW_USEDEFAULT, CW_USEDEFAULT, 560, 1080, NULL, NULL, instance, NULL);
    if (!hwnd) return 1;
    g_app.window = hwnd;
    ShowWindow(hwnd, show); UpdateWindow(hwnd);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (wc.hbrBackground) DeleteObject(wc.hbrBackground);
    return (int)msg.wParam;
}
