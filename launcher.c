#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>

static const wchar_t *APP_URL = L"https://gym-fit.nada3tia-1100.workers.dev";
static const wchar_t *APP_NAME = L"شو جيم فِت";

static int file_exists(const wchar_t *p) {
    DWORD a = GetFileAttributesW(p);
    return (a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY));
}

static void join(wchar_t *out, size_t n, const wchar_t *a, const wchar_t *b) {
    _snwprintf(out, n, L"%s\\%s", a, b);
    out[n - 1] = 0;
}

static int find_browser(wchar_t *out, size_t n) {
    wchar_t base[MAX_PATH];
    wchar_t cand[MAX_PATH];
    const wchar_t *subs[] = {
        L"Microsoft\\Edge\\Application\\msedge.exe",
        L"Google\\Chrome\\Application\\chrome.exe"
    };
    int pass;
    /* Program Files / Program Files (x86) / LocalAppData */
    for (pass = 0; pass < 3; pass++) {
        int i;
        for (i = 0; i < 2; i++) {
            if (pass == 0) { if (!GetEnvironmentVariableW(L"ProgramFiles(x86)", base, MAX_PATH)) continue; }
            else if (pass == 1) { if (!GetEnvironmentVariableW(L"ProgramFiles", base, MAX_PATH)) continue; }
            else { if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) continue; }
            join(cand, MAX_PATH, base, subs[i]);
            if (file_exists(cand)) { wcsncpy(out, cand, n - 1); out[n - 1] = 0; return 1; }
        }
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hInst; (void)hPrev; (void)cmd; (void)show;
    HANDLE mtx = CreateMutexW(NULL, TRUE, L"GymFitAppSingleInstance");
    if (mtx && GetLastError() == ERROR_ALREADY_EXISTS) return 0;

    wchar_t browser[MAX_PATH];
    wchar_t local[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);

    if (!find_browser(browser, MAX_PATH)) {
        ShellExecuteW(NULL, L"open", APP_URL, NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }

    wchar_t profile[MAX_PATH];
    _snwprintf(profile, MAX_PATH, L"%s\\GymFit\\profile", local);
    profile[MAX_PATH - 1] = 0;
    /* ensure dirs exist */
    wchar_t dir[MAX_PATH];
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH - 1] = 0;
    CreateDirectoryW(dir, NULL);
    CreateDirectoryW(profile, NULL);

    wchar_t cl[MAX_PATH * 4];
    _snwprintf(cl, MAX_PATH * 4,
        L"\"%s\" --app=\"%s\" --user-data-dir=\"%s\" --window-size=1440,900 "
        L"--no-first-run --no-default-browser-check --disable-features=Translate,MediaRouter "
        L"--app-auto-launched",
        browser, APP_URL, profile);
    cl[MAX_PATH * 4 - 1] = 0;

    STARTUPINFOW si;
    PROCESS_INFORMATION pi;
    ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si);
    ZeroMemory(&pi, sizeof(pi));
    if (!CreateProcessW(browser, cl, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) {
        ShellExecuteW(NULL, L"open", APP_URL, NULL, NULL, SW_SHOWNORMAL);
        return 0;
    }
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    if (mtx) CloseHandle(mtx);
    return 0;
}
