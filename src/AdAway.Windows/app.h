#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_SOURCES 16
#define MAX_SOURCE_NAME 128
#define MAX_SOURCE_URL 768
#define MAX_RULE_TEXT 32768
#define MAX_RULES 250000
#define DOMAIN_CAP 254
#define IP_CAP 48
#define APP_TITLE L"AdAway"

typedef struct HostSource {
    wchar_t name[MAX_SOURCE_NAME];
    wchar_t url[MAX_SOURCE_URL];
    BOOL enabled;
    BOOL allowList;
    BOOL redirectList;
} HostSource;

typedef struct Settings {
    HostSource sources[MAX_SOURCES];
    int sourceCount;
    wchar_t appData[MAX_PATH];
    wchar_t settingsPath[MAX_PATH];
    wchar_t allowPath[MAX_PATH];
    wchar_t blockPath[MAX_PATH];
    wchar_t backupPath[MAX_PATH];
    wchar_t allowedText[MAX_RULE_TEXT];
    wchar_t blockedText[MAX_RULE_TEXT];
} Settings;

typedef struct Rule {
    char *domain;
    char target[IP_CAP];
    BOOL wildcard;
} Rule;

typedef struct RuleSet {
    Rule *items;
    size_t count;
    size_t capacity;
    size_t *slots;
    size_t slotCount;
} RuleSet;

typedef struct ApplyResult {
    BOOL success;
    BOOL cancelled;
    wchar_t message[512];
    size_t blockedCount;
    size_t allowedCount;
    size_t redirectedCount;
    int updatedSources;
} ApplyResult;

typedef enum AppPage {
    PAGE_HOME = 0,
    PAGE_SOURCES = 1,
    PAGE_RULES = 2,
    PAGE_PREFERENCES = 3
} AppPage;

typedef enum HomeIcon {
    HOME_ICON_BLOCKED,
    HOME_ICON_ALLOWED,
    HOME_ICON_REDIRECTED,
    HOME_ICON_BOOKMARK,
    HOME_ICON_SYNC,
    HOME_ICON_DOWNLOAD,
    HOME_ICON_LOG,
    HOME_ICON_HELP,
    HOME_ICON_FAVORITE,
    HOME_ICON_GITHUB,
    HOME_ICON_SETTINGS,
    HOME_ICON_PLAYLIST_ADD,
    HOME_ICON_MENU,
    HOME_ICON_PAUSE,
    HOME_ICON_COUNT
} HomeIcon;

typedef struct AppState {
    HWND window;
    HWND sourceList;
    HWND sourceNameEdit;
    HWND sourceUrlEdit;
    HWND allowEdit;
    HWND blockEdit;
    HFONT font;
    HICON logo;
    HICON homeIcons[HOME_ICON_COUNT];
    HBRUSH editBrush;
    Settings settings;
    AppPage page;
    BOOL drawerOpen;
    BOOL busy;
    BOOL protectionOn;
    wchar_t status[256];
    size_t blockedCount;
    size_t allowedCount;
    size_t redirectedCount;
    int updatedSources;
    int selectedSource;
} AppState;

extern AppState g_app;
extern UINT g_uiDpi;

void UI_InitDpi(void);
int UI_Scale(int logicalPixels);

void Settings_Load(Settings *settings);
void Settings_Save(Settings *settings);
void Settings_SaveRuleFiles(Settings *settings);
void Settings_LoadRuleFiles(Settings *settings);

void RuleSet_Init(RuleSet *set);
void RuleSet_Free(RuleSet *set);
BOOL RuleSet_Add(RuleSet *set, const char *domain, const char *target, BOOL allowWildcard);
BOOL RuleSet_Contains(const RuleSet *set, const char *domain);
BOOL RuleSet_IsAllowed(const RuleSet *set, const char *domain);
void RuleSet_Sort(RuleSet *set);
BOOL Blocklist_Build(const Settings *settings, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected, ApplyResult *result);

BOOL Hosts_IsActive(const wchar_t *hostsPath);
BOOL Hosts_Apply(const Settings *settings, const RuleSet *blocked, const RuleSet *allowed, const RuleSet *redirected);
BOOL Hosts_Restore(const Settings *settings);
BOOL Hosts_GetPath(wchar_t *path, size_t cchPath);
void Hosts_FlushDns(void);

LRESULT CALLBACK MainWndProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam);
void UI_Refresh(HWND hwnd);
void UI_SetPage(HWND hwnd, AppPage page);
void UI_UpdateControls(HWND hwnd);
void UI_StartApply(HWND hwnd);
