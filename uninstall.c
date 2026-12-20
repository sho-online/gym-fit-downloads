#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include <string.h>

int WINAPI wWinMain(HINSTANCE h, HINSTANCE p, PWSTR c, int s) {
    (void)h; (void)p; (void)c; (void)s;
    if (MessageBoxW(NULL, L"تشيل «شو جيم فِت» من الجهاز؟\nالبيانات اللي جوّه البرنامج على السيرفر مش هتتأثر.",
                    L"إلغاء تثبيت شو جيم فِت", MB_YESNO | MB_ICONQUESTION | MB_RTLREADING) != IDYES)
        return 0;

    wchar_t local[MAX_PATH], dir[MAX_PATH], f[MAX_PATH], up[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH], lnk[MAX_PATH];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH-1]=0;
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
    /* حذف المجلد كله بعد ما البرنامج يقفل — سكريبت جوّه المجلد نفسه عشان المسارات العربي تتحل بـ%~dp0 */
    wchar_t bat[MAX_PATH], cmd[MAX_PATH * 2];
    _snwprintf(bat, MAX_PATH, L"%s\\_un.bat", dir); bat[MAX_PATH-1]=0;
    HANDLE hf = CreateFileW(bat, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (hf != INVALID_HANDLE_VALUE) {
        const char *body =
            "@echo off\r\n"
            "timeout /t 2 /nobreak >nul\r\n"
            "cd /d \"%TEMP%\"\r\n"
            "for /l %%%%i in (1,1,15) do (\r\n"
            "  rmdir /s /q \"%~dp0\" 2>nul\r\n"
            "  if not exist \"%~dp0\" goto done\r\n"
            "  timeout /t 1 /nobreak >nul\r\n"
            ")\r\n"
            ":done\r\n"
            "del \"%~f0\"\r\n";
        DWORD wrote = 0;
        WriteFile(hf, body, (DWORD)strlen(body), &wrote, NULL);
        CloseHandle(hf);
        STARTUPINFOW si; PROCESS_INFORMATION pi;
        ZeroMemory(&si, sizeof(si)); si.cb = sizeof(si); si.dwFlags = STARTF_USESHOWWINDOW; si.wShowWindow = SW_HIDE;
        ZeroMemory(&pi, sizeof(pi));
        _snwprintf(cmd, MAX_PATH * 2, L"cmd.exe /c \"%s\"", bat); cmd[MAX_PATH*2-1]=0;
        if (CreateProcessW(NULL, cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi)) {
            CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
        }
    }
    MessageBoxW(NULL, L"اتشال. تقدر تقفل الرسالة دي.", L"شو جيم فِت", MB_OK | MB_ICONINFORMATION | MB_RTLREADING);
    return 0;
}
