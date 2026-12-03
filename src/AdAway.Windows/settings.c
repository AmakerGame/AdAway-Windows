#include "app.h"
#include <shlobj.h>
#include <wchar.h>
#include <stdlib.h>
#include <stdio.h>

static void SetPath(wchar_t *out, size_t cch, const wchar_t *base, const wchar_t *leaf)
{
    _snwprintf_s(out, cch, _TRUNCATE, L"%s\\%s", base, leaf);
}

static void AddDefaultSource(Settings *s, const wchar_t *name, const wchar_t *url)
{
    if (s->sourceCount >= MAX_SOURCES) return;
    HostSource *source = &s->sources[s->sourceCount++];
    wcsncpy_s(source->name, MAX_SOURCE_NAME, name, _TRUNCATE);
    wcsncpy_s(source->url, MAX_SOURCE_URL, url, _TRUNCATE);
    source->enabled = TRUE;
}

static BOOL ReadUtf8Text(const wchar_t *path, wchar_t *text, size_t cchText)
{
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    LARGE_INTEGER size;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > 1024 * 1024) {
        CloseHandle(file);
        return FALSE;
    }
    DWORD bytes = (DWORD)size.QuadPart;
    char *buffer = (char *)malloc((size_t)bytes + 1);
    if (!buffer) { CloseHandle(file); return FALSE; }
    DWORD read = 0;
    BOOL ok = ReadFile(file, buffer, bytes, &read, NULL);
    CloseHandle(file);
    if (!ok) { free(buffer); return FALSE; }
    buffer[read] = '\0';
    char *start = buffer;
    if (read >= 3 && (unsigned char)buffer[0] == 0xEF && (unsigned char)buffer[1] == 0xBB && (unsigned char)buffer[2] == 0xBF) start += 3;
    int chars = MultiByteToWideChar(CP_UTF8, 0, start, -1, text, (int)cchText);
    if (chars == 0) chars = MultiByteToWideChar(CP_ACP, 0, start, -1, text, (int)cchText);
    free(buffer);
    return chars > 0;
}

static void WriteUtf8Text(const wchar_t *path, const wchar_t *text)
{
    int chars = (int)wcsnlen_s(text, MAX_RULE_TEXT);
    int bytes = WideCharToMultiByte(CP_UTF8, 0, text, chars, NULL, 0, NULL, NULL);
    if (bytes < 0) return;
    char *buffer = (char *)malloc((size_t)bytes + 3);
    if (!buffer) return;
    static const unsigned char utf8Bom[] = { 0xEF, 0xBB, 0xBF };
    memcpy(buffer, utf8Bom, sizeof(utf8Bom));
    if (bytes > 0) WideCharToMultiByte(CP_UTF8, 0, text, chars, buffer + 3, bytes, NULL, NULL);
    HANDLE file = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, buffer, (DWORD)bytes + 3, &written, NULL);
        FlushFileBuffers(file);
        CloseHandle(file);
    }
    free(buffer);
}

static ULONGLONG ReadProfileU64(const wchar_t *section, const wchar_t *key, const wchar_t *path)
{
    wchar_t value[40];
    GetPrivateProfileStringW(section, key, L"0", value, 40, path);
    return _wcstoui64(value, NULL, 10);
}

static void WriteProfileU64(const wchar_t *section, const wchar_t *key, ULONGLONG number, const wchar_t *path)
{
    wchar_t value[40];
    _snwprintf_s(value, 40, _TRUNCATE, L"%llu", number);
    WritePrivateProfileStringW(section, key, value, path);
}

static void Settings_LoadInternal(Settings *settings, const wchar_t *folder)
{
    ZeroMemory(settings, sizeof(*settings));
    wchar_t appFolder[MAX_PATH];
    if (folder && folder[0]) {
        wcsncpy_s(appFolder, MAX_PATH, folder, _TRUNCATE);
    } else {
        if (FAILED(SHGetFolderPathW(NULL, CSIDL_APPDATA | CSIDL_FLAG_CREATE, NULL, SHGFP_TYPE_CURRENT, settings->appData))) {
            GetTempPathW(MAX_PATH, settings->appData);
        }
        SetPath(appFolder, MAX_PATH, settings->appData, L"AdAway-Windows");
    }
    CreateDirectoryW(appFolder, NULL);
    wcsncpy_s(settings->appData, MAX_PATH, appFolder, _TRUNCATE);
    SetPath(settings->settingsPath, MAX_PATH, appFolder, L"settings.ini");
    SetPath(settings->allowPath, MAX_PATH, appFolder, L"allowed.txt");
    SetPath(settings->blockPath, MAX_PATH, appFolder, L"blocked.txt");
    SetPath(settings->redirectPath, MAX_PATH, appFolder, L"redirected.txt");
    SetPath(settings->sourceBlockedPath, MAX_PATH, appFolder, L"sources-blocked.txt");
    SetPath(settings->sourceAllowedPath, MAX_PATH, appFolder, L"sources-allowed.txt");
    SetPath(settings->sourceRedirectedPath, MAX_PATH, appFolder, L"sources-redirected.txt");
    SetPath(settings->sourceDisabledBlockedPath, MAX_PATH, appFolder, L"sources-disabled-blocked.txt");
    SetPath(settings->sourceDisabledAllowedPath, MAX_PATH, appFolder, L"sources-disabled-allowed.txt");
    SetPath(settings->sourceDisabledRedirectedPath, MAX_PATH, appFolder, L"sources-disabled-redirected.txt");
    SetPath(settings->backupPath, MAX_PATH, appFolder, L"hosts.original.bak");

    BOOL initialized = GetPrivateProfileIntW(L"Application", L"Initialized", 0, settings->settingsPath) != 0;
    int method = GetPrivateProfileIntW(L"Application", L"AdBlockMethod", METHOD_UNSET, settings->settingsPath);
    settings->method = method == METHOD_HOSTS || method == METHOD_VPN ? (AdBlockMethod)method : METHOD_UNSET;
    settings->configurationDirty = GetPrivateProfileIntW(L"Application", L"ConfigurationDirty", 0, settings->settingsPath) != 0;
    settings->checkSourcesOnStart = GetPrivateProfileIntW(L"Application", L"CheckSourcesOnStart", 1, settings->settingsPath) != 0;
    settings->enableIpv6 = GetPrivateProfileIntW(L"Application", L"EnableIpv6", 0, settings->settingsPath) != 0;
    settings->dailyUpdate = GetPrivateProfileIntW(L"Application", L"DailyUpdate", 0, settings->settingsPath) != 0;
    settings->syncOnUpdate = GetPrivateProfileIntW(L"Application", L"SyncOnUpdate", 1, settings->settingsPath) != 0;
    settings->themeMode = (int)GetPrivateProfileIntW(L"Application", L"ThemeMode", 0, settings->settingsPath);
    if (settings->themeMode < 0 || settings->themeMode > 2) settings->themeMode = 0;
    GetPrivateProfileStringW(L"Application", L"RedirectionIpv4", L"127.0.0.1", settings->redirectIpv4, IP_CAP, settings->settingsPath);
    GetPrivateProfileStringW(L"Application", L"RedirectionIpv6", L"::1", settings->redirectIpv6, IP_CAP, settings->settingsPath);
    settings->savedBlockedCount = (size_t)GetPrivateProfileIntW(L"Application", L"BlockedCount", 0, settings->settingsPath);
    settings->savedAllowedCount = (size_t)GetPrivateProfileIntW(L"Application", L"AllowedCount", 0, settings->settingsPath);
    settings->savedRedirectedCount = (size_t)GetPrivateProfileIntW(L"Application", L"RedirectedCount", 0, settings->settingsPath);
    if (!initialized) {
        AddDefaultSource(settings, L"AdAway hosts", L"https://adaway.org/hosts.txt");
        AddDefaultSource(settings, L"StevenBlack hosts", L"https://raw.githubusercontent.com/StevenBlack/hosts/master/hosts");
        AddDefaultSource(settings, L"Peter Lowe ad servers", L"https://pgl.yoyo.org/adservers/serverlist.php?hostformat=hosts&showintro=0&mimetype=plaintext");
        Settings_Save(settings);
    } else {
        int count = GetPrivateProfileIntW(L"Sources", L"Count", 0, settings->settingsPath);
        settings->sourceCount = count < 0 ? 0 : (count > MAX_SOURCES ? MAX_SOURCES : count);
        for (int i = 0; i < settings->sourceCount; ++i) {
            wchar_t key[64];
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dName", i);
            GetPrivateProfileStringW(L"Sources", key, L"Hosts source", settings->sources[i].name, MAX_SOURCE_NAME, settings->settingsPath);
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dUrl", i);
            GetPrivateProfileStringW(L"Sources", key, L"", settings->sources[i].url, MAX_SOURCE_URL, settings->settingsPath);
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dEnabled", i);
            settings->sources[i].enabled = GetPrivateProfileIntW(L"Sources", key, 1, settings->settingsPath) != 0;
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dAllow", i);
            settings->sources[i].allowList = GetPrivateProfileIntW(L"Sources", key, 0, settings->settingsPath) != 0;
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dRedirect", i);
            settings->sources[i].redirectList = GetPrivateProfileIntW(L"Sources", key, 0, settings->settingsPath) != 0;
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dFile", i);
            settings->sources[i].localFile = GetPrivateProfileIntW(L"Sources", key, 0, settings->settingsPath) != 0;
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dLocalModified", i);
            settings->sources[i].localModified = ReadProfileU64(L"Sources", key, settings->settingsPath);
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dOnlineModified", i);
            settings->sources[i].onlineModified = ReadProfileU64(L"Sources", key, settings->settingsPath);
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dRuleCount", i);
            settings->sources[i].ruleCount = ReadProfileU64(L"Sources", key, settings->settingsPath);
            _snwprintf_s(key, 64, _TRUNCATE, L"Source%dETag", i);
            GetPrivateProfileStringW(L"Sources", key, L"", settings->sources[i].entityTag, _countof(settings->sources[i].entityTag), settings->settingsPath);
        }
    }
    Settings_LoadRuleFiles(settings);
}

void Settings_Load(Settings *settings)
{
    Settings_LoadInternal(settings, NULL);
}

void Settings_LoadFromFolder(Settings *settings, const wchar_t *folder)
{
    Settings_LoadInternal(settings, folder);
}

void Settings_Save(Settings *settings)
{
    wchar_t number[32], key[64], value[32];
    WritePrivateProfileStringW(L"Application", L"Initialized", L"1", settings->settingsPath);
    _snwprintf_s(value, 32, _TRUNCATE, L"%d", settings->method);
    WritePrivateProfileStringW(L"Application", L"AdBlockMethod", value, settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"ConfigurationDirty", settings->configurationDirty ? L"1" : L"0", settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"CheckSourcesOnStart", settings->checkSourcesOnStart ? L"1" : L"0", settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"EnableIpv6", settings->enableIpv6 ? L"1" : L"0", settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"DailyUpdate", settings->dailyUpdate ? L"1" : L"0", settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"SyncOnUpdate", settings->syncOnUpdate ? L"1" : L"0", settings->settingsPath);
    { wchar_t mode[4]; _snwprintf_s(mode, 4, _TRUNCATE, L"%d", settings->themeMode); WritePrivateProfileStringW(L"Application", L"ThemeMode", mode, settings->settingsPath); }
    WritePrivateProfileStringW(L"Application", L"RedirectionIpv4", settings->redirectIpv4, settings->settingsPath);
    WritePrivateProfileStringW(L"Application", L"RedirectionIpv6", settings->redirectIpv6, settings->settingsPath);
    _snwprintf_s(number, 32, _TRUNCATE, L"%zu", settings->savedBlockedCount);
    WritePrivateProfileStringW(L"Application", L"BlockedCount", number, settings->settingsPath);
    _snwprintf_s(number, 32, _TRUNCATE, L"%zu", settings->savedAllowedCount);
    WritePrivateProfileStringW(L"Application", L"AllowedCount", number, settings->settingsPath);
    _snwprintf_s(number, 32, _TRUNCATE, L"%zu", settings->savedRedirectedCount);
    WritePrivateProfileStringW(L"Application", L"RedirectedCount", number, settings->settingsPath);
    _snwprintf_s(number, 32, _TRUNCATE, L"%d", settings->sourceCount);
    WritePrivateProfileStringW(L"Sources", L"Count", number, settings->settingsPath);
    for (int i = 0; i < settings->sourceCount; ++i) {
        HostSource *source = &settings->sources[i];
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dName", i);
        WritePrivateProfileStringW(L"Sources", key, source->name, settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dUrl", i);
        WritePrivateProfileStringW(L"Sources", key, source->url, settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dEnabled", i);
        WritePrivateProfileStringW(L"Sources", key, source->enabled ? L"1" : L"0", settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dAllow", i);
        WritePrivateProfileStringW(L"Sources", key, source->allowList ? L"1" : L"0", settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dRedirect", i);
        WritePrivateProfileStringW(L"Sources", key, source->redirectList ? L"1" : L"0", settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dFile", i);
        WritePrivateProfileStringW(L"Sources", key, source->localFile ? L"1" : L"0", settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dLocalModified", i);
        WriteProfileU64(L"Sources", key, source->localModified, settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dOnlineModified", i);
        WriteProfileU64(L"Sources", key, source->onlineModified, settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dRuleCount", i);
        WriteProfileU64(L"Sources", key, source->ruleCount, settings->settingsPath);
        _snwprintf_s(key, 64, _TRUNCATE, L"Source%dETag", i);
        WritePrivateProfileStringW(L"Sources", key, source->entityTag, settings->settingsPath);
    }
    (void)value;
}

void Settings_SaveRuleFiles(Settings *settings)
{
    WriteUtf8Text(settings->allowPath, settings->allowedText);
    WriteUtf8Text(settings->blockPath, settings->blockedText);
    WriteUtf8Text(settings->redirectPath, settings->redirectedText);
    WriteUtf8Text(settings->sourceDisabledBlockedPath, settings->sourceDisabledBlockedText);
    WriteUtf8Text(settings->sourceDisabledAllowedPath, settings->sourceDisabledAllowedText);
    WriteUtf8Text(settings->sourceDisabledRedirectedPath, settings->sourceDisabledRedirectedText);
}

void Settings_LoadRuleFiles(Settings *settings)
{
    settings->allowedText[0] = L'\0';
    settings->blockedText[0] = L'\0';
    settings->redirectedText[0] = L'\0';
    settings->sourceDisabledBlockedText[0] = L'\0';
    settings->sourceDisabledAllowedText[0] = L'\0';
    settings->sourceDisabledRedirectedText[0] = L'\0';
    ReadUtf8Text(settings->allowPath, settings->allowedText, MAX_RULE_TEXT);
    ReadUtf8Text(settings->blockPath, settings->blockedText, MAX_RULE_TEXT);
    ReadUtf8Text(settings->redirectPath, settings->redirectedText, MAX_RULE_TEXT);
    ReadUtf8Text(settings->sourceDisabledBlockedPath, settings->sourceDisabledBlockedText, MAX_RULE_TEXT);
    ReadUtf8Text(settings->sourceDisabledAllowedPath, settings->sourceDisabledAllowedText, MAX_RULE_TEXT);
    ReadUtf8Text(settings->sourceDisabledRedirectedPath, settings->sourceDisabledRedirectedText, MAX_RULE_TEXT);
}
