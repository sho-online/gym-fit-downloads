#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <stdio.h>
#include "WebView2.h"

static const wchar_t *APP_URL = L"https://gym-fit.nada3tia-1100.workers.dev";
static const wchar_t *APP_TITLE = L"شو جيم فِت";
static ICoreWebView2Controller *g_ctrl = NULL;
static ICoreWebView2 *g_web = NULL;
static HWND g_hwnd = NULL;
static int g_ready = 0;

static void resize_webview(void) {
    if (!g_ctrl) return;
    RECT rc; GetClientRect(g_hwnd, &rc);
    g_ctrl->lpVtbl->put_Bounds(g_ctrl, rc);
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
    if (FAILED(hr) || !env) { MessageBoxW(g_hwnd, L"مش قادر أشغّل محرك العرض (WebView2).\nاتأكد إن Microsoft Edge WebView2 Runtime متسطب.", APP_TITLE, MB_OK | MB_ICONERROR | MB_RTLREADING); return S_OK; }
    ch.iface.lpVtbl = NULL;
    /* build vtable */
    static ICoreWebView2CreateCoreWebView2ControllerCompletedHandlerVtbl vt;
    vt.QueryInterface = CtrlH_QueryInterface; vt.AddRef = CtrlH_AddRef; vt.Release = CtrlH_Release; vt.Invoke = CtrlH_Invoke;
    ch.iface.lpVtbl = &vt; ch.refs = 1;
    env->lpVtbl->CreateCoreWebView2Controller(env, g_hwnd, &ch.iface);
    return S_OK;
}

static HRESULT STDMETHODCALLTYPE CtrlH_Invoke(ICoreWebView2CreateCoreWebView2ControllerCompletedHandler *This, HRESULT hr, ICoreWebView2Controller *controller) {
    if (FAILED(hr) || !controller) return S_OK;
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
        wchar_t ud[MAX_PATH], path[MAX_PATH];
        GetEnvironmentVariableW(L"LOCALAPPDATA", ud, MAX_PATH);
        _snwprintf(path, MAX_PATH, L"%s\\GymFit\\webview", ud); path[MAX_PATH-1]=0;
        static EnvH eh;
        static ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandlerVtbl evt;
        evt.QueryInterface = EnvH_QueryInterface; evt.AddRef = EnvH_AddRef; evt.Release = EnvH_Release; evt.Invoke = EnvH_Invoke;
        eh.iface.lpVtbl = &evt; eh.refs = 1;
        HRESULT hr = CreateCoreWebView2EnvironmentWithOptions(NULL, path, NULL, &eh.iface);
        if (FAILED(hr)) MessageBoxW(h, L"WebView2 Runtime مش موجود على الجهاز.", APP_TITLE, MB_OK | MB_ICONERROR | MB_RTLREADING);
        return 0;
    }
    case WM_SIZE: resize_webview(); return 0;
    case WM_PAINT: {
        PAINTSTRUCT ps; HDC dc = BeginPaint(h, &ps);
        RECT rc; GetClientRect(h, &rc);
        HBRUSH b = CreateSolidBrush(RGB(10,10,12));
        FillRect(dc, &rc, b); DeleteObject(b);
        if (!g_ready) {
            SetBkMode(dc, TRANSPARENT);
            SetTextColor(dc, RGB(244,244,245));
            HFONT f = CreateFontW(-22, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Segoe UI");
            HGDIOBJ old = SelectObject(dc, f);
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

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hPrev; (void)cmd;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    WNDCLASSEXW wc; ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(RGB(10,10,12));
    wc.lpszClassName = L"GymFitShell";
    wc.hIcon = LoadIconW(hInst, MAKEINTRESOURCEW(1));
    wc.hIconSm = wc.hIcon;
    RegisterClassExW(&wc);
    HWND win = CreateWindowExW(0, L"GymFitShell", APP_TITLE, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, NULL, NULL, hInst, NULL);
    ShowWindow(win, show ? show : SW_SHOWMAXIMIZED);
    UpdateWindow(win);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    if (g_ctrl) g_ctrl->lpVtbl->Release(g_ctrl);
    if (g_web) g_web->lpVtbl->Release(g_web);
    CoUninitialize();
    return 0;
}
