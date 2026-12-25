/* aula-switch: global hotkeys for AULA Hall-effect keyboard profiles. */
#if defined(__MINGW32__) && !defined(__USE_MINGW_ANSI_STDIO)
#define __USE_MINGW_ANSI_STDIO 1
#endif
#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#include <windows.h>
#include <windowsx.h>
#include <setupapi.h>
#include <hidsdi.h>
#include <shellapi.h>
#include <dwmapi.h>
#include <wchar.h>
#include <string.h>

#ifdef _MSC_VER
#pragma comment(lib, "setupapi.lib")
#pragma comment(lib, "hid.lib")
#pragma comment(lib, "dwmapi.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#endif

#define WM_TRAY        (WM_APP + 1)
#define WM_REC_KEY     (WM_APP + 2)
#define WM_REC_ESC     (WM_APP + 3)
#define WM_REC_CLEAR   (WM_APP + 4)
#define WM_CHORD       (WM_APP + 5)

/* ---- palette ---- */
#define BG_TOP       RGB(21, 21, 28)
#define BG_BOT       RGB(13, 13, 17)
#define CARD         RGB(28, 28, 35)
#define CARD_ACTIVE  RGB(36, 36, 48)
#define CARD_BORDER  RGB(46, 46, 58)
#define CHIP         RGB(44, 44, 55)
#define CHIP_HOVER   RGB(60, 60, 74)
#define KEYCAP       RGB(54, 54, 68)
#define KEYCAP_EDGE  RGB(84, 84, 104)
#define BTN          RGB(48, 48, 60)
#define BTN_HOVER    RGB(66, 66, 82)
#define ACCENT       RGB(99, 102, 241)
#define ACCENT_HOVER RGB(122, 125, 255)
#define INK          RGB(240, 240, 246)
#define MUTED        RGB(146, 146, 162)
#define GREEN        RGB(74, 222, 128)
#define RED          RGB(248, 113, 113)
#define DIVIDER      RGB(36, 36, 46)
#define WIN_W     480
#define WIN_H     468
#define TITLE_H   52
#define PROJECT_GITHUB_URL L"https://github.com/Kryzexx/Aula-Tweak"

#define CARD_X    20
#define CARD_W    440
#define CARD_H    64
#define CARD_Y0   126
#define CARD_STEP 76
#define LBL_X     36
#define LBL_W     76
#define CHIP_X    120
#define CHIP_W    220
#define BTN_X     352
#define BTN_W     92
#define CTRL_Y    14
#define CTRL_H    36
#define RESET_X   384
#define RESET_W   72
#define RESET_Y   430
#define RESET_H   28

#define ROW1_X    20
#define ROW1_Y    128
#define ROW1_W    440
#define ROW1_H    74
#define ROW2_Y    214
#define ROW2_H    64
#define ROW3_Y    294
#define ROW3_H    64
#define CHK_X     40
#define CHK_SZ    22

#define INFO_CX   436
#define INFO_CY   165
#define TIP_X     120
#define TIP_Y     202
#define TIP_W     340
#define TIP_H     140

static UINT mods[4], keys[4], keys2[4], dpi = 96;
static int recording = -1, active = -1, connected = 0;
static int view = 0;                       
static int hover_kind = 0, hover_idx = -1;
static BOOL notify_on = TRUE, startup_on = FALSE, tray_icon_on = TRUE;
static BOOL tray_added = FALSE, tip_show = FALSE;
static USHORT vendor = 0x1CA2;
static wchar_t ini[MAX_PATH], status[160];
static HFONT title_font, bar_font, font, cap_font, small_font, tiny_font;
static NOTIFYICONDATAW tray;
static UINT taskbar_msg;
static HICON icon_small, icon_large, icon_toast;
static HWND g_hwnd;
static HHOOK rec_hook;
static BOOL rec_done = FALSE;
static BOOL key_down[256], chord_fired[4];
static BOOL capture_first_pending = FALSE;
static UINT capture_first_key = 0, capture_first_mods = 0;

/* toast state */
static HWND g_toast;
static wchar_t toast_title[64], toast_body[160];
static COLORREF toast_accent = ACCENT;
static ULONGLONG toast_start, toast_t0, toast_hold;
static int toast_phase; /* 0 in, 1 hold, 2 out */
static int toast_bx, toast_by, toast_w, toast_h;

static void show_toast(const wchar_t *title, const wchar_t *body, COLORREF accent);

static int imax(int a, int b) { return a > b ? a : b; }
static int S(int v) { return MulDiv(v, dpi, 96); }

/* ---- device I/O ---- */
static HANDLE open_keyboard(void) {
    GUID guid; HidD_GetHidGuid(&guid);
    HDEVINFO set = SetupDiGetClassDevsW(&guid, NULL, NULL, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
    if (set == INVALID_HANDLE_VALUE) return INVALID_HANDLE_VALUE;
    SP_DEVICE_INTERFACE_DATA item = { sizeof item };
    HANDLE found = INVALID_HANDLE_VALUE;
    for (DWORD i = 0; found == INVALID_HANDLE_VALUE && SetupDiEnumDeviceInterfaces(set, NULL, &guid, i, &item); i++) {
        union { SP_DEVICE_INTERFACE_DETAIL_DATA_W d; BYTE raw[1024]; } u;
        u.d.cbSize = sizeof u.d;
        if (!SetupDiGetDeviceInterfaceDetailW(set, &item, &u.d, sizeof u, NULL, NULL)) continue;
        HANDLE h = CreateFileW(u.d.DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               NULL, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, NULL);
        if (h == INVALID_HANDLE_VALUE) continue;
        HIDD_ATTRIBUTES attr = { sizeof attr };
        PHIDP_PREPARSED_DATA pp;
        if (HidD_GetAttributes(h, &attr) && attr.VendorID == vendor && HidD_GetPreparsedData(h, &pp)) {
            HIDP_CAPS caps;
            if (HidP_GetCaps(pp, &caps) == HIDP_STATUS_SUCCESS && caps.UsagePage == 0xFFA0 && caps.Usage == 1
                && caps.OutputReportByteLength == 65 && caps.InputReportByteLength == 65)
                found = h;
            HidD_FreePreparsedData(pp);
        }
        if (found != h) CloseHandle(h);
    }
    SetupDiDestroyDeviceInfoList(set);
    return found;
}

static BOOL io(HANDLE h, BYTE *buf, BOOL write, DWORD ms) {
    OVERLAPPED o = {0}; DWORD n = 0;
    o.hEvent = CreateEventW(NULL, TRUE, FALSE, NULL);
    if (!o.hEvent) return FALSE;

    BOOL ok = write ? WriteFile(h, buf, 65, NULL, &o) : ReadFile(h, buf, 65, NULL, &o);
    if (ok || GetLastError() == ERROR_IO_PENDING) {
        if (WaitForSingleObject(o.hEvent, ms) == WAIT_OBJECT_0) {
            ok = GetOverlappedResult(h, &o, &n, FALSE);
        } else {
            /* Reap the cancelled operation before its stack OVERLAPPED goes away. */
            // this mfer bugged out 3000 times 
            CancelIoEx(h, &o);
            GetOverlappedResult(h, &o, &n, TRUE);
            ok = FALSE;
        }
    } else ok = FALSE;

    CloseHandle(o.hEvent);
    return ok && n > 0;
}

static BOOL select_profile(int p) {
    HANDLE h = open_keyboard();
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    BYTE out[65] = { 0, 0x5C, 4, 0, 0, 112, (BYTE)p, 0xFF, 0xFF }, in[65];
    out[4] = (BYTE)(0x35 + 0x5C + 4 + 0xFF);
    HidD_FlushQueue(h);
    BOOL done = FALSE;
    if (io(h, out, TRUE, 500)) {
        ULONGLONG end = GetTickCount64() + 1500;
        while (!done && GetTickCount64() < end && io(h, in, FALSE, 500))
            done = in[1] == 0x5C && in[3] == 0x80 && in[6] == 112 && in[7] == p;
    }
    CloseHandle(h);
    return done;
}

static BOOL device_present(void) {
    HANDLE h = open_keyboard();
    if (h == INVALID_HANDLE_VALUE) return FALSE;
    CloseHandle(h);
    return TRUE;
}

/* ---- settings storage ---- */
static void load_settings(void) {
    notify_on = GetPrivateProfileIntW(L"settings", L"notify", 1, ini) ? TRUE : FALSE;
    tray_icon_on = GetPrivateProfileIntW(L"settings", L"tray_icon", 1, ini) ? TRUE : FALSE;
}

static void save_settings(void) {
    wchar_t v[8];
    swprintf(v, 8, L"%d", notify_on ? 1 : 0);
    WritePrivateProfileStringW(L"settings", L"notify", v, ini);
    swprintf(v, 8, L"%d", tray_icon_on ? 1 : 0);
    WritePrivateProfileStringW(L"settings", L"tray_icon", v, ini);
}

#define APPROVED_KEY L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\StartupApproved\\Run"

static BOOL startup_disabled(void) {
    HKEY k; BOOL off = FALSE;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, APPROVED_KEY, 0, KEY_READ, &k) == ERROR_SUCCESS) {
        BYTE data[32]; DWORD sz = sizeof data, type = 0;
        if (RegQueryValueExW(k, L"AULASwitch", NULL, &type, data, &sz) == ERROR_SUCCESS && type == REG_BINARY && sz)
            off = data[0] & 1;               /* odd first byte = disabled */
        RegCloseKey(k);
    }
    return off;
}

static BOOL get_startup(void) {
    HKEY k; BOOL on = FALSE;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, KEY_READ, &k) == ERROR_SUCCESS) {
        wchar_t val[1024]; DWORD sz = sizeof val, type = 0;
        if (RegQueryValueExW(k, L"AULASwitch", NULL, &type, (BYTE *)val, &sz) == ERROR_SUCCESS && type == REG_SZ)
            on = TRUE;
        RegCloseKey(k);
    }
    return on && !startup_disabled();
}

static BOOL set_startup(BOOL on) {
    HKEY k;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Run", 0, NULL, 0,
                        KEY_SET_VALUE, NULL, &k, NULL) != ERROR_SUCCESS) return FALSE;

    BOOL ok = TRUE;
    if (on) {
        wchar_t exe[1024], val[1040];
        DWORD len = GetModuleFileNameW(NULL, exe, (DWORD)(sizeof exe / sizeof exe[0]));
        int written = -1;
        if (len && len < (DWORD)(sizeof exe / sizeof exe[0])) {
            written = tray_icon_on
                ? swprintf(val, 1040, L"\"%ls\" --tray", exe)
                : swprintf(val, 1040, L"\"%ls\"", exe);
        }
        if (!len || len >= (DWORD)(sizeof exe / sizeof exe[0]) || written < 0 || written >= 1040) {
            ok = FALSE;
        } else {
            ok = RegSetValueExW(k, L"AULASwitch", 0, REG_SZ, (const BYTE *)val,
                                (DWORD)((wcslen(val) + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
        }
        if (ok) {
            LONG result = RegDeleteKeyValueW(HKEY_CURRENT_USER, APPROVED_KEY, L"AULASwitch");
            ok = result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
        }
    } else {
        LONG result = RegDeleteValueW(k, L"AULASwitch");
        ok = result == ERROR_SUCCESS || result == ERROR_FILE_NOT_FOUND;
    }

    RegCloseKey(k);
    return ok;
}
static void update_tray(HWND w) {
    if (!tray_added) return;
    if (!connected) wcscpy(tray.szTip, L"AULA Switch \x2014 not connected");
    else if (active >= 0) swprintf(tray.szTip, 128, L"AULA Switch \x2014 profile %d", active + 1);
    else wcscpy(tray.szTip, L"AULA Switch \x2014 connected");
    Shell_NotifyIconW(NIM_MODIFY, &tray);
    (void)w;
}

static BOOL apply_tray_icon(void) {
    if (tray_icon_on) {
        if (!tray_added) tray_added = Shell_NotifyIconW(NIM_ADD, &tray);
        return tray_added;
    }
    if (tray_added) Shell_NotifyIconW(NIM_DELETE, &tray);
    tray_added = FALSE;
    return TRUE;
}

static void refresh_device(HWND w) {
    int now = device_present() ? 1 : 0;
    if (now != connected) {
        connected = now;
        update_tray(w);
        InvalidateRect(w, NULL, FALSE);
    }
}

static void do_switch(HWND w, int p) {
    if (select_profile(p)) {
        active = p;
        connected = 1;
        swprintf(status, 160, L"Profile %d is active", p + 1);
        show_toast(L"Profile switched", status, GREEN);
        update_tray(w);
    } else {
        wcscpy(status, L"No reply \x2014 connect by USB and close AULA HUB");
        show_toast(L"Could not switch", status, RED);
    }
    InvalidateRect(w, NULL, FALSE);
}

/* ---- hotkey registration ---- */
static void unregister_all(HWND w) {
    for (int i = 0; i < 4; i++) UnregisterHotKey(w, i);
}

static BOOL register_all(HWND w) {
    BOOL ok = TRUE;
    for (int i = 0; i < 4; i++) {
        if (keys[i] && !keys2[i] &&
            !RegisterHotKey(w, i, mods[i] | MOD_NOREPEAT, keys[i])) {
            swprintf(status, 160, L"Profile %d hotkey is used by another app", i + 1);
            ok = FALSE;
        }
    }
    return ok;
}

static void settings_load_keys(BOOL save) {
    for (int i = 0; i < 4; i++) {
        wchar_t name[16], val[16];
        swprintf(name, 16, L"profile%d", i + 1);
        if (save) {
            swprintf(val, 16, L"%u", mods[i]);
            WritePrivateProfileStringW(name, L"mods", val, ini);
            swprintf(val, 16, L"%u", keys[i]);
            WritePrivateProfileStringW(name, L"key", val, ini);
            swprintf(val, 16, L"%u", keys2[i]);
            WritePrivateProfileStringW(name, L"key2", val, ini);
        } else {
            mods[i] = GetPrivateProfileIntW(name, L"mods", MOD_CONTROL | MOD_ALT, ini);
            keys[i] = GetPrivateProfileIntW(name, L"key", '1' + i, ini);
            keys2[i] = GetPrivateProfileIntW(name, L"key2", 0, ini);
            if (keys[i] > 255) keys[i] = 0;
            if (keys2[i] > 255 || keys2[i] == keys[i]) keys2[i] = 0;
            if (!keys[i]) keys2[i] = 0;
        }
    }
}

static void reset_hotkeys(HWND w) {
    unregister_all(w);
    for (int i = 0; i < 4; i++) {
        mods[i] = MOD_CONTROL | MOD_ALT;
        keys[i] = '1' + i;
        keys2[i] = 0;
        chord_fired[i] = FALSE;
    }
    settings_load_keys(TRUE);
    if (register_all(w)) wcscpy(status, L"Hotkeys reset to defaults");
    InvalidateRect(w, NULL, FALSE);
}

static BOOL is_modifier_key(UINT vk) {
    return vk == VK_CONTROL || vk == VK_LCONTROL || vk == VK_RCONTROL ||
           vk == VK_MENU || vk == VK_LMENU || vk == VK_RMENU ||
           vk == VK_SHIFT || vk == VK_LSHIFT || vk == VK_RSHIFT ||
           vk == VK_LWIN || vk == VK_RWIN;
}

static UINT current_modifiers(void) {
    UINT mask = 0;
    if (key_down[VK_CONTROL] || key_down[VK_LCONTROL] || key_down[VK_RCONTROL]) mask |= MOD_CONTROL;
    if (key_down[VK_MENU] || key_down[VK_LMENU] || key_down[VK_RMENU]) mask |= MOD_ALT;
    if (key_down[VK_SHIFT] || key_down[VK_LSHIFT] || key_down[VK_RSHIFT]) mask |= MOD_SHIFT;
    if (key_down[VK_LWIN] || key_down[VK_RWIN]) mask |= MOD_WIN;
    return mask;
}

static LRESULT CALLBACK rec_proc(int code, WPARAM wp, LPARAM lp) {
    if (code != HC_ACTION) return CallNextHookEx(rec_hook, code, wp, lp);

    KBDLLHOOKSTRUCT *k = (KBDLLHOOKSTRUCT *)lp;
    UINT vk = k->vkCode;
    if (vk >= 256) return CallNextHookEx(rec_hook, code, wp, lp);

    BOOL down = (wp == WM_KEYDOWN || wp == WM_SYSKEYDOWN);
    BOOL up = (wp == WM_KEYUP || wp == WM_SYSKEYUP);
    if (!down && !up) return CallNextHookEx(rec_hook, code, wp, lp);

    key_down[vk] = down;

    if (recording >= 0) {
        if (down && !rec_done) {
            if (vk == VK_ESCAPE) {
                rec_done = TRUE;
                PostMessageW(g_hwnd, WM_REC_ESC, 0, 0);
            } else if (vk == VK_BACK) {
                rec_done = TRUE;
                PostMessageW(g_hwnd, WM_REC_CLEAR, 0, 0);
            } else if (!is_modifier_key(vk) && vk != VK_PACKET) {
                UINT md = current_modifiers();
                if (!capture_first_pending) {
                    capture_first_pending = TRUE;
                    capture_first_key = vk;
                    capture_first_mods = md;
                } else if (vk != capture_first_key && key_down[capture_first_key] &&
                           md == capture_first_mods) {
                    rec_done = TRUE;
                    PostMessageW(g_hwnd, WM_REC_KEY, (WPARAM)capture_first_key,
                                 (LPARAM)MAKELONG((WORD)vk, (WORD)capture_first_mods));
                }
            }
        } else if (up && !rec_done && capture_first_pending && vk == capture_first_key) {
            /* A single key is committed on release; a second held key turns it into a chord. */
            rec_done = TRUE;
            PostMessageW(g_hwnd, WM_REC_KEY, (WPARAM)capture_first_key,
                         (LPARAM)MAKELONG(0, (WORD)capture_first_mods));
        }
        return 1;
    }

    if (down) {
        UINT md = current_modifiers();
        for (int i = 0; i < 4; i++) {
            if (keys[i] && keys2[i] && !chord_fired[i] && md == mods[i] &&
                key_down[keys[i]] && key_down[keys2[i]]) {
                chord_fired[i] = TRUE;
                PostMessageW(g_hwnd, WM_CHORD, (WPARAM)i, 0);
            }
        }
    } else {
        UINT md = current_modifiers();
        for (int i = 0; i < 4; i++) {
            if (!keys2[i] || !key_down[keys[i]] || !key_down[keys2[i]] || md != mods[i])
                chord_fired[i] = FALSE;
        }
    }
    return CallNextHookEx(rec_hook, code, wp, lp);
}

static BOOL same_binding(int i, UINT key1, UINT key2, UINT md) {
    if (mods[i] != md) return FALSE;
    if (keys[i] == key1 && keys2[i] == key2) return TRUE;
    return key2 && keys[i] == key2 && keys2[i] == key1;
}

static void end_recording(HWND w) {
    recording = -1;
    rec_done = TRUE;
    capture_first_pending = FALSE;
    capture_first_key = capture_first_mods = 0;
    memset(key_down, 0, sizeof key_down);
    for (int i = 0; i < 4; i++) chord_fired[i] = FALSE;
    register_all(w);
    InvalidateRect(w, NULL, FALSE);
}

static void start_recording(HWND w, int idx) {
    unregister_all(w);
    recording = idx;
    rec_done = FALSE;
    capture_first_pending = FALSE;
    capture_first_key = capture_first_mods = 0;
    memset(key_down, 0, sizeof key_down);
    if (GetAsyncKeyState(VK_LCONTROL) & 0x8000) key_down[VK_LCONTROL] = TRUE;
    if (GetAsyncKeyState(VK_RCONTROL) & 0x8000) key_down[VK_RCONTROL] = TRUE;
    if (GetAsyncKeyState(VK_LMENU) & 0x8000) key_down[VK_LMENU] = TRUE;
    if (GetAsyncKeyState(VK_RMENU) & 0x8000) key_down[VK_RMENU] = TRUE;
    if (GetAsyncKeyState(VK_LSHIFT) & 0x8000) key_down[VK_LSHIFT] = TRUE;
    if (GetAsyncKeyState(VK_RSHIFT) & 0x8000) key_down[VK_RSHIFT] = TRUE;
    if (GetAsyncKeyState(VK_LWIN) & 0x8000) key_down[VK_LWIN] = TRUE;
    if (GetAsyncKeyState(VK_RWIN) & 0x8000) key_down[VK_RWIN] = TRUE;
    for (int i = 0; i < 4; i++) chord_fired[i] = FALSE;
    SetFocus(w);
    wcscpy(status, rec_hook ?
        L"Press a key or hold two together \x2014 Esc cancels, Backspace clears" :
        L"Keyboard hook unavailable \x2014 single-key capture only");
    InvalidateRect(w, NULL, FALSE);
}

/* ---- drawing primitives ---- */
static void rrect(HDC dc, int x, int y, int w, int h, int rad, COLORREF fill, COLORREF border, int bw) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = bw > 0 ? CreatePen(PS_SOLID, S(bw), border) : NULL;
    HGDIOBJ ob = SelectObject(dc, br);
    HGDIOBJ op = SelectObject(dc, pen ? pen : GetStockObject(NULL_PEN));
    RoundRect(dc, S(x), S(y), S(x + w), S(y + h), S(rad), S(rad));
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(br);
    if (pen) DeleteObject(pen);
}

static void border_rrect(HDC dc, int x, int y, int w, int h, int rad, COLORREF border, int bw) {
    HPEN pen = CreatePen(PS_SOLID, S(bw), border);
    HGDIOBJ op = SelectObject(dc, pen);
    HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
    RoundRect(dc, S(x), S(y), S(x + w), S(y + h), S(rad), S(rad));
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(pen);
}

static void text(HDC dc, int x, int y, int w, int h, const wchar_t *s, COLORREF c, HFONT f, UINT align) {
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, align | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

static void text_wrap(HDC dc, int x, int y, int w, int h, const wchar_t *s, COLORREF c, HFONT f) {
    RECT r = { S(x), S(y), S(x + w), S(y + h) };
    SelectObject(dc, f);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, DT_LEFT | DT_WORDBREAK | DT_NOPREFIX | DT_EDITCONTROL);
}

static int measure(HDC dc, const wchar_t *s, HFONT f) {
    HGDIOBJ old = SelectObject(dc, f);
    SIZE sz = {0};
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, old);
    return sz.cx;
}

static void circle(HDC dc, int cx, int cy, int r, COLORREF c) {
    HBRUSH br = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, S(cx - r), S(cy - r), S(cx + r), S(cy + r));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br);
}

static void circle_b(HDC dc, int cx, int cy, int r, COLORREF fill, COLORREF border, int bw) {
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, S(bw), border);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    Ellipse(dc, S(cx - r), S(cy - r), S(cx + r), S(cy + r));
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
}

static void draw_github_mark(HDC dc, int x, int y, int size, COLORREF color, COLORREF cut_color) {
    /* Octocat silhouette based on the standard GitHub mark, scaled into a square. */
    static const POINT shape[] = {
        {82,8},{40,32},{22,52},{8,77},{0,108},{0,137},{8,168},{22,193},{39,212},
        {58,226},{87,236},{90,232},{90,211},{75,212},{61,208},{31,172},{34,169},
        {46,172},{63,191},{74,195},{90,192},{97,176},{64,165},{46,141},{43,109},
        {55,84},{53,63},{56,53},{71,54},{88,64},{118,60},{151,64},{168,54},
        {182,52},{186,63},{184,85},{196,109},{193,141},{175,165},{142,175},
        {149,189},{149,232},{152,236},{162,235},{201,211},{217,193},{230,170},
        {239,137},{239,108},{231,77},{209,42},{190,25},{165,11},{134,3},{105,3}
    };
    POINT p[sizeof(shape) / sizeof(shape[0])];
    for (int i = 0; i < (int)(sizeof(shape) / sizeof(shape[0])); ++i) {
        p[i].x = S(x) + MulDiv(shape[i].x, S(size), 240);
        p[i].y = S(y) + MulDiv(shape[i].y, S(size), 240);
    }
    HBRUSH br = CreateSolidBrush(color);
    HGDIOBJ old_br = SelectObject(dc, br);
    HGDIOBJ old_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    Polygon(dc, p, (int)(sizeof(p) / sizeof(p[0])));
    SelectObject(dc, old_pen);
    SelectObject(dc, old_br);
    DeleteObject(br);

    /* Small negative-space eyes make the Octocat read clearly at footer size. */
    HBRUSH cut = CreateSolidBrush(cut_color);
    HGDIOBJ old_cut = SelectObject(dc, cut);
    HGDIOBJ old_cut_pen = SelectObject(dc, GetStockObject(NULL_PEN));
    Ellipse(dc, S(x + 8), S(y + 10), S(x + 10), S(y + 12));
    Ellipse(dc, S(x + 14), S(y + 10), S(x + 16), S(y + 12));
    SelectObject(dc, old_cut_pen);
    SelectObject(dc, old_cut);
    DeleteObject(cut);
}

static void draw_sliders(HDC dc, int cx, int cy, int s, COLORREF c, COLORREF bgc) {
    int off[3] = { -5, 0, 5 }, kn[3] = { 4, -4, 2 };
    for (int i = 0; i < 3; i++) {
        int y = cy + off[i];
        HPEN pen = CreatePen(PS_SOLID, S(2), c);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(cx - s / 2), S(y), NULL);
        LineTo(dc, S(cx + s / 2), S(y));
        SelectObject(dc, op);
        DeleteObject(pen);
    }
    for (int i = 0; i < 3; i++) {
        int y = cy + off[i];
        circle(dc, cx + kn[i], y, 3, bgc);
        circle(dc, cx + kn[i], y, 2, c);
    }
}

static void checkbox(HDC dc, int x, int y, int s, BOOL on) {
    rrect(dc, x, y, s, s, 6, on ? ACCENT : RGB(34, 34, 42), on ? ACCENT : RGB(84, 84, 104), 1);
    if (on) {
        HPEN pen = CreatePen(PS_SOLID, S(2), RGB(255, 255, 255));
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(x + s / 5), S(y + s / 2), NULL);
        LineTo(dc, S(x + s * 2 / 5), S(y + s * 3 / 4));
        LineTo(dc, S(x + s * 4 / 5), S(y + s / 4));
        SelectObject(dc, op);
        DeleteObject(pen);
    }
}

/* ---- hotkey keycap rendering ---- */
static void draw_hotkey(HDC dc, int idx, int cx, int cy, int cw, int ch) {
    if (recording == idx) {
        text(dc, cx, cy, cw, ch, L"Press keys...", INK, font, DT_CENTER);
        return;
    }
    if (!keys[idx]) {
        text(dc, cx, cy, cw, ch, L"Not set", MUTED, font, DT_CENTER);
        return;
    }

    wchar_t display[128] = L"";
    if (mods[idx] & MOD_CONTROL) wcscat(display, L"Ctrl+");
    if (mods[idx] & MOD_ALT)     wcscat(display, L"Alt+");
    if (mods[idx] & MOD_SHIFT)   wcscat(display, L"Shift+");
    if (mods[idx] & MOD_WIN)     wcscat(display, L"Win+");

    wchar_t key1[32] = L"?", key2[32] = L"";
    GetKeyNameTextW((LONG)(MapVirtualKeyW(keys[idx], MAPVK_VK_TO_VSC) << 16), key1, 32);
    if (!key1[0]) wcscpy(key1, L"?");
    if (keys2[idx]) {
        GetKeyNameTextW((LONG)(MapVirtualKeyW(keys2[idx], MAPVK_VK_TO_VSC) << 16), key2, 32);
        if (!key2[0]) wcscpy(key2, L"?");
    }
    wcscat(display, key1);
    if (keys2[idx]) {
        wcscat(display, L" + ");
        wcscat(display, key2);
    }
    text(dc, cx + 6, cy, cw - 12, ch, display, INK, cap_font, DT_CENTER);
}

/* ---- runtime logo rendering ---- */
static float wave_y(float f) {
    float d = (f - 0.5f) * 2.0f;
    return 0.03f - 0.06f * (1.0f - d * d);
}

static void ribbon_band(HDC dc, int sz, float x0, float x1, COLORREF c) {
    POINT p[12]; int n = 0, N = 5;
    float base = sz * 0.70f, amp = sz * 0.075f, h = sz * 0.105f;
    for (int i = 0; i < N; i++) {
        float x = x0 + (x1 - x0) * i / (N - 1);
        float f = (x / (float)sz - 0.14f) / 0.72f;
        if (f < 0) f = 0;
        if (f > 1) f = 1;
        p[n].x = (LONG)(x + 0.5f);
        p[n].y = (LONG)(base + amp * wave_y(f) + 0.5f);
        n++;
    }
    for (int i = N - 1; i >= 0; i--) {
        float x = x0 + (x1 - x0) * i / (N - 1);
        float f = (x / (float)sz - 0.14f) / 0.72f;
        if (f < 0) f = 0;
        if (f > 1) f = 1;
        p[n].x = (LONG)(x + 0.5f);
        p[n].y = (LONG)(base + amp * wave_y(f) + h + 0.5f);
        n++;
    }
    HBRUSH br = CreateSolidBrush(c);
    HPEN pen = CreatePen(PS_SOLID, imax(1, sz / 96), c);
    HGDIOBJ ob = SelectObject(dc, br), op = SelectObject(dc, pen);
    Polygon(dc, p, n);
    SelectObject(dc, ob); SelectObject(dc, op);
    DeleteObject(br); DeleteObject(pen);
}

static void draw_logo(HDC dc, int sz) {
    int inset = (int)(sz * 0.03f);
    int rad = (int)(sz * 0.24f);

    {
        HBRUSH bg = CreateSolidBrush(RGB(16, 22, 38));
        HPEN bpen = CreatePen(PS_SOLID, imax(1, sz / 24), RGB(92, 188, 240));
        HGDIOBJ ob = SelectObject(dc, bg), op = SelectObject(dc, bpen);
        RoundRect(dc, inset, inset, sz - inset, sz - inset, rad, rad);
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(bg); DeleteObject(bpen);
    }

    int bx = (int)(sz * 0.13f), by = (int)(sz * 0.26f);
    int bw = (int)(sz * 0.74f), bh = (int)(sz * 0.35f);
    int cs = bh * 24 / 100;
    int cr = (int)(sz * 0.05f);

    {
        HBRUSH wbr = CreateSolidBrush(RGB(245, 247, 252));
        HPEN kpen = CreatePen(PS_SOLID, imax(1, sz / 48), RGB(52, 68, 96));
        HGDIOBJ ob = SelectObject(dc, wbr), op = SelectObject(dc, kpen);
        RoundRect(dc, bx, by, bx + bw, by + bh, cr, cr);

        {
            HBRUSH cb = CreateSolidBrush(RGB(84, 206, 252));
            HPEN cp = CreatePen(PS_SOLID, imax(1, sz / 64), RGB(26, 126, 196));
            HGDIOBJ ob2 = SelectObject(dc, cb), op2 = SelectObject(dc, cp);
            int kx = bx + bw * 5 / 100, ky = by + bh * 13 / 100;
            RoundRect(dc, kx, ky, kx + cs, ky + cs, cs / 3, cs / 3);
            SelectObject(dc, ob2); SelectObject(dc, op2);
            DeleteObject(cb); DeleteObject(cp);
        }
        {
            int xs[4] = { 18, 30, 60, 72 };
            for (int i = 0; i < 4; i++) {
                int kx = bx + bw * xs[i] / 100, ky = by + bh * 13 / 100;
                RoundRect(dc, kx, ky, kx + cs, ky + cs, cs / 3, cs / 3);
            }
        }
        {
            int ex = bx + bw / 2, ey = by + bh / 10, er = bh * 15 / 100;
            POINT ep[4];
            ep[0].x = ex;      ep[0].y = ey;
            ep[1].x = ex + er; ep[1].y = ey + er;
            ep[2].x = ex;      ep[2].y = ey + 2 * er;
            ep[3].x = ex - er; ep[3].y = ey + er;
            HBRUSH eb = CreateSolidBrush(RGB(46, 56, 86));
            HGDIOBJ ob2 = SelectObject(dc, eb), op2 = SelectObject(dc, GetStockObject(NULL_PEN));
            Polygon(dc, ep, 4);
            SelectObject(dc, ob2); SelectObject(dc, op2);
            DeleteObject(eb);
        }
        {
            int kx0 = bx + bw * 45 / 1000, kw = bw - 2 * (bw * 45 / 1000);
            int ktop = by + bh * 42 / 100, kbot = by + bh * 93 / 100;
            int rows = 3, cols = 6, rh = (kbot - ktop) / rows;
            int pad = imax(1, rh / 6);
            HPEN gpen = CreatePen(PS_SOLID, imax(1, sz / 90), RGB(70, 86, 114));
            HGDIOBJ op2 = SelectObject(dc, gpen);
            MoveToEx(dc, kx0, ktop, NULL); LineTo(dc, kx0 + kw, ktop);
            MoveToEx(dc, kx0, kbot, NULL); LineTo(dc, kx0 + kw, kbot);
            for (int r = 1; r < rows; r++) {
                MoveToEx(dc, kx0, ktop + r * rh, NULL);
                LineTo(dc, kx0 + kw, ktop + r * rh);
            }
            for (int r = 0; r < rows; r++)
                for (int c = 1; c < cols; c++) {
                    int x = kx0 + kw * c / cols;
                    MoveToEx(dc, x, ktop + r * rh + pad, NULL);
                    LineTo(dc, x, ktop + (r + 1) * rh - pad);
                }
            SelectObject(dc, op2);
            DeleteObject(gpen);
        }
        SelectObject(dc, ob); SelectObject(dc, op);
        DeleteObject(wbr); DeleteObject(kpen);
    }

    ribbon_band(dc, sz, sz * 0.14f, sz * 0.84f, RGB(58, 100, 235));
    ribbon_band(dc, sz, sz * 0.46f, sz * 0.86f, RGB(96, 88, 235));
    ribbon_band(dc, sz, sz * 0.64f, sz * 0.88f, RGB(150, 84, 235));
}

static HICON make_icon(int size) {
    const int SS = 4;
    int big = size * SS;
    HDC dc = CreateCompatibleDC(NULL);
    BITMAPINFO bi;
    ZeroMemory(&bi, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = big;
    bi.bmiHeader.biHeight = -big;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;
    void *bits = NULL;
    HBITMAP dib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, NULL, 0);
    HGDIOBJ old = SelectObject(dc, dib);
    RECT full = { 0, 0, big, big };
    HBRUSH blk = CreateSolidBrush(RGB(0, 0, 0));
    FillRect(dc, &full, blk);
    DeleteObject(blk);
    draw_logo(dc, big);
    GdiFlush();
    SelectObject(dc, old);

    bi.bmiHeader.biWidth = size;
    bi.bmiHeader.biHeight = -size;
    void *out = NULL;
    HBITMAP odib = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &out, NULL, 0);

    BYTE *src = (BYTE *)bits, *dst = (BYTE *)out;
    for (int y = 0; y < size; y++) {
        for (int x = 0; x < size; x++) {
            int r = 0, g = 0, b = 0, cnt = 0;
            for (int sy = 0; sy < SS; sy++) {
                for (int sx = 0; sx < SS; sx++) {
                    BYTE *p = src + (((size_t)(y * SS + sy)) * big + (x * SS + sx)) * 4;
                    if (p[0] | p[1] | p[2]) { b += p[0]; g += p[1]; r += p[2]; cnt++; }
                }
            }
            BYTE *d = dst + ((size_t)y * size + x) * 4;
            if (cnt) {
                d[0] = (BYTE)(b / cnt); d[1] = (BYTE)(g / cnt); d[2] = (BYTE)(r / cnt);
                d[3] = (BYTE)(cnt * 255 / (SS * SS));
            } else {
                d[0] = d[1] = d[2] = d[3] = 0;
            }
        }
    }

    HDC mdc = CreateCompatibleDC(NULL);
    HBITMAP mask = CreateBitmap(size, size, 1, 1, NULL);
    HGDIOBJ mo = SelectObject(mdc, mask);
    PatBlt(mdc, 0, 0, size, size, BLACKNESS);
    SelectObject(mdc, mo);
    DeleteDC(mdc);

    ICONINFO ii;
    ZeroMemory(&ii, sizeof ii);
    ii.fIcon = TRUE;
    ii.hbmMask = mask;
    ii.hbmColor = odib;
    HICON icon = CreateIconIndirect(&ii);
    DeleteObject(mask);
    DeleteObject(odib);
    DeleteObject(dib);
    DeleteDC(dc);
    return icon;
}

static HICON load_icon_file(int size) {
    wchar_t path[MAX_PATH];
    GetModuleFileNameW(NULL, path, MAX_PATH);
    wchar_t *slash = wcsrchr(path, L'\\');
    if (slash) wcscpy(slash + 1, L"aula.ico");
    return (HICON)LoadImageW(NULL, path, IMAGE_ICON, size, size, LR_LOADFROMFILE);
}

/* ---- background gradient ---- */
static void fill_gradient(HDC dc, int w, int h) {
    for (int y = 0; y < h; y += 2) {
        int t = y * 255 / h;
        int r = 21 + (13 - 21) * t / 255;
        int g = 21 + (13 - 21) * t / 255;
        int b = 28 + (17 - 28) * t / 255;
        RECT line = { 0, y, w, y + 2 };
        SetDCBrushColor(dc, RGB(r, g, b));
        FillRect(dc, &line, GetStockObject(DC_BRUSH));
    }
}

/* ---- chrome & views ---- */
static void paint_chrome(HDC dc) {
    /* divider */
    RECT dv = { S(0), S(TITLE_H - 1), S(WIN_W), S(TITLE_H) };
    SetDCBrushColor(dc, DIVIDER); FillRect(dc, &dv, GetStockObject(DC_BRUSH));

    /* logo + title */
    DrawIconEx(dc, S(16), S(13), icon_large, S(26), S(26), 0, NULL, DI_NORMAL);
    text(dc, 52, 10, 260, 32, L"AULA Switch", INK, bar_font, DT_LEFT);

    /* gear (main view only) */
    if (view == 0) {
        BOOL hov = hover_kind == 4;
        if (hov) rrect(dc, 352, 9, 34, 34, 8, RGB(44, 44, 56), 0, 0);
        draw_sliders(dc, 369, 26, 16, INK, hov ? RGB(44, 44, 56) : RGB(22, 22, 29));
    }

    /* minimize */
    if (hover_kind == 9) rrect(dc, 390, 9, 34, 34, 8, RGB(44, 44, 56), 0, 0);
    {
        HPEN pen = CreatePen(PS_SOLID, S(2), INK);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(407 - 6), S(26), NULL);
        LineTo(dc, S(407 + 6), S(26));
        SelectObject(dc, op);
        DeleteObject(pen);
    }

    /* close */
    BOOL chov = hover_kind == 10;
    if (chov) rrect(dc, 428, 9, 34, 34, 8, RGB(180, 42, 42), 0, 0);
    {
        HPEN pen = CreatePen(PS_SOLID, S(2), INK);
        HGDIOBJ op = SelectObject(dc, pen);
        int cx = 445, cy = 26;
        MoveToEx(dc, S(cx - 6), S(cy - 6), NULL); LineTo(dc, S(cx + 6), S(cy + 6));
        MoveToEx(dc, S(cx + 6), S(cy - 6), NULL); LineTo(dc, S(cx - 6), S(cy + 6));
        SelectObject(dc, op);
        DeleteObject(pen);
    }
}

static void paint_main(HDC dc) {
    text(dc, 24, 62, 300, 30, L"Keyboard profiles", INK, title_font, DT_LEFT);
    text(dc, 24, 92, 300, 18, L"Switch profiles with global hotkeys", MUTED, small_font, DT_LEFT);

    /* connection pill */
    rrect(dc, 328, 64, 128, 28, 14, RGB(36, 36, 46), RGB(52, 52, 66), 1);
    circle(dc, 346, 78, 6, connected ? RGB(24, 70, 44) : RGB(70, 24, 24));
    circle(dc, 346, 78, 4, connected ? GREEN : RED);
    text(dc, 356, 64, 92, 28, connected ? L"Connected" : L"Offline", connected ? INK : MUTED, small_font, DT_LEFT);

    RECT div = { S(24), S(114), S(456), S(115) };
    SetDCBrushColor(dc, DIVIDER); FillRect(dc, &div, GetStockObject(DC_BRUSH));

    for (int i = 0; i < 4; i++) {
        int cy = CARD_Y0 + CARD_STEP * i;
        BOOL act = active == i;
        rrect(dc, CARD_X, cy + 2, CARD_W, CARD_H, 14, RGB(9, 9, 13), 0, 0);
        rrect(dc, CARD_X, cy, CARD_W, CARD_H, 14,
              act ? CARD_ACTIVE : CARD, act ? ACCENT : CARD_BORDER, act ? 2 : 1);
        if (act) rrect(dc, CARD_X + 7, cy + 20, 4, 24, 2, ACCENT, 0, 0);

        wchar_t name[16]; swprintf(name, 16, L"Profile %d", i + 1);
        text(dc, LBL_X, cy, LBL_W, CARD_H, name, INK, font, DT_LEFT);

        BOOL ch = hover_kind == 1 && hover_idx == i;
        COLORREF cfill = recording == i ? ACCENT : (ch ? CHIP_HOVER : CHIP);
        COLORREF cborder = recording == i ? RGB(150, 152, 255) : RGB(58, 58, 72);
        rrect(dc, CHIP_X, cy + CTRL_Y, CHIP_W, CTRL_H, 8, cfill, cborder, 1);
        draw_hotkey(dc, i, CHIP_X, cy + CTRL_Y, CHIP_W, CTRL_H);

        BOOL bh = hover_kind == 2 && hover_idx == i;
        COLORREF bfill = act ? (bh ? ACCENT_HOVER : ACCENT) : (bh ? BTN_HOVER : BTN);
        rrect(dc, BTN_X, cy + CTRL_Y, BTN_W, CTRL_H, 8, bfill, 0, 0);
        text(dc, BTN_X, cy + CTRL_Y, BTN_W, CTRL_H, act ? L"Active" : L"Use", INK, font, DT_CENTER);
    }

    text(dc, 24, 430, 340, 26, status, MUTED, small_font, DT_LEFT);
    BOOL rh = hover_kind == 3;
    rrect(dc, RESET_X, RESET_Y, RESET_W, RESET_H, 8, rh ? BTN_HOVER : BTN, RGB(58, 58, 72), 1);
    text(dc, RESET_X, RESET_Y, RESET_W, RESET_H, L"Reset", INK, small_font, DT_CENTER);
}

static void paint_settings(HDC dc) {
    BOOL bhover = hover_kind == 7;
    rrect(dc, 20, 64, 36, 36, 10, bhover ? BTN_HOVER : CHIP, RGB(58, 58, 72), 1);
    {
        HPEN pen = CreatePen(PS_SOLID, S(2), INK);
        HGDIOBJ op = SelectObject(dc, pen);
        MoveToEx(dc, S(42), S(73), NULL);
        LineTo(dc, S(33), S(82));
        LineTo(dc, S(42), S(91));
        SelectObject(dc, op);
        DeleteObject(pen);
    }
    text(dc, 68, 62, 300, 30, L"Settings", INK, title_font, DT_LEFT);
    text(dc, 68, 94, 340, 18, L"Startup, notifications & tray visibility", MUTED, small_font, DT_LEFT);

    RECT div = { S(24), S(116), S(456), S(117) };
    SetDCBrushColor(dc, DIVIDER); FillRect(dc, &div, GetStockObject(DC_BRUSH));

    /* row 1: start with windows + Recommended + info */
    BOOL r1h = hover_kind == 5;
    rrect(dc, ROW1_X, ROW1_Y + 2, ROW1_W, ROW1_H, 14, RGB(9, 9, 13), 0, 0);
    rrect(dc, ROW1_X, ROW1_Y, ROW1_W, ROW1_H, 14, r1h ? CARD_ACTIVE : CARD,
          r1h ? ACCENT : CARD_BORDER, r1h ? 2 : 1);
    checkbox(dc, CHK_X, ROW1_Y + 26, CHK_SZ, startup_on);
    text(dc, 76, ROW1_Y + 12, 320, 22, L"Start with Windows", INK, font, DT_LEFT);
    text(dc, 76, ROW1_Y + 34, 340, 18,
         tray_icon_on ? L"Launch to the tray when you sign in" : L"Open normally when you sign in",
         MUTED, small_font, DT_LEFT);
    text(dc, 76, ROW1_Y + 54, 200, 16, L"Recommended", RGB(118, 214, 156), tiny_font, DT_LEFT);

    BOOL ihover = hover_kind == 8;
    circle_b(dc, INFO_CX, INFO_CY, 13, ihover ? BTN_HOVER : CHIP, ihover ? ACCENT : RGB(76, 76, 96), 1);
    text(dc, INFO_CX - 13, INFO_CY - 13, 26, 26, L"!", INK, bar_font, DT_CENTER);

    /* row 2: notifications */
    BOOL r2h = hover_kind == 6;
    rrect(dc, ROW1_X, ROW2_Y + 2, ROW1_W, ROW2_H, 14, RGB(9, 9, 13), 0, 0);
    rrect(dc, ROW1_X, ROW2_Y, ROW1_W, ROW2_H, 14, r2h ? CARD_ACTIVE : CARD,
          r2h ? ACCENT : CARD_BORDER, r2h ? 2 : 1);
    checkbox(dc, CHK_X, ROW2_Y + 21, CHK_SZ, notify_on);
    text(dc, 76, ROW2_Y + 10, 320, 22, L"Show notifications", INK, font, DT_LEFT);
    text(dc, 76, ROW2_Y + 32, 320, 18, L"Notify me when a profile is switched", MUTED, small_font, DT_LEFT);

    /* row 3: notification-area icon visibility */
    BOOL r3h = hover_kind == 12;
    rrect(dc, ROW1_X, ROW3_Y + 2, ROW1_W, ROW3_H, 14, RGB(9, 9, 13), 0, 0);
    rrect(dc, ROW1_X, ROW3_Y, ROW1_W, ROW3_H, 14, r3h ? CARD_ACTIVE : CARD,
          r3h ? ACCENT : CARD_BORDER, r3h ? 2 : 1);
    checkbox(dc, CHK_X, ROW3_Y + 21, CHK_SZ, tray_icon_on);
    text(dc, 76, ROW3_Y + 10, 340, 22, L"Show tray icon", INK, font, DT_LEFT);
    text(dc, 76, ROW3_Y + 32, 340, 18, L"Off removes it; Windows controls overflow placement", MUTED, small_font, DT_LEFT);

    if (tip_show) {
        rrect(dc, TIP_X, TIP_Y + 3, TIP_W, TIP_H, 14, RGB(7, 7, 10), 0, 0);
        rrect(dc, TIP_X, TIP_Y, TIP_W, TIP_H, 14, RGB(28, 28, 36), ACCENT, 1);
        text(dc, TIP_X + 16, TIP_Y + 10, TIP_W - 32, 24, L"Lightweight & safe", INK, font, DT_LEFT);
        text_wrap(dc, TIP_X + 16, TIP_Y + 38, TIP_W - 32, TIP_H - 48,
            L"AULA Switch only talks to your keyboard over USB. It uses about 2\x2013"
            L"3 MB of RAM and near-zero CPU while idle, makes no network connections, "
            L"and stores its settings in a small local ini file. Safe to leave running at all times.",
            MUTED, small_font);
    }

    text(dc, 24, 399, 420, 24, status, MUTED, small_font, DT_LEFT);

    RECT footer_div = { S(24), S(431), S(456), S(432) };
    SetDCBrushColor(dc, DIVIDER);
    FillRect(dc, &footer_div, GetStockObject(DC_BRUSH));

    /* Keep the credit and heart on one shared baseline. */
    int credit_w = MulDiv(measure(dc, L"Made by Kryzexx", tiny_font), 96, dpi);
    text(dc, 24, 436, credit_w + 3, 20, L"Made by Kryzexx", MUTED, tiny_font, DT_LEFT);
    text(dc, 24 + credit_w + 4, 436, 16, 20, L"\x2665", RED, tiny_font, DT_LEFT);

    BOOL gh_hover = hover_kind == 11;
    draw_github_mark(dc, 424, 434, 25, gh_hover ? ACCENT_HOVER : INK, BG_BOT);
}

static void paint(HWND w) {
    PAINTSTRUCT ps; RECT r; HDC screen = BeginPaint(w, &ps);
    GetClientRect(w, &r);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, r.right, r.bottom), old = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    fill_gradient(dc, r.right, r.bottom);
    paint_chrome(dc);
    if (view == 0) paint_main(dc); else paint_settings(dc);
    border_rrect(dc, 0, 0, WIN_W, WIN_H, 16, RGB(48, 48, 60), 1);
    BitBlt(screen, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
    EndPaint(w, &ps);
}

/* ---- custom toast ---- */
static void paint_toast(HWND tw) {
    PAINTSTRUCT ps; RECT r; HDC screen = BeginPaint(tw, &ps);
    GetClientRect(tw, &r);
    HDC dc = CreateCompatibleDC(screen);
    HBITMAP bmp = CreateCompatibleBitmap(screen, r.right, r.bottom), old = SelectObject(dc, bmp);
    SetBkMode(dc, TRANSPARENT);
    SetDCBrushColor(dc, RGB(26, 26, 34));
    FillRect(dc, &r, GetStockObject(DC_BRUSH));
    border_rrect(dc, 0, 0, 380, 96, 16, RGB(64, 64, 82), 1);

    DrawIconEx(dc, S(18), S(26), icon_toast, S(44), S(44), 0, NULL, DI_NORMAL);
    text(dc, 76, 16, 290, 24, toast_title, INK, bar_font, DT_LEFT);
    text(dc, 76, 42, 290, 20, toast_body, MUTED, small_font, DT_LEFT);

    double total = 180.0 + 3200.0 + 240.0;
    ULONGLONG now = GetTickCount64();
    double rem = 1.0 - (double)(now - toast_start) / total;
    if (rem < 0) rem = 0;
    if (rem > 1) rem = 1;
    rrect(dc, 18, 84, 344, 3, 1, RGB(46, 46, 58), 0, 0);
    int pw = (int)(344 * rem);
    if (pw > 2) rrect(dc, 18, 84, pw, 3, 1, toast_accent, 0, 0);

    BitBlt(screen, 0, 0, r.right, r.bottom, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old); DeleteObject(bmp); DeleteDC(dc);
    EndPaint(tw, &ps);
}

static LRESULT CALLBACK proc_toast(HWND tw, UINT m, WPARAM wp, LPARAM lp) {
    switch (m) {
    case WM_TIMER: {
        ULONGLONG now = GetTickCount64();
        double alpha = 1.0; int y = toast_by;
        if (toast_phase == 0) {
            double p = (double)(now - toast_t0) / 180.0; if (p > 1) p = 1;
            alpha = p; y = toast_by + (int)((1 - p) * S(20));
            if (p >= 1) { toast_phase = 1; toast_hold = now; }
        } else if (toast_phase == 1) {
            alpha = 1; y = toast_by;
            if (now - toast_hold > 3200) { toast_phase = 2; toast_t0 = now; }
        } else {
            double p = (double)(now - toast_t0) / 240.0; if (p > 1) p = 1;
            alpha = 1 - p;
            if (p >= 1) { KillTimer(tw, 1); ShowWindow(tw, SW_HIDE); return 0; }
        }
        SetLayeredWindowAttributes(tw, 0, (BYTE)(alpha * 255), LWA_ALPHA);
        SetWindowPos(tw, HWND_TOPMOST, toast_bx, y, 0, 0, SWP_NOACTIVATE | SWP_NOSIZE | SWP_SHOWWINDOW);
        InvalidateRect(tw, NULL, FALSE);
        return 0;
    }
    case WM_PAINT: paint_toast(tw); return 0;
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_LBUTTONUP:
        KillTimer(tw, 1);
        ShowWindow(tw, SW_HIDE);
        if (g_hwnd) { ShowWindow(g_hwnd, SW_SHOW); SetForegroundWindow(g_hwnd); }
        return 0;
    case WM_CLOSE: ShowWindow(tw, SW_HIDE); return 0;
    }
    return DefWindowProcW(tw, m, wp, lp);
}

static void show_toast(const wchar_t *title, const wchar_t *body, COLORREF accent) {
    if (!notify_on) return;
    wcsncpy(toast_title, title, 63); toast_title[63] = 0;
    wcsncpy(toast_body, body, 159); toast_body[159] = 0;
    toast_accent = accent;

    RECT wa; SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
    toast_w = S(380); toast_h = S(96);
    toast_bx = wa.right - toast_w - S(16);
    toast_by = wa.bottom - toast_h - S(16);

    if (!g_toast) {
        g_toast = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_LAYERED | WS_EX_NOACTIVATE,
            L"aula_toast", L"", WS_POPUP, 0, 0, toast_w, toast_h,
            NULL, NULL, GetModuleHandleW(NULL), NULL);
        if (!g_toast) return;
        HRGN rgn = CreateRoundRectRgn(0, 0, toast_w + 1, toast_h + 1, S(20), S(20));
        SetWindowRgn(g_toast, rgn, TRUE);
        SetLayeredWindowAttributes(g_toast, 0, 0, LWA_ALPHA);
    }
    ULONGLONG now = GetTickCount64();
    toast_start = toast_t0 = now;
    toast_phase = 0;
    SetWindowPos(g_toast, HWND_TOPMOST, toast_bx, toast_by + S(20), toast_w, toast_h,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    SetTimer(g_toast, 1, 30, NULL);
    InvalidateRect(g_toast, NULL, FALSE);
}

/* ---- hit testing ---- */
static int hit_test_title(int x, int y) {
    if (y >= 9 && y < 43) {
        if (view == 0 && x >= 352 && x < 386) return 4;
        if (x >= 390 && x < 424) return 9;
        if (x >= 428 && x < 462) return 10;
    }
    return 0;
}

static int hit_test_main(int x, int y, int *idx) {
    *idx = 0;
    if (x >= RESET_X && x < RESET_X + RESET_W && y >= RESET_Y && y < RESET_Y + RESET_H) return 3;
    for (int i = 0; i < 4; i++) {
        int cy = CARD_Y0 + CARD_STEP * i;
        if (y < cy + CTRL_Y || y >= cy + CTRL_Y + CTRL_H) continue;
        if (x >= CHIP_X && x < CHIP_X + CHIP_W) { *idx = i; return 1; }
        if (x >= BTN_X  && x < BTN_X + BTN_W)   { *idx = i; return 2; }
    }
    return 0;
}

static int hit_test_settings(int x, int y, int *idx) {
    *idx = 0;
    if (x >= 419 && x < 453 && y >= 432 && y < 462) return 11;
    if (x >= ROW1_X && x < ROW1_X + ROW1_W && y >= ROW3_Y && y < ROW3_Y + ROW3_H) return 12;
    if (x >= INFO_CX - 17 && x < INFO_CX + 17 && y >= INFO_CY - 17 && y < INFO_CY + 17) return 8;
    if (x >= 20 && x < 56 && y >= 64 && y < 100) return 7;
    if (x >= ROW1_X && x < ROW1_X + ROW1_W && y >= ROW1_Y && y < ROW1_Y + ROW1_H) return 5;
    if (x >= ROW1_X && x < ROW1_X + ROW1_W && y >= ROW2_Y && y < ROW2_Y + ROW2_H) return 6;
    return 0;
}

static int hit(int x, int y, int *idx) {
    *idx = 0;
    int k = hit_test_title(x, y);
    if (k) return k;
    return view == 0 ? hit_test_main(x, y, idx) : hit_test_settings(x, y, idx);
}

/* ---- window proc ---- */
static LRESULT CALLBACK proc(HWND w, UINT m, WPARAM wp, LPARAM lp) {
    if (taskbar_msg && m == taskbar_msg) { tray_added = FALSE; apply_tray_icon(); update_tray(w); return 0; }
    switch (m) {
    case WM_PAINT: paint(w); return 0;
    case WM_ERASEBKGND: return 1;

    case WM_SIZE: {
        RECT rc; GetClientRect(w, &rc);
        HRGN rgn = CreateRoundRectRgn(0, 0, rc.right + 1, rc.bottom + 1, S(16), S(16));
        SetWindowRgn(w, rgn, TRUE);
        return 0;
    }

    case WM_NCHITTEST: {
        POINT pt = { GET_X_LPARAM(lp), GET_Y_LPARAM(lp) };
        ScreenToClient(w, &pt);
        int x = MulDiv(pt.x, 96, dpi), y = MulDiv(pt.y, 96, dpi);
        if (y >= 0 && y < TITLE_H) {
            if (hit_test_title(x, y)) return HTCLIENT;
            return HTCAPTION;
        }
        return HTCLIENT;
    }

    case WM_SHOWWINDOW:
        if (wp) { refresh_device(w); SetTimer(w, 1, 15000, NULL); }
        else KillTimer(w, 1);
        return 0;
    case WM_TIMER:
        if (wp == 1) refresh_device(w);
        return 0;

    case WM_HOTKEY: do_switch(w, (int)wp); return 0;
    case WM_CHORD: do_switch(w, (int)wp); return 0;

    case WM_REC_KEY: {
        if (recording < 0) return 0;
        UINT vk = (UINT)wp;
        UINT vk2 = (UINT)LOWORD((DWORD_PTR)lp);
        UINT md = (UINT)HIWORD((DWORD_PTR)lp);
        for (int i = 0; i < 4; i++) {
            if (i != recording && same_binding(i, vk, vk2, md)) {
                keys[i] = keys2[i] = mods[i] = 0;
            }
        }
        keys[recording] = vk;
        keys2[recording] = vk2;
        mods[recording] = md;
        settings_load_keys(TRUE);
        if (vk2) wcscpy(status, L"Two-key shortcut saved");
        else if (md == 0 && !(vk >= VK_F1 && vk <= VK_F24))
            wcscpy(status, L"Saved \x2014 single keys can block typing");
        else
            wcscpy(status, L"Hotkey saved");
        end_recording(w);
        return 0;
    }
    case WM_REC_ESC:
        if (recording >= 0) { wcscpy(status, L"Recording cancelled"); end_recording(w); }
        return 0;
    case WM_REC_CLEAR:
        if (recording >= 0) {
            keys[recording] = 0; keys2[recording] = 0; mods[recording] = 0;
            settings_load_keys(TRUE);
            wcscpy(status, L"Hotkey cleared");
            end_recording(w);
        }
        return 0;

    case WM_MOUSEMOVE: {
        int x = MulDiv(GET_X_LPARAM(lp), 96, dpi), y = MulDiv(GET_Y_LPARAM(lp), 96, dpi);
        int idx, kind = hit(x, y, &idx);
        if (recording >= 0) kind = 0;
        BOOL old_tip = tip_show;
        if (view == 1) {
            if (kind == 8) tip_show = TRUE;
            else if (tip_show && kind == 0 && x >= TIP_X && x < TIP_X + TIP_W && y >= 140 && y < TIP_Y + TIP_H) tip_show = TRUE;
            else tip_show = FALSE;
        } else tip_show = FALSE;
        if (kind != hover_kind || (kind && idx != hover_idx) || tip_show != old_tip) {
            hover_kind = kind; hover_idx = idx;
            InvalidateRect(w, NULL, FALSE);
        }
        TRACKMOUSEEVENT tme = { sizeof tme, TME_LEAVE, w, 0 };
        TrackMouseEvent(&tme);
        return 0;
    }
    case WM_MOUSELEAVE:
        if (hover_kind || tip_show) {
            hover_kind = 0; hover_idx = -1; tip_show = FALSE;
            InvalidateRect(w, NULL, FALSE);
        }
        return 0;

    case WM_SETCURSOR:
        if (LOWORD(lp) == HTCLIENT) {
            POINT pt; GetCursorPos(&pt); ScreenToClient(w, &pt);
            int x = MulDiv(pt.x, 96, dpi), y = MulDiv(pt.y, 96, dpi), idx;
            if (recording >= 0 || hit(x, y, &idx)) {
                SetCursor(LoadCursorW(NULL, (LPCWSTR)IDC_HAND));
                return TRUE;
            }
        }
        break;

    case WM_LBUTTONUP: {
        int x = MulDiv(GET_X_LPARAM(lp), 96, dpi), y = MulDiv(GET_Y_LPARAM(lp), 96, dpi);
        if (recording >= 0) { wcscpy(status, L"Recording cancelled"); end_recording(w); return 0; }
        int idx, kind = hit(x, y, &idx);

        if (kind == 10) { SendMessageW(w, WM_CLOSE, 0, 0); return 0; }
        if (kind == 9)  { ShowWindow(w, SW_MINIMIZE); return 0; }
        if (kind == 11) {
            ShellExecuteW(w, L"open", PROJECT_GITHUB_URL, NULL, NULL, SW_SHOWNORMAL);
            return 0;
        }
        if (kind == 4)  {
            view = 1; hover_kind = 0; hover_idx = -1; tip_show = FALSE;
            InvalidateRect(w, NULL, FALSE); return 0;
        }

        if (view == 0) {
            if (kind == 1) start_recording(w, idx);
            else if (kind == 2) do_switch(w, idx);
            else if (kind == 3) reset_hotkeys(w);
        } else {
            if (kind == 5) {
                BOOL desired = !startup_on;
                if (set_startup(desired)) {
                    startup_on = desired;
                    wcscpy(status, startup_on ? L"Will start with Windows" : L"Removed from startup");
                } else {
                    wcscpy(status, L"Could not update Windows startup setting");
                }
            } else if (kind == 6) {
                notify_on = !notify_on;
                save_settings();
                wcscpy(status, notify_on ? L"Notifications enabled" : L"Notifications disabled");
            } else if (kind == 12) {
                BOOL desired = !tray_icon_on;
                tray_icon_on = desired;
                if (!apply_tray_icon()) {
                    tray_icon_on = !desired;
                    apply_tray_icon();
                    wcscpy(status, L"Could not change tray icon visibility");
                } else {
                    save_settings();
                    update_tray(w);
                    if (startup_on && !set_startup(TRUE))
                        wcscpy(status, L"Tray setting saved; startup entry could not be updated");
                    else
                        wcscpy(status, tray_icon_on ? L"Tray icon shown" : L"Tray icon hidden");
                }
            } else if (kind == 7) {
                view = 0; hover_kind = 0; hover_idx = -1; tip_show = FALSE;
            }
            InvalidateRect(w, NULL, FALSE);
        }
        return 0;
    }

    case WM_KEYDOWN: case WM_SYSKEYDOWN: {
        if (recording >= 0) {
            if (rec_hook) return 0;
            UINT vk = (UINT)wp, md = 0;
            if (vk == VK_CONTROL || vk == VK_MENU || vk == VK_SHIFT || vk == VK_LWIN || vk == VK_RWIN) return 0;
            if (GetKeyState(VK_CONTROL) < 0) md |= MOD_CONTROL;
            if (GetKeyState(VK_MENU) < 0) md |= MOD_ALT;
            if (GetKeyState(VK_SHIFT) < 0) md |= MOD_SHIFT;
            if (GetKeyState(VK_LWIN) < 0 || GetKeyState(VK_RWIN) < 0) md |= MOD_WIN;
            if (vk == VK_ESCAPE) { wcscpy(status, L"Recording cancelled"); end_recording(w); return 0; }
            if (vk == VK_BACK) {
                keys[recording] = 0; keys2[recording] = 0; mods[recording] = 0;
                settings_load_keys(TRUE);
                wcscpy(status, L"Hotkey cleared");
                end_recording(w);
                return 0;
            }
            for (int i = 0; i < 4; i++)
                if (i != recording && same_binding(i, vk, 0, md))
                    keys[i] = keys2[i] = mods[i] = 0;
            keys[recording] = vk; keys2[recording] = 0; mods[recording] = md;
            settings_load_keys(TRUE);
            if (md == 0 && !(vk >= VK_F1 && vk <= VK_F24))
                wcscpy(status, L"Saved \x2014 single keys can block typing");
            else
                wcscpy(status, L"Hotkey saved");
            end_recording(w);
            return 0;
        }
        if (view == 1 && (UINT)wp == VK_ESCAPE) {
            view = 0; tip_show = FALSE; hover_kind = 0;
            InvalidateRect(w, NULL, FALSE);
        }
        break;
    }
    case WM_SYSKEYUP:
    case WM_SYSCHAR:
        return 0;

    case WM_KILLFOCUS:
        if (recording >= 0) { wcscpy(status, L"Recording cancelled"); end_recording(w); }
        return 0;

    case WM_TRAY:
        if (lp == WM_LBUTTONUP || lp == WM_LBUTTONDBLCLK) { ShowWindow(w, SW_SHOW); SetForegroundWindow(w); }
        if (lp == WM_RBUTTONUP) {
            POINT pt; GetCursorPos(&pt);
            HMENU menu = CreatePopupMenu();
            AppendMenuW(menu, MF_STRING, 1, L"Show");
            AppendMenuW(menu, MF_STRING, 2, L"Settings");
            AppendMenuW(menu, MF_STRING, 3, L"Reset hotkeys");
            SetForegroundWindow(w);
            int cmd = TrackPopupMenu(menu, TPM_RETURNCMD | TPM_RIGHTBUTTON, pt.x, pt.y, 0, w, NULL);
            DestroyMenu(menu);
            if (cmd == 1) { ShowWindow(w, SW_SHOW); SetForegroundWindow(w); }
            else if (cmd == 2) { view = 1; ShowWindow(w, SW_SHOW); SetForegroundWindow(w); InvalidateRect(w, NULL, FALSE); }
            else if (cmd == 3) reset_hotkeys(w);
        }
        return 0;

    case WM_CLOSE:
        /* X always hides to tray. The process keeps running (hotkeys, hook,
           toasts all stay alive). Only Task Manager can end it. */
        if (recording >= 0) { wcscpy(status, L"Recording cancelled"); end_recording(w); }
        ShowWindow(w, SW_HIDE);
        if (tray_added)
            show_toast(L"Still running",
                       L"Right-click the tray icon to restore \x2014 Task Manager to quit",
                       ACCENT);
        return 0;
    case WM_DESTROY:
        if (rec_hook) { UnhookWindowsHookEx(rec_hook); rec_hook = NULL; }
        if (g_toast) { KillTimer(g_toast, 1); DestroyWindow(g_toast); g_toast = NULL; }
        if (tray_added) Shell_NotifyIconW(NIM_DELETE, &tray);
        tray_added = FALSE;
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(w, m, wp, lp);
}

int WINAPI wWinMain(HINSTANCE inst, HINSTANCE prev, PWSTR args, int show) {
    (void)prev;
    CreateMutexW(NULL, TRUE, L"aula-switch");
    if (GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND existing = FindWindowW(L"aula", NULL);
        if (existing) { ShowWindow(existing, SW_RESTORE); SetForegroundWindow(existing); }
        return 0;
    }
    SetProcessDPIAware();
    HDC dc = GetDC(NULL); dpi = GetDeviceCaps(dc, LOGPIXELSX); ReleaseDC(NULL, dc);

    GetModuleFileNameW(NULL, ini, MAX_PATH - 4);
    wchar_t *slash = wcsrchr(ini, L'\\');
    if (slash) wcscpy(slash + 1, L"aula.ini");
    vendor = GetPrivateProfileIntW(L"device", L"vendor", 0x1CA2, ini);

    load_settings();
    startup_on = get_startup();
    /* Re-point the entry in case the exe was moved or renamed since it was enabled. */
    if (startup_on) set_startup(TRUE);

    title_font = CreateFontW(-S(20), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    bar_font   = CreateFontW(-S(15), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    font       = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    cap_font   = CreateFontW(-S(11), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    small_font = CreateFontW(-S(12), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
    tiny_font  = CreateFontW(-S(11), 0, 0, 0, FW_NORMAL,   0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");

    int smsz = GetSystemMetrics(SM_CXSMICON); if (smsz < 16) smsz = 16;
    int lgsz = GetSystemMetrics(SM_CXICON);   if (lgsz < 32) lgsz = 32;
    icon_small = load_icon_file(smsz); if (!icon_small) icon_small = make_icon(smsz);
    icon_large = load_icon_file(lgsz); if (!icon_large) icon_large = make_icon(lgsz);
    icon_toast = load_icon_file(64);   if (!icon_toast) icon_toast = make_icon(64);

    WNDCLASSEXW wc;
    ZeroMemory(&wc, sizeof wc);
    wc.cbSize        = sizeof wc;
    wc.lpfnWndProc   = proc;
    wc.hInstance     = inst;
    wc.lpszClassName = L"aula";
    wc.hCursor       = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    wc.hIcon         = icon_large;
    wc.hIconSm       = icon_small;
    RegisterClassExW(&wc);

    WNDCLASSEXW wt;
    ZeroMemory(&wt, sizeof wt);
    wt.cbSize        = sizeof wt;
    wt.lpfnWndProc   = proc_toast;
    wt.hInstance     = inst;
    wt.lpszClassName = L"aula_toast";
    wt.hCursor       = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    RegisterClassExW(&wt);

    DWORD style = WS_POPUP | WS_MINIMIZEBOX | WS_SYSMENU;
    HWND w = CreateWindowExW(WS_EX_APPWINDOW, L"aula", L"AULA Switch", style, CW_USEDEFAULT, CW_USEDEFAULT,
                             S(WIN_W), S(WIN_H), NULL, NULL, inst, NULL);
    g_hwnd = w;
    if (!w) return 1;

    /* Keep this hook active so two ordinary keys can trigger a global chord. */
    rec_hook = SetWindowsHookExW(WH_KEYBOARD_LL, rec_proc, GetModuleHandleW(NULL), 0);

    taskbar_msg = RegisterWindowMessageW(L"TaskbarCreated");
    ZeroMemory(&tray, sizeof tray);
    tray.cbSize           = sizeof tray;
    tray.hWnd             = w;
    tray.uID              = 1;
    tray.uCallbackMessage = WM_TRAY;
    tray.uFlags           = NIF_ICON | NIF_MESSAGE | NIF_TIP;
    tray.hIcon            = icon_small;
    wcscpy(tray.szTip, L"AULA Switch");
    apply_tray_icon();

    settings_load_keys(FALSE);
    connected = device_present() ? 1 : 0;
    if (register_all(w)) {
        if (connected)
            wcscpy(status, L"Connected - active profile readback is not supported");
        else
            wcscpy(status, L"Keyboard not detected - connect by USB");
    }
    if (!rec_hook) wcscpy(status, L"Global keyboard hook unavailable; two-key chords disabled");
    update_tray(w);

    /* Only hide at startup when the tray icon was successfully registered.
       Otherwise show the window so there is always a visible way to reach the app. */
    if (wcsstr(args, L"--tray") && tray_added) ShowWindow(w, SW_HIDE);
    else ShowWindow(w, show);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) { TranslateMessage(&msg); DispatchMessageW(&msg); }
    return 0;
}
