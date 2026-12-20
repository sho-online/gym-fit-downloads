#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objidl.h>
#include <shlguid.h>
#include <stdio.h>
#include <stdarg.h>


extern const unsigned char launcher_data[];
extern const unsigned char launcher_end[];
extern const unsigned char uninst_data[];
extern const unsigned char uninst_end[];

static HWND gBtnOpen = NULL, gBtnClose = NULL, gText = NULL;
static wchar_t gTarget[MAX_PATH];

static void set_text(const wchar_t *t) { if (gText) SetWindowTextW(gText, t); }

#ifdef QUIET
static void logf_(const char *fmt, ...) { (void)fmt; }
#else
static void logf_(const char *fmt, ...) {
    wchar_t self[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t *sl = wcsrchr(self, L'\\');
    if (sl) *sl = 0;
    _snwprintf(path, MAX_PATH, L"%s\\setup-log.txt", self); path[MAX_PATH-1]=0;
    FILE *f = _wfopen(path, L"a");
    if (!f) return;
    va_list ap; va_start(ap, fmt);
    vfprintf(f, fmt, ap); va_end(ap);
    fprintf(f, "\n");
    fclose(f);
}
#endif
static int desktop_dir(wchar_t *out) {
    if (SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, out) == S_OK) return 1;
    wchar_t up[MAX_PATH];
    if (GetEnvironmentVariableW(L"USERPROFILE", up, MAX_PATH)) { _snwprintf(out, MAX_PATH, L"%s\\Desktop", up); return 1; }
    return 0;
}
static int programs_dir(wchar_t *out) {
    if (SHGetFolderPathW(NULL, CSIDL_PROGRAMS, NULL, 0, out) == S_OK) return 1;
    wchar_t ap[MAX_PATH];
    if (GetEnvironmentVariableW(L"APPDATA", ap, MAX_PATH)) {
        _snwprintf(out, MAX_PATH, L"%s\\Microsoft\\Windows\\Start Menu\\Programs", ap);
        return 1;
    }
    return 0;
}

static int write_blob(const wchar_t *path, const unsigned char *data, const unsigned char *end) {
    DWORD n = (DWORD)(end - data), wrote = 0;
    HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return 0;
    BOOL ok = WriteFile(h, data, n, &wrote, NULL);
    CloseHandle(h);
    return ok && wrote == n;
}

static int copy_file(const wchar_t *src, const wchar_t *dst) {
    return CopyFileW(src, dst, FALSE) ? 1 : 0;
}

/* إنشاء اختصار .lnk */
static int make_shortcut(const wchar_t *lnk, const wchar_t *target, const wchar_t *icon, const wchar_t *workdir) {
    {   /* اتأكد إن فولدر الاختصار موجود */
        wchar_t parent[MAX_PATH];
        wcsncpy(parent, lnk, MAX_PATH - 1); parent[MAX_PATH-1] = 0;
        wchar_t *bs = wcsrchr(parent, L'\\');
        if (bs) { *bs = 0; CreateDirectoryW(parent, NULL); }
        logf_("  parent=%d attrs=%lx", (int)wcslen(parent), (unsigned long)GetFileAttributesW(parent));
    }
    IShellLinkW *sl = NULL;
    IPersistFile *pf = NULL;
    int ok = 0;
    HRESULT hc = CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl);
    logf_("  CoCreateInstance hr=0x%lx", (unsigned long)hc);
    if (SUCCEEDED(hc)) {
        sl->lpVtbl->SetPath(sl, target);
        sl->lpVtbl->SetWorkingDirectory(sl, workdir);
        sl->lpVtbl->SetIconLocation(sl, icon, 0);
        sl->lpVtbl->SetDescription(sl, L"شو جيم فِت");
        HRESULT hq = sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf);
        logf_("  QueryInterface hr=0x%lx", (unsigned long)hq);
        if (SUCCEEDED(hq)) {
            HRESULT hs = pf->lpVtbl->Save(pf, lnk, TRUE);
            logf_("  Save hr=0x%lx", (unsigned long)hs);
            ok = SUCCEEDED(hs);
            pf->lpVtbl->Release(pf);
        }
        sl->lpVtbl->Release(sl);
    }
    return ok;
}

static void install(HWND hwnd) {
    wchar_t local[MAX_PATH] = L"", dir[MAX_PATH], exe[MAX_PATH], une[MAX_PATH], ico[MAX_PATH], lnk[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH];
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(dir, MAX_PATH, L"%s\\GymFit", local); dir[MAX_PATH-1]=0;
    CreateDirectoryW(dir, NULL);

    _snwprintf(exe, MAX_PATH, L"%s\\GymFit.exe", dir); exe[MAX_PATH-1]=0;
    _snwprintf(une, MAX_PATH, L"%s\\Uninstall.exe", dir); une[MAX_PATH-1]=0;
    _snwprintf(ico, MAX_PATH, L"%s\\icon.ico", dir); ico[MAX_PATH-1]=0;

    logf_("=== setup start dir=%ls", dir);
    set_text(L"بيحط الملفات…");
    if (!write_blob(exe, launcher_data, launcher_end)) { set_text(L"مش قادر أكتب ملف البرنامج."); return; }
    write_blob(une, uninst_data, uninst_end);
    /* الأيقونة من الملف اللي جنب المثبت */
    wchar_t self[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    PathRemoveFileSpecW(self);
    _snwprintf(lnk, MAX_PATH, L"%s\\icon.ico", self); lnk[MAX_PATH-1]=0;
    if (!copy_file(lnk, ico)) {
        /* لو مش موجودة، الأيقونة هتكون جوه الـexe نفسه */
        wcscpy(ico, exe);
    }

    set_text(L"بيعمل الاختصارات…");
    if (desktop_dir(desk)) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", desk); lnk[MAX_PATH-1]=0;
        if (!make_shortcut(lnk, exe, ico, dir)) {
            _snwprintf(lnk, MAX_PATH, L"%s\\GymFit.lnk", desk); lnk[MAX_PATH-1]=0;
            logf_("desktop arabic failed, ascii retry=%d", make_shortcut(lnk, exe, ico, dir));
        }
    } else logf_("desktop dir NOT found");
    if (programs_dir(sm)) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", sm); lnk[MAX_PATH-1]=0;
        if (!make_shortcut(lnk, exe, ico, dir)) {
            _snwprintf(lnk, MAX_PATH, L"%s\\GymFit.lnk", sm); lnk[MAX_PATH-1]=0;
            logf_("startmenu arabic failed, ascii retry=%d", make_shortcut(lnk, exe, ico, dir));
        }
    } else logf_("programs dir NOT found");

    set_text(L"بيسجل البرنامج في قائمة البرامج…");
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GymFit",
                        0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        const wchar_t *name = L"شو جيم فِت";
        RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)name, (DWORD)((wcslen(name) + 1) * 2));
        const wchar_t *ver = L"1.0.0";
        RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)ver, (DWORD)((wcslen(ver) + 1) * 2));
        const wchar_t *pub = L"SHO";
        RegSetValueExW(k, L"Publisher", 0, REG_SZ, (const BYTE *)pub, (DWORD)((wcslen(pub) + 1) * 2));
        RegSetValueExW(k, L"DisplayIcon", 0, REG_SZ, (const BYTE *)ico, (DWORD)((wcslen(ico) + 1) * 2));
        RegSetValueExW(k, L"InstallLocation", 0, REG_SZ, (const BYTE *)dir, (DWORD)((wcslen(dir) + 1) * 2));
        RegSetValueExW(k, L"UninstallString", 0, REG_SZ, (const BYTE *)une, (DWORD)((wcslen(une) + 1) * 2));
        DWORD one = 1;
        RegSetValueExW(k, L"NoModify", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegCloseKey(k);
    }
    wcscpy(gTarget, exe);
    logf_("registry written, target=%ls", exe);
    set_text(L"تم التثبيت ✓");
    EnableWindow(gBtnOpen, TRUE);
}

static void launch(void) {
    if (!gTarget[0]) return;
    ShellExecuteW(NULL, L"open", gTarget, NULL, NULL, SW_SHOWNORMAL);
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
        if (ic) {
            SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)ic);
            SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)ic);
        }
        gText = CreateWindowExW(0, L"STATIC", L"بيتم التثبيت…", WS_CHILD | WS_VISIBLE | SS_CENTER | SS_NOPREFIX,
            20, 40, 360, 40, h, NULL, NULL, NULL);
        gBtnOpen = CreateWindowExW(0, L"BUTTON", L"افتح البرنامج", WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
            40, 110, 150, 38, h, (HMENU)1, NULL, NULL);
        gBtnClose = CreateWindowExW(0, L"BUTTON", L"إغلاق", WS_CHILD | WS_VISIBLE | WS_TABSTOP,
            210, 110, 150, 38, h, (HMENU)2, NULL, NULL);
        EnableWindow(gBtnOpen, FALSE);
        install(h);
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(w) == 1) { launch(); DestroyWindow(h); }
        else if (LOWORD(w) == 2) DestroyWindow(h);
        return 0;
    case WM_CLOSE:
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hPrev; (void)cmd; (void)show;
    HRESULT hrco = CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    logf_("CoInitializeEx hr=%ld", (long)hrco);
    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(14, 14, 17));
    wc.lpszClassName = L"GymFitSetup";
    RegisterClassExW(&wc);

    int w = 400, h = 200;
    int x = (GetSystemMetrics(SM_CXSCREEN) - w) / 2;
    int y = (GetSystemMetrics(SM_CYSCREEN) - h) / 2;
    HWND win = CreateWindowExW(0, L"GymFitSetup", L"تثبيت شو جيم فِت", WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        x, y, w, h, NULL, NULL, hInst, NULL);
    ShowWindow(win, SW_SHOW);
    UpdateWindow(win);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    CoUninitialize();
    return 0;
}
