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
    int lightPinOpacity = 70;     // pin opacity in light mode, 0..100
    bool lightPaneDivider = true;  // light mode: line between the panes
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
    g_settings.lightPinOpacity = Clamp100(Wh_GetIntSetting(L"lightPinOpacity"));
    g_settings.lightPaneDivider = Wh_GetIntSetting(L"lightPaneDivider");
    g_settings.removeBorders = Wh_GetIntSetting(L"removeWindowBorders");

    g_settings.captionColorRef = 0xFFFFFFFF;
    auto color = WindhawkUtils::StringSetting::make(L"darkTitleBarColor");
    PCWSTR hex = color.get()[0] == L'#' ? color.get() + 1 : color.get();
    if (wcslen(hex) == 6) {
        wchar_t* end = nullptr;
        unsigned long rgb = wcstoul(hex, &end, 16);
        if (end && *end == 0) {
            g_settings.captionColorRef =
                RGB((rgb >> 16) & 0xFF, (rgb >> 8) & 0xFF, rgb & 0xFF);
        }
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

// What the mod needs to know about a theme handle, worked out once when the
// handle is opened (or first drawn with) instead of on every paint.
struct ThemeInfo {
    Kind kind = Kind::Other;
    bool listView = false;     // LVP_LISTITEM highlights
    bool previewPane = false;  // pane splitter
    bool probed = false;       // class unknown, identified by its parts
};

SRWLOCK g_themeLock = SRWLOCK_INIT;
std::unordered_map<HTHEME, ThemeInfo> g_themes;

ThemeInfo InfoFromClassList(LPCWSTR classList) {
    std::wstring_view cls = classList;
    ThemeInfo info;
    info.kind = ContainsNoCase(cls, L"TreeView")    ? Kind::TreeView
                : ContainsNoCase(cls, L"ScrollBar") ? Kind::ScrollBar
                                                    : Kind::Other;
    info.listView = ContainsNoCase(cls, L"ListView");
    info.previewPane = ContainsNoCase(cls, L"PreviewPane");
    return info;
}

void RememberTheme(HTHEME h, LPCWSTR classList) {
    if (!h || !classList) {
        return;
    }
    ThemeInfo info = InfoFromClassList(classList);
    AcquireSRWLockExclusive(&g_themeLock);
    g_themes[h] = info;
    ReleaseSRWLockExclusive(&g_themeLock);
}

void ForgetTheme(HTHEME h) {
    AcquireSRWLockExclusive(&g_themeLock);
    g_themes.erase(h);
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

ThemeInfo InfoOf(HTHEME th) {
    AcquireSRWLockShared(&g_themeLock);
    auto it = g_themes.find(th);
    bool found = it != g_themes.end();
    ThemeInfo info = found ? it->second : ThemeInfo{};
    ReleaseSRWLockShared(&g_themeLock);
    if (found) {
        return info;
    }

    info.kind = ProbeKind(th);
    info.probed = true;
    AcquireSRWLockExclusive(&g_themeLock);
    g_themes[th] = info;
    ReleaseSRWLockExclusive(&g_themeLock);
    return info;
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

// A closed handle value can be reused for another class.
using CloseThemeData_t = decltype(&CloseThemeData);
CloseThemeData_t CloseThemeData_Orig;
HRESULT WINAPI CloseThemeData_Hook(HTHEME h) {
    ForgetTheme(h);
    return CloseThemeData_Orig(h);
}
// ---------------------------------------------------------------- dim levels

// Hover/selection backgrounds of tree items (nav pane) and list items (file
// list). These fade toward transparent so the pane background shows through.
int HighlightLevel(ThemeInfo const& info, int part, int state) {
    if (g_settings.highlightStrength >= 100 || part != 1 || state <= 1) {
        return -1;
    }
    if (info.kind == Kind::TreeView || info.listView) {  // TVP_TREEITEM, LVP_LISTITEM
        return g_settings.highlightStrength;
    }
    return -1;
}

// Vertical pane splitters, e.g. between the navigation pane and the files
// (PreviewPane class, parts 3/4: a few px wide, full height). The class is
// often unknown, so also match by shape.
bool IsPaneSplitter(ThemeInfo const& info, int part, LPCRECT rc) {
    if (part != 3 && part != 4) {
        return false;
    }
    int w = rc->right - rc->left, h = rc->bottom - rc->top;
    bool shape = w > 0 && w <= 4 && h >= 100;
    return info.previewPane || (shape && info.probed && info.kind == Kind::Other);
}

// In light mode the splitter is drawn almost white. Draw it as a 1px line in
// the colour of the line under the command bar (see exui Tone::Line).
constexpr COLORREF kLightDividerColor = RGB(0xE5, 0xE5, 0xE5);

bool LightDivider(ThemeInfo const& info, int part, LPCRECT rc) {
    return g_settings.lightPaneDivider && !IsDarkMode() && IsPaneSplitter(info, part, rc);
}

void DrawLightDivider(HDC hdc, LPCRECT rc, LPCRECT clip) {
    int x = rc->left + (rc->right - rc->left) / 2;
    RECT line = {x, rc->top, x + 1, rc->bottom};
    if (clip && !IntersectRect(&line, &line, clip)) {
        return;
    }
    if (HBRUSH brush = CreateSolidBrush(kLightDividerColor)) {
        FillRect(hdc, &line, brush);
        DeleteObject(brush);
    }
}

// The status bar has no theme part to hook. In light mode, a line in the same
// colour is drawn across the window above it, when the folder view (the
// DirectUIHWND that hosts the navigation pane, files and status bar) paints.
bool IsFolderViewHost(HWND hwnd) {
    WCHAR cls[32];
    if (!GetClassNameW(hwnd, cls, ARRAYSIZE(cls)) || wcscmp(cls, L"DirectUIHWND") != 0) {
        return false;
    }
    HWND parent = GetParent(hwnd);
    return parent && GetClassNameW(parent, cls, ARRAYSIZE(cls)) && wcscmp(cls, L"DUIViewWndClassName") == 0;
}

// Bottom edge of the files view in the host's client coordinates, or -1.
int FilesViewBottom(HWND host) {
    for (HWND sink = FindWindowEx(host, nullptr, L"CtrlNotifySink", nullptr); sink;
         sink = FindWindowEx(host, sink, L"CtrlNotifySink", nullptr)) {
        if (IsWindowVisible(sink) && FindWindowEx(sink, nullptr, L"SHELLDLL_DefView", nullptr)) {
            RECT r;
            GetWindowRect(sink, &r);
            MapWindowPoints(HWND_DESKTOP, host, reinterpret_cast<POINT*>(&r), 2);
            return r.bottom;
        }
    }
    return -1;
}

decltype(&EndPaint) EndPaint_Orig;
BOOL WINAPI EndPaint_Hook(HWND hwnd, const PAINTSTRUCT* ps) {
    if (g_settings.lightPaneDivider && ps && ps->hdc && !IsDarkMode() && IsFolderViewHost(hwnd)) {
        RECT client;
        int y = FilesViewBottom(hwnd);
        // No line when the status bar is hidden (the files view reaches the bottom).
        if (GetClientRect(hwnd, &client) && y > 0 && y < client.bottom) {
            RECT line = {client.left, y, client.right, y + 1};
            if (HBRUSH brush = CreateSolidBrush(kLightDividerColor)) {
                FillRect(ps->hdc, &line, brush);
                DeleteObject(brush);
            }
        }
    }
    return EndPaint_Orig(hwnd, ps);
}

// Brightness (0..100) to draw a part at, or -1 to leave it untouched.
int DimLevel(ThemeInfo const& info, int part, int state, LPCRECT rc) {
    int normal = g_settings.strength;
    int hover = g_settings.hoverStrength;
    Kind kind = info.kind;

    if (g_settings.dimSeparators && IsPaneSplitter(info, part, rc)) {
        return normal;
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

        // The dominant colour. Theme parts use only a few colours, so a few
        // slots are enough; anti-aliased edge pixels don't win anyway.
        DWORD base = 0;
        if (!transparentBase) {
            constexpr int kSlots = 8;
            DWORD colors[kSlots];
            int counts[kSlots] = {};
            int used = 0;
            int best = -1;
            for (size_t i = 0; i < n; ++i) {
                int slot = 0;
                while (slot < used && colors[slot] != px[i]) {
                    ++slot;
                }
                if (slot == used) {
                    if (used == kSlots) {
                        continue;
                    }
                    colors[used++] = px[i];
                }
                if (++counts[slot] > best) {
                    best = counts[slot];
                    base = colors[slot];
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
        ThemeInfo info = InfoOf(th);
        if (LightDivider(info, part, rc)) {
            HRESULT hr = DrawThemeBackground_Next(th, hdc, part, state, rc, clip);
            DrawLightDivider(hdc, rc, clip);
            return hr;
        }
        int level = HighlightLevel(info, part, state);
        bool toTransparent = level >= 0;
        if (!toTransparent) {
            level = DimLevel(info, part, state, rc);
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
        ThemeInfo info = InfoOf(th);
        if (LightDivider(info, part, rc)) {
            HRESULT hr = DrawThemeBackgroundEx_Next(th, hdc, part, state, rc, opts);
            bool clipped = opts && (opts->dwFlags & DTBG_CLIPRECT);
            DrawLightDivider(hdc, rc, clipped ? &opts->rcClip : nullptr);
            return hr;
        }
        int level = HighlightLevel(info, part, state);
        bool toTransparent = level >= 0;
        if (!toTransparent) {
            level = DimLevel(info, part, state, rc);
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
    // Dark mode uses the dim strength; light mode has its own pin opacity.
    int level = !g_settings.dimPins ? 100 : IsDarkMode() ? g_settings.strength : g_settings.lightPinOpacity;
    if (level < 100 && (bf.AlphaFormat & AC_SRC_ALPHA) && w <= 48 && h <= 48) {
        BITMAP bm = {};
        HGDIOBJ src = GetCurrentObject(s, OBJ_BITMAP);
        if (src && GetObjectW(src, sizeof(bm), &bm) && bm.bmBitsPixel == 32 &&
            bm.bmWidth == sw && bm.bmWidth <= 48 &&
            bm.bmHeight <= bm.bmWidth * 8) {
            bf.SourceConstantAlpha = (BYTE)(bf.SourceConstantAlpha * level / 100);
        }
    }
    return GdiAlphaBlend_Orig(d, x, y, w, h, s, sx, sy, sw, sh, bf);
}

// ---------------------------------------------------------------- window frames
// Removes the 1px DWM border and sets a dark-mode title bar colour on every
// top-level window. Runs on its own thread in the explorer.exe process that
// owns the taskbar (the shell process), started when the taskbar exists.

namespace frame {

constexpr DWORD kBorderColor = 34;   // DWMWA_BORDER_COLOR
constexpr DWORD kCaptionColor = 35;  // DWMWA_CAPTION_COLOR
constexpr DWORD kTextColor = 36;     // DWMWA_TEXT_COLOR
constexpr DWORD kColorNone = 0xFFFFFFFE;
constexpr DWORD kColorDefault = 0xFFFFFFFF;
constexpr COLORREF kLightCaptionText = RGB(0xFF, 0xFF, 0xFF);

std::atomic<bool> g_started;
HANDLE g_thread;
DWORD g_threadId;

// Frame thread only.
bool g_dark = true;
// What the mod set on each window, so it only ever resets its own values and
// leaves colours that apps set themselves alone.
enum : BYTE { kSetBorder = 1, kSetCaption = 2 };
std::unordered_map<HWND, BYTE> g_touched;

// Explorer's own popups (WinUI 3 context menus) set their border colour each
// time they open; keep it at "none" while border removal is on.
std::atomic<bool> g_guardBorders{false};
using DwmSetWindowAttribute_t = decltype(&DwmSetWindowAttribute);
DwmSetWindowAttribute_t DwmSetWindowAttribute_Orig;
HRESULT WINAPI DwmSetWindowAttribute_Hook(HWND hwnd, DWORD attr, LPCVOID value, DWORD size) {
    if (attr == kBorderColor && g_guardBorders && value && size == sizeof(DWORD) &&
        *(const DWORD*)value != kColorNone) {
        DWORD none = kColorNone;
        return DwmSetWindowAttribute_Orig(hwnd, attr, &none, sizeof(none));
    }
    return DwmSetWindowAttribute_Orig(hwnd, attr, value, size);
}

HRESULT SetAttribute(HWND hwnd, DWORD attr, DWORD value) {
    auto set = DwmSetWindowAttribute_Orig ? DwmSetWindowAttribute_Orig : DwmSetWindowAttribute;
    return set(hwnd, attr, &value, sizeof(value));
}

void Apply(HWND hwnd) {
    bool caption = g_settings.captionColorRef != kColorDefault && g_dark;
    auto it = g_touched.find(hwnd);
    BYTE set = it != g_touched.end() ? it->second : 0;
    BYTE was = set;

    if (g_settings.removeBorders) {
        SetAttribute(hwnd, kBorderColor, kColorNone);
        set |= kSetBorder;
    }
    if (caption) {
        SetAttribute(hwnd, kCaptionColor, g_settings.captionColorRef);
        // Apps without dark title bars keep dark caption text; make it readable.
        SetAttribute(hwnd, kTextColor, kLightCaptionText);
        set |= kSetCaption;
    } else if (set & kSetCaption) {
        // Back to light mode: undo only what the mod set.
        SetAttribute(hwnd, kCaptionColor, kColorDefault);
        SetAttribute(hwnd, kTextColor, kColorDefault);
        set &= ~kSetCaption;
    }

    if (set) {
        g_touched[hwnd] = set;
    } else if (was) {
        g_touched.erase(hwnd);
    }
}

void ApplyAll() {
    EnumWindows(
        [](HWND hwnd, LPARAM) -> BOOL {
            Apply(hwnd);
            return TRUE;
        },
        0);
}

// Puts back the defaults on the windows the mod changed (and that still exist).
void RestoreTouched() {
    for (auto [hwnd, set] : g_touched) {
        if (!IsWindow(hwnd)) {
            continue;
        }
        if (set & kSetBorder) {
            SetAttribute(hwnd, kBorderColor, kColorDefault);
        }
        if (set & kSetCaption) {
            SetAttribute(hwnd, kCaptionColor, kColorDefault);
            SetAttribute(hwnd, kTextColor, kColorDefault);
        }
    }
    g_touched.clear();
}
void CALLBACK OnWinEvent(HWINEVENTHOOK, DWORD event, HWND hwnd, LONG idObject, LONG, DWORD, DWORD) {
    if (idObject != OBJID_WINDOW || !hwnd) {
        return;
    }
    if (event == EVENT_OBJECT_DESTROY) {
        g_touched.erase(hwnd);
    } else if (GetAncestor(hwnd, GA_ROOT) == hwnd) {
        Apply(hwnd);
    }
}

bool ReadDarkMode() {
    DWORD v = 1;
    DWORD size = sizeof(v);
    RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
                 L"AppsUseLightTheme", RRF_RT_REG_DWORD, nullptr, &v, &size);
    return v == 0;
}

DWORD WINAPI ThreadProc(LPVOID readyEvent) {
    MSG msg;
    // Create the message queue before Start() returns, so that a WM_QUIT
    // posted by Stop() can't be lost.
    PeekMessage(&msg, nullptr, WM_USER, WM_USER, PM_NOREMOVE);
    SetEvent((HANDLE)readyEvent);

    // Dark mode changes are signalled through the Personalize key.
    HKEY key = nullptr;
    HANDLE changed = CreateEvent(nullptr, FALSE, FALSE, nullptr);
    RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize", 0,
                  KEY_NOTIFY, &key);
    auto watch = [&] {
        if (key && changed) {
            RegNotifyChangeKeyValue(key, FALSE, REG_NOTIFY_CHANGE_LAST_SET, changed, TRUE);
        }
    };
    watch();

    g_dark = ReadDarkMode();
    ApplyAll();
    HWINEVENTHOOK hookShow =
        SetWinEventHook(EVENT_OBJECT_CREATE, EVENT_OBJECT_SHOW, nullptr, OnWinEvent, 0, 0, WINEVENT_OUTOFCONTEXT);

    bool quit = false;
    while (!quit) {
        DWORD count = changed ? 1 : 0;
        DWORD r = MsgWaitForMultipleObjects(count, &changed, FALSE, INFINITE, QS_ALLINPUT);
        if (count && r == WAIT_OBJECT_0) {
            watch();
            bool dark = ReadDarkMode();
            if (dark != g_dark) {
                g_dark = dark;
                ApplyAll();
            }
            continue;
        }
        while (PeekMessage(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if (msg.message == WM_QUIT) {
                quit = true;
                break;
            }

            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    if (hookShow) {
        UnhookWinEvent(hookShow);
    }
    RestoreTouched();
    if (key) {
        RegCloseKey(key);
    }
    if (changed) {
        CloseHandle(changed);
    }
    return 0;
}

// Called in the shell process once the taskbar window exists (from
// Wh_ModAfterInit, or when Explorer creates the taskbar after the mod loaded).
void Start() {
    // Nothing to do with both features off.
    if (!g_settings.removeBorders && g_settings.captionColorRef == kColorDefault) {
        return;
    }
    if (g_started.exchange(true)) {
        return;
    }
    HANDLE ready = CreateEvent(nullptr, TRUE, FALSE, nullptr);
    if (!ready) {
        return;
    }
    g_thread = CreateThread(nullptr, 0, ThreadProc, ready, 0, &g_threadId);
    if (g_thread) {
        WaitForSingleObject(ready, INFINITE);
    }
    CloseHandle(ready);
}


void Stop() {
    g_guardBorders = false;
    if (g_thread) {
        PostThreadMessage(g_threadId, WM_QUIT, 0, 0);
        WaitForSingleObject(g_thread, INFINITE);
        CloseHandle(g_thread);
        g_thread = nullptr;
    }
}

bool IsShellProcess() {
    DWORD pid = 0;
    GetWindowThreadProcessId(FindWindow(L"Shell_TrayWnd", nullptr), &pid);
    return pid == GetCurrentProcessId();
}

}  // namespace frame

// ---------------------------------------------------------------- lifecycle

template <typename T>
void HookExport(HMODULE module, const char* name, T hook, T* original) {
    auto target = module ? reinterpret_cast<T>(GetProcAddress(module, name)) : nullptr;
    if (target) {
        WindhawkUtils::SetFunctionHook(target, hook, original);
    } else {
        Wh_Log(L"Missing export %S", name);
    }
}

// Explorer-only hooks (called from Wh_ModInit in explorer.exe).
void Init() {
    HMODULE ux = LoadLibraryEx(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    HMODULE gdi = GetModuleHandle(L"gdi32.dll");
    HookExport(ux, "DrawThemeBackground", DrawThemeBackground_Hook, &DrawThemeBackground_Next);
    HookExport(ux, "DrawThemeBackgroundEx", DrawThemeBackgroundEx_Hook, &DrawThemeBackgroundEx_Next);
    HookExport(gdi, "Polyline", Polyline_Hook, &Polyline_Next);
    HookExport(ux, "OpenThemeData", OpenThemeData_Hook, &OpenThemeData_Orig);
    HookExport(ux, "OpenThemeDataEx", OpenThemeDataEx_Hook, &OpenThemeDataEx_Orig);
    HookExport(ux, "OpenThemeDataForDpi", OpenThemeDataForDpi_Hook, &OpenThemeDataForDpi_Orig);
    HookExport(ux, "CloseThemeData", CloseThemeData_Hook, &CloseThemeData_Orig);
    HookExport(gdi, "GdiAlphaBlend", GdiAlphaBlend_Hook, &GdiAlphaBlend_Orig);
    if (g_settings.lightPaneDivider) {
        HookExport(GetModuleHandle(L"user32.dll"), "EndPaint", EndPaint_Hook, &EndPaint_Orig);
    }
    if (g_settings.removeBorders) {
        frame::g_guardBorders = true;
        HookExport(LoadLibraryEx(L"dwmapi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32), "DwmSetWindowAttribute",
                   frame::DwmSetWindowAttribute_Hook, &frame::DwmSetWindowAttribute_Orig);
    }
}

void AfterInit() {
    if (frame::IsShellProcess()) {
        frame::Start();
    }
}

// The taskbar was just created on this thread: this is the shell process.
void OnTaskbarCreated() {
    frame::Start();
}

void Uninit() {
    frame::Stop();
}

}  // namespace dimchrome
