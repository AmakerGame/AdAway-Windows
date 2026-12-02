#include "app.h"
#include <commdlg.h>
#include <stdio.h>
#include <string.h>

#define BACKUP_HEADER_V1 "ADAWAY-WINDOWS-BACKUP-1\r\n"
#define BACKUP_HEADER_V2 "ADAWAY-WINDOWS-BACKUP-2\r\n"
#define BACKUP_ENTRY_COUNT 7
#define BACKUP_V1_ENTRY_COUNT 4
#define BACKUP_FILE_LIMIT (2u * 1024u * 1024u)

typedef struct BackupEntry {
    const char *name;
    const wchar_t *path;
} BackupEntry;

static void SetMessage(wchar_t *message, size_t cchMessage, const wchar_t *text)
{
    if (message && cchMessage) wcsncpy_s(message, cchMessage, text, _TRUNCATE);
}

static void Entries(const Settings *settings, BackupEntry entries[BACKUP_ENTRY_COUNT])
{
    entries[0] = (BackupEntry){ "settings.ini", settings->settingsPath };
    entries[1] = (BackupEntry){ "allowed.txt", settings->allowPath };
    entries[2] = (BackupEntry){ "blocked.txt", settings->blockPath };
    entries[3] = (BackupEntry){ "redirected.txt", settings->redirectPath };
    entries[4] = (BackupEntry){ "sources-disabled-blocked.txt", settings->sourceDisabledBlockedPath };
    entries[5] = (BackupEntry){ "sources-disabled-allowed.txt", settings->sourceDisabledAllowedPath };
    entries[6] = (BackupEntry){ "sources-disabled-redirected.txt", settings->sourceDisabledRedirectedPath };
}

static BOOL WriteAll(HANDLE file, const void *data, size_t length)
{
    const BYTE *bytes = (const BYTE *)data;
    while (length) {
        DWORD chunk = length > 1024u * 1024u ? 1024u * 1024u : (DWORD)length;
        DWORD written = 0;
        if (!WriteFile(file, bytes, chunk, &written, NULL) || written != chunk) return FALSE;
        bytes += written;
        length -= written;
    }
    return TRUE;
}

static BOOL ReadAll(HANDLE file, void *data, size_t length)
{
    BYTE *bytes = (BYTE *)data;
    while (length) {
        DWORD chunk = length > 1024u * 1024u ? 1024u * 1024u : (DWORD)length;
        DWORD read = 0;
        if (!ReadFile(file, bytes, chunk, &read, NULL) || read != chunk) return FALSE;
        bytes += read;
        length -= read;
    }
    return TRUE;
}

static BOOL WriteEntry(HANDLE archive, const BackupEntry *entry)
{
    HANDLE source = CreateFileW(entry->path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    ULONGLONG size = 0;
    if (source != INVALID_HANDLE_VALUE) {
        LARGE_INTEGER length;
        if (!GetFileSizeEx(source, &length) || length.QuadPart < 0 || (ULONGLONG)length.QuadPart > BACKUP_FILE_LIMIT) {
            CloseHandle(source);
            return FALSE;
        }
        size = (ULONGLONG)length.QuadPart;
    } else if (GetLastError() != ERROR_FILE_NOT_FOUND) {
        return FALSE;
    }
    DWORD nameLength = (DWORD)strlen(entry->name);
    BOOL ok = WriteAll(archive, &nameLength, sizeof(nameLength)) && WriteAll(archive, &size, sizeof(size)) && WriteAll(archive, entry->name, nameLength);
    BYTE buffer[16384];
    while (ok && size) {
        DWORD wanted = size > sizeof(buffer) ? (DWORD)sizeof(buffer) : (DWORD)size;
        DWORD read = 0;
        if (source == INVALID_HANDLE_VALUE || !ReadFile(source, buffer, wanted, &read, NULL) || read != wanted || !WriteAll(archive, buffer, read)) ok = FALSE;
        else size -= read;
    }
    if (source != INVALID_HANDLE_VALUE) CloseHandle(source);
    return ok;
}

BOOL Backup_Export(HWND owner, const Settings *settings, wchar_t *message, size_t cchMessage)
{
    wchar_t path[MAX_PATH] = L"AdAway-settings.adawaybackup";
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"AdAway backup (*.adawaybackup)\0*.adawaybackup\0All files (*.*)\0*.*\0\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.lpstrDefExt = L"adawaybackup";
    dialog.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    if (!GetSaveFileNameW(&dialog)) {
        if (CommDlgExtendedError()) SetMessage(message, cchMessage, L"Could not open the backup save dialog.");
        return FALSE;
    }
    HANDLE archive = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (archive == INVALID_HANDLE_VALUE) { SetMessage(message, cchMessage, L"Could not create the backup file."); return FALSE; }
    BackupEntry entries[BACKUP_ENTRY_COUNT]; Entries(settings, entries);
    BOOL ok = WriteAll(archive, BACKUP_HEADER_V2, sizeof(BACKUP_HEADER_V2) - 1);
    for (int i = 0; ok && i < BACKUP_ENTRY_COUNT; ++i) ok = WriteEntry(archive, &entries[i]);
    if (ok) ok = FlushFileBuffers(archive);
    CloseHandle(archive);
    if (!ok) { DeleteFileW(path); SetMessage(message, cchMessage, L"Could not finish writing the backup. The incomplete file was removed."); return FALSE; }
    SetMessage(message, cchMessage, L"Backup saved.");
    return TRUE;
}

static int FindEntry(const BackupEntry entries[BACKUP_ENTRY_COUNT], const char *name, DWORD length)
{
    for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) if (strlen(entries[i].name) == length && memcmp(entries[i].name, name, length) == 0) return i;
    return -1;
}

BOOL Backup_Import(HWND owner, Settings *settings, wchar_t *message, size_t cchMessage)
{
    wchar_t path[MAX_PATH] = L"";
    OPENFILENAMEW dialog = {0};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = owner;
    dialog.lpstrFilter = L"AdAway backup (*.adawaybackup)\0*.adawaybackup\0All files (*.*)\0*.*\0\0";
    dialog.lpstrFile = path;
    dialog.nMaxFile = MAX_PATH;
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    if (!GetOpenFileNameW(&dialog)) {
        if (CommDlgExtendedError()) SetMessage(message, cchMessage, L"Could not open the backup file dialog.");
        return FALSE;
    }
    BackupEntry entries[BACKUP_ENTRY_COUNT]; Entries(settings, entries);
    HANDLE archive = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (archive == INVALID_HANDLE_VALUE) { SetMessage(message, cchMessage, L"Could not open this backup file."); return FALSE; }
    char header[sizeof(BACKUP_HEADER_V2) - 1];
    BOOL headerRead = ReadAll(archive, header, sizeof(header));
    BOOL isV2 = headerRead && memcmp(header, BACKUP_HEADER_V2, sizeof(header)) == 0;
    BOOL isV1 = headerRead && memcmp(header, BACKUP_HEADER_V1, sizeof(header)) == 0;
    BOOL ok = isV1 || isV2;
    int entryCount = isV2 ? BACKUP_ENTRY_COUNT : BACKUP_V1_ENTRY_COUNT;
    wchar_t tempPaths[BACKUP_ENTRY_COUNT][MAX_PATH];
    BOOL seen[BACKUP_ENTRY_COUNT] = { FALSE };
    for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) _snwprintf_s(tempPaths[i], MAX_PATH, _TRUNCATE, L"%s\\.adaway-import-%d.tmp", settings->appData, i);
    for (int record = 0; ok && record < entryCount; ++record) {
        DWORD nameLength = 0;
        ULONGLONG size = 0;
        char name[64] = {0};
        if (!ReadAll(archive, &nameLength, sizeof(nameLength)) || !ReadAll(archive, &size, sizeof(size)) ||
            !nameLength || nameLength >= sizeof(name) || size > BACKUP_FILE_LIMIT || !ReadAll(archive, name, nameLength)) { ok = FALSE; break; }
        int index = FindEntry(entries, name, nameLength);
        if (index < 0 || seen[index]) { ok = FALSE; break; }
        seen[index] = TRUE;
        HANDLE temp = CreateFileW(tempPaths[index], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (temp == INVALID_HANDLE_VALUE) { ok = FALSE; break; }
        BYTE buffer[16384];
        while (ok && size) {
            DWORD wanted = size > sizeof(buffer) ? (DWORD)sizeof(buffer) : (DWORD)size;
            DWORD read = 0;
            if (!ReadFile(archive, buffer, wanted, &read, NULL) || read != wanted || !WriteAll(temp, buffer, read)) ok = FALSE;
            else size -= read;
        }
        if (ok) ok = FlushFileBuffers(temp);
        CloseHandle(temp);
    }
    CloseHandle(archive);
    for (int i = 0; i < entryCount; ++i) if (!seen[i]) ok = FALSE;
    if (ok && isV1) {
        for (int i = BACKUP_V1_ENTRY_COUNT; i < BACKUP_ENTRY_COUNT; ++i) {
            HANDLE empty = CreateFileW(tempPaths[i], GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
            if (empty == INVALID_HANDLE_VALUE) { ok = FALSE; break; }
            CloseHandle(empty);seen[i] = TRUE;
        }
    }
    if (!ok) {
        for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) DeleteFileW(tempPaths[i]);
        SetMessage(message, cchMessage, L"This file is incomplete or is not a valid AdAway backup.");
        return FALSE;
    }

    wchar_t oldPaths[BACKUP_ENTRY_COUNT][MAX_PATH];
    BOOL existed[BACKUP_ENTRY_COUNT] = { FALSE };
    BOOL installed[BACKUP_ENTRY_COUNT] = { FALSE };
    for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) {
        _snwprintf_s(oldPaths[i], MAX_PATH, _TRUNCATE, L"%s\\.adaway-before-import-%d.tmp", settings->appData, i);
        DeleteFileW(oldPaths[i]);
        existed[i] = GetFileAttributesW(entries[i].path) != INVALID_FILE_ATTRIBUTES;
        if (existed[i] && !CopyFileW(entries[i].path, oldPaths[i], TRUE)) { ok = FALSE; break; }
    }
    for (int i = 0; ok && i < BACKUP_ENTRY_COUNT; ++i) {
        if (!MoveFileExW(tempPaths[i], entries[i].path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) ok = FALSE;
        else installed[i] = TRUE;
    }
    if (!ok) {
        for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) {
            if (installed[i]) {
                if (existed[i]) MoveFileExW(oldPaths[i], entries[i].path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
                else DeleteFileW(entries[i].path);
            }
            DeleteFileW(tempPaths[i]);
            DeleteFileW(oldPaths[i]);
        }
        SetMessage(message, cchMessage, L"Could not restore the backup. The previous settings were kept.");
        return FALSE;
    }
    for (int i = 0; i < BACKUP_ENTRY_COUNT; ++i) DeleteFileW(oldPaths[i]);
    wchar_t folder[MAX_PATH]; wcsncpy_s(folder, MAX_PATH, settings->appData, _TRUNCATE);
    Settings_LoadFromFolder(settings, folder);
    SetMessage(message, cchMessage, L"Backup restored.");
    return TRUE;
}
