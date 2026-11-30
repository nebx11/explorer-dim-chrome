// ============================================================================
// Explorer Dim Chrome additions
//
// Win32 (non-XAML) parts of File Explorer that the XAML styler can't reach:
// scrollbars, tree chevrons, pin icons, separators, hover/selection
// highlights. Plus window border removal and dark title bars for all windows.
// ============================================================================

namespace dimchrome {

struct Settings {
    int strength = 50;           // brightness of dimmed elements, 0..100
    int hoverStrength = 70;      // brightness when hovered/pressed
    int highlightStrength = 50;  // strength of hover/selection item highlight
    bool dimScrollbars = true;
    bool dimChevrons = true;
    bool dimPins = true;
    bool dimSeparators = true;
    bool removeBorders = true;
    DWORD captionColorRef = 0xFFFFFFFF;  // COLORREF, or 0xFFFFFFFF = default
};
Settings g_settings;

int Clamp100(int v) {
    return v < 0 ? 0 : v > 100 ? 100 : v;
}

void LoadSettings() {
    g_settings.strength = Clamp100(Wh_GetIntSetting(L"dimStrength"));
    g_settings.hoverStrength = Clamp100(Wh_GetIntSetting(L"dimHoverStrength"));
    g_settings.highlightStrength =
        Clamp100(Wh_GetIntSetting(L"highlightStrength"));
    g_settings.dimScrollbars = Wh_GetIntSetting(L"dimScrollbars");
    g_settings.dimChevrons = Wh_GetIntSetting(L"dimChevrons");
    g_settings.dimPins = Wh_GetIntSetting(L"dimPins");
    g_settings.dimSeparators = Wh_GetIntSetting(L"dimSeparators");
    g_settings.removeBorders = Wh_GetIntSetting(L"removeWindowBorders");

    g_settings.captionColorRef = 0xFFFFFFFF;
    PCWSTR color = Wh_GetStringSetting(L"darkTitleBarColor");
    if (color) {
        PCWSTR hex = color[0] == L'#' ? color + 1 : color;
        if (wcslen(hex) == 6) {
            wchar_t* end = nullptr;
            unsigned long rgb = wcstoul(hex, &end, 16);
            if (end && *end == 0) {
                g_settings.captionColorRef =
                    RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
            }
        }
        Wh_FreeStringSetting(color);
    }
}

bool ContainsNoCase(std::wstring_view hay, std::wstring_view needle) {
    if (needle.size() > hay.size()) {
        return false;
    }
    for (size_t i = 0; i + needle.size() <= hay.size(); ++i) {
        bool match = true;
        for (size_t j = 0; j < needle.size(); ++j) {
            if (towlower(hay[i + j]) != towlower(needle[j])) {
                match = false;
                break;
            }
        }
        if (match) {
            return true;
        }
    }
    return false;
}

bool IsDarkMode() {
    static std::atomic<DWORD> lastCheck{0};
    static std::atomic<bool> dark{true};
    DWORD now = GetTickCount();
    DWORD last = lastCheck.load();
    if (last == 0 || now - last > 2000) {
        DWORD v = 1, size = sizeof(v);
        if (RegGetValueW(
                HKEY_CURRENT_USER,
                L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\"
                L"Personalize",
                L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v,
                &size) == ERROR_SUCCESS) {
            dark = (v == 0);
        }
        lastCheck = now ? now : 1;
    }
    return dark;
}

COLORREF BlendColor(COLORREF fg, COLORREF bg, int pct) {
    auto mix = [pct](int f, int b) { return (BYTE)(b + (f - b) * pct / 100); };
    return RGB(mix(GetRValue(fg), GetRValue(bg)),
               mix(GetGValue(fg), GetGValue(bg)),
               mix(GetBValue(fg), GetBValue(bg)));
}

int Luminance(COLORREF c) {
    return (GetRValue(c) * 30 + GetGValue(c) * 59 + GetBValue(c) * 11) / 100;
}

constexpr COLORREF kDarkPaneBackground = RGB(0x19, 0x19, 0x19);

// ---------------------------------------------------------------- theme classes

enum class Kind { Other, TreeView, ScrollBar };

SRWLOCK g_themeLock = SRWLOCK_INIT;
std::unordered_map<HTHEME, std::wstring> g_themeClass;

void RememberTheme(HTHEME h, LPCWSTR classList) {
    if (!h || !classList) {
        return;
    }
    AcquireSRWLockExclusive(&g_themeLock);
    g_themeClass[h] = classList;
    ReleaseSRWLockExclusive(&g_themeLock);
}

// Theme handles opened before the mod loaded, or opened internally by user32
// (window scrollbars), never pass through the OpenThemeData hooks. Identify
// those by which parts their class defines.
Kind ProbeKind(HTHEME th) {
    auto has = [th](int part) { return IsThemePartDefined(th, part, 0) != FALSE; };
    if (has(SBP_THUMBBTNVERT) && has(SBP_GRIPPERVERT) && has(SBP_SIZEBOX) &&
        !has(12)) {
        return Kind::ScrollBar;
    }
    if (has(TVP_GLYPH) && has(TVP_HOTGLYPH) && !has(5)) {
        return Kind::TreeView;
    }
    return Kind::Other;
}

Kind KindOfName(std::wstring_view cls) {
    if (ContainsNoCase(cls, L"TreeView")) {
        return Kind::TreeView;
    }
    if (ContainsNoCase(cls, L"ScrollBar")) {
        return Kind::ScrollBar;
    }
    return Kind::Other;
}

// Returns the class name (real, or "?Probed" for unknown handles).
Kind KindOf(HTHEME th, std::wstring* nameOut) {
    std::wstring cls;
    AcquireSRWLockShared(&g_themeLock);
    auto it = g_themeClass.find(th);
    if (it != g_themeClass.end()) {
        cls = it->second;
    }
    ReleaseSRWLockShared(&g_themeLock);

    if (cls.empty()) {
        Kind k = ProbeKind(th);
        cls = k == Kind::ScrollBar  ? L"?ScrollBar"
              : k == Kind::TreeView ? L"?TreeView"
                                    : L"?other";
        AcquireSRWLockExclusive(&g_themeLock);
        g_themeClass[th] = cls;
        ReleaseSRWLockExclusive(&g_themeLock);
    }
    *nameOut = cls;
    return KindOfName(cls);
}

using OpenThemeData_t = HTHEME(WINAPI*)(HWND, LPCWSTR);
OpenThemeData_t OpenThemeData_Orig;
HTHEME WINAPI OpenThemeData_Hook(HWND hwnd, LPCWSTR cls) {
    HTHEME h = OpenThemeData_Orig(hwnd, cls);
    RememberTheme(h, cls);
    return h;
}

using OpenThemeDataEx_t = HTHEME(WINAPI*)(HWND, LPCWSTR, DWORD);
OpenThemeDataEx_t OpenThemeDataEx_Orig;
HTHEME WINAPI OpenThemeDataEx_Hook(HWND hwnd, LPCWSTR cls, DWORD flags) {
    HTHEME h = OpenThemeDataEx_Orig(hwnd, cls, flags);
    RememberTheme(h, cls);
    return h;
}

using OpenThemeDataForDpi_t = HTHEME(WINAPI*)(HWND, LPCWSTR, UINT);
OpenThemeDataForDpi_t OpenThemeDataForDpi_Orig;
HTHEME WINAPI OpenThemeDataForDpi_Hook(HWND hwnd, LPCWSTR cls, UINT dpi) {
    HTHEME h = OpenThemeDataForDpi_Orig(hwnd, cls, dpi);
    RememberTheme(h, cls);
    return h;
}

// ---------------------------------------------------------------- dim levels

// Hover/selection backgrounds of tree items (nav pane) and list items (file
// list). These fade toward transparent so the pane background shows through.
int HighlightLevel(Kind kind, std::wstring_view cls, int part, int state) {
    if (g_settings.highlightStrength >= 100 || part != 1 || state <= 1) {
        return -1;
    }
    if (kind == Kind::TreeView) {  // TVP_TREEITEM
        return g_settings.highlightStrength;
    }
    if (ContainsNoCase(cls, L"ListView")) {  // LVP_LISTITEM
        return g_settings.highlightStrength;
    }
    return -1;
}

// Brightness (0..100) to draw a part at, or -1 to leave it untouched.
int DimLevel(Kind kind, std::wstring_view cls, int part, int state, LPCRECT rc) {
    int normal = g_settings.strength, hover = g_settings.hoverStrength;

    // Vertical pane splitters (PreviewPane class, parts 3/4: a few px wide,
    // full height). The class is often unknown, so also match by shape.
    if (g_settings.dimSeparators && (part == 3 || part == 4)) {
        int w = rc->right - rc->left, h = rc->bottom - rc->top;
        bool shape = w > 0 && w <= 4 && h >= 100;
        if (ContainsNoCase(cls, L"PreviewPane") ||
            (shape && !cls.empty() && cls[0] == L'?' && kind == Kind::Other)) {
            return normal;
        }
    }

    if (kind == Kind::TreeView && g_settings.dimChevrons) {
        if (part == TVP_GLYPH) {
            return normal;
        }
        if (part == TVP_HOTGLYPH) {
            return hover;
        }
    }

    if (kind == Kind::ScrollBar && g_settings.dimScrollbars) {
        bool hot = (state == SCRBS_HOT || state == SCRBS_PRESSED);
        switch (part) {
            case SBP_THUMBBTNHORZ:
            case SBP_THUMBBTNVERT:
            case SBP_GRIPPERHORZ:
            case SBP_GRIPPERVERT:
                return hot ? hover : normal;
            case SBP_ARROWBTN: {
                // Groups of 4 (normal, hot, pressed, disabled), then hover
                // states 17-20.
                int s = (state - 1) % 4;
                bool arrowHot = state <= 16 && (s == 1 || s == 2);
                return arrowHot ? hover : normal;
            }
        }
    }
    return -1;
}

// ---------------------------------------------------------------- fading

using GdiAlphaBlend_t = decltype(&GdiAlphaBlend);
GdiAlphaBlend_t GdiAlphaBlend_Orig;

BOOL RealAlphaBlend(HDC d, int x, int y, int w, int h, HDC s, int sx, int sy,
                    int sw, int sh, BLENDFUNCTION bf) {
    return (GdiAlphaBlend_Orig ? GdiAlphaBlend_Orig : GdiAlphaBlend)(
        d, x, y, w, h, s, sx, sy, sw, sh, bf);
}

// Render the part on a transparent canvas, pull every pixel toward a base
// colour by `level`, and composite the result onto the target. The base is the
// part's own dominant colour (e.g. a track baked into a scrollbar thumb), or
// transparent. Never reads back from the target DC.
template <typename DrawFn>
bool DrawFaded(HDC hdc, RECT r, int level, bool transparentBase, DrawFn draw) {
    DWORD type = GetObjectType(hdc);
    if (type != OBJ_DC && type != OBJ_MEMDC) {
        return false;
    }

    RECT clip;
    if (GetClipBox(hdc, &clip) == ERROR) {
        return false;
    }
    if (!IntersectRect(&r, &r, &clip)) {
        return true;  // nothing visible
    }
    int w = r.right - r.left, h = r.bottom - r.top;
    if (w <= 0 || h <= 0 || w > 4096 || h > 4096) {
        return false;
    }

    BITMAPINFO bi = {};
    bi.bmiHeader.biSize = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    void* bits = nullptr;
    HDC mem = CreateCompatibleDC(hdc);
    HBITMAP bmp =
        CreateDIBSection(hdc, &bi, DIB_RGB_COLORS, &bits, nullptr, 0);
    bool ok = false;
    if (mem && bmp) {
        HGDIOBJ old = SelectObject(mem, bmp);
        POINT oldOrg;
        SetViewportOrgEx(mem, -r.left, -r.top, &oldOrg);
        draw(mem);
        SetViewportOrgEx(mem, oldOrg.x, oldOrg.y, nullptr);
        GdiFlush();

        auto* px = (DWORD*)bits;
        size_t n = (size_t)w * h;

        // GDI-drawn content leaves alpha at 0; treat coloured pixels as opaque.
        bool anyAlpha = false;
        for (size_t i = 0; i < n && !anyAlpha; ++i) {
            anyAlpha = (px[i] >> 24) != 0;
        }
        if (!anyAlpha) {
            for (size_t i = 0; i < n; ++i) {
                if (px[i] & 0xFFFFFF) {
                    px[i] |= 0xFF000000;
                }
            }
        }

        DWORD base = 0;
        if (!transparentBase) {
            std::unordered_map<DWORD, int> counts;
            int best = -1;
            for (size_t i = 0; i < n; ++i) {
                int c = ++counts[px[i]];
                if (c > best) {
                    best = c;
                    base = px[i];
                }
            }
        }

        auto* b = (BYTE*)&base;
        for (size_t i = 0; i < n; ++i) {
            auto* p = (BYTE*)&px[i];
            for (int k = 0; k < 4; ++k) {
                p[k] = (BYTE)(b[k] + ((int)p[k] - (int)b[k]) * level / 100);
            }
            for (int k = 0; k < 3; ++k) {  // keep premultiplied (rgb <= a)
                if (p[k] > p[3]) {
                    p[k] = p[3];
                }
            }
        }

        BLENDFUNCTION bf = {AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        ok = RealAlphaBlend(hdc, r.left, r.top, w, h, mem, 0, 0, w, h, bf) !=
             FALSE;
        SelectObject(mem, old);
    }
    if (bmp) {
        DeleteObject(bmp);
    }
    if (mem) {
        DeleteDC(mem);
    }
    return ok;
}

// ---------------------------------------------------------------- draw hooks

decltype(&DrawThemeBackground) DrawThemeBackground_Next;
HRESULT WINAPI DrawThemeBackground_Hook(HTHEME th,
                                        HDC hdc,
                                        int part,
                                        int state,
                                        LPCRECT rc,
                                        LPCRECT clip) {
    if (rc) {
        std::wstring cls;
        Kind kind = KindOf(th, &cls);
        int level = HighlightLevel(kind, cls, part, state);
        bool toTransparent = level >= 0;
        if (!toTransparent) {
            level = DimLevel(kind, cls, part, state, rc);
        }
        if (level >= 0 && level < 100) {
            RECT r = *rc;
            if (clip && !IntersectRect(&r, &r, clip)) {
                return S_OK;
            }
            HRESULT hr = S_OK;
            if (DrawFaded(hdc, r, level, toTransparent, [&](HDC dc) {
                    hr = DrawThemeBackground_Next(th, dc, part, state, rc,
                                                  clip);
                })) {
                return hr;
            }
        }
    }
    return DrawThemeBackground_Next(th, hdc, part, state, rc, clip);
}

decltype(&DrawThemeBackgroundEx) DrawThemeBackgroundEx_Next;
HRESULT WINAPI DrawThemeBackgroundEx_Hook(HTHEME th,
                                          HDC hdc,
                                          int part,
                                          int state,
                                          LPCRECT rc,
                                          const DTBGOPTS* opts) {
    if (rc) {
        std::wstring cls;
        Kind kind = KindOf(th, &cls);
        int level = HighlightLevel(kind, cls, part, state);
        bool toTransparent = level >= 0;
        if (!toTransparent) {
            level = DimLevel(kind, cls, part, state, rc);
        }
        if (level >= 0 && level < 100) {
            RECT r = *rc;
            if (opts && (opts->dwFlags & DTBG_CLIPRECT) &&
                !IntersectRect(&r, &r, &opts->rcClip)) {
                return S_OK;
            }
            HRESULT hr = S_OK;
            if (DrawFaded(hdc, r, level, toTransparent, [&](HDC dc) {
                    hr = DrawThemeBackgroundEx_Next(th, dc, part, state, rc,
                                                    opts);
                })) {
                return hr;
            }
        }
    }
    return DrawThemeBackgroundEx_Next(th, hdc, part, state, rc, opts);
}

// Nav-pane separators are 2-point horizontal polylines. Redraw them with a pen
// whose colour is pulled toward the pane background.
decltype(&Polyline) Polyline_Next;
BOOL WINAPI Polyline_Hook(HDC hdc, const POINT* p, int n) {
    if (g_settings.dimSeparators && p && n == 2 && p[0].y == p[1].y &&
        abs(p[1].x - p[0].x) >= 40 && IsDarkMode()) {
        HGDIOBJ pen = GetCurrentObject(hdc, OBJ_PEN);
        COLORREF color = 0;
        int width = 1;
        bool known = false;
        if (pen == GetStockObject(DC_PEN)) {
            color = GetDCPenColor(hdc);
            known = true;
        } else if (GetObjectType(pen) == OBJ_EXTPEN) {
            EXTLOGPEN elp = {};
            if (GetObjectW(pen, sizeof(elp), &elp)) {
                color = elp.elpColor;
                width = elp.elpWidth ? elp.elpWidth : 1;
                known = true;
            }
        } else {
            LOGPEN lp = {};
            if (GetObjectW(pen, sizeof(lp), &lp)) {
                color = lp.lopnColor;
                width = lp.lopnWidth.x ? lp.lopnWidth.x : 1;
                known = true;
            }
        }
        if (known && Luminance(color) > 0x28) {
            HPEN dim = CreatePen(
                PS_SOLID, width,
                BlendColor(color, kDarkPaneBackground, g_settings.strength));
            if (dim) {
                HGDIOBJ old = SelectObject(hdc, dim);
                BOOL ret = Polyline_Next(hdc, p, n);
                SelectObject(hdc, old);
                DeleteObject(dim);
                return ret;
            }
        }
    }
    return Polyline_Next(hdc, p, n);
}

// Pins in the nav pane come from a tiny image list (one column, a few images),
// unlike folder icons, which come from the large system image list.
BOOL WINAPI GdiAlphaBlend_Hook(HDC d,
                               int x,
                               int y,
                               int w,
                               int h,
                               HDC s,
                               int sx,
                               int sy,
                               int sw,
                               int sh,
                               BLENDFUNCTION bf) {
    if (g_settings.dimPins && g_settings.strength < 100 &&
        (bf.AlphaFormat & AC_SRC_ALPHA) && w <= 48 && h <= 48) {
        BITMAP bm = {};
        HGDIOBJ src = GetCurrentObject(s, OBJ_BITMAP);
        if (src && GetObjectW(src, sizeof(bm), &bm) && bm.bmBitsPixel == 32 &&
            bm.bmWidth == sw && bm.bmWidth <= 48 &&
            bm.bmHeight <= bm.bmWidth * 8) {
            bf.SourceConstantAlpha =
                (BYTE)(bf.SourceConstantAlpha * g_settings.strength / 100);
        }
    }
    return GdiAlphaBlend_Orig(d, x, y, w, h, s, sx, sy, sw, sh, bf);
}

// ---------------------------------------------------------------- window frames
// Removes the 1px DWM border and sets a dark-mode title bar colour on every
// top-level window. Runs on its own thread in one explorer.exe process only.

namespace frame {

constexpr int kBorderColor = 34;   // DWMWA_BORDER_COLOR
constexpr int kCaptionColor = 35;  // DWMWA_CAPTION_COLOR
constexpr DWORD kColorNone = 0xFFFFFFFE;
constexpr DWORD kColorDefault = 0xFFFFFFFF;
constexpr UINT kMsgReapply = WM_APP + 1;

HANDLE g_mutex;
HANDLE g_thread;
DWORD g_threadId;
std::atomic<bool> g_lastDark{true};

// Explorer's own popups (WinUI 3 context menus) set their border colour each
// time they open; keep it at "none" while border removal is on.
std::atomic<bool> g_guardBorders{false};
using DwmSetWindowAttribute_t = decltype(&DwmSetWindowAttribute);
DwmSetWindowAttribute_t DwmSetWindowAttribute_Orig;
HRESULT WINAPI DwmSetWindowAttribute_Hook(HWND hwnd, DWORD attr, LPCVOID value, DWORD size) {
    if (attr == (DWORD)kBorderColor && g_guardBorders && value && size == sizeof(DWORD) &&
        *(const DWORD*)value != kColorNone) {
        DWORD none = kColorNone;
        return DwmSetWindowAttribute_Orig(hwnd, attr, &none, sizeof(none));
    }
    return DwmSetWindowAttribute_Orig(hwnd, attr, value, size);
}

void Apply(HWND hwnd, bool restore) {
    DWORD border =
        (!restore && g_settings.removeBorders) ? kColorNone : kColorDefault;
    DWORD caption = kColorDefault;
    if (!restore && g_settings.captionColorRef != kColorDefault &&
        g_lastDark) {
        caption = g_settings.captionColorRef;
    }
    DwmSetWindowAttribute(hwnd, kBorderColor, &border, sizeof(border));
    DwmSetWindowAttribute(hwnd, kCaptionColor, &caption, sizeof(caption));
}

void ApplyAll(bool restore) {
    EnumWindows(
        [](HWND hwnd, LPARAM lParam) -> BOOL {
            Apply(hwnd, lParam != 0);
            return TRUE;
        },
        restore);
}

void CALLBACK OnWinEvent(HWINEVENTHOOK,
                         DWORD,
                         HWND hwnd,
                         LONG idObject,
                         LONG,
                         DWORD,
                         DWORD) {
    if (idObject == OBJID_WINDOW && hwnd && GetAncestor(hwnd, GA_ROOT) == hwnd) {
        Apply(hwnd, false);
    }
}

DWORD WINAPI ThreadProc(LPVOID) {
    MSG msg;
    // make sure the thread has a message queue before signalling readiness
    PeekMessage(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);

    g_lastDark = IsDarkMode();
    ApplyAll(false);

    HWINEVENTHOOK hook =
        SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr,
                        OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT);
    UINT_PTR timer = SetTimer(nullptr, 0, 2000, nullptr);

    while (GetMessage(&msg, nullptr, 0, 0) > 0) {
        if (msg.message == WM_TIMER && msg.hwnd == nullptr) {
            bool dark = IsDarkMode();
            if (dark != g_lastDark) {
                g_lastDark = dark;
                ApplyAll(false);
            }
            continue;
        }
        if (msg.message == kMsgReapply) {
            g_lastDark = IsDarkMode();
            ApplyAll(false);
            continue;
        }
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }

    if (timer) {
        KillTimer(nullptr, timer);
    }
    if (hook) {
        UnhookWinEvent(hook);
    }
    ApplyAll(true);
    return 0;
}

void Start() {
    // explorer.exe can run as several processes; only one should do this.
    g_mutex = CreateMutex(nullptr, FALSE, L"Local\\WindhawkExplorerDimChromeFrames");
    if (!g_mutex) {
        return;
    }
    if (WaitForSingleObject(g_mutex, 0) != WAIT_OBJECT_0) {
        CloseHandle(g_mutex);
        g_mutex = nullptr;
        return;
    }
    g_thread = CreateThread(nullptr, 0, ThreadProc, nullptr, 0, &g_threadId);
}

void Reapply() {
    if (g_thread) {
        PostThreadMessage(g_threadId, kMsgReapply, 0, 0);
    }
}

void Stop() {
    g_guardBorders = false;
    if (g_thread) {
        PostThreadMessage(g_threadId, WM_QUIT, 0, 0);
        WaitForSingleObject(g_thread, 5000);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
    if (g_mutex) {
        ReleaseMutex(g_mutex);
        CloseHandle(g_mutex);
        g_mutex = nullptr;
    }
}

}  // namespace frame

// ---------------------------------------------------------------- lifecycle

template <typename T>
void HookExport(HMODULE module, const char* name, T hook, T* original) {
    void* target = module ? (void*)GetProcAddress(module, name) : nullptr;
    if (target) {
        Wh_SetFunctionHook(target, (void*)hook, (void**)original);
    } else {
        Wh_Log(L"Missing export %S", name);
    }
}

// Explorer-only hooks (called from Wh_ModInit in explorer.exe).
void Init() {
    HMODULE ux = LoadLibraryEx(L"uxtheme.dll", nullptr,
                               LOAD_LIBRARY_SEARCH_SYSTEM32);
    HookExport(ux, "DrawThemeBackground", DrawThemeBackground_Hook,
               &DrawThemeBackground_Next);
    HookExport(ux, "DrawThemeBackgroundEx", DrawThemeBackgroundEx_Hook,
               &DrawThemeBackgroundEx_Next);
    HookExport(GetModuleHandle(L"gdi32.dll"), "Polyline", Polyline_Hook,
               &Polyline_Next);
    HookExport(ux, "OpenThemeData", OpenThemeData_Hook, &OpenThemeData_Orig);
    HookExport(ux, "OpenThemeDataEx", OpenThemeDataEx_Hook,
               &OpenThemeDataEx_Orig);
    HookExport(ux, "OpenThemeDataForDpi", OpenThemeDataForDpi_Hook,
               &OpenThemeDataForDpi_Orig);
    HookExport(GetModuleHandle(L"gdi32.dll"), "GdiAlphaBlend",
               GdiAlphaBlend_Hook, &GdiAlphaBlend_Orig);
    if (g_settings.removeBorders) {
        frame::g_guardBorders = true;
        HookExport(LoadLibraryEx(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "DwmSetWindowAttribute",
                   frame::DwmSetWindowAttribute_Hook, &frame::DwmSetWindowAttribute_Orig);
    }
}

void AfterInit() {
    frame::Start();
}

void Uninit() {
    frame::Stop();
}

void SettingsChanged() {
    frame::Reapply();
}

}  // namespace dimchrome

