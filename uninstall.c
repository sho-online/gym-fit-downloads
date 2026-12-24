#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>

/* يقتل أي عملية شغالة من جوّه مجلد التثبيت (GymFit.exe و محرك العرض msedgewebview2.exe)
   قبل الحذف، عشان الملفات تبقى مش مقفولة. */
static void KillInsideDir(const wchar_t *dir) {
    DWORD me = GetCurrentProcessId();
    size_t dl = wcslen(dir);
    for (int pass = 0; pass < 5; pass++) {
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
        Sleep(700);
    }
}

int WINAPI wWinMain(HINSTANCE h, HINSTANCE p, PWSTR c, int s) {
    (void)h; (void)p; (void)c; (void)s;
    if (MessageBoxW(NULL, L"تشيل «شو جيم فِت» من الجهاز؟\nالبيانات اللي جوّه البرنامج على السيرفر مش هتتأثر.",
                    L"إلغاء تثبيت شو جيم فِت", MB_YESNO | MB_ICONQUESTION | MB_RTLREADING) != IDYES)
        return 0;

    wchar_t local[MAX_PATH], dir[MAX_PATH], f[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH], lnk[MAX_PATH];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH-1]=0;

    /* البرنامج ومحرك العرض لازم يقفلوا الأول، وإلا runtime و webview بيفضلوا مقفولين */
    KillInsideDir(dir);

    _snwprintf(f, MAX_PATH, L"%s\\GymFit.exe", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);
    _snwprintf(f, MAX_PATH, L"%s\\icon.ico", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);
    _snwprintf(f, MAX_PATH, L"%s\\GymFit.lnk", dir); f[MAX_PATH-1]=0;
    DeleteFileW(f);
    _snwprintf(f, MAX_PATH, L"%s\\Uninstall.exe", dir); f[MAX_PATH-1]=0;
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

    /* السكريبت بيتكتب في %TEMP% مش جوّه المجلد، وبياخد مسار التثبيت كوسيط أول.
       كده مفيش مشكلة مع المسار المنتهي بشرطة ولا مع حذف السكريبت نفسه. */
    wchar_t temp[MAX_PATH], bat[MAX_PATH], cmd[MAX_PATH * 3];
    GetEnvironmentVariableW(L"TEMP", temp, MAX_PATH);
    if (!temp[0]) GetEnvironmentVariableW(L"LOCALAPPDATA", temp, MAX_PATH);
    _snwprintf(bat, MAX_PATH, L"%s\\_gymfit_un_%lu.bat", temp, (unsigned long)GetCurrentProcessId()); bat[MAX_PATH-1]=0;
    HANDLE hf = CreateFileW(bat, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf != INVALID_HANDLE_VALUE) {
        const char *body =
            "@echo off\r\n"
            "setlocal\r\n"
            "set \"TARGET=%~1\"\r\n"
            "timeout /t 1 /nobreak >nul\r\n"
            "for /l %%%%i in (1,1,120) do (\r\n"
            "  if not exist \"%TARGET%\" goto done\r\n"
            "  rmdir /s /q \"%TARGET%\" 2>nul\r\n"
            "  if not exist \"%TARGET%\" goto done\r\n"
            "  timeout /t 1 /nobreak >nul\r\n"
            ")\r\n"
            ":done\r\n"
            "reg delete \"HKCU\\Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GymFit\" /f >nul 2>&1\r\n"
            "del \"%~f0\"\r\n";
        DWORD wrote = 0;
        WriteFile(hf, body, (DWORD)strlen(body), &wrote, NULL);
        CloseHandle(hf);
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        ZeroMemory(&pi, sizeof(pi));
        _snwprintf(cmd, MAX_PATH * 3, L"cmd.exe /c \"\"%s\" \"%s\"\"", bat, dir); cmd[MAX_PATH*3-1]=0;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
    }
    MessageBoxW(NULL, L"اتشال. المجلد بيتفضّى في الخلفية خلال ثواني — تقدر تقفل الرسالة دي.",
                L"شو جيم فِت", MB_OK | MB_ICONINFORMATION | MB_RTLREADING);
    return 0;
}
