#include "app.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char BEGIN_MARKER[] = "# BEGIN AdAway managed hosts";
static const char END_MARKER[] = "# END AdAway managed hosts";

static BOOL EnterNativeSystemView(PVOID *cookie)
{
    BOOL wow64 = FALSE;
    *cookie = NULL;
    if (!IsWow64Process(GetCurrentProcess(), &wow64)) return FALSE;
    if (wow64 && !Wow64DisableWow64FsRedirection(cookie)) return FALSE;
    return TRUE;
}

static void LeaveNativeSystemView(PVOID cookie)
{
    if (cookie) Wow64RevertWow64FsRedirection(cookie);
}

BOOL Hosts_GetPath(wchar_t *path, size_t cchPath)
{
    wchar_t windows[MAX_PATH];
    UINT length = GetWindowsDirectoryW(windows, MAX_PATH);
    if (!length || length >= MAX_PATH) return FALSE;
    return _snwprintf_s(path, cchPath, _TRUNCATE, L"%s\\System32\\drivers\\etc\\hosts", windows) >= 0;
}

static BOOL ReadWholeFile(const wchar_t *path, char **buffer, size_t *size)
{
    *buffer = NULL; *size = 0;
    HANDLE file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND;
    LARGE_INTEGER length;
    if (!GetFileSizeEx(file, &length) || length.QuadPart < 0 || length.QuadPart > 64LL * 1024 * 1024) { CloseHandle(file); return FALSE; }
    char *data = (char *)malloc((size_t)length.QuadPart + 1);
    if (!data) { CloseHandle(file); return FALSE; }
    DWORD read = 0;
    BOOL ok = ReadFile(file, data, (DWORD)length.QuadPart, &read, NULL);
    CloseHandle(file);
    if (!ok || read != (DWORD)length.QuadPart) { free(data); return FALSE; }
    data[read] = '\0';
    *buffer = data; *size = read;
    return TRUE;
}

static const char *FindBytes(const char *data, size_t size, const char *pattern, size_t patternSize)
{
    if (patternSize > size) return NULL;
    for (size_t i = 0; i <= size - patternSize; ++i) if (memcmp(data + i, pattern, patternSize) == 0) return data + i;
    return NULL;
}

static BOOL StripManagedSection(const char *input, size_t inputSize, char **output, size_t *outputSize)
{
    const char *start = FindBytes(input, inputSize, BEGIN_MARKER, sizeof(BEGIN_MARKER) - 1);
    if (!start) {
        char *copy = (char *)malloc(inputSize + 1);
        if (!copy) return FALSE;
        memcpy(copy, input, inputSize); copy[inputSize] = '\0';
        *output = copy; *outputSize = inputSize;
        return TRUE;
    }
    size_t before = (size_t)(start - input);
    size_t fromStart = before + sizeof(BEGIN_MARKER) - 1;
    const char *end = FindBytes(input + fromStart, inputSize - fromStart, END_MARKER, sizeof(END_MARKER) - 1);
    if (!end) return FALSE;
    size_t after = (size_t)(end - input) + sizeof(END_MARKER) - 1;
    if (after < inputSize && input[after] == '\r') ++after;
    if (after < inputSize && input[after] == '\n') ++after;
    size_t suffix = inputSize - after;
    char *copy = (char *)malloc(before + suffix + 1);
    if (!copy) return FALSE;
    memcpy(copy, input, before);
    memcpy(copy + before, input + after, suffix);
    copy[before + suffix] = '\0';
    *output = copy; *outputSize = before + suffix;
    return TRUE;
}

static BOOL WriteAtomic(const wchar_t *path, const char *data, size_t size)
{
    wchar_t temp[MAX_PATH];
    if (FAILED(_snwprintf_s(temp, MAX_PATH, _TRUNCATE, L"%s.adaway.tmp", path))) return FALSE;
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = TRUE;
    size_t offset = 0;
    while (offset < size) {
        DWORD chunk = (DWORD)((size - offset) > 1024 * 1024 ? 1024 * 1024 : (size - offset));
        DWORD written = 0;
        if (!WriteFile(file, data + offset, chunk, &written, NULL) || written != chunk) { ok = FALSE; break; }
        offset += written;
    }
    if (ok) ok = FlushFileBuffers(file);
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(temp);
    return ok;
}

BOOL Hosts_IsActive(const wchar_t *hostsPath)
{
    PVOID cookie;
    if (!EnterNativeSystemView(&cookie)) return FALSE;
    char *data = NULL; size_t size = 0;
    BOOL exists = ReadWholeFile(hostsPath, &data, &size);
    BOOL active = exists && data && FindBytes(data, size, BEGIN_MARKER, sizeof(BEGIN_MARKER) - 1) != NULL;
    free(data);
    LeaveNativeSystemView(cookie);
    return active;
}

static BOOL AppendText(char *buffer, size_t capacity, size_t *position, const char *text)
{
    size_t length = strlen(text);
    if (*position + length >= capacity) return FALSE;
    memcpy(buffer + *position, text, length);
    *position += length;
    buffer[*position] = '\0';
    return TRUE;
}

static BOOL BuildOutput(const char *base, size_t baseSize, const RuleSet *blocked, const RuleSet *allowed, const RuleSet *redirected, char **output, size_t *outputSize)
{
    size_t capacity = baseSize + (blocked->count + redirected->count) * 320 + 1024;
    char *buffer = (char *)malloc(capacity);
    if (!buffer) return FALSE;
    size_t pos = 0;
    memcpy(buffer, base, baseSize); pos = baseSize; buffer[pos] = '\0';
    if (pos && buffer[pos - 1] != '\n') AppendText(buffer, capacity, &pos, "\r\n");
    AppendText(buffer, capacity, &pos, BEGIN_MARKER);
    AppendText(buffer, capacity, &pos, "\r\n");
    for (size_t i = 0; i < redirected->count; ++i) {
        const Rule *rule = &redirected->items[i];
        if (!rule->enabled) continue;
        if (RuleSet_IsAllowed(allowed, rule->domain) || RuleSet_Contains(blocked, rule->domain)) continue;
        if (!rule->target[0]) continue;
        char line[DOMAIN_CAP + IP_CAP + 8];
        _snprintf_s(line, sizeof(line), _TRUNCATE, "%s %s\r\n", rule->target, rule->domain);
        if (!AppendText(buffer, capacity, &pos, line)) { free(buffer); return FALSE; }
    }
    for (size_t i = 0; i < blocked->count; ++i) {
        const Rule *rule = &blocked->items[i];
        if (!rule->enabled) continue;
        /* A block rule takes precedence over a conflicting redirect. */
        if (RuleSet_IsAllowed(allowed, rule->domain)) continue;
        char line[DOMAIN_CAP + 16];
        _snprintf_s(line, sizeof(line), _TRUNCATE, "0.0.0.0 %s\r\n", rule->domain);
        if (!AppendText(buffer, capacity, &pos, line)) { free(buffer); return FALSE; }
    }
    AppendText(buffer, capacity, &pos, END_MARKER);
    AppendText(buffer, capacity, &pos, "\r\n");
    *output = buffer; *outputSize = pos;
    return TRUE;
}

BOOL Hosts_Apply(const Settings *settings, const RuleSet *blocked, const RuleSet *allowed, const RuleSet *redirected)
{
    wchar_t hostsPath[MAX_PATH];
    if (!Hosts_GetPath(hostsPath, MAX_PATH)) return FALSE;
    PVOID cookie;
    if (!EnterNativeSystemView(&cookie)) return FALSE;
    DWORD attributes = GetFileAttributesW(hostsPath);
    BOOL hostsExists = attributes != INVALID_FILE_ATTRIBUTES;
    if (GetFileAttributesW(settings->backupPath) == INVALID_FILE_ATTRIBUTES) {
        if (hostsExists) {
            if (!CopyFileW(hostsPath, settings->backupPath, TRUE)) { LeaveNativeSystemView(cookie); return FALSE; }
        } else {
            HANDLE backup = CreateFileW(settings->backupPath, GENERIC_WRITE, 0, NULL, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, NULL);
            if (backup == INVALID_HANDLE_VALUE) { LeaveNativeSystemView(cookie); return FALSE; }
            CloseHandle(backup);
        }
    }
    char *original = NULL, *preserved = NULL, *output = NULL;
    size_t originalSize = 0, preservedSize = 0, outputSize = 0;
    BOOL ok = ReadWholeFile(hostsPath, &original, &originalSize);
    if (ok) ok = StripManagedSection(original ? original : "", originalSize, &preserved, &preservedSize);
    if (ok) ok = BuildOutput(preserved ? preserved : "", preservedSize, blocked, allowed, redirected, &output, &outputSize);
    if (ok) ok = WriteAtomic(hostsPath, output, outputSize);
    free(original); free(preserved); free(output);
    LeaveNativeSystemView(cookie);
    if (ok) Hosts_FlushDns();
    return ok;
}

BOOL Hosts_Restore(const Settings *settings)
{
    wchar_t hostsPath[MAX_PATH];
    if (!Hosts_GetPath(hostsPath, MAX_PATH)) return FALSE;
    PVOID cookie;
    if (!EnterNativeSystemView(&cookie)) return FALSE;
    BOOL ok = FALSE;
    if (GetFileAttributesW(settings->backupPath) != INVALID_FILE_ATTRIBUTES) {
        char *backup = NULL; size_t size = 0;
        ok = ReadWholeFile(settings->backupPath, &backup, &size);
        if (ok) ok = WriteAtomic(hostsPath, backup ? backup : "", size);
        free(backup);
        if (ok) DeleteFileW(settings->backupPath);
    } else {
        char *current = NULL, *preserved = NULL; size_t size = 0, preservedSize = 0;
        ok = ReadWholeFile(hostsPath, &current, &size);
        if (ok) ok = StripManagedSection(current ? current : "", size, &preserved, &preservedSize);
        if (ok) ok = WriteAtomic(hostsPath, preserved ? preserved : "", preservedSize);
        free(current); free(preserved);
    }
    LeaveNativeSystemView(cookie);
    if (ok) Hosts_FlushDns();
    return ok;
}

void Hosts_FlushDns(void)
{
    wchar_t command[] = L"ipconfig.exe /flushdns";
    STARTUPINFOW startup;
    PROCESS_INFORMATION process;
    ZeroMemory(&startup, sizeof(startup));
    ZeroMemory(&process, sizeof(process));
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_HIDE;
    if (CreateProcessW(NULL, command, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &startup, &process)) {
        WaitForSingleObject(process.hProcess, 10000);
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}
