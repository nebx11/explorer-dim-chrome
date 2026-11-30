// ============================================================================
// Taskbar and Start menu styling (system XAML / Windows.UI.Xaml)
//
//   Rectangle#BackgroundStroke   Visibility      = Collapsed  (top line / edge)
//   Border#AcrylicBorder         BorderThickness = 0          (borders)
//   Border#AppBorder             BorderThickness = 0          (Search panel)
//
// Runs in explorer.exe (taskbar and its flyouts), StartMenuExperienceHost.exe
// (Start menu) and SearchHost.exe (Windows Search).
// ============================================================================

namespace tbui {

namespace wf = winrt::Windows::Foundation;
namespace wux = winrt::Windows::UI::Xaml;

bool g_hideTopLine = true;
bool g_noFlyoutBorders = true;
bool g_isStartMenuProcess = false;
bool g_isSearchProcess = false;
bool g_isShellProcess = false;      // ShellExperienceHost.exe / ShellHost.exe
bool g_evenStartBackground = true;  // hide the Start menu's lighter top overlay

thread_local xaml::AppliedValues<wux::DependencyObject, wux::DependencyProperty> g_applied;

#if DIMCHROME_DEBUG_LOG
// Debug: log elements that draw an outline, with their parent chain.
void DumpBordered(wux::FrameworkElement const& fe, std::wstring const& type, std::wstring const& name) {
    static thread_local std::unordered_set<std::wstring> seen;
    wux::Thickness th{};
    wux::Media::Brush brush{nullptr};
    if (auto c = fe.try_as<wux::Controls::Control>()) { th = c.BorderThickness(); brush = c.BorderBrush(); }
    else if (auto b = fe.try_as<wux::Controls::Border>()) { th = b.BorderThickness(); brush = b.BorderBrush(); }
    else if (auto g = fe.try_as<wux::Controls::Grid>()) { th = g.BorderThickness(); brush = g.BorderBrush(); }
    else if (auto s = fe.try_as<wux::Controls::StackPanel>()) { th = s.BorderThickness(); brush = s.BorderBrush(); }
    if (!brush || (th.Left == 0 && th.Top == 0 && th.Right == 0 && th.Bottom == 0)) return;
    std::wstring col;
    if (auto sc = brush.try_as<wux::Media::SolidColorBrush>()) {
        auto c = sc.Color(); wchar_t b[24]; swprintf_s(b, L"#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); col = b;
        if (c.A == 0) return;  // invisible
    } else col = winrt::get_class_name(brush).c_str();
    std::wstring chain;
    wux::DependencyObject d = fe;
    for (int i = 0; i < 5 && (d = wux::Media::VisualTreeHelper::GetParent(d)); ++i) {
        chain += L" < "; chain += winrt::get_class_name(d);
        if (auto pf = d.try_as<wux::FrameworkElement>(); pf && !pf.Name().empty()) chain += L"#" + std::wstring(pf.Name());
    }
    wchar_t buf[64]; swprintf_s(buf, L" th=%.1f,%.1f,%.1f,%.1f ", th.Left, th.Top, th.Right, th.Bottom);
    std::wstring line = type + L"#" + name + buf + col + chain;
    if (!seen.insert(line).second) return;
    DbgLog(L"BD %s", line.c_str());
}

// Debug: log Start menu elements that paint a background (to find targets).
[[maybe_unused]] void DumpBackground(wux::FrameworkElement const& fe, std::wstring const& type, std::wstring const& name) {
    static thread_local std::unordered_set<std::wstring> seen;
    wux::Media::Brush brush{nullptr};
    if (auto p = fe.try_as<wux::Controls::Panel>()) brush = p.Background();
    else if (auto b = fe.try_as<wux::Controls::Border>()) brush = b.Background();
    else if (auto c = fe.try_as<wux::Controls::Control>()) brush = c.Background();
    std::wstring extra;
    if (auto b = fe.try_as<wux::Controls::Border>()) {
        auto th = b.BorderThickness(); wchar_t buf[96];
        auto bb = b.BorderBrush().try_as<wux::Media::SolidColorBrush>();
        swprintf_s(buf, L" border=%.1f,%.1f,%.1f,%.1f", th.Left, th.Top, th.Right, th.Bottom); extra += buf;
        if (bb) { auto c = bb.Color(); swprintf_s(buf, L" borderBrush=#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); extra += buf; }
        else if (b.BorderBrush()) { extra += L" borderBrush="; extra += winrt::get_class_name(b.BorderBrush()); }
    }
    if (auto s = fe.try_as<wux::Shapes::Shape>()) {
        wchar_t buf[96]; swprintf_s(buf, L" shape %.0fx%.0f strokeTh=%.1f", fe.ActualWidth(), fe.ActualHeight(), s.StrokeThickness()); extra += buf;
        if (auto st = s.Stroke().try_as<wux::Media::SolidColorBrush>()) { auto c = st.Color(); swprintf_s(buf, L" stroke=#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); extra += buf; }
        if (auto fl = s.Fill().try_as<wux::Media::SolidColorBrush>()) { auto c = fl.Color(); swprintf_s(buf, L" fill=#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); extra += buf; }
        brush = s.Fill();
    }
    if (!brush && extra.empty()) return;
    std::wstring desc = brush ? std::wstring(winrt::get_class_name(brush)) : std::wstring(L"(no bg)");
    if (auto s = brush.try_as<wux::Media::SolidColorBrush>()) {
        auto c = s.Color(); wchar_t buf[40]; swprintf_s(buf, L" #%02X%02X%02X%02X op=%.2f", c.A, c.R, c.G, c.B, s.Opacity()); desc += buf;
    } else if (auto a = brush.try_as<wux::Media::AcrylicBrush>()) {
        auto c = a.TintColor(); auto fb = a.FallbackColor(); wchar_t buf[80];
        swprintf_s(buf, L" tint=#%02X%02X%02X%02X tintOp=%.2f fallback=#%02X%02X%02X%02X", c.A, c.R, c.G, c.B, a.TintOpacity(), fb.A, fb.R, fb.G, fb.B); desc += buf;
    }
    std::wstring parent;
    if (auto p = wux::Media::VisualTreeHelper::GetParent(fe)) {
        parent = winrt::get_class_name(p);
        if (auto pf = p.try_as<wux::FrameworkElement>()) parent += L"#" + std::wstring(pf.Name());
    }
    desc += extra;
    std::wstring key = type + L"#" + name + L"|" + desc + L"|" + parent;
    if (!seen.insert(key).second) return;
    DbgLog(L"BG %s#%s  %s  parent=%s", type.c_str(), name.c_str(), desc.c_str(), parent.c_str());
}
#endif

struct Traits {
    // {9D7C2E61-0B4A-4F8E-A6D3-5E1C8B2F7A42}
    static constexpr CLSID kClsid = {
        0x9d7c2e61, 0x0b4a, 0x4f8e, {0xa6, 0xd3, 0x5e, 0x1c, 0x8b, 0x2f, 0x7a, 0x42}};
    static constexpr const wchar_t* kConnectionPrefix = L"VisualDiagConnection";
    using DispatcherQueue = winrt::Windows::System::DispatcherQueue;

    static HMODULE DiagnosticsModule() {
        return LoadLibraryEx(L"Windows.UI.Xaml.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    }

    static bool ApplyRules(wf::IInspectable const& obj) {
        auto fe = obj.try_as<wux::FrameworkElement>();
        if (!fe) {
            return false;
        }
        std::wstring type(winrt::get_class_name(fe));
        std::wstring name(fe.Name());
#if DIMCHROME_DEBUG_LOG
        try {
            DumpBordered(fe, type, name);
        } catch (...) {
        }
#endif

        if (name == L"BackgroundStroke" || name == L"AcrylicBorder") {
            DbgLog(L"tbui candidate %s#%s", type.c_str(), name.c_str());
        }
        if (g_hideTopLine && name == L"BackgroundStroke" && xaml::EndsWith(type, L".Rectangle")) {
            // Visibility alone can be overridden by the taskbar's own state
            // animations, so also make the line fully transparent.
            g_applied.Set(fe, wux::UIElement::VisibilityProperty(), winrt::box_value(wux::Visibility::Collapsed));
            g_applied.Set(fe, wux::UIElement::OpacityProperty(), winrt::box_value(0.0));
            g_applied.Set(fe, wux::Shapes::Shape::FillProperty(),
                          wux::Media::SolidColorBrush(winrt::Windows::UI::Color{0, 0, 0, 0}));
            DbgLog(L"tbui hid BackgroundStroke: vis=%d op=%.2f", (int)fe.Visibility(), fe.Opacity());
            return true;
        }
        if (g_isStartMenuProcess && g_evenStartBackground && name == L"AcrylicOverlay" &&
            xaml::EndsWith(type, L".Border")) {
            g_applied.Set(fe, wux::UIElement::VisibilityProperty(), winrt::box_value(wux::Visibility::Collapsed));
            return true;
        }
        // Windows Search draws its panel outline with AppBorder (AccentAppBorder
        // when the accent colour is shown on Start).
        if (g_isSearchProcess && g_noFlyoutBorders && (name == L"AppBorder" || name == L"AccentAppBorder") &&
            xaml::EndsWith(type, L".Border")) {
            g_applied.Set(fe, wux::Controls::Border::BorderThicknessProperty(),
                          winrt::box_value(wux::Thickness{0, 0, 0, 0}));
            return true;
        }
        if (g_noFlyoutBorders && name == L"AcrylicBorder" && xaml::EndsWith(type, L".Border")) {
            g_applied.Set(fe, wux::Controls::Border::BorderThicknessProperty(),
                          winrt::box_value(wux::Thickness{0, 0, 0, 0}));
            return true;
        }
        if (g_noFlyoutBorders && !g_isStartMenuProcess && !g_isSearchProcess) {
            if (auto prop = FlyoutOutlineProperty(fe, type, name)) {
                g_applied.Set(fe, prop, winrt::box_value(wux::Thickness{0, 0, 0, 0}));
                return true;
            }
        }
        return false;
    }

    // Flyout panels (Quick Settings, notification centre and calendar, toasts,
    // keyboard layout, tray overflow) draw their outer edge as a uniform 1px
    // line in the system flyout stroke colour, #66757575.
    static wux::DependencyProperty FlyoutOutlineProperty(wux::FrameworkElement const& fe, std::wstring const& type,
                                                         std::wstring const& name) {
        wux::DependencyProperty prop{nullptr};
        wux::Thickness th{};
        wux::Media::Brush brush{nullptr};
        if (auto b = fe.try_as<wux::Controls::Border>()) {
            prop = wux::Controls::Border::BorderThicknessProperty(); th = b.BorderThickness(); brush = b.BorderBrush();
        } else if (auto g = fe.try_as<wux::Controls::Grid>()) {
            prop = wux::Controls::Grid::BorderThicknessProperty(); th = g.BorderThickness(); brush = g.BorderBrush();
        } else {
            return nullptr;
        }
        if (name == L"OverflowFlyoutBackgroundBorder") {
            return prop;  // tray overflow (#33000000)
        }
        if (th.Left != 1 || th.Top != 1 || th.Right != 1 || th.Bottom != 1) {
            return nullptr;
        }
        auto solid = brush.try_as<wux::Media::SolidColorBrush>();
        if (!solid) {
            return nullptr;
        }
        auto c = solid.Color();
        return (c.A == 0x66 && c.R == 0x75 && c.G == 0x75 && c.B == 0x75) ? prop : nullptr;
    }

    static void RestoreAllForCurrentThread() {
        g_applied.RestoreAll([] { return wux::DependencyProperty::UnsetValue(); });
    }
};

using Hook = xaml::XamlHook<Traits>;

// Processes whose XAML lives on a CoreWindow (attached a moment after it opens).
bool IsCoreWindowProcess() {
    return g_isStartMenuProcess || g_isSearchProcess || g_isShellProcess;
}

bool Enabled() {
    return g_hideTopLine || g_noFlyoutBorders || (g_isStartMenuProcess && g_evenStartBackground);
}

// The taskbar's XAML lives in a DesktopWindowContentBridge child of the taskbar
// window. Flyouts and the input switcher get their own XAML host windows. The
// Start menu's XAML lives on its CoreWindow.
bool IsTaskbarXamlWindow(HWND hwnd) {
    if (IsCoreWindowProcess()) {
        return xaml::ClassIs(hwnd, L"Windows.UI.Core.CoreWindow");
    }
    if (xaml::ClassIs(hwnd, L"XamlExplorerHostIslandWindow") ||
        xaml::ClassIs(hwnd, L"Shell_InputSwitchTopLevelWindow")) {
        return true;
    }
    if (xaml::ClassIs(hwnd, L"Windows.UI.Composition.DesktopWindowContentBridge")) {
        HWND parent = GetParent(hwnd);
        return xaml::ClassIs(parent, L"Shell_TrayWnd") || xaml::ClassIs(parent, L"Shell_SecondaryTrayWnd");
    }
    return false;
}

void OnWindowCreated(HWND hwnd) {
    if (xaml::ClassIs(hwnd, L"Windows.UI.Composition.DesktopWindowContentBridge")) {
        WCHAR pc[64] = L"";
        GetClassName(GetParent(hwnd), pc, 64);
        DbgLog(L"bridge created, parent=%s match=%d", pc, (int)IsTaskbarXamlWindow(hwnd));
    }
    if (!Enabled() || !IsTaskbarXamlWindow(hwnd)) {
        return;
    }
    if (g_isSearchProcess || g_isShellProcess) {
        // Search's XAML isn't ready when its window is created; attach a
        // moment later, on the window's own thread.
        PTP_TIMER timer = CreateThreadpoolTimer(
            [](PTP_CALLBACK_INSTANCE, PVOID ctx, PTP_TIMER t) {
                xaml::RunOnWindowThread((HWND)ctx, [] { Hook::EnableCurrentThread(); });
                CloseThreadpoolTimer(t);
            },
            hwnd, nullptr);
        if (timer) {
            FILETIME due = {};
            *(LONGLONG*)&due = -1000 * 10000LL;  // 1 s
            SetThreadpoolTimer(timer, &due, 0, 0);
        }
        return;
    }
    Hook::EnableCurrentThread();
}

std::vector<HWND> ExistingWindows() {
    std::vector<HWND> result = xaml::ProcessWindows(IsTaskbarXamlWindow);  // top-level hosts
    if (IsCoreWindowProcess()) {
        return result;
    }
    for (HWND tray : xaml::ProcessWindows([](HWND h) {
             return xaml::ClassIs(h, L"Shell_TrayWnd") || xaml::ClassIs(h, L"Shell_SecondaryTrayWnd");
         })) {
        if (HWND bridge = FindWindowEx(tray, nullptr, L"Windows.UI.Composition.DesktopWindowContentBridge", nullptr)) {
            result.push_back(bridge);
        }
    }
    return result;
}

void AfterInit() {
    if (!Enabled()) {
        return;
    }
    auto windows = ExistingWindows();
    DbgLog(L"tbui AfterInit: %d existing windows", (int)windows.size());
    for (HWND hwnd : windows) {
        xaml::RunOnWindowThread(hwnd, [] { Hook::EnableCurrentThread(); });
    }
}

void Uninit() {
    for (HWND hwnd : ExistingWindows()) {
        xaml::RunOnWindowThread(hwnd, [] {
            if (Hook::threadEnabled) {
                Hook::TeardownCurrentThread();
            }
        });
    }
    Hook::Detach();
}

}  // namespace tbui

// ============================================================================
// Shared window-creation hooks and the TAP COM server
// ============================================================================

namespace xamlglue {

void OnWindowCreated(HWND hwnd) {
    exui::OnWindowCreated(hwnd);
    tbui::OnWindowCreated(hwnd);
}

using CreateWindowExW_t = decltype(&CreateWindowExW);
CreateWindowExW_t CreateWindowExW_Orig;
HWND WINAPI CreateWindowExW_Hook(DWORD exStyle, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w,
                                 int h, HWND parent, HMENU menu, HINSTANCE inst, LPVOID param) {
    HWND hwnd = CreateWindowExW_Orig(exStyle, cls, title, style, x, y, w, h, parent, menu, inst, param);
    if (hwnd) {
        OnWindowCreated(hwnd);
    }
    return hwnd;
}

using CreateWindowInBand_t = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU,
                                           HINSTANCE, PVOID, DWORD);
CreateWindowInBand_t CreateWindowInBand_Orig;
HWND WINAPI CreateWindowInBand_Hook(DWORD exStyle, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w,
                                    int h, HWND parent, HMENU menu, HINSTANCE inst, PVOID param, DWORD band) {
    HWND hwnd = CreateWindowInBand_Orig(exStyle, cls, title, style, x, y, w, h, parent, menu, inst, param, band);
    if (hwnd) {
        OnWindowCreated(hwnd);
    }
    return hwnd;
}

using CreateWindowInBandEx_t = HWND(WINAPI*)(DWORD, LPCWSTR, LPCWSTR, DWORD, int, int, int, int, HWND, HMENU,
                                             HINSTANCE, PVOID, DWORD, DWORD);
CreateWindowInBandEx_t CreateWindowInBandEx_Orig;
HWND WINAPI CreateWindowInBandEx_Hook(DWORD exStyle, LPCWSTR cls, LPCWSTR title, DWORD style, int x, int y, int w,
                                      int h, HWND parent, HMENU menu, HINSTANCE inst, PVOID param, DWORD band,
                                      DWORD typeFlags) {
    HWND hwnd = CreateWindowInBandEx_Orig(exStyle, cls, title, style, x, y, w, h, parent, menu, inst, param, band,
                                          typeFlags);
    if (hwnd) {
        OnWindowCreated(hwnd);
    }
    return hwnd;
}

void Init() {
    WindhawkUtils::SetFunctionHook(CreateWindowExW, CreateWindowExW_Hook, &CreateWindowExW_Orig);
    HMODULE user32 = GetModuleHandle(L"user32.dll");
    if (auto p = (CreateWindowInBand_t)GetProcAddress(user32, "CreateWindowInBand")) {
        WindhawkUtils::SetFunctionHook(p, CreateWindowInBand_Hook, &CreateWindowInBand_Orig);
    }
    if (auto p = (CreateWindowInBandEx_t)GetProcAddress(user32, "CreateWindowInBandEx")) {
        WindhawkUtils::SetFunctionHook(p, CreateWindowInBandEx_Hook, &CreateWindowInBandEx_Orig);
    }
}

}  // namespace xamlglue

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdll-attribute-on-redeclaration"

__declspec(dllexport) _Use_decl_annotations_ STDAPI DllGetClassObject(REFCLSID clsid, REFIID riid, LPVOID* ppv) try {
    *ppv = nullptr;
    if (clsid == exui::Traits::kClsid) {
        return winrt::make<xaml::SimpleFactory<xaml::TAP<exui::Traits>>>().as(riid, ppv);
    }
    if (clsid == tbui::Traits::kClsid) {
        return winrt::make<xaml::SimpleFactory<xaml::TAP<tbui::Traits>>>().as(riid, ppv);
    }
    return CLASS_E_CLASSNOTAVAILABLE;
} catch (...) {
    return winrt::to_hresult();
}

__declspec(dllexport) _Use_decl_annotations_ STDAPI DllCanUnloadNow() {
    return winrt::get_module_lock() ? S_FALSE : S_OK;
}

#pragma clang diagnostic pop

