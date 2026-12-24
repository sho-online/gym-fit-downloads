#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>

/* يقتل أي عملية شغالة من جوّه مجلد التثبيت (GymFit.exe و محرك العرض msedgewebview2.exe)
   عشان الملفات تبقى مش مقفولة. */
static void KillInsideDir(const wchar_t *dir) {
    DWORD me = GetCurrentProcessId();
    size_t dl = wcslen(dir);
    for (int pass = 0; pass < 6; pass++) {
        HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
        if (snap == INVALID_HANDLE_VALUE) return;
        PROCESSENTRY32W pe;
        ZeroMemory(&pe, sizeof(pe));
        pe.dwSize = sizeof(pe);
        int killed = 0;
        if (Process32FirstW(snap, &pe)) {
            do {
                if (pe.th32ProcessID == me) continue;
                HANDLE hp = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION | PROCESS_TERMINATE, FALSE, pe.th32ProcessID);
                if (!hp) continue;
                wchar_t path[MAX_PATH * 2];
                DWORD n = MAX_PATH * 2;
                if (QueryFullProcessImageNameW(hp, 0, path, &n) && n > dl) {
                    if (_wcsnicmp(path, dir, dl) == 0 && path[dl] == L'\\') {
                        if (TerminateProcess(hp, 1)) killed++;
                    }
                }
                CloseHandle(hp);
            } while (Process32NextW(snap, &pe));
        }
        CloseHandle(snap);
        if (!killed) return;
        Sleep(800);
    }
}

/* حذف شجرة كاملة، مع بادئة \\?\ عشان المسارات الطويلة بتاعة محرك العرض */
static void DeleteTree(const wchar_t *path) {
    wchar_t buf[MAX_PATH * 2];
    _snwprintf(buf, MAX_PATH * 2, L"\\\\?\\%s", path); buf[MAX_PATH*2-1]=0;
    WIN32_FIND_DATAW fd;
    wchar_t pat[MAX_PATH * 2];
    _snwprintf(pat, MAX_PATH * 2, L"%s\\*", buf); pat[MAX_PATH*2-1]=0;
    HANDLE h = FindFirstFileW(pat, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
            wchar_t child[MAX_PATH * 2];
            _snwprintf(child, MAX_PATH * 2, L"%s\\%s", buf, fd.cFileName); child[MAX_PATH*2-1]=0;
            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                DeleteTree(child);
                RemoveDirectoryW(child);
            } else {
                SetFileAttributesW(child, FILE_ATTRIBUTE_NORMAL);
                DeleteFileW(child);
            }
        } while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    RemoveDirectoryW(buf);
}

/* وضع التنظيف: النسخة اللي بتشتغل من %TEMP% بتمسح مجلد التثبيت كله */
static int CleanupMode(const wchar_t *dir) {
    wchar_t self[MAX_PATH * 2];
    GetModuleFileNameW(NULL, self, MAX_PATH * 2);
    for (int pass = 0; pass < 60; pass++) {
        KillInsideDir(dir);
        DeleteTree(dir);
        if (GetFileAttributesW(dir) == INVALID_FILE_ATTRIBUTES) break;
        Sleep(1000);
    }
    RegDeleteKeyW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GymFit");
    /* النسخة المؤقتة نفسها تتحذف مع إعادة التشغيل (ملف صغير في %TEMP%) */
    MoveFileExW(self, NULL, MOVEFILE_DELAY_UNTIL_REBOOT);
    return 0;
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE p, PWSTR c, int s) {
    (void)h; (void)p; (void)s;

    wchar_t local[MAX_PATH], dir[MAX_PATH], f[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH], lnk[MAX_PATH];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH-1]=0;

    /* لو اتشغلنا كنسخة تنظيف من %TEMP%: امسح المجلد كله واخرج */
    if (wcsstr(c, L"--cleanup") != NULL) return CleanupMode(dir);

    if (MessageBoxW(NULL, L"تشيل «شو جيم فِت» من الجهاز؟\nالبيانات اللي جوّه البرنامج على السيرفر مش هتتأثر.",
                    L"إلغاء تثبيت شو جيم فِت", MB_YESNO | MB_ICONQUESTION | MB_RTLREADING) != IDYES)
        return 0;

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

    /* ننسخ نفسنا في %TEMP% ونشغّل النسخة دي، عشان العملية الشغالة متبقاش جوّه المجلد */
    wchar_t temp[MAX_PATH], copy[MAX_PATH], self[MAX_PATH], cmd[MAX_PATH * 4];
    GetEnvironmentVariableW(L"TEMP", temp, MAX_PATH);
    if (!temp[0]) GetEnvironmentVariableW(L"LOCALAPPDATA", temp, MAX_PATH);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    _snwprintf(copy, MAX_PATH, L"%s\\gymfit-un_%lu.exe", temp, (unsigned long)GetCurrentProcessId()); copy[MAX_PATH-1]=0;
    if (CopyFileW(self, copy, FALSE)) {
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        ZeroMemory(&pi, sizeof(pi));
        _snwprintf(cmd, MAX_PATH * 4, L"\"%s\" --cleanup \"%s\"", copy, dir); cmd[MAX_PATH*4-1]=0;
        if (!CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            DeleteFileW(copy);
        } else {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
    }
    MessageBoxW(NULL, L"اتشال. المجلد بيتفضّى في الخلفية خلال ثواني — تقدر تقفل الرسالة دي.",
                L"شو جيم فِت", MB_OK | MB_ICONINFORMATION | MB_RTLREADING);
    return 0;
}
