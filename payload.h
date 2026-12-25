/* payload.h — قراءة حزمة WebView2 المدمجة في آخر الملف نفسه */
#ifndef GYM_PAYLOAD_H
#define GYM_PAYLOAD_H

#include <windows.h>
#include <stdio.h>

/* آخر ٢٤ بايت في الملف: 16 بايت علامة + 8 بايت حجم الحزمة */
static const unsigned char GYM_MAGIC[16] = { 'G','Y','M','F','I','T','P','A','Y','L','O','A','D','0','2','\0' };

static int payload_info(LONGLONG *offset, LONGLONG *size) {
    wchar_t self[MAX_PATH];
    if (!GetModuleFileNameW(NULL, self, MAX_PATH)) return 0;
    HANDLE h = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    LARGE_INTEGER fs;
    if (!GetFileSizeEx(h, &fs) || fs.QuadPart < 4096) { CloseHandle(h); return 0; }
    unsigned char tail[24];
    LARGE_INTEGER pos; pos.QuadPart = fs.QuadPart - 24;
    DWORD got = 0;
    if (!SetFilePointerEx(h, pos, NULL, FILE_BEGIN) || !ReadFile(h, tail, 24, &got, NULL) || got != 24) { CloseHandle(h); return 0; }
    for (int i = 0; i < 16; i++) if (tail[i] != GYM_MAGIC[i]) { CloseHandle(h); return 0; }
    LONGLONG n = 0;
    for (int i = 7; i >= 0; i--) n = (n << 8) | tail[16 + i];
    if (n <= 0 || n > fs.QuadPart - 24) { CloseHandle(h); return 0; }
    *size = n;
    *offset = fs.QuadPart - 24 - n;
    CloseHandle(h);
    return 1;
}

/* يكتب الحزمة (cab) في ملف */
static int payload_write(const wchar_t *dst) {
    LONGLONG off = 0, size = 0;
    if (!payload_info(&off, &size)) return 0;
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    HANDLE in = CreateFileW(self, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
    if (in == INVALID_HANDLE_VALUE) return 0;
    HANDLE out = CreateFileW(dst, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (out == INVALID_HANDLE_VALUE) { CloseHandle(in); return 0; }
    LARGE_INTEGER p; p.QuadPart = off;
    SetFilePointerEx(in, p, NULL, FILE_BEGIN);
    unsigned char *buf = (unsigned char *)malloc(1 << 20);
    int ok = buf ? 1 : 0;
    LONGLONG left = size;
    DWORD rd = 0, wr = 0;
    while (ok && left > 0) {
        DWORD chunk = (DWORD)(left > (1 << 20) ? (1 << 20) : left);
        if (!ReadFile(in, buf, chunk, &rd, NULL) || rd == 0) { ok = 0; break; }
        if (!WriteFile(out, buf, rd, &wr, NULL) || wr != rd) { ok = 0; break; }
        left -= rd;
    }
    if (buf) free(buf);
    CloseHandle(in); CloseHandle(out);
    if (!ok) DeleteFileW(dst);
    return ok;
}


/* هل محرك WebView2 (النسخة العامة evergreen) متسطب على الجهاز؟ */
static int webview2_evergreen_present(void) {
    const wchar_t *keys[2] = {
        L"SOFTWARE\\WOW6432Node\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}",
        L"SOFTWARE\\Microsoft\\EdgeUpdate\\Clients\\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}"
    };
    for (int i = 0; i < 2; i++) {
        HKEY k;
        if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, keys[i], 0, KEY_READ, &k) == ERROR_SUCCESS) {
            wchar_t pv[64];
            DWORD sz = sizeof(pv), type = 0;
            if (RegQueryValueExW(k, L"pv", NULL, &type, (BYTE *)pv, &sz) == ERROR_SUCCESS &&
                type == REG_SZ && pv[0] && wcscmp(pv, L"0.0.0.0") != 0) {
                RegCloseKey(k);
                return 1;
            }
            RegCloseKey(k);
        }
    }
    if (GetFileAttributesW(L"C:\\Program Files (x86)\\Microsoft\\EdgeWebView\\Application") != INVALID_FILE_ATTRIBUTES) return 1;
    return 0;
}

/* يشغّل حزمة الـbootstrapper المدمجة: بتنزّل مكوّن WebView2 من مايكروسوفت مرة واحدة */
static int payload_run_bootstrapper(int *exitCode) {
    wchar_t tmp[MAX_PATH], dst[MAX_PATH];
    if (!GetTempPathW(MAX_PATH, tmp)) return 0;
    _snwprintf(dst, MAX_PATH, L"%sgywv2boot.exe", tmp); dst[MAX_PATH - 1] = 0;
    if (!payload_write(dst)) return 0;
    wchar_t cmd[MAX_PATH + 64];
    _snwprintf(cmd, MAX_PATH + 64, L"\"%s\" /silent /install", dst); cmd[MAX_PATH + 63] = 0;
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    ZeroMemory(&pi, sizeof(pi));
    int ok = 0;
    if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
        WaitForSingleObject(pi.hProcess, 15 * 60 * 1000);
        DWORD code = 1;
        GetExitCodeProcess(pi.hProcess, &code);
        if (exitCode) *exitCode = (int)code;
        CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
        ok = (code == 0);
    }
    DeleteFileW(dst);
    return ok;
}

/* ينشئ المسار كله (المجلدات الأب كمان) */
static void ensure_dir(const wchar_t *path) {
    wchar_t tmp[MAX_PATH];
    wcsncpy(tmp, path, MAX_PATH - 1); tmp[MAX_PATH - 1] = 0;
    for (wchar_t *p = tmp + 1; *p; p++) {
        if (*p == L'\\') { *p = 0; CreateDirectoryW(tmp, NULL); *p = L'\\'; }
    }
    CreateDirectoryW(tmp, NULL);
}

/* فك ضغط cab بمجلد معيّن باستخدام expand.exe (موجود في ويندوز) */
static int expand_cab(const wchar_t *cab, const wchar_t *destDir) {
    ensure_dir(destDir);
    wchar_t cmd[1600];
    _snwprintf(cmd, 1600, L"\"%s\\expand.exe\" \"%s\" -F:* \"%s\"", L"C:\\Windows\\System32", cab, destDir);
    cmd[1599] = 0;
    STARTUPINFOW si; PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) return 0;
    WaitForSingleObject(pi.hProcess, 15 * 60 * 1000);
    DWORD code = 1;
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hProcess); CloseHandle(pi.hThread);
    return code == 0;
}

/* يدوّر على msedgewebview2.exe في مجلد أو مجلد فرعي واحد */
static int find_webview_runtime(const wchar_t *dir, wchar_t *out) {
    wchar_t p[MAX_PATH];
    _snwprintf(p, MAX_PATH, L"%s\\msedgewebview2.exe", dir); p[MAX_PATH - 1] = 0;
    if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { wcscpy(out, dir); return 1; }
    wchar_t pat[MAX_PATH];
    _snwprintf(pat, MAX_PATH, L"%s\\*", dir); pat[MAX_PATH - 1] = 0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return 0;
    int found = 0;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) continue;
        if (fd.cFileName[0] == L'.') continue;
        wchar_t sub[MAX_PATH];
        _snwprintf(sub, MAX_PATH, L"%s\\%s", dir, fd.cFileName); sub[MAX_PATH - 1] = 0;
        _snwprintf(p, MAX_PATH, L"%s\\msedgewebview2.exe", sub); p[MAX_PATH - 1] = 0;
        if (GetFileAttributesW(p) != INVALID_FILE_ATTRIBUTES) { wcscpy(out, sub); found = 1; break; }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    return found;
}

#endif
