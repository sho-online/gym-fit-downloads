#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

static FILE *g_log = NULL;
static void Log(const wchar_t *fmt, ...) {
    if (!g_log) {
        wchar_t p[MAX_PATH];
        GetEnvironmentVariableW(L"TEMP", p, MAX_PATH);
        if (!p[0]) GetEnvironmentVariableW(L"LOCALAPPDATA", p, MAX_PATH);
        wcscat(p, L"\\gymfit-uninstall.log");
        g_log = _wfopen(p, L"a, ccs=UTF-8");
        if (!g_log) return;
    }
    va_list a; va_start(a, fmt);
    vfwprintf(g_log, fmt, a);
    va_end(a);
    fwprintf(g_log, L"\n");
    fflush(g_log);
}

/* يقتل أي عملية شغالة من جوّه مجلد التثبيت (GymFit.exe و محرك العرض msedgewebview2.exe) */
static int KillInsideDir(const wchar_t *dir) {
    DWORD me = GetCurrentProcessId();
    size_t dl = wcslen(dir);
    int total = 0;
    for (int pass = 0; pass < 6; pass++) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) break;
        PROCESSENTRY32W pe; ZeroMemory(&pe, sizeof(pe)); pe.dwSize = sizeof(pe);
        int killed = 0;
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == me) continue;
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (!hp) continue;
                wchar_t path[MAX_PATH * 2]; DWORD n = MAX_PATH * 2;
                if (QueryFullProcessImageNameW(hp, 0, path, &n) && n > dl) {
                    if (_wcsnicmp(path, dir, dl) == 0 && path[dl] == L'\\') {
                        if (TerminateProcess(hp, 1)) killed++;
                    }
                }
                CloseHandle(hp);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        total += killed;
        if (!killed) break;
        Sleep(800);
    }
    Log(L"kill_inside_dir=%d", total);
    return total;
}

/* حذف شجرة كاملة. المسار بيوصل هنا بالبادئة \\?\ مرة واحدة بس، والتفريع بيمرّرها زي ما هي. */
static int g_files = 0, g_dirs = 0, g_failed = 0;
static void DeleteTreePrefixed(const wchar_t *prefixed) {
    wchar_t pat[MAX_PATH * 4];
    _snwprintf(pat, MAX_PATH * 4, L"%s\\*", prefixed); pat[MAX_PATH*4-1]=0;
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) { g_failed++; return; }
    do {
        if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
        wchar_t child[MAX_PATH * 4];
        _snwprintf(child, MAX_PATH * 4, L"%s\\%s", prefixed, fd.cFileName); child[MAX_PATH*4-1]=0;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
            DeleteTreePrefixed(child);
            if (RemoveDirectoryW(child)) g_dirs++; else g_failed++;
        } else {
            SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
            if (DeleteFileW(child)) g_files++; else g_failed++;
        }
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE p, PWSTR c, int s) {
    (void)h; (void)p; (void)c; (void)s;

    wchar_t local[MAX_PATH], dir[MAX_PATH], f[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH], lnk[MAX_PATH];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH-1]=0;
    Log(L"---- uninstall start dir=%s", dir);

    if (MessageBoxW(NULL, L"تشيل «شو جيم فِت» من الجهاز؟\nالبيانات اللي جوّه البرنامج على السيرفر مش هتتأثر.",
                    L"إلغاء تثبيت شو جيم فِت", MB_YESNO | MB_ICONQUESTION | MB_RTLREADING) != IDYES) {
        Log(L"cancelled by user");
        return 0;
    }

    KillInsideDir(dir);

    _snwprintf(f, MAX_PATH, L"%s\\GymFit.exe", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);
    _snwprintf(f, MAX_PATH, L"%s\\icon.ico", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);
    _snwprintf(f, MAX_PATH, L"%s\\GymFit.lnk", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);

    if (SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk) == S_OK) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", desk); lnk[MAX_PATH-1]=0;
        DeleteFileW(lnk);
    }
    if (SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, sm) == S_OK) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", sm); lnk[MAX_PATH-1]=0;
        DeleteFileW(lnk);
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت", sm); lnk[MAX_PATH-1]=0;
        RemoveDirectoryW(lnk);
    }
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GymFit");

    /* نحذف الشجرة كلها من نفس العملية (مفيش سكريبت ولا عملية تانية)، وبعدين ننقل
       ملف الإزالة الشغّال بره المجلد عشان نقدر نحذف المجلد نفسه. */
    for (int pass = 0; pass < 20; pass++) {
        g_files = g_dirs = g_failed = 0;
        wchar_t pre[MAX_PATH * 2];
        _snwprintf(pre, MAX_PATH * 2, L"\\\\?\\%s", dir); pre[MAX_PATH*2-1]=0;
        DeleteTreePrefixed(pre);
        Log(L"pass=%d files=%d dirs=%d failed=%d", pass, g_files, g_dirs, g_failed);
        if (g_files == 0 && g_failed == 0) break;
        KillInsideDir(dir);
        Sleep(700);
    }

    wchar_t temp[MAX_PATH], moved[MAX_PATH], self[MAX_PATH];
    GetEnvironmentVariableW(L"TEMP", temp, MAX_PATH);
    if (!temp[0]) GetEnvironmentVariableW(L"LOCALAPPDATA", temp, MAX_PATH);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    _snwprintf(moved, MAX_PATH, L"%s\\gymfit-un_%lu.exe", temp, (unsigned long)GetCurrentProcessId()); moved[MAX_PATH-1]=0;
    BOOL ok = MoveFileExW(self, moved, MOVEFILE_REPLACE_EXISTING);
    Log(L"move_self=%d err=%lu", ok, ok ? 0 : GetLastError());
    BOOL rd = RemoveDirectoryW(dir);
    Log(L"remove_dir=%d err=%lu exists=%d", rd, rd ? 0 : GetLastError(), GetFileAttributesW(dir) != INVALID_FILE_ATTRIBUTES);
    if (ok) MoveFileExW(moved, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);

    MessageBoxW(NULL, L"اتشال. تقدر تقفل الرسالة دي.", L"شو جيم فِت", MB_OK | MB_ICONINFORMATION | MB_RTLREADING);
    return 0;
}
