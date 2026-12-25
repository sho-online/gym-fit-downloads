/* شو جيم فِت — مثبت بخطوات (ترحيب ← مكان التثبيت ← تقدم ← خلاصة) */
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <windowsx.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <objidl.h>
#include <shlguid.h>
#include <stdio.h>
#include <stdarg.h>
#include "payload.h"

extern const unsigned char launcher_data[];
extern const unsigned char launcher_end[];
extern const unsigned char uninst_data[];
extern const unsigned char uninst_end[];

#define CW 760
#define CH 520
#define TITLE_H 40
#define HEAD_H 92
#define FOOT_H 78

#define ID_PRIMARY 1
#define ID_BACK    2
#define ID_CANCEL  3
#define ID_CHANGE  4
#define ID_RUN     5

#define WM_STEP (WM_APP + 1)

static HWND g_hwnd = NULL;
static int g_page = 0;              /* 0 welcome, 1 location, 2 progress, 3 finish */
static int g_hover = 0;
static int g_steps_done = 0;        /* 0..3 */
static int g_installing = 0;
static int g_installed = 0;
static int g_run_after = 1;
static int g_failed = 0;
static wchar_t g_dir[MAX_PATH];
static wchar_t g_exe[MAX_PATH];
static wchar_t g_err[300];
static HFONT g_f_title = NULL, g_f_body = NULL, g_f_small = NULL, g_f_btn = NULL;


/* خط عربي جوّه المثبت نفسه — مش معتمدين على خطوط الويندوز */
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

/* ---------- ألوان الهوية ---------- */
static const COLORREF C_BG      = RGB(13, 13, 15);
static const COLORREF C_CARD    = RGB(21, 21, 25);
static const COLORREF C_LINE    = RGB(38, 38, 44);
static const COLORREF C_TXT     = RGB(240, 240, 243);
static const COLORREF C_DIM     = RGB(150, 150, 160);
static const COLORREF C_ACCENT  = RGB(35, 196, 128);
static const COLORREF C_ACCENT2 = RGB(24, 150, 96);

static void logf_(const char *fmt, ...) {
    wchar_t self[MAX_PATH], path[MAX_PATH];
    GetModuleFileNameW(NULL, self, MAX_PATH);
    wchar_t *sl = wcsrchr(self, L'\\');
    if (sl) *sl = 0;
    _snwprintf(path, MAX_PATH, L"%s\\setup-log.txt", self); path[MAX_PATH-1] = 0;
    FILE *f = _wfopen(path, L"a");
    if (!f) return;
    va_list ap; va_start(ap, fmt); vfprintf(f, fmt, ap); va_end(ap);
    fprintf(f, "\n"); fclose(f);
}

/* ---------- رسومات ---------- */
static void round_rect(HDC dc, RECT r, int rad, COLORREF fill, COLORREF border) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
}

static void txt(HDC dc, const wchar_t *s, RECT r, COLORREF col, HFONT f, UINT fmt) {
    HGDIOBJ o = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, col);
    DrawTextW(dc, s, -1, &r, fmt | DT_RTLREADING);
    SelectObject(dc, o);
}

static void btn_rect(int id, RECT *r) {
    int y = CH - FOOT_H + 20, h = 40, w = 132;
    switch (id) {
    case ID_PRIMARY: r->left = 26; r->right = 26 + w; break;
    case ID_BACK:    r->left = 26 + w + 10; r->right = 26 + 2 * w + 10; break;
    case ID_CANCEL:  r->left = CW - 26 - w; r->right = CW - 26; break;
    case ID_CHANGE:  r->left = CW - 26 - 120; r->right = CW - 26; r->top = 246; r->bottom = 246 + 38; return;
    case ID_RUN:     r->left = 26; r->right = CW - 26; r->top = 300; r->bottom = 344; return;
    default: r->left = r->right = r->top = r->bottom = 0; return;
    }
    r->top = y; r->bottom = y + h;
}

static int btn_visible(int id) {
    if (id == ID_PRIMARY) return !(g_page == 2 && !g_installed) || g_page == 3;
    if (id == ID_BACK) return g_page == 1;
    if (id == ID_CANCEL) return g_page < 3 && !g_installing;
    if (id == ID_CHANGE) return g_page == 1;
    if (id == ID_RUN) return g_page == 3;
    return 0;
}

static const wchar_t *primary_label(void) {
    if (g_page == 0) return L"التالي";
    if (g_page == 1) return L"تثبيت";
    if (g_page == 3) return L"إنهاء";
    return L"";
}

static void draw_button(HDC dc, int id) {
    if (!btn_visible(id)) return;
    RECT r; btn_rect(id, &r);
    int hot = (g_hover == id);
    const wchar_t *label = L"";
    if (id == ID_PRIMARY) label = primary_label();
    else if (id == ID_BACK) label = L"رجوع";
    else if (id == ID_CANCEL) label = L"إلغاء";
    else if (id == ID_CHANGE) label = L"تغيير…";

    if (id == ID_PRIMARY) {
        round_rect(dc, r, 10, hot ? C_ACCENT : C_ACCENT2, hot ? C_ACCENT : C_ACCENT2);
        txt(dc, label, r, RGB(6, 24, 16), g_f_btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    } else {
        round_rect(dc, r, 10, hot ? RGB(34, 34, 40) : C_CARD, C_LINE);
        txt(dc, label, r, C_TXT, g_f_btn, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_run_toggle(HDC dc) {
    if (!btn_visible(ID_RUN)) return;
    RECT r; btn_rect(ID_RUN, &r);
    round_rect(dc, r, 10, g_hover == ID_RUN ? RGB(30, 30, 36) : C_CARD, C_LINE);
    RECT box = { r.right - 52, r.top + 11, r.right - 12, r.bottom - 11 };
    round_rect(dc, box, 9, g_run_after ? C_ACCENT2 : RGB(50, 50, 58), g_run_after ? C_ACCENT : C_LINE);
    int cx = g_run_after ? box.left + 8 : box.right - 8;
    HBRUSH kb = CreateSolidBrush(g_run_after ? RGB(6, 24, 16) : RGB(220, 220, 226));
    HGDIOBJ ok2 = SelectObject(dc, kb);
    HPEN kp = CreatePen(PS_SOLID, 1, g_run_after ? C_ACCENT : C_LINE);
    HGDIOBJ okp = SelectObject(dc, kp);
    Ellipse(dc, cx - 8, (box.top + box.bottom) / 2 - 8, cx + 8, (box.top + box.bottom) / 2 + 8);
    SelectObject(dc, ok2); SelectObject(dc, okp); DeleteObject(kb); DeleteObject(kp);
    RECT tr = { r.left + 18, r.top, box.left - 14, r.bottom };
    txt(dc, L"تشغيل شو جيم فِت بعد التثبيت", tr, C_TXT, g_f_body, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

static void title_rects(RECT *mn, RECT *cl) {
    cl->left = 0; cl->right = 46; cl->top = 0; cl->bottom = TITLE_H;
    mn->left = 46; mn->right = 92; mn->top = 0; mn->bottom = TITLE_H;
}

static void draw_title(HDC dc) {
    RECT bar = { 0, 0, CW, TITLE_H };
    HBRUSH b = CreateSolidBrush(RGB(10, 10, 12));
    FillRect(dc, &bar, b); DeleteObject(b);
    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, TITLE_H - 1, NULL); LineTo(dc, CW, TITLE_H - 1);
    SelectObject(dc, op); DeleteObject(pen);
    HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 20, 20, LR_DEFAULTCOLOR);
    if (ic) { DrawIconEx(dc, CW - 30, 10, ic, 20, 20, 0, NULL, DI_NORMAL); DestroyIcon(ic); }
    RECT tr = { 10, 0, CW - 40, TITLE_H };
    txt(dc, L"تثبيت شو جيم فِت", tr, C_DIM, g_f_small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT mn, cl; title_rects(&mn, &cl);
    const wchar_t *gl[2] = { L"\u2715", L"\u2014" };
    RECT rr[2]; rr[0] = cl; rr[1] = mn;
    for (int i = 0; i < 2; i++) {
        if (g_hover == (i == 0 ? 101 : 102)) {
            HBRUSH hb = CreateSolidBrush(i == 0 ? RGB(196, 18, 38) : RGB(38, 38, 44));
            FillRect(dc, &rr[i], hb); DeleteObject(hb);
        }
        txt(dc, gl[i], rr[i], RGB(226, 226, 230), g_f_small, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static void draw_head(HDC dc) {
    RECT hd = { 0, 0, CW, HEAD_H };
    HBRUSH b = CreateSolidBrush(RGB(10, 10, 12));
    FillRect(dc, &hd, b); DeleteObject(b);
    HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 44, 44, LR_DEFAULTCOLOR);
    if (ic) { DrawIconEx(dc, CW - 26 - 44, 22, ic, 44, 44, 0, NULL, DI_NORMAL); DestroyIcon(ic); }
    RECT t1 = { 26, 20, CW - 90, 52 };
    txt(dc, L"شو جيم فِت", t1, C_TXT, g_f_title, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    RECT t2 = { 26, 50, CW - 90, 76 };
    txt(dc, L"إدارة الجيم — المثبت", t2, C_DIM, g_f_small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, HEAD_H - 1, NULL); LineTo(dc, CW, HEAD_H - 1);
    SelectObject(dc, op); DeleteObject(pen);
}

static void draw_foot(HDC dc) {
    HPEN pen = CreatePen(PS_SOLID, 1, C_LINE);
    HGDIOBJ op = SelectObject(dc, pen);
    MoveToEx(dc, 0, CH - FOOT_H, NULL); LineTo(dc, CW, CH - FOOT_H);
    SelectObject(dc, op); DeleteObject(pen);
    draw_button(dc, ID_PRIMARY);
    draw_button(dc, ID_BACK);
    draw_button(dc, ID_CANCEL);
    draw_button(dc, ID_CHANGE);
    draw_run_toggle(dc);
}

static void draw_page0(HDC dc) {
    RECT t = { 26, 132, CW - 26, 176 };
    txt(dc, L"أهلًا بيك في شو جيم فِت", t, C_TXT, g_f_title, DT_RIGHT | DT_SINGLELINE);
    RECT b1 = { 26, 182, CW - 26, 240 };
    txt(dc, L"المثبت ده هيحط برنامج إدارة الجيم على الجهاز، ويعمل اختصار على الديسكتوب وفي قائمة البرامج.", b1, C_DIM, g_f_body, DT_RIGHT | DT_WORDBREAK);
    RECT b2 = { 26, 250, CW - 26, 300 };
    txt(dc, L"دقيقة واحدة، ومحتاج نت مرة واحدة وقت التثبيت عشان ينزّل مكوّن Windows الإضافي.", b2, C_DIM, g_f_body, DT_RIGHT | DT_WORDBREAK);
    RECT card = { 26, 318, CW - 26, 402 };
    round_rect(dc, card, 12, C_CARD, C_LINE);
    RECT ct = { card.left + 18, card.top + 12, card.right - 18, card.bottom - 12 };
    txt(dc, L"الخطوات: مكان التثبيت ← نسخ الملفات ← الاختصارات ← خلاصة.", ct, C_DIM, g_f_small, DT_RIGHT | DT_WORDBREAK);
}

static void draw_page1(HDC dc) {
    RECT t = { 26, 128, CW - 26, 168 };
    txt(dc, L"فين تحب تحط البرنامج؟", t, C_TXT, g_f_title, DT_RIGHT | DT_SINGLELINE);
    RECT card = { 26, 182, CW - 26 - 130, 234 };
    round_rect(dc, card, 10, C_CARD, C_LINE);
    RECT pt = { card.left + 14, card.top, card.right - 14, card.bottom };
    txt(dc, g_dir, pt, C_TXT, g_f_body, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
    RECT n1 = { 26, 288, CW - 26, 322 };
    txt(dc, L"المساحة المطلوبة حوالي ٣ ميجا. الاختصارات بتتعمل على الديسكتوب وفي قائمة البرامج.", n1, C_DIM, g_f_small, DT_RIGHT | DT_WORDBREAK);
    RECT n2 = { 26, 330, CW - 26, 396 };
    txt(dc, L"البرنامج بيتسطب للمستخدم الحالي بس، ومش محتاج صلاحيات أدمن.", n2, C_DIM, g_f_small, DT_RIGHT | DT_WORDBREAK);
}

static void draw_page2(HDC dc) {
    RECT t = { 26, 128, CW - 26, 168 };
    txt(dc, g_failed ? L"التثبيت وقف" : (g_installed ? L"خلصنا" : L"بيتم التثبيت…"), t, g_failed ? RGB(240, 120, 120) : C_TXT, g_f_title, DT_RIGHT | DT_SINGLELINE);
    RECT bar = { 26, 190, CW - 26, 204 };
    round_rect(dc, bar, 7, C_CARD, C_LINE);
    int pct = g_steps_done * 100 / 4;
    if (pct > 0) {
        RECT fill = bar; fill.right = bar.left + (bar.right - bar.left) * pct / 100;
        if (fill.right > fill.left + 4) round_rect(dc, fill, 7, C_ACCENT2, C_ACCENT2);
    }
    const wchar_t *steps[4] = { L"نسخ ملفات البرنامج", L"تجهيز محرك العرض (WebView2)", L"عمل الاختصارات", L"تسجيل البرنامج في الجهاز" };
    for (int i = 0; i < 4; i++) {
        RECT row = { 26, 222 + i * 42, CW - 26, 256 + i * 42 };
        int done = i < g_steps_done;
        COLORREF c = done ? C_TXT : C_DIM;
        round_rect(dc, row, 10, C_CARD, C_LINE);
        RECT mark = { row.right - 44, row.top + 10, row.right - 16, row.bottom - 10 };
        txt(dc, done ? L"✓" : L"•", mark, done ? C_ACCENT : C_DIM, g_f_body, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        RECT lbl = { row.left + 16, row.top, row.right - 52, row.bottom };
        txt(dc, steps[i], lbl, c, g_f_body, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
    }
    if (g_failed) {
        RECT e = { 26, 400, CW - 26, 452 };
        txt(dc, g_err[0] ? g_err : L"حصل خطأ وأنا بكتب الملفات. جرّب تشغّل المثبت تاني.", e, RGB(240, 140, 140), g_f_small, DT_RIGHT | DT_WORDBREAK);
    }
}

static void draw_page3(HDC dc) {
    RECT t = { 26, 128, CW - 26, 172 };
    txt(dc, L"تم التثبيت بنجاح ✓", t, C_ACCENT, g_f_title, DT_RIGHT | DT_SINGLELINE);
    RECT b1 = { 26, 180, CW - 26, 226 };
    txt(dc, L"البرنامج جاهز على الجهاز، والاختصارات اتعملت.", b1, C_DIM, g_f_body, DT_RIGHT | DT_WORDBREAK);
    RECT card = { 26, 244, CW - 26, 288 };
    round_rect(dc, card, 10, C_CARD, C_LINE);
    RECT pt = { card.left + 14, card.top, card.right - 14, card.bottom };
    txt(dc, g_exe, pt, C_DIM, g_f_small, DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_PATH_ELLIPSIS);
}

static void paint(HWND h) {
    PAINTSTRUCT ps;
    HDC dc = BeginPaint(h, &ps);
    HDC mem = CreateCompatibleDC(dc);
    HBITMAP bmp = CreateCompatibleBitmap(dc, CW, CH + TITLE_H);
    HGDIOBJ ob = SelectObject(mem, bmp);
    RECT all = { 0, 0, CW, CH + TITLE_H };
    HBRUSH bg = CreateSolidBrush(C_BG);
    FillRect(mem, &all, bg); DeleteObject(bg);
    draw_title(mem);
    SetViewportOrgEx(mem, 0, TITLE_H, NULL);
    draw_head(mem);
    if (g_page == 0) draw_page0(mem);
    else if (g_page == 1) draw_page1(mem);
    else if (g_page == 2) draw_page2(mem);
    else draw_page3(mem);
    draw_foot(mem);
    SetViewportOrgEx(mem, 0, 0, NULL);
    BitBlt(dc, 0, 0, CW, CH + TITLE_H, mem, 0, 0, SRCCOPY);
    SelectObject(mem, ob); DeleteObject(bmp); DeleteDC(mem);
    EndPaint(h, &ps);
}

/* ---------- التثبيت ---------- */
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
static int make_shortcut(const wchar_t *lnk, const wchar_t *target, const wchar_t *icon, const wchar_t *workdir) {
    wchar_t parent[MAX_PATH];
    wcsncpy(parent, lnk, MAX_PATH - 1); parent[MAX_PATH - 1] = 0;
    wchar_t *bs = wcsrchr(parent, L'\\');
    if (bs) { *bs = 0; CreateDirectoryW(parent, NULL); }
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; int ok = 0;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) {
        sl->lpVtbl->SetPath(sl, target);
        sl->lpVtbl->SetWorkingDirectory(sl, workdir);
        sl->lpVtbl->SetIconLocation(sl, icon, 0);
        sl->lpVtbl->SetDescription(sl, L"شو جيم فِت — إدارة الجيم");
        if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
            ok = SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE));
            pf->lpVtbl->Release(pf);
        }
        sl->lpVtbl->Release(sl);
    }
    return ok;
}

static DWORD WINAPI install_thread(LPVOID p) {
    (void)p;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);   /* الاختصارات محتاجة COM على نفس الثريد */
    wchar_t exe[MAX_PATH], une[MAX_PATH], ico[MAX_PATH], lnk[MAX_PATH], desk[MAX_PATH], sm[MAX_PATH], self[MAX_PATH], src[MAX_PATH];
    CreateDirectoryW(g_dir, NULL);
    _snwprintf(exe, MAX_PATH, L"%s\\GymFit.exe", g_dir); exe[MAX_PATH - 1] = 0;
    _snwprintf(une, MAX_PATH, L"%s\\Uninstall.exe", g_dir); une[MAX_PATH - 1] = 0;
    _snwprintf(ico, MAX_PATH, L"%s\\icon.ico", g_dir); ico[MAX_PATH - 1] = 0;
    logf_("=== install dir=%ls", g_dir);

    /* 1: الملفات */
    if (!write_blob(exe, launcher_data, launcher_end)) {
        wcscpy(g_err, L"مش قادر أكتب ملف البرنامج في المكان ده. جرّب مكان تاني.");
        PostMessageW(g_hwnd, WM_STEP, 99, 0);
        CoUninitialize();
        return 0;
    }
    write_blob(une, uninst_data, uninst_end);
    GetModuleFileNameW(NULL, self, MAX_PATH);
    PathRemoveFileSpecW(self);
    _snwprintf(src, MAX_PATH, L"%s\\icon.ico", self); src[MAX_PATH - 1] = 0;
    if (!CopyFileW(src, ico, FALSE)) wcscpy(ico, exe);
    Sleep(300);
    PostMessageW(g_hwnd, WM_STEP, 1, 0);

    /* 2: محرك العرض — بننزّل مكوّن WebView2 من مايكروسوفت مرة واحدة لو مش موجود */
    {
        wchar_t rt[MAX_PATH], probe[MAX_PATH];
        _snwprintf(rt, MAX_PATH, L"%s\\runtime", g_dir); rt[MAX_PATH-1]=0;
        int have = find_webview_runtime(rt, probe);
        LONGLONG off = 0, size = 0;
        int hasPayload = payload_info(&off, &size);
        logf_("runtime: local=%d payload=%d evergreen=%d", have, hasPayload, webview2_evergreen_present());
        if (!have && !webview2_evergreen_present()) {
            int code = -1;
            int ran = hasPayload ? payload_run_bootstrapper(&code) : 0;
            int after = webview2_evergreen_present();
            logf_("runtime: bootstrapper ran=%d code=%d present_after=%d", ran, code, after);
            if (!after) {
                wcscpy(g_err, L"محتاج نت مرة واحدة عشان ينزّل مكوّن Windows الإضافي (WebView2). وصّل النت وجرّب تاني.");
                PostMessageW(g_hwnd, WM_STEP, 99, 0);
                CoUninitialize();
                return 0;
            }
        }
    }
    PostMessageW(g_hwnd, WM_STEP, 2, 0);

    /* 2: الاختصارات */
    logf_("shortcuts: desktop=%d programs=%d", desktop_dir(desk), programs_dir(sm));
    if (desk[0]) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", desk); lnk[MAX_PATH - 1] = 0;
        if (!make_shortcut(lnk, exe, ico, g_dir)) {
            _snwprintf(lnk, MAX_PATH, L"%s\\GymFit.lnk", desk); lnk[MAX_PATH - 1] = 0;
            make_shortcut(lnk, exe, ico, g_dir);
        }
    }
    if (programs_dir(sm)) {
        _snwprintf(lnk, MAX_PATH, L"%s\\شو جيم فِت.lnk", sm); lnk[MAX_PATH - 1] = 0;
        if (!make_shortcut(lnk, exe, ico, g_dir)) {
            _snwprintf(lnk, MAX_PATH, L"%s\\GymFit.lnk", sm); lnk[MAX_PATH - 1] = 0;
            make_shortcut(lnk, exe, ico, g_dir);
        }
    }
    Sleep(300);
    PostMessageW(g_hwnd, WM_STEP, 3, 0);

    /* 3: السجل */
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\GymFit",
                        0, NULL, 0, KEY_WRITE, NULL, &k, NULL) == ERROR_SUCCESS) {
        const wchar_t *name = L"شو جيم فِت — إدارة الجيم";
        const wchar_t *ver = L"1.0.0";
        const wchar_t *pub = L"SHO";
        RegSetValueExW(k, L"DisplayName", 0, REG_SZ, (const BYTE *)name, (DWORD)((wcslen(name) + 1) * 2));
        RegSetValueExW(k, L"DisplayVersion", 0, REG_SZ, (const BYTE *)ver, (DWORD)((wcslen(ver) + 1) * 2));
        RegSetValueExW(k, L"Publisher", 0, REG_SZ, (const BYTE *)pub, (DWORD)((wcslen(pub) + 1) * 2));
        RegSetValueExW(k, L"DisplayIcon", 0, REG_SZ, (const BYTE *)ico, (DWORD)((wcslen(ico) + 1) * 2));
        RegSetValueExW(k, L"InstallLocation", 0, REG_SZ, (const BYTE *)g_dir, (DWORD)((wcslen(g_dir) + 1) * 2));
        RegSetValueExW(k, L"UninstallString", 0, REG_SZ, (const BYTE *)une, (DWORD)((wcslen(une) + 1) * 2));
        DWORD one = 1;
        RegSetValueExW(k, L"NoModify", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegSetValueExW(k, L"NoRepair", 0, REG_DWORD, (const BYTE *)&one, sizeof(one));
        RegCloseKey(k);
    }
    wcscpy(g_exe, exe);
    Sleep(300);
    PostMessageW(g_hwnd, WM_STEP, 4, 0);
    CoUninitialize();
    return 0;
}

static void browse_folder(void) {
    BROWSEINFOW bi;
    ZeroMemory(&bi, sizeof(bi));
    wchar_t name[MAX_PATH] = L"";
    bi.lpszTitle = L"اختار المكان اللي تحب تحط فيه البرنامج";
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE | BIF_USENEWUI;
    LPITEMIDLIST pidl = SHBrowseForFolderW(&bi);
    if (!pidl) return;
    if (SHGetPathFromIDListW(pidl, name)) {
        wchar_t chosen[MAX_PATH];
        wcscpy(chosen, name);
        int n = (int)wcslen(chosen);
        if (n > 6 && _wcsicmp(chosen + n - 6, L"GymFit") != 0 && chosen[n - 1] != L'\\') {
            wcscat(chosen, L"\\GymFit");
        } else if (n > 0 && chosen[n - 1] == L'\\') {
            wcscat(chosen, L"GymFit");
        }
        wcscpy(g_dir, chosen);
        InvalidateRect(g_hwnd, NULL, FALSE);
    }
    CoTaskMemFree(pidl);
}

static void go_page(int p) {
    g_page = p;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void start_install(void) {
    g_installing = 1;
    g_steps_done = 0;
    g_page = 2;
    CreateThread(NULL, 0, install_thread, NULL, 0, NULL);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void finish(void) {
    if (g_run_after && g_exe[0]) ShellExecuteW(NULL, L"open", g_exe, NULL, NULL, SW_SHOWNORMAL);
    DestroyWindow(g_hwnd);
}

static void click(int id) {
    if (id == ID_CANCEL) { DestroyWindow(g_hwnd); return; }
    if (id == ID_CHANGE) { browse_folder(); return; }
    if (id == ID_RUN) { g_run_after = !g_run_after; InvalidateRect(g_hwnd, NULL, FALSE); return; }
    if (id == ID_BACK) { if (g_page == 1) go_page(0); return; }
    if (id == ID_PRIMARY) {
        if (g_page == 0) go_page(1);
        else if (g_page == 1) start_install();
        else if (g_page == 3) finish();
    }
}

static LRESULT CALLBACK WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    switch (m) {
    case WM_CREATE: {
        HICON ic = (HICON)LoadImageW(GetModuleHandleW(NULL), MAKEINTRESOURCEW(1), IMAGE_ICON, 48, 48, LR_DEFAULTCOLOR);
        if (ic) { SendMessageW(h, WM_SETICON, ICON_BIG, (LPARAM)ic); SendMessageW(h, WM_SETICON, ICON_SMALL, (LPARAM)ic); }
        load_private_fonts();
        g_f_title = CreateFontW(-26, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
        g_f_body  = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
        g_f_small = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
        g_f_btn   = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Tajawal");
        return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_PAINT: paint(h); return 0;
    case WM_STEP:
        if (w == 99) { g_failed = 1; g_installing = 0; InvalidateRect(h, NULL, FALSE); return 0; }
        g_steps_done = (int)w;
        if (g_steps_done >= 4) { g_installing = 0; g_installed = 1; g_page = 3; }
        InvalidateRect(h, NULL, FALSE);
        return 0;
    case WM_MOUSEMOVE: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        int old = g_hover, hit = 0;
        if (p.y < TITLE_H) {
            RECT mn, cl; title_rects(&mn, &cl);
            if (PtInRect(&cl, p)) hit = 101; else if (PtInRect(&mn, p)) hit = 102;
            if (hit != old) { g_hover = hit; InvalidateRect(h, NULL, FALSE); }
            TRACKMOUSEEVENT tm0 = { sizeof(tm0), TME_LEAVE, h, 0 };
            TrackMouseEvent(&tm0);
            return 0;
        }
        p.y -= TITLE_H;
        int ids[5] = { ID_PRIMARY, ID_BACK, ID_CANCEL, ID_CHANGE, ID_RUN };
        for (int i = 0; i < 5; i++) {
            if (!btn_visible(ids[i])) continue;
            RECT r; btn_rect(ids[i], &r);
            if (PtInRect(&r, p)) { hit = ids[i]; break; }
        }
        if (hit != old) { g_hover = hit; InvalidateRect(h, NULL, FALSE); }
        TRACKMOUSEEVENT tm = { sizeof(tm), TME_LEAVE, h, 0 };
        TrackMouseEvent(&tm);
        return 0;
    }
    case WM_MOUSELEAVE: if (g_hover) { g_hover = 0; InvalidateRect(h, NULL, FALSE); } return 0;
    case WM_LBUTTONDOWN: {
        POINT p = { GET_X_LPARAM(l), GET_Y_LPARAM(l) };
        if (p.y < TITLE_H) {
            RECT mn, cl; title_rects(&mn, &cl);
            if (PtInRect(&cl, p)) { DestroyWindow(h); return 0; }
            if (PtInRect(&mn, p)) { ShowWindow(h, SW_MINIMIZE); return 0; }
            SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0);
            return 0;
        }
        p.y -= TITLE_H;
        int ids[5] = { ID_PRIMARY, ID_BACK, ID_CANCEL, ID_CHANGE, ID_RUN };
        for (int i = 0; i < 5; i++) {
            if (!btn_visible(ids[i])) continue;
            RECT r; btn_rect(ids[i], &r);
            if (PtInRect(&r, p)) { click(ids[i]); return 0; }
        }
        /* اسحب النافذة من الهيدر */
        if (p.y < HEAD_H) { SendMessageW(h, WM_NCLBUTTONDOWN, HTCAPTION, 0); }
        return 0;
    }
    case WM_SETCURSOR: {
        POINT p; GetCursorPos(&p); ScreenToClient(h, &p);
        if (p.y < TITLE_H) {
            RECT mn, cl; title_rects(&mn, &cl);
            if (PtInRect(&cl, p) || PtInRect(&mn, p)) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
            break;
        }
        p.y -= TITLE_H;
        int ids[5] = { ID_PRIMARY, ID_BACK, ID_CANCEL, ID_CHANGE, ID_RUN };
        for (int i = 0; i < 5; i++) {
            if (!btn_visible(ids[i])) continue;
            RECT r; btn_rect(ids[i], &r);
            if (PtInRect(&r, p)) { SetCursor(LoadCursorW(NULL, IDC_HAND)); return TRUE; }
        }
        break;
    }
    case WM_KEYDOWN:
        if (w == VK_RETURN) { if (btn_visible(ID_PRIMARY)) click(ID_PRIMARY); return 0; }
        if (w == VK_ESCAPE) { if (btn_visible(ID_CANCEL)) click(ID_CANCEL); return 0; }
        if (w == VK_BACK) { if (btn_visible(ID_BACK)) click(ID_BACK); return 0; }
        return 0;
    case WM_CLOSE:
        if (g_installing) return 0;
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, m, w, l);
}

int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show) {
    (void)hPrev; (void)show;
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    wchar_t local[MAX_PATH] = L"";
    GetEnvironmentVariableW(L"LOCALAPPDATA", local, MAX_PATH);
    _snwprintf(g_dir, MAX_PATH, L"%s\\GymFit", local); g_dir[MAX_PATH - 1] = 0;
    logf_("setup start, dir=%ls cmd=%ls", g_dir, cmd ? cmd : L"");

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hbrBackground = CreateSolidBrush(C_BG);
    wc.lpszClassName = L"GymFitSetup2";
    RegisterClassExW(&wc);

    int x = (GetSystemMetrics(SM_CXSCREEN) - CW) / 2;
    if (x < 0) x = 0;
    int y = (GetSystemMetrics(SM_CYSCREEN) - (CH + TITLE_H)) / 2;
    if (y < 0) y = 0;
    g_hwnd = CreateWindowExW(0, L"GymFitSetup2", L"تثبيت شو جيم فِت", WS_POPUP,
        x, y, CW, CH + TITLE_H, NULL, NULL, hInst, NULL);
    ShowWindow(g_hwnd, SW_SHOW);
    SetForegroundWindow(g_hwnd);
    SetFocus(g_hwnd);
    UpdateWindow(g_hwnd);
    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    CoUninitialize();
    return 0;
}
