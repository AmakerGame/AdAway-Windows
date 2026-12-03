#pragma once
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define MAX_SOURCES 128
#define MAX_SOURCE_NAME 128
#define MAX_SOURCE_URL 768
#define MAX_RULE_TEXT 32768
#define MAX_RULES 250000
#define DOMAIN_CAP 254
#define IP_CAP 48
#define APP_TITLE L"AdAway"
#define ID_HOME 1001
#define ID_SOURCES 1002
#define ID_RULES 1003
#define ID_APPLY 1004
#define ID_RESTORE 1005
#define ID_ADD 1006
#define ID_SAVE 1007
#define ID_TOGGLE_SOURCE 1008
#define ID_CHOOSE_METHOD 1009
#define ID_VPN_METHOD 1010
#define ID_PREFERENCES 1011
#define ID_RULE_BLOCKED 1020
#define ID_RULE_ALLOWED 1021
#define ID_RULE_REDIRECTED 1022
#define ID_RULE_LIST 1023
#define ID_RULE_SEARCH 1024
#define ID_RULE_DOMAIN 1025
#define ID_RULE_TARGET 1026
#define ID_RULE_ADD 1027
#define ID_RULE_SAVE 1028
#define ID_RULE_DELETE 1029
#define ID_RULE_TOGGLE 1030
#define ID_SOURCE_TYPE 1031
#define ID_SOURCE_DELETE 1032
#define ID_BACKUP_EXPORT 1033
#define ID_BACKUP_IMPORT 1034
#define ID_OPEN_HOSTS 1035
#define ID_SHOW_HELP 1036
#define ID_SHOW_LOG 1037
#define ID_SHOW_SUPPORT 1038
#define ID_LOG_REFRESH 1039
#define ID_HELP_FAQ 1040
#define ID_HELP_PROBLEMS 1041
#define ID_HELP_WINDOWS 1042
#define ID_PAGE_TEXT 1043
#define ID_SUPPORT_PAYPAL 1044
#define ID_SUPPORT_SPONSOR 1045
#define ID_RULE_COPY 1046
#define ID_UPDATE_ON_START 1047
#define ID_SOURCE_LOCATION_TYPE 1048
#define ID_SOURCE_BROWSE 1049
#define ID_RULE_SOURCE_TOGGLE 1050
#define ID_RULE_SOURCE_PREVIOUS 1051
#define ID_RULE_SOURCE_NEXT 1052
#define ID_PREF_IPV6 1053
#define ID_PREF_REDIRECT4 1054
#define ID_PREF_REDIRECT6 1055
#define ID_PREF_DAILY 1056
#define ID_PREF_THEME 1057
#define ID_PREF_SYNC 1058
#define ID_PREF_GO_UPDATE 1059
#define ID_PREF_GO_HOSTS 1060
#define ID_PREF_GO_BACKUP 1061
#define ID_PREF_EDIT4 1062
#define ID_PREF_EDIT6 1063
#define ID_SOURCE_REDIRECT 1065
#define ID_WELCOME_BACK 1066
#define ID_WELCOME_NEXT 1067
#define ID_WELCOME_RETRY 1068
#define WM_APP_STARTUP_CHECK (WM_APP + 2)
#define MAX_VISIBLE_RULES 32768

typedef struct HostSource {
    wchar_t name[MAX_SOURCE_NAME];
    wchar_t url[MAX_SOURCE_URL];
    BOOL enabled;
    BOOL allowList;
    BOOL redirectList;
    BOOL localFile;
    /* Update tracking, like HostsSource in the Android app. Unix seconds, 0 = unknown. */
    ULONGLONG localModified;
    ULONGLONG onlineModified;
    ULONGLONG ruleCount;
    wchar_t entityTag[96];
} HostSource;

typedef enum AdBlockMethod {
    METHOD_UNSET = 0,
    METHOD_HOSTS = 1,
    METHOD_VPN = 2
} AdBlockMethod;

typedef struct Settings {
    HostSource sources[MAX_SOURCES];
    int sourceCount;
    wchar_t appData[MAX_PATH];
    wchar_t settingsPath[MAX_PATH];
    wchar_t allowPath[MAX_PATH];
    wchar_t blockPath[MAX_PATH];
    wchar_t redirectPath[MAX_PATH];
    wchar_t sourceBlockedPath[MAX_PATH];
    wchar_t sourceAllowedPath[MAX_PATH];
    wchar_t sourceRedirectedPath[MAX_PATH];
    wchar_t sourceDisabledBlockedPath[MAX_PATH];
    wchar_t sourceDisabledAllowedPath[MAX_PATH];
    wchar_t sourceDisabledRedirectedPath[MAX_PATH];
    wchar_t backupPath[MAX_PATH];
    AdBlockMethod method;
    BOOL configurationDirty;
    BOOL checkSourcesOnStart;
    BOOL enableIpv6;
    BOOL dailyUpdate;
    BOOL syncOnUpdate;
    int themeMode; /* 0 = follow system, 1 = light, 2 = dark */
    wchar_t redirectIpv4[IP_CAP];
    wchar_t redirectIpv6[IP_CAP];
    size_t savedBlockedCount;
    size_t savedAllowedCount;
    size_t savedRedirectedCount;
    wchar_t allowedText[MAX_RULE_TEXT];
    wchar_t blockedText[MAX_RULE_TEXT];
    wchar_t redirectedText[MAX_RULE_TEXT];
    wchar_t sourceDisabledBlockedText[MAX_RULE_TEXT];
    wchar_t sourceDisabledAllowedText[MAX_RULE_TEXT];
    wchar_t sourceDisabledRedirectedText[MAX_RULE_TEXT];
} Settings;

typedef struct Rule {
    char *domain;
    char target[IP_CAP];
    BOOL wildcard;
    BOOL enabled;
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
    int outdatedSources;
} ApplyResult;

typedef enum AppPage {
    PAGE_HOME = 0,
    PAGE_SOURCES = 1,
    PAGE_RULES = 2,
    PAGE_PREFERENCES = 3,
    PAGE_SETUP = 4,
    PAGE_HELP = 5,
    PAGE_LOG = 6,
    PAGE_SUPPORT = 7,
    PAGE_PREF_UPDATE = 8,
    PAGE_PREF_HOSTS = 9,
    PAGE_PREF_BACKUP = 10,
    PAGE_SYNC = 11,
    PAGE_WELCOME_SUPPORT = 12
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
    HWND ruleList;
    HWND ruleSearch;
    HWND ruleDomainEdit;
    HWND ruleTargetEdit;
    HWND pageText;
    wchar_t progress[600];
    BOOL wizard;
    HWND prefRedirect4;
    HWND prefRedirect6;
    HFONT font;
    HICON logo;
    HICON homeIcons[HOME_ICON_COUNT];
    HBRUSH editBrush;
    Settings settings;
    AppPage page;
    BOOL drawerOpen;
    BOOL busy;
    BOOL protectionOn;
    BOOL sourceCheckOnly;
    BOOL configurationDirty;
    BOOL runElevatedApply;
    BOOL runElevatedRestore;
    wchar_t status[256];
    size_t blockedCount;
    size_t allowedCount;
    size_t redirectedCount;
    int updatedSources;
    int selectedSource;
    int selectedRuleType;
    int helpTab;
    int sourceRulePage;
    int sourceRulePageCount;
    BOOL includeSourceRules;
    BOOL selectedSourceRule;
    BOOL sourceRulesAvailable;
} AppState;

extern AppState g_app;
extern UINT g_uiDpi;

void UI_InitDpi(void);
int UI_Scale(int logicalPixels);

void Settings_Load(Settings *settings);
void Settings_LoadFromFolder(Settings *settings, const wchar_t *folder);
void Settings_Save(Settings *settings);
void Settings_SaveRuleFiles(Settings *settings);
void Settings_LoadRuleFiles(Settings *settings);
BOOL Backup_Export(HWND owner, const Settings *settings, wchar_t *message, size_t cchMessage);
BOOL Backup_Import(HWND owner, Settings *settings, wchar_t *message, size_t cchMessage);

void RuleSet_Init(RuleSet *set);
void RuleSet_Free(RuleSet *set);
BOOL RuleSet_Add(RuleSet *set, const char *domain, const char *target, BOOL allowWildcard);
BOOL RuleSet_Contains(const RuleSet *set, const char *domain);
BOOL RuleSet_IsAllowed(const RuleSet *set, const char *domain);
void RuleSet_Sort(RuleSet *set);
BOOL Blocklist_Build(Settings *settings, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected,
    RuleSet *sourceBlocked, RuleSet *sourceAllowed, RuleSet *sourceRedirected, ApplyResult *result);
typedef void (*ProgressCallback)(const wchar_t *text);
void Blocklist_SetProgress(ProgressCallback callback);
BOOL Blocklist_CheckSources(Settings *settings, ApplyResult *result);
void Blocklist_CountSources(const Settings *settings, int *upToDate, int *outdated);
ULONGLONG Blocklist_UnixNow(void);
BOOL Blocklist_SaveSourceRules(const Settings *settings, const RuleSet *blocked, const RuleSet *allowed, const RuleSet *redirected);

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
void UI_StartRestore(HWND hwnd);
