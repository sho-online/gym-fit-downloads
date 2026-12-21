#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdarg.h>
#include "WebView2.h"
#include "payload.h"

#ifndef APP_URL_DEF
#define APP_URL_DEF L"https://gym-fit.nada3tia-1100.workers.dev"
#endif
#ifndef APP_TITLE_DEF
#define APP_TITLE_DEF L"شو جيم فيت — إدارة الجيم"
#endif
#ifndef APP_CLASS_DEF
#define APP_CLASS_DEF L"GymFitShell"
#endif
#ifndef APP_DATA_DEF
#define APP_DATA_DEF L"GymFit"
#endif
static const wchar_t *APP_URL = APP_URL_DEF;
static const wchar_t *APP_TITLE = APP_TITLE_DEF;
#define BAR_H 40

/* خط عربي جوّه البرنامج نفسه — مش معتمدين على خطوط الويندوز */
static void load_private_fonts(void) {
    const int ids[2] = { 2, 3 };
    const wchar_t *names[2] = { L"gymfit_r.ttf", L"gymfit_b.ttf" };
    wchar_t dir[MAX_PATH];
    GetTempPathW(MAX_PATH, dir);
    for (int i = 0; i < 2; i++) {
        HRSRC r = FindResourceW(NULL, MAKEINTRESOURCEW(ids[i]), RT_RCDATA);
        if (!r) continue;
        DWORD n = SizeofResource(NULL, r);
        HGLOBAL g = LoadResource(NULL, r);
        void *p = g ? LockResource(g) : NULL;
        if (!p || !n) continue;
        wchar_t path[MAX_PATH];
        _snwprintf(path, MAX_PATH, L"%s%s", dir, names[i]); path[MAX_PATH-1] = 0;
        HANDLE h = CreateFileW(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        DWORD w = 0; WriteFile(h, p, n, &w, NULL); CloseHandle(h);
        AddFontResourceExW(path, FR_PRIVATE, 0);
    }
}


/* ---------- محرك العرض: نستخدم النسخة اللي جوه البرنامج ---------- */
static wchar_t g_rtDir[MAX_PATH] = L"";

static void say_error(const wchar_t *msg) {
    MessageBoxW(NULL, msg, APP_TITLE, MB_OK | MB_ICONERROR | MB_RTLREADING);
}

static void rtlog(const wchar_t *fmt, ...) {
    wchar_t path[MAX_PATH], buf[1024];
    GetTempPathW(MAX_PATH, path);
    wcscat(path, L"gymfit-rt.log");
    FILE *f = _wfopen(path, L"a");
    if (!f) return;
    va_list ap; va_start(ap, fmt);
    vfwprintf(f, fmt, ap); va_end(ap);
    fwprintf(f, L"\n");
    fclose(f);
}

static int prepare_runtime(void) {
    wchar_t self[MAX_PATH], dir[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wcscpy(dir, self);
    wchar_t *sl = wcsrchr(dir, L'\\');
    if (sl) *sl = 0;

    wchar_t probe[MAX_PATH];
    /* 1) مجلد runtime جنب البرنامج (بعد التثبيت) */
    _snwprintf(probe, MAX_PATH, L"%s\\runtime", dir); probe[MAX_PATH-1]=0;
    if (find_webview_runtime(probe, g_rtDir)) return 1;
    /* 2) النسخة نفسها جنبه */
    if (find_webview_runtime(dir, g_rtDir)) return 1;
    /* 3) نسخة مثبتة من البرنامج الأساسي (للّوحة المحمولة) */
    wchar_t local[MAX_PATH];
    if (GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH)) {
        _snwprintf(probe, MAX_PATH, L"%s\\GymFit\\runtime", local); probe[MAX_PATH-1]=0;
        if (find_webview_runtime(probe, g_rtDir)) return 1;
        _snwprintf(probe, MAX_PATH, L"%s\\%s\\runtime", local, APP_DATA_DEF); probe[MAX_PATH-1]=0;
        if (find_webview_runtime(probe, g_rtDir)) return 1;
    }
    /* 4) لو الحزمة مدمجة في الملف: نفكها مرة واحدة */
    LONGLONG off = 0, size = 0;
    int hasPayload = payload_info(&off, &size);
    rtlog(L"runtime: dir=%s hasPayload=%d off=%lld size=%lld", dir, hasPayload, off, size);
    if (hasPayload) {
        wchar_t base[MAX_PATH], cab[MAX_PATH];
        if (!GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH)) GetTempPathW(MAX_PATH, base);
        _snwprintf(probe, MAX_PATH, L"%s\\%s\\runtime", base, APP_DATA_DEF); probe[MAX_PATH-1]=0;
        CreateDirectoryW(probe, NULL);
        _snwprintf(cab, MAX_PATH, L"%s\\webview2.cab", probe); cab[MAX_PATH-1]=0;
        int wrote = payload_write(cab);
        int exp = 0;
        if (wrote) { exp = expand_cab(cab, probe); DeleteFileW(cab); }
        int found = find_webview_runtime(probe, g_rtDir);
        rtlog(L"extract: probe=%s wrote=%d expand=%d found=%d rt=%s", probe, wrote, exp, found, g_rtDir);
        if (found) return 1;
    }
    return 0;
}

static ICoreWebView2Controller *g_ctrl = NULL;
static ICoreWebView2 *g_web = NULL;
static HWND g_hwnd = NULL;
static int g_ready = 0;
static int g_max = 0;
static int g_hot = 0; /* 0 none, 1 min, 2 max, 3 close */
#define BTN_W 46

static void btn_rects(HWND h, RECT *mn, RECT *mx, RECT *cl) {
    RECT rc; GetClientRect(h, &rc);
    /* RTL: buttons on the left */
    cl->left = 0; cl->right = BTN_W; cl->top = 0; cl->bottom = BAR_H;
    mx->left = BTN_W; mx->right = BTN_W * 2; mx->top = 0; mx->bottom = BAR_H;
    mn->left = BTN_W * 2; mn->right = BTN_W * 3; mn->top = 0; mn->bottom = BAR_H;
}

static void draw_bar(HWND h, HDC dc) {
    RECT rc; GetClientRect(h, &rc);
    RECT bar = { 0, 0, rc.right, BAR_H };
    HBRUSH bg = CreateSolidBrush(RGB(13, 13, 15));
    FillRect(dc, &bar, bg);
    DeleteObject(bg);
    /* خط فاصل */
    HPEN pen = CreatePen(PS_SOLID, 1, RGB(38, 38, 44));
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, BAR_H - 1, NULL); LineTo(dc, rc.right, BAR_H - 1);
    SelectObject(dc, op); DeleteObject(pen);
    /* الأيقونة */
    HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 22, 22, LR_DEFAULTCOLOR);
    if (ic) { DrawIconEx(dc, rc.right - 34, 9, ic, 22, 22, 0, NULL, DI_NORMAL); DestroyIcon(ic); }
    /* الاسم */
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(240, 240, 243));
    HFONT f = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
    HGDIOBJ old = SelectObject(dc, f);
    RECT tr = { 10, 0, rc.right - 44, BAR_H };
    DrawTextW(dc, APP_TITLE, -1, &tr, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_RTLREADING);
    /* الأزرار */
    RECT mn, mx, cl; btn_rects(h, &mn, &mx, &cl);
    const wchar_t *glyphs[3] = { L"\u2014", L"\u25A1", L"\u2715" };
    for (int i = 0; i < 3; i++) {
        RECT r = i == 0 ? mn : (i == 1 ? mx : cl);
        if (g_hot == i + 1) {
            HBRUSH hb = CreateSolidBrush(i == 2 ? RGB(196, 18, 38) : RGB(38, 38, 44));
            FillRect(dc, &r, hb); DeleteObject(hb);
        }
        SetTextColor(dc, RGB(226, 226, 230));
        DrawTextW(dc, glyphs[i], -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
    SelectObject(dc, old); DeleteObject(f);
}

static void resize_webview(void) {
    if (!g_ctrl) return;
    RECT rc; GetClientRect(g_hwnd, &rc);
    RECT wv = { 0, BAR_H, rc.right, rc.bottom };
    if (wv.bottom < BAR_H) wv.bottom = BAR_H;
    g_ctrl->lpVtbl->put_Bounds(g_ctrl, wv);
}

/* ---- environment handler ---- */
typedef struct { ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler iface; int refs; } EnvH;
static HRESULT STDMETHODCALLTYPE EnvH_QueryInterface(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This, REFIID riid, void **ppv) { *ppv = This; return S_OK; }
static ULONG STDMETHODCALLTYPE EnvH_AddRef(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This) { return 1; }
static ULONG STDMETHODCALLTYPE EnvH_Release(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This) { return 1; }

/* ---- controller handler ---- */
static HRESULT STDMETHODCALLTYPE CtrlH_Invoke(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, HRESULT hr, ICoreWebView2Controller *controller);
typedef struct { ICoreWebView2CreateCoreWebView2ControllerCompletedHandler iface; int refs; } CtrlH;
static HRESULT STDMETHODCALLTYPE CtrlH_QueryInterface(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, REFIID riid, void **ppv) { *ppv = This; return S_OK; }
static ULONG STDMETHODCALLTYPE CtrlH_AddRef(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This) { return 1; }
static ULONG STDMETHODCALLTYPE CtrlH_Release(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This) { return 1; }

static HRESULT STDMETHODCALLTYPE EnvH_Invoke(ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler *This, HRESULT hr, ICoreWebView2Environment *env) {
    static CtrlH ch;
    if (FAILED(hr) || !env) {
        say_error(L"مش قادر أشغّل محرك العرض اللي جوّه البرنامج.\nاقفل البرنامج وافتحه تاني، ولو المشكلة كملت ابعتلنا رسالة.");
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        return S_OK;
    }
    ch.iface.lpVtbl = NULL;
    /* build vtable */
    static ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl vt;
    vt.QueryInterface = CtrlH_QueryInterface; vt.AddRef = CtrlH_AddRef; vt.Release = CtrlH_Release; vt.Invoke = CtrlH_Invoke;
    ch.iface.lpVtbl = &vt; ch.refs = 1;
    env->lpVtbl->CreateCoreWebView2Controller(env, g_hwnd, &ch.iface);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE CtrlH_Invoke(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, HRESULT hr, ICoreWebView2Controller *controller) {
    if (FAILED(hr) || !controller) {
        say_error(L"مش قادر أفتح شاشة البرنامج.\nجرّب تشغّل البرنامج تاني.");
        PostMessageW(g_hwnd, WM_CLOSE, 0, 0);
        return S_OK;
    }
    g_ctrl = controller;
    g_ctrl->lpVtbl->AddRef(g_ctrl);
    g_ctrl->lpVtbl->get_CoreWebView2(g_ctrl, &g_web);
    resize_webview();
    g_ctrl->lpVtbl->put_IsVisible(g_ctrl, TRUE);
    if (g_web) {
        g_web->lpVtbl->Navigate(g_web, APP_URL);
        ICoreWebView2Settings *st = NULL;
        if (SUCCEEDED(g_web->lpVtbl->get_Settings(g_web, &st)) && st) {
            st->lpVtbl->put_AreDefaultContextMenusEnabled(st, FALSE);
            st->lpVtbl->put_AreDevToolsEnabled(st, FALSE);
            st->lpVtbl->put_IsStatusBarEnabled(st, FALSE);
            st->lpVtbl->Release(st);
        }
    }
    g_ready = 1;
    InvalidateRect(g_hwnd, NULL, TRUE);
    return S_OK;
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        g_hwnd = h;
        HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 32, 32, LR_DEFAULTCOLOR);
        if (ic) { SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)ic); SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)ic); }
        load_private_fonts();
        wchar_t ud[MAX_PATH], path[MAX_PATH];
        GetEnvironmentVariableW(L"LOCALAPPDATA", ud, MAX_PATH);
        _snwprintf(path, MAX_PATH, L"%s\\GymFit\\webview", ud); path[MAX_PATH-1]=0;
        static EnvH eh;
        static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl evt;
        evt.QueryInterface = EnvH_QueryInterface; evt.AddRef = EnvH_AddRef; evt.Release = EnvH_Release; evt.Invoke = EnvH_Invoke;
        eh.iface.lpVtbl = &evt; eh.refs = 1;
        if (g_rtDir[0]) SetEnvironmentVariableW(L"WEBVIEW2_BROWSER_EXECUTABLE_FOLDER", g_rtDir);
        HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(NULL, path, NULL, &eh.iface);
        if (FAILED(hr)) {
            wchar_t m[900];
            _snwprintf(m, 900, L"مش قادر أشغّل محرك العرض.\n\nمجلد النسخة: %s\nكود الخطأ: 0x%08lX\n\nجرّب تشغّل البرنامج تاني، ولو المشكلة كملت ابعت الرسالة دي للدعم.",
                       g_rtDir[0] ? g_rtDir : L"(النسخة المثبتة في ويندوز)", (unsigned long)hr);
            m[899] = 0;
            say_error(m);
            PostMessageW(h, WM_CLOSE, 0, 0);
        }
        return 0;
    }
    case WM_NCCALCSIZE:
        if (w) return 0;
        break;
    case WM_NCPAINT: return 0;
    case WM_NCHITTEST: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        ScreenToClient(h, &p);
        RECT rc; GetClientRect(h, &rc);
        RECT mn, mx, cl; btn_rects(h, &mn, &mx, &cl);
        if (PtInRect(&mn, p) || PtInRect(&mx, p) || PtInRect(&cl, p)) return HTCLIENT;
        if (p.y >= 0 && p.y < BAR_H) return HTCAPTION;
        return HTCLIENT;
    }
    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        RECT mn, mx, cl; btn_rects(h, &mn, &mx, &cl);
        int hot = 0;
        if (PtInRect(&mn, p)) hot = 1; else if (PtInRect(&mx, p)) hot = 2; else if (PtInRect(&cl, p)) hot = 3;
        if (hot != g_hot) { g_hot = hot; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_hot) { g_hot = 0; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        RECT mn, mx, cl; btn_rects(h, &mn, &mx, &cl);
        if (PtInRect(&cl, p)) { PostMessageW(h, WM_CLOSE, 0, 0); return 0; }
        if (PtInRect(&mx, p)) { ShowWindow(h, IsZoomed(h) ? SW_RESTORE : SW_MAXIMIZE); return 0; }
        if (PtInRect(&mn, p)) { ShowWindow(h, SW_MINIMIZE); return 0; }
        SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
        return 0;
    }
    case WM_GETMINMAXINFO: {
        HMONITOR mon = MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST);
        MONITORINFO mi; mi.cbSize = sizeof(mi);
        if (GetMonitorInfoW(mon, &mi)) {
            MINMAXINFO *mm = (MINMAXINFO *)l;
            mm->ptMaxPosition.x = mi.rcWork.left - mi.rcMonitor.left;
            mm->ptMaxPosition.y = mi.rcWork.top - mi.rcMonitor.top;
            mm->ptMaxSize.x = mi.rcWork.right - mi.rcWork.left;
            mm->ptMaxSize.y = mi.rcWork.bottom - mi.rcWork.top;
        }
        return 0;
    }
    case WM_SIZE: resize_webview(); InvalidateRect(h, NULL, FALSE); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(RGB(10,10,12));
        FillRect(dc, &rc, b); DeleteObject(b);
        draw_bar(h, dc);
        if (!g_ready) {
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(244,244,245));
            HFONT f = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
            HGDIOBJ old = SelectObject(dc, f);
            rc.top = BAR_H;
            DrawTextW(dc, L"بيحمّل شو جيم فِت…", -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            SelectObject(dc, old); DeleteObject(f);
        }
        EndPaint(h, &ps);
        return 0;
    }
    case WM_CLOSE:
        if (g_ctrl) g_ctrl->lpVtbl->Close(g_ctrl);
        DestroyWindow(h);
        return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

static VOID CALLBACK ready_watchdog(HWND h, UINT m, UINT_PTR id, DWORD t) {
    (void)m; (void)t;
    if (g_ready) { KillTimer(h, id); return; }
    KillTimer(h, id);
    say_error(L"البرنامج أخد وقت طويل ومفتحش.\nاقفله وافتحه تاني — ولو المشكلة كملت ابعتلنا رسالة.");
    PostMessageW(h, WM_CLOSE, 0, 0);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hPrev; (void)cmd;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    prepare_runtime();
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(10,10,12));
    wc.lpszClassName = APP_CLASS_DEF;
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);
    HWND win = CreateWindowExW(0, APP_CLASS_DEF, APP_TITLE, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, NULL, NULL, hInst, NULL);
    ShowWindow(win, (show == SW_SHOWMINIMIZED || show == SW_SHOWMINNOACTIVE) ? show : SW_SHOWNORMAL);
    UpdateWindow(win);
    SetTimer(win, 1, 45000, ready_watchdog);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_ctrl) g_ctrl->lpVtbl->Release(g_ctrl);
    if (g_web) g_web->lpVtbl->Release(g_web);
    CoUninitialize();
    return 0;
}
