#include "app.h"
#include <wininet.h>
#include <ws2tcpip.h>
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#define SOURCE_LIMIT (32u * 1024u * 1024u)
#define LINE_LIMIT 8192
static BOOL g_ruleAddFailed = FALSE;
static ULONGLONG g_parsedHosts = 0;
static ProgressCallback g_progress = NULL;

void Blocklist_SetProgress(ProgressCallback callback) { g_progress = callback; }

/* Status wording follows the status_* strings of the Android app. */
static void Progress(const wchar_t *format, const wchar_t *argument)
{
    wchar_t text[600];
    if (!g_progress) return;
    _snwprintf_s(text, _countof(text), _TRUNCATE, format, argument ? argument : L"");
    g_progress(text);
}
#define SECONDS_PER_WEEK (7ULL * 24ULL * 3600ULL)

static ULONGLONG FileTimeToUnix(const FILETIME *time)
{
    ULARGE_INTEGER value;
    value.LowPart = time->dwLowDateTime;
    value.HighPart = time->dwHighDateTime;
    if (value.QuadPart < 116444736000000000ULL) return 0;
    return (value.QuadPart - 116444736000000000ULL) / 10000000ULL;
}

ULONGLONG Blocklist_UnixNow(void)
{
    FILETIME now;
    GetSystemTimeAsFileTime(&now);
    return FileTimeToUnix(&now);
}

/* Reads Last-Modified (as Unix seconds) and ETag from a response, like SourceModel in the Android app. */
static void ReadResponseValidators(HINTERNET request, ULONGLONG *lastModified, wchar_t *entityTag, size_t cchEntityTag)
{
    SYSTEMTIME modified;
    DWORD size = sizeof(modified);
    *lastModified = 0;
    if (HttpQueryInfoW(request, HTTP_QUERY_LAST_MODIFIED | HTTP_QUERY_FLAG_SYSTEMTIME, &modified, &size, NULL)) {
        FILETIME fileTime;
        if (SystemTimeToFileTime(&modified, &fileTime)) *lastModified = FileTimeToUnix(&fileTime);
    }
    if (entityTag && cchEntityTag) {
        DWORD bytes = (DWORD)(cchEntityTag * sizeof(wchar_t));
        entityTag[0] = L'\0';
        if (!HttpQueryInfoW(request, HTTP_QUERY_ETAG, entityTag, &bytes, NULL)) entityTag[0] = L'\0';
    }
}

static BOOL SourceIsOutdated(const HostSource *source, ULONGLONG now)
{
    if (!source->localModified) return TRUE;
    if (!source->onlineModified) return source->localModified + SECONDS_PER_WEEK < now;
    return source->onlineModified > source->localModified;
}

void Blocklist_CountSources(const Settings *settings, int *upToDate, int *outdated)
{
    ULONGLONG now = Blocklist_UnixNow();
    *upToDate = 0;
    *outdated = 0;
    for (int i = 0; i < settings->sourceCount; ++i) {
        const HostSource *source = &settings->sources[i];
        if (!source->enabled) continue;
        if (SourceIsOutdated(source, now)) ++*outdated;
        else ++*upToDate;
    }
}

static uint64_t HashText(const char *text)
{
    uint64_t hash = 1469598103934665603ULL;
    for (const unsigned char *p = (const unsigned char *)text; *p; ++p) {
        hash ^= (uint64_t)tolower(*p);
        hash *= 1099511628211ULL;
    }
    return hash;
}

static BOOL NormalizeDomain(const char *input, char *output, size_t cchOutput, BOOL allowWildcard, BOOL *wildcard)
{
    if (wildcard) *wildcard = FALSE;
    while (*input == ' ' || *input == '\t') ++input;
    size_t length = strlen(input);
    while (length && (input[length - 1] == ' ' || input[length - 1] == '\t' || input[length - 1] == '\r' || input[length - 1] == '\n')) --length;
    if (!length || length >= cchOutput || length > 253) return FALSE;
    if (allowWildcard && length > 2 && input[0] == '*' && input[1] == '.') {
        input += 2;
        length -= 2;
        if (wildcard) *wildcard = TRUE;
    }
    while (length && input[length - 1] == '.') --length;
    if (!length || length > 253 || length >= cchOutput) return FALSE;
    size_t labelLength = 0;
    for (size_t i = 0; i < length; ++i) {
        unsigned char c = (unsigned char)input[i];
        if (c >= 128) return FALSE;
        if (c == '.') {
            if (!labelLength || labelLength > 63 || output[i - 1] == '-') return FALSE;
            labelLength = 0;
            output[i] = '.';
            continue;
        }
        c = (unsigned char)tolower(c);
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return FALSE;
        if (!labelLength && c == '-') return FALSE;
        output[i] = (char)c;
        ++labelLength;
    }
    if (!labelLength || labelLength > 63 || output[length - 1] == '-') return FALSE;
    output[length] = '\0';
    if (!strchr(output, '.') || _stricmp(output, "localhost") == 0) return FALSE;
    return TRUE;
}

static BOOL Rehash(RuleSet *set, size_t slotCount)
{
    size_t *slots = (size_t *)calloc(slotCount, sizeof(size_t));
    if (!slots) return FALSE;
    for (size_t i = 0; i < set->count; ++i) {
        size_t slot = (size_t)(HashText(set->items[i].domain) & (slotCount - 1));
        while (slots[slot]) slot = (slot + 1) & (slotCount - 1);
        slots[slot] = i + 1;
    }
    free(set->slots);
    set->slots = slots;
    set->slotCount = slotCount;
    return TRUE;
}

void RuleSet_Init(RuleSet *set)
{
    ZeroMemory(set, sizeof(*set));
}

void RuleSet_Free(RuleSet *set)
{
    for (size_t i = 0; i < set->count; ++i) free(set->items[i].domain);
    free(set->items);
    free(set->slots);
    ZeroMemory(set, sizeof(*set));
}

static size_t FindSlot(const RuleSet *set, const char *domain, BOOL *found)
{
    size_t slot = (size_t)(HashText(domain) & (set->slotCount - 1));
    while (set->slots[slot]) {
        size_t index = set->slots[slot] - 1;
        if (_stricmp(set->items[index].domain, domain) == 0) {
            *found = TRUE;
            return slot;
        }
        slot = (slot + 1) & (set->slotCount - 1);
    }
    *found = FALSE;
    return slot;
}

static const Rule *FindRule(const RuleSet *set, const char *domain)
{
    if (!set->slotCount) return NULL;
    BOOL found = FALSE;
    size_t slot = FindSlot(set, domain, &found);
    return found ? &set->items[set->slots[slot] - 1] : NULL;
}

static Rule *FindMutableRule(RuleSet *set, const char *domain)
{
    if (!set->slotCount) return NULL;
    BOOL found = FALSE;
    size_t slot = FindSlot(set, domain, &found);
    return found ? &set->items[set->slots[slot] - 1] : NULL;
}

BOOL RuleSet_Add(RuleSet *set, const char *input, const char *target, BOOL allowWildcard)
{
    char domain[DOMAIN_CAP];
    BOOL wildcard = FALSE;
    if (!NormalizeDomain(input, domain, sizeof(domain), allowWildcard, &wildcard)) return TRUE;
    if (!set->slotCount && !Rehash(set, 1024)) { g_ruleAddFailed=TRUE; return FALSE; }
    if ((set->count + 1) * 10 >= set->slotCount * 7 && !Rehash(set, set->slotCount * 2)) { g_ruleAddFailed=TRUE; return FALSE; }
    BOOL found;
    size_t slot = FindSlot(set, domain, &found);
    if (found) {
        Rule *entry = &set->items[set->slots[slot] - 1];
        entry->enabled = TRUE;
        if (wildcard) entry->wildcard = TRUE;
        if (target && *target) strncpy_s(entry->target, IP_CAP, target, _TRUNCATE);
        return TRUE;
    }
    if (set->count >= MAX_RULES) { g_ruleAddFailed=TRUE; return FALSE; }
    if (set->count == set->capacity) {
        size_t capacity = set->capacity ? set->capacity * 2 : 1024;
        if (capacity > MAX_RULES) capacity = MAX_RULES;
        Rule *items = (Rule *)realloc(set->items, capacity * sizeof(Rule));
        if (!items) { g_ruleAddFailed=TRUE; return FALSE; }
        set->items = items;
        set->capacity = capacity;
    }
    char *copy = _strdup(domain);
    if (!copy) { g_ruleAddFailed=TRUE; return FALSE; }
    Rule *item = &set->items[set->count];
    item->domain = copy;
    item->target[0] = '\0';
    item->wildcard = wildcard;
    item->enabled = TRUE;
    if (target && *target) strncpy_s(item->target, IP_CAP, target, _TRUNCATE);
    set->slots[slot] = ++set->count;
    return TRUE;
}

BOOL RuleSet_Contains(const RuleSet *set, const char *input)
{
    char domain[DOMAIN_CAP];
    if (!NormalizeDomain(input, domain, sizeof(domain), TRUE, NULL)) return FALSE;
    const Rule *rule = FindRule(set, domain);
    return rule != NULL && rule->enabled;
}

BOOL RuleSet_IsAllowed(const RuleSet *set, const char *input)
{
    char domain[DOMAIN_CAP];
    if (!NormalizeDomain(input, domain, sizeof(domain), FALSE, NULL)) return FALSE;
    const Rule *exact = FindRule(set, domain);
    if (exact && exact->enabled) return TRUE;

    /* A wildcard exception only needs one hash lookup per hostname label.
       The old full-list scan made large allow lists quadratic. */
    for (const char *dot = strchr(domain, '.'); dot; dot = strchr(dot + 1, '.')) {
        const Rule *rule = FindRule(set, dot + 1);
        if (rule && rule->enabled && rule->wildcard) return TRUE;
    }
    return FALSE;
}

static int CompareRule(const void *left, const void *right)
{
    const Rule *a = (const Rule *)left;
    const Rule *b = (const Rule *)right;
    return _stricmp(a->domain, b->domain);
}

void RuleSet_Sort(RuleSet *set)
{
    if (set->count > 1) {
        qsort(set->items, set->count, sizeof(Rule), CompareRule);
        if (!Rehash(set, set->slotCount)) g_ruleAddFailed = TRUE;
    }
}

static char *Trim(char *text)
{
    while (*text == ' ' || *text == '\t') ++text;
    size_t length = strlen(text);
    while (length && (text[length - 1] == ' ' || text[length - 1] == '\t' || text[length - 1] == '\r' || text[length - 1] == '\n')) text[--length] = '\0';
    return text;
}

static BOOL IsIpAddress(const char *text)
{
    IN_ADDR ipv4;
    IN6_ADDR ipv6;
    return InetPtonA(AF_INET, text, &ipv4) == 1 || InetPtonA(AF_INET6, text, &ipv6) == 1;
}

static BOOL IsLocalBlockIp(const char *text)
{
    return _stricmp(text, "0.0.0.0") == 0 || _stricmp(text, "127.0.0.1") == 0 || _stricmp(text, "::1") == 0 || _stricmp(text, "::") == 0;
}

static BOOL CountedAdd(RuleSet *set, const char *host, const char *target, BOOL allowWildcard)
{
    char normalized[DOMAIN_CAP];
    if (NormalizeDomain(host, normalized, sizeof(normalized), allowWildcard, NULL)) ++g_parsedHosts;
    return RuleSet_Add(set, host, target, allowWildcard);
}

static void ParseSourceLine(const char *line, const HostSource *source, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected)
{
    char buffer[LINE_LIMIT];
    strncpy_s(buffer, sizeof(buffer), line, _TRUNCATE);
    char *comment = strchr(buffer, '#');
    if (comment) *comment = '\0';
    char *text = Trim(buffer);
    if (!*text || *text == '!' || *text == '[') return;
    char *tokens[128];
    size_t count = 0;
    char *context = NULL;
    for (char *token = strtok_s(text, " \t", &context); token && count < 128; token = strtok_s(NULL, " \t", &context)) tokens[count++] = token;
    if (!count) return;
    if (source->allowList) {
        const char *host = count > 1 && IsIpAddress(tokens[0]) ? tokens[1] : tokens[0];
        CountedAdd(allowed, host, NULL, TRUE);
        return;
    }
    if (count > 1 && IsIpAddress(tokens[0])) {
        const char *ip = tokens[0];
        if (IsLocalBlockIp(ip)) {
            for (size_t i = 1; i < count; ++i) CountedAdd(blocked, tokens[i], NULL, FALSE);
        } else if (source->redirectList) {
            for (size_t i = 1; i < count; ++i) CountedAdd(redirected, tokens[i], ip, FALSE);
        }
        return;
    }
    for (size_t i = 0; i < count; ++i) CountedAdd(blocked, tokens[i], NULL, FALSE);
}

static BOOL LoadLocalFileSource(HostSource *source, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected, wchar_t *error, size_t cchError)
{
    HANDLE file = CreateFileW(source->url, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) {
        _snwprintf_s(error, cchError, _TRUNCATE, L"Could not open the local source %s.", source->name);
        return FALSE;
    }
    LARGE_INTEGER size;
    FILETIME lastWrite = {0};
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 0 || size.QuadPart > SOURCE_LIMIT) {
        CloseHandle(file);
        _snwprintf_s(error, cchError, _TRUNCATE, L"The local source %s is larger than 32 MB or could not be read.", source->name);
        return FALSE;
    }
    if (!GetFileTime(file, NULL, NULL, &lastWrite)) ZeroMemory(&lastWrite, sizeof(lastWrite));
    size_t length = (size_t)size.QuadPart;
    char *buffer = (char *)malloc(length + 1);
    if (!buffer) {
        CloseHandle(file);
        _snwprintf_s(error, cchError, _TRUNCATE, L"Not enough memory to read %s.", source->name);
        return FALSE;
    }
    size_t offset = 0;
    BOOL ok = TRUE;
    while (offset < length) {
        DWORD wanted = length - offset > 1024u * 1024u ? 1024u * 1024u : (DWORD)(length - offset);
        DWORD received = 0;
        if (!ReadFile(file, buffer + offset, wanted, &received, NULL) || !received) { ok = FALSE; break; }
        offset += received;
    }
    CloseHandle(file);
    if (!ok) {
        free(buffer);
        _snwprintf_s(error, cchError, _TRUNCATE, L"Could not read the local source %s completely.", source->name);
        return FALSE;
    }
    buffer[length] = '\0';
    g_parsedHosts = 0;
    char *line = buffer;
    if (length >= 3 && (unsigned char)buffer[0] == 0xEF && (unsigned char)buffer[1] == 0xBB && (unsigned char)buffer[2] == 0xBF) line += 3;
    while (*line) {
        char *end = strchr(line, '\n');
        if (end) *end = '\0';
        if (strlen(line) < LINE_LIMIT) ParseSourceLine(line, source, blocked, allowed, redirected);
        if (!end) break;
        line = end + 1;
    }
    free(buffer);
    source->ruleCount = g_parsedHosts;
    source->onlineModified = FileTimeToUnix(&lastWrite);
    source->localModified = Blocklist_UnixNow();
    if (source->onlineModified > source->localModified) source->localModified = source->onlineModified;
    source->entityTag[0] = L'\0';
    return TRUE;
}

static BOOL DownloadSource(HostSource *source, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected, wchar_t *error, size_t cchError)
{
    if (source->localFile) return LoadLocalFileSource(source, blocked, allowed, redirected, error, cchError);
    HINTERNET session = InternetOpenW(L"AdAway for Windows", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
    if (!session) { _snwprintf_s(error, cchError, _TRUNCATE, L"Cannot initialize Windows internet services."); return FALSE; }
    DWORD timeout = 20000;
    InternetSetOptionW(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionW(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
    InternetSetOptionW(session, INTERNET_OPTION_SEND_TIMEOUT, &timeout, sizeof(timeout));
    HINTERNET request = InternetOpenUrlW(session, source->url, L"Accept: text/plain,*/*\r\n", (DWORD)-1L,
        INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_KEEP_CONNECTION | INTERNET_FLAG_SECURE, 0);
    if (!request) {
        _snwprintf_s(error, cchError, _TRUNCATE, L"Could not download %s. Check the connection or source URL.", source->name);
        InternetCloseHandle(session);
        return FALSE;
    }
    DWORD status = 0, statusSize = sizeof(status);
    if (HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &statusSize, NULL) && status >= 400) {
        _snwprintf_s(error, cchError, _TRUNCATE, L"%s returned HTTP %lu.", source->name, status);
        InternetCloseHandle(request); InternetCloseHandle(session); return FALSE;
    }
    DWORD contentLength = 0, lengthSize = sizeof(contentLength);
    if (HttpQueryInfoW(request, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &contentLength, &lengthSize, NULL) && contentLength > SOURCE_LIMIT) {
        _snwprintf_s(error, cchError, _TRUNCATE, L"%s is larger than 32 MB.", source->name);
        InternetCloseHandle(request); InternetCloseHandle(session); return FALSE;
    }

    ULONGLONG remoteModified = 0;
    wchar_t remoteTag[96];
    ReadResponseValidators(request, &remoteModified, remoteTag, _countof(remoteTag));
    g_parsedHosts = 0;
    char chunk[16384], line[LINE_LIMIT];
    size_t total = 0, lineLength = 0;
    BOOL overlong = FALSE, ok = TRUE, firstLine = TRUE;
    DWORD bytesRead = 0;
    for (;;) {
        if (!InternetReadFile(request, chunk, sizeof(chunk), &bytesRead)) { ok = FALSE; break; }
        if (!bytesRead) break;
        total += bytesRead;
        if (total > SOURCE_LIMIT) { ok = FALSE; break; }
        for (DWORD i = 0; i < bytesRead; ++i) {
            char c = chunk[i];
            if (c == '\n') {
                if (!overlong) {
                    line[lineLength] = '\0';
                    if (firstLine && lineLength >= 3 && (unsigned char)line[0] == 0xEF && (unsigned char)line[1] == 0xBB && (unsigned char)line[2] == 0xBF) { memmove(line, line + 3, lineLength - 2); lineLength -= 3; }
                    ParseSourceLine(line, source, blocked, allowed, redirected);
                }
                firstLine = FALSE;
                lineLength = 0; overlong = FALSE;
            } else if (!overlong) {
                if (lineLength + 1 >= sizeof(line)) overlong = TRUE;
                else line[lineLength++] = c;
            }
        }
    }
    if (ok && lineLength && !overlong) { line[lineLength] = '\0'; ParseSourceLine(line, source, blocked, allowed, redirected); }
    if (!ok) _snwprintf_s(error, cchError, _TRUNCATE, total > SOURCE_LIMIT ? L"%s exceeded the 32 MB source limit." : L"Could not read %s completely.", source->name);
    InternetCloseHandle(request);
    InternetCloseHandle(session);
    if (ok) {
        source->ruleCount = g_parsedHosts;
        source->localModified = Blocklist_UnixNow();
        source->onlineModified = remoteModified;
        wcsncpy_s(source->entityTag, _countof(source->entityTag), remoteTag, _TRUNCATE);
    }
    return ok;
}

BOOL Blocklist_CheckSources(Settings *settings, ApplyResult *result)
{
    HINTERNET session = NULL;
    int enabled = 0;
    Progress(L"Checking for update", NULL);
    for (int i = 0; i < settings->sourceCount; ++i) {
        HostSource *source = &settings->sources[i];
        if (!source->enabled) continue;
        ++enabled;
        Progress(L"Checking %s source for update", source->name);
        if (source->localFile) {
            HANDLE file = CreateFileW(source->url, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
            if (file == INVALID_HANDLE_VALUE) {
                _snwprintf_s(result->message, 512, _TRUNCATE, L"Could not open the local source %s.", source->name);
                if (session) InternetCloseHandle(session);
                return FALSE;
            }
            LARGE_INTEGER size;
            FILETIME lastWrite = {0};
            BOOL valid = GetFileSizeEx(file, &size) && size.QuadPart >= 0 && size.QuadPart <= SOURCE_LIMIT;
            if (valid && GetFileTime(file, NULL, NULL, &lastWrite)) source->onlineModified = FileTimeToUnix(&lastWrite);
            CloseHandle(file);
            if (!valid) {
                _snwprintf_s(result->message, 512, _TRUNCATE, L"The local source %s is larger than 32 MB or could not be read.", source->name);
                if (session) InternetCloseHandle(session);
                return FALSE;
            }
            continue;
        }
        if (_wcsnicmp(source->url, L"https://", 8) != 0) {
            _snwprintf_s(result->message, 512, _TRUNCATE, L"%s does not use HTTPS.", source->name);
            if (session) InternetCloseHandle(session);
            return FALSE;
        }
        if (!session) {
            session = InternetOpenW(L"AdAway for Windows", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0);
            if (!session) {
                _snwprintf_s(result->message, 512, _TRUNCATE, L"Cannot initialize Windows internet services.");
                return FALSE;
            }
            DWORD timeout = 20000;
            InternetSetOptionW(session, INTERNET_OPTION_CONNECT_TIMEOUT, &timeout, sizeof(timeout));
            InternetSetOptionW(session, INTERNET_OPTION_RECEIVE_TIMEOUT, &timeout, sizeof(timeout));
        }
        HINTERNET request = InternetOpenUrlW(session, source->url, L"Accept: text/plain,*/*\r\n", (DWORD)-1L,
            INTERNET_FLAG_RELOAD | INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_KEEP_CONNECTION | INTERNET_FLAG_SECURE, 0);
        if (!request) {
            _snwprintf_s(result->message, 512, _TRUNCATE, L"Could not reach %s. Check the connection or source URL.", source->name);
            InternetCloseHandle(session);
            return FALSE;
        }
        DWORD status = 0, statusSize = sizeof(status);
        BOOL hasStatus = HttpQueryInfoW(request, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &statusSize, NULL);
        if (hasStatus && status >= 400) {
            _snwprintf_s(result->message, 512, _TRUNCATE, L"%s returned HTTP %lu.", source->name, status);
            InternetCloseHandle(request);
            InternetCloseHandle(session);
            return FALSE;
        }
        /* Only the response headers are needed to decide whether the source is outdated. */
        ReadResponseValidators(request, &source->onlineModified, NULL, 0);
        InternetCloseHandle(request);
    }
    if (session) InternetCloseHandle(session);
    if (!enabled) {
        _snwprintf_s(result->message, 512, _TRUNCATE, L"No hosts sources are enabled.");
        return FALSE;
    }
    int upToDate = 0, outdated = 0;
    Blocklist_CountSources(settings, &upToDate, &outdated);
    result->updatedSources = upToDate;
    result->outdatedSources = outdated;
    if (outdated) _snwprintf_s(result->message, 512, _TRUNCATE, L"Source update available");
    else _snwprintf_s(result->message, 512, _TRUNCATE, L"No source update found");
    return TRUE;
}

static BOOL CopyRuleSet(const RuleSet *source, RuleSet *copy)
{
    for (size_t i = 0; i < source->count; ++i) {
        const Rule *rule = &source->items[i];
        char domain[DOMAIN_CAP + 3];
        if (rule->wildcard) _snprintf_s(domain, sizeof(domain), _TRUNCATE, "*.%s", rule->domain);
        else strncpy_s(domain, sizeof(domain), rule->domain, _TRUNCATE);
        if (!RuleSet_Add(copy, domain, rule->target[0] ? rule->target : NULL, TRUE)) return FALSE;
    }
    return TRUE;
}

static BOOL WriteRuleCache(const wchar_t *path, const RuleSet *set, BOOL redirected)
{
    wchar_t temp[MAX_PATH];
    if (_snwprintf_s(temp, MAX_PATH, _TRUNCATE, L"%s.tmp", path) < 0) return FALSE;
    HANDLE file = CreateFileW(temp, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return FALSE;
    BOOL ok = TRUE;
    for (size_t i = 0; ok && i < set->count; ++i) {
        const Rule *rule = &set->items[i];
        char domain[DOMAIN_CAP + 3], line[DOMAIN_CAP + IP_CAP + 16];
        if (rule->wildcard) _snprintf_s(domain, sizeof(domain), _TRUNCATE, "*.%s", rule->domain);
        else strncpy_s(domain, sizeof(domain), rule->domain, _TRUNCATE);
        if (redirected) _snprintf_s(line, sizeof(line), _TRUNCATE, "%s %s\r\n", rule->target, domain);
        else _snprintf_s(line, sizeof(line), _TRUNCATE, "%s\r\n", domain);
        DWORD length = (DWORD)strlen(line), written = 0;
        ok = WriteFile(file, line, length, &written, NULL) && written == length;
    }
    if (ok) ok = FlushFileBuffers(file);
    CloseHandle(file);
    if (ok) ok = MoveFileExW(temp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
    if (!ok) DeleteFileW(temp);
    return ok;
}

BOOL Blocklist_SaveSourceRules(const Settings *settings, const RuleSet *blocked, const RuleSet *allowed, const RuleSet *redirected)
{
    BOOL okBlocked = WriteRuleCache(settings->sourceBlockedPath, blocked, FALSE);
    BOOL okAllowed = WriteRuleCache(settings->sourceAllowedPath, allowed, FALSE);
    BOOL okRedirected = WriteRuleCache(settings->sourceRedirectedPath, redirected, TRUE);
    if (!okBlocked || !okAllowed || !okRedirected) {
        DeleteFileW(settings->sourceBlockedPath);
        DeleteFileW(settings->sourceAllowedPath);
        DeleteFileW(settings->sourceRedirectedPath);
        return FALSE;
    }
    return TRUE;
}

static void ParseCustomText(const wchar_t *text, BOOL allowList, RuleSet *blocked, RuleSet *allowed)
{
    char line[LINE_LIMIT];
    size_t used = 0;
    for (const wchar_t *p = text; ; ++p) {
        if (*p == L'\0' || *p == L'\n') {
            line[used] = '\0';
            if (used) {
                char *comment = strchr(line, '#'); if (comment) *comment = '\0';
                char *value = Trim(line);
                if (*value) {
                    if (allowList) RuleSet_Add(allowed, value, NULL, TRUE);
                    else {
                        HostSource custom = {0};
                        ParseSourceLine(value, &custom, blocked, allowed, &(RuleSet){0});
                    }
                }
            }
            used = 0;
            if (*p == L'\0') break;
        } else if (*p != L'\r' && used + 1 < sizeof(line)) {
            char utf8[5] = {0};
            WideCharToMultiByte(CP_UTF8, 0, p, 1, utf8, sizeof(utf8), NULL, NULL);
            size_t amount = strlen(utf8);
            if (used + amount < sizeof(line)) { memcpy(line + used, utf8, amount); used += amount; }
        }
    }
}

static void ParseCustomRedirectLine(char *line, RuleSet *redirected)
{
    char *comment = strchr(line, '#');
    if (comment) *comment = '\0';
    char *content = Trim(line);
    if (!*content) return;
    char *tokens[128]; size_t count = 0; char *context = NULL;
    for (char *token = strtok_s(content, " \t", &context); token && count < _countof(tokens); token = strtok_s(NULL, " \t", &context)) tokens[count++] = token;
    if (count < 2 || !IsIpAddress(tokens[0])) return;
    for (size_t i = 1; i < count; ++i) RuleSet_Add(redirected, tokens[i], tokens[0], FALSE);
}

static void ParseCustomRedirectText(const wchar_t *text, RuleSet *redirected)
{
    char line[LINE_LIMIT];
    size_t used = 0;
    for (const wchar_t *p = text; ; ++p) {
        if (*p == L'\0' || *p == L'\n') {
            line[used] = '\0';
            if (used) ParseCustomRedirectLine(line, redirected);
            used = 0;
            if (*p == L'\0') break;
        } else if (*p != L'\r' && used + 5 < sizeof(line)) {
            char utf8[5] = {0};
            int amount = WideCharToMultiByte(CP_UTF8, 0, p, 1, utf8, (int)sizeof(utf8), NULL, NULL);
            if (amount > 0 && used + (size_t)amount < sizeof(line)) {
                memcpy(line + used, utf8, (size_t)amount);
                used += (size_t)amount;
            }
        }
    }
}

static void DisableMatchingRules(RuleSet *rules, const RuleSet *disabled)
{
    for (size_t i = 0; i < disabled->count; ++i) {
        const Rule *item = &disabled->items[i];
        Rule *rule = FindMutableRule(rules, item->domain);
        if (!rule || rule->wildcard != item->wildcard) continue;
        if (item->target[0] && _stricmp(item->target, rule->target) != 0) continue;
        rule->enabled = FALSE;
    }
}

BOOL Blocklist_Build(Settings *settings, RuleSet *blocked, RuleSet *allowed, RuleSet *redirected,
    RuleSet *sourceBlocked, RuleSet *sourceAllowed, RuleSet *sourceRedirected, ApplyResult *result)
{
    g_ruleAddFailed = FALSE;
    WSADATA wsa;
    if (WSAStartup(MAKEWORD(2, 2), &wsa) != 0) { _snwprintf_s(result->message,512,_TRUNCATE,L"Windows networking could not be initialized."); return FALSE; }
    int enabled = 0;
    Progress(L"Retrieving sources", NULL);
    for (int i = 0; i < settings->sourceCount; ++i) {
        HostSource *source = &settings->sources[i];
        if (!source->enabled) continue;
        ++enabled;
        if (!source->localFile && _wcsnicmp(source->url, L"https://", 8) != 0) {
            _snwprintf_s(result->message, 512, _TRUNCATE, L"Only HTTPS blocklist sources are supported.");
            WSACleanup(); return FALSE;
        }
        Progress(source->localFile ? L"Reading source %s" : L"Downloading source %s", source->url);
        if (!DownloadSource(source, blocked, allowed, redirected, result->message, 512)) { WSACleanup(); return FALSE; }
        Progress(L"Parsing %s source", source->name);
        ++result->updatedSources;
    }
    Progress(L"Syncing rule database", NULL);
    if (!CopyRuleSet(blocked, sourceBlocked) || !CopyRuleSet(allowed, sourceAllowed) || !CopyRuleSet(redirected, sourceRedirected) || g_ruleAddFailed) {
        _snwprintf_s(result->message,512,_TRUNCATE,L"Not enough memory to prepare the source lists.");
        WSACleanup(); return FALSE;
    }
    RuleSet disabledBlocked,disabledAllowed,disabledRedirected,dummy;
    RuleSet_Init(&disabledBlocked);RuleSet_Init(&disabledAllowed);RuleSet_Init(&disabledRedirected);RuleSet_Init(&dummy);
    ParseCustomText(settings->sourceDisabledBlockedText,FALSE,&disabledBlocked,&dummy);
    ParseCustomText(settings->sourceDisabledAllowedText,TRUE,&dummy,&disabledAllowed);
    ParseCustomRedirectText(settings->sourceDisabledRedirectedText,&disabledRedirected);
    if (g_ruleAddFailed) {
        RuleSet_Free(&disabledBlocked);RuleSet_Free(&disabledAllowed);RuleSet_Free(&disabledRedirected);RuleSet_Free(&dummy);
        _snwprintf_s(result->message,512,_TRUNCATE,L"Not enough memory to read disabled source rules.");
        WSACleanup(); return FALSE;
    }
    DisableMatchingRules(blocked,&disabledBlocked);
    DisableMatchingRules(allowed,&disabledAllowed);
    DisableMatchingRules(redirected,&disabledRedirected);
    RuleSet_Free(&disabledBlocked);RuleSet_Free(&disabledAllowed);RuleSet_Free(&disabledRedirected);RuleSet_Free(&dummy);
    ParseCustomText(settings->allowedText, TRUE, blocked, allowed);
    ParseCustomText(settings->blockedText, FALSE, blocked, allowed);
    ParseCustomRedirectText(settings->redirectedText, redirected);
    if (g_ruleAddFailed) { _snwprintf_s(result->message,512,_TRUNCATE,L"The blocklists exceed available memory or the maximum rule limit."); WSACleanup(); return FALSE; }
    if (!blocked->count && !redirected->count) {
        _snwprintf_s(result->message, 512, _TRUNCATE, enabled ? L"No blocked or redirected host rules were found in the enabled sources or custom lists." : L"Enable a hosts source or add custom blocked domains first.");
        WSACleanup(); return FALSE;
    }
    RuleSet_Sort(sourceBlocked); RuleSet_Sort(sourceAllowed); RuleSet_Sort(sourceRedirected);
    RuleSet_Sort(blocked); RuleSet_Sort(allowed); RuleSet_Sort(redirected);
    if (g_ruleAddFailed) { _snwprintf_s(result->message,512,_TRUNCATE,L"The blocklists exceed available memory or the maximum rule limit."); WSACleanup(); return FALSE; }
    for (size_t i = 0; i < allowed->count; ++i) if (allowed->items[i].enabled) ++result->allowedCount;
    for (size_t i = 0; i < blocked->count; ++i) {
        if (blocked->items[i].enabled&&!RuleSet_IsAllowed(allowed, blocked->items[i].domain)) ++result->blockedCount;
    }
    for (size_t i = 0; i < redirected->count; ++i) {
        const char *domain = redirected->items[i].domain;
        if (redirected->items[i].enabled&&!RuleSet_IsAllowed(allowed, domain) && !RuleSet_Contains(blocked, domain)) ++result->redirectedCount;
    }
    WSACleanup();
    return TRUE;
}
