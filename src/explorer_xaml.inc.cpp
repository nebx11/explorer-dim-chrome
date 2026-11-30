// ============================================================================
// File Explorer header styling (WinUI 3 / Microsoft.UI.Xaml)
//
//   Grid#NavigationBarControlGrid                 Background  = body
//   Path#SelectedBackgroundPath (selected tab)    Fill        = body
//   AddressBarControl > Grid#PART_LayoutRoot      Background  = header
//   AutoSuggestBox#FileExplorerSearchBox TextBox  Background  = header
//   AppBarSeparator                               Opacity     = 0.4
//   Command bar root grid                         BorderBrush = line
//   MenuFlyoutPresenter (context menus)           BorderThickness = 0
//
// Colours follow each element's ActualTheme.
// ============================================================================

namespace exui {

namespace wf = winrt::Windows::Foundation;
namespace mux = winrt::Microsoft::UI::Xaml;

bool g_enabled = true;       // "Style the File Explorer header" setting
bool g_noMenuBorder = true;  // "Remove context menu borders" setting

thread_local xaml::AppliedValues<mux::DependencyObject, mux::DependencyProperty> g_applied;
thread_local std::vector<mux::FrameworkElement::ActualThemeChanged_revoker> g_themeRevokers;

enum class Tone { Body, Header, Line };

mux::Media::SolidColorBrush ToneBrush(Tone tone, mux::FrameworkElement const& fe) {
    bool dark = fe.ActualTheme() == mux::ElementTheme::Dark;
    BYTE v = 0;
    switch (tone) {
        case Tone::Body:   v = dark ? 0x19 : 0xFF; break;
        case Tone::Header: v = dark ? 0x20 : 0xF3; break;
        case Tone::Line:   v = dark ? 0x26 : 0xE5; break;
    }
    return mux::Media::SolidColorBrush(winrt::Windows::UI::Color{0xFF, v, v, v});
}

std::wstring ClassOf(mux::DependencyObject const& d) {
    return d ? std::wstring(winrt::get_class_name(d)) : std::wstring();
}

mux::DependencyObject ParentOf(mux::DependencyObject const& d) {
    return d ? mux::Media::VisualTreeHelper::GetParent(d) : nullptr;
}

bool HasAncestor(mux::DependencyObject d, int maxDepth, std::wstring_view classSuffix, std::wstring_view name) {
    for (int i = 0; i < maxDepth && (d = ParentOf(d)); ++i) {
        if (!xaml::EndsWith(ClassOf(d), classSuffix)) {
            continue;
        }
        if (auto fe = d.try_as<mux::FrameworkElement>(); fe && fe.Name() == name) {
            return true;
        }
    }
    return false;
}

bool ApplyToElement(mux::FrameworkElement const& fe, bool watchTheme) {
    std::wstring type = ClassOf(fe);
    std::wstring name(fe.Name());
    bool themed = true;

    if (xaml::EndsWith(type, L".Grid") && name == L"NavigationBarControlGrid") {
        g_applied.Set(fe, mux::Controls::Panel::BackgroundProperty(), ToneBrush(Tone::Body, fe));
    } else if (xaml::EndsWith(type, L".Path") && name == L"SelectedBackgroundPath") {
        g_applied.Set(fe, mux::Shapes::Shape::FillProperty(), ToneBrush(Tone::Body, fe));
    } else if (xaml::EndsWith(type, L".Grid") && name == L"PART_LayoutRoot" &&
               ClassOf(ParentOf(fe)) == L"FileExplorerExtensions.AddressBarControl") {
        g_applied.Set(fe, mux::Controls::Panel::BackgroundProperty(), ToneBrush(Tone::Header, fe));
    } else if (xaml::EndsWith(type, L".TextBox") &&
               HasAncestor(fe, 4, L".AutoSuggestBox", L"FileExplorerSearchBox")) {
        g_applied.Set(fe, mux::Controls::Control::BackgroundProperty(), ToneBrush(Tone::Header, fe));
    } else if (xaml::EndsWith(type, L".AppBarSeparator")) {
        g_applied.Set(fe, mux::UIElement::OpacityProperty(), winrt::box_value(0.4));
        themed = false;
    } else if (xaml::EndsWith(type, L".Grid") &&
               (name == L"CommandBarControlRootGrid" ||
                ClassOf(ParentOf(fe)) == L"FileExplorerExtensions.CommandBarControl_Wave1")) {
        g_applied.Set(fe, mux::Controls::Grid::BorderBrushProperty(), ToneBrush(Tone::Line, fe));
    } else {
        return false;
    }

    if (themed && watchTheme) {
        // Re-pick colours when the element switches between light and dark.
        g_themeRevokers.push_back(fe.ActualThemeChanged(
            winrt::auto_revoke, [](mux::FrameworkElement const& sender, wf::IInspectable const&) {
                try {
                    ApplyToElement(sender, false);
                } catch (...) {
                }
            }));
    }
    return true;
}

#if DIMCHROME_DEBUG_LOG
// Debug: log elements that draw a border, with their parent chain, to find
// what outlines a menu.
void DumpBordered(mux::FrameworkElement const& fe) {
    mux::Thickness th{};
    mux::Media::Brush brush{nullptr};
    if (auto c = fe.try_as<mux::Controls::Control>()) { th = c.BorderThickness(); brush = c.BorderBrush(); }
    else if (auto b = fe.try_as<mux::Controls::Border>()) { th = b.BorderThickness(); brush = b.BorderBrush(); }
    else if (auto g = fe.try_as<mux::Controls::Grid>()) { th = g.BorderThickness(); brush = g.BorderBrush(); }
    else if (auto s = fe.try_as<mux::Controls::StackPanel>()) { th = s.BorderThickness(); brush = s.BorderBrush(); }
    bool shape = false;
    if (auto sh = fe.try_as<mux::Shapes::Shape>()) { th.Left = sh.StrokeThickness(); brush = sh.Stroke(); shape = true; }
    std::wstring type = ClassOf(fe);
    bool menuish = type.find(L"Menu") != std::wstring::npos || type.find(L"Flyout") != std::wstring::npos ||
                   type.find(L"ContextMenu") != std::wstring::npos;
    if (!menuish && (!brush || (th.Left == 0 && th.Top == 0))) return;
    std::wstring col = L"-";
    if (auto sc = brush.try_as<mux::Media::SolidColorBrush>()) {
        auto c = sc.Color(); wchar_t b[24]; swprintf_s(b, L"#%02X%02X%02X%02X", c.A, c.R, c.G, c.B); col = b;
    } else if (brush) col = winrt::get_class_name(brush).c_str();
    std::wstring chain;
    mux::DependencyObject d = fe;
    for (int i = 0; i < 6 && (d = ParentOf(d)); ++i) {
        chain += L" < " + ClassOf(d);
        if (auto pf = d.try_as<mux::FrameworkElement>(); pf && !pf.Name().empty()) chain += L"#" + std::wstring(pf.Name());
    }
    DbgLog(L"BD %s#%s th=%.1f,%.1f %s%s %.0fx%.0f%s", type.c_str(), fe.Name().c_str(), th.Left, th.Top,
           shape ? L"stroke=" : L"brush=", col.c_str(), fe.ActualWidth(), fe.ActualHeight(), chain.c_str());
}
#endif

// Right-click menus are CommandBarFlyouts: a row of icon buttons
// (PrimaryItemsRoot) above a list (SecondaryItemsControl). Each draws its own
// 1px outline; submenus are plain MenuFlyoutPresenters.
// Returns the BorderThickness property to clear, or null if fe isn't one.
mux::DependencyProperty MenuOutlineProperty(mux::FrameworkElement const& fe) {
    std::wstring type = ClassOf(fe);
    std::wstring name(fe.Name());
    if (xaml::EndsWith(type, L".Grid") && name == L"PrimaryItemsRoot" &&
        xaml::EndsWith(ClassOf(ParentOf(ParentOf(ParentOf(ParentOf(fe))))), L".CommandBarFlyoutCommandBar")) {
        return mux::Controls::Grid::BorderThicknessProperty();
    }
    if (xaml::EndsWith(type, L".CommandBarOverflowPresenter") && name == L"SecondaryItemsControl") {
        return mux::Controls::Control::BorderThicknessProperty();
    }
    if (xaml::EndsWith(type, L".Border") && name.empty()) {
        auto layoutRoot = ParentOf(fe).try_as<mux::FrameworkElement>();
        if (layoutRoot && layoutRoot.Name() == L"LayoutRoot" &&
            xaml::EndsWith(ClassOf(ParentOf(layoutRoot)), L".CommandBarOverflowPresenter")) {
            return mux::Controls::Border::BorderThicknessProperty();
        }
    }
    return nullptr;
}

struct Traits {
    // {4F5B9A1E-6C33-4D6B-9C2A-2B1D7E0C9A11}
    static constexpr CLSID kClsid = {
        0x4f5b9a1e, 0x6c33, 0x4d6b, {0x9c, 0x2a, 0x2b, 0x1d, 0x7e, 0x0c, 0x9a, 0x11}};
    static constexpr const wchar_t* kConnectionPrefix = L"WinUIVisualDiagConnection";
    using DispatcherQueue = winrt::Microsoft::UI::Dispatching::DispatcherQueue;

    static HMODULE DiagnosticsModule() { return GetModuleHandle(L"Microsoft.Internal.FrameworkUdk.dll"); }

    static bool ApplyRules(wf::IInspectable const& obj) {
        auto fe = obj.try_as<mux::FrameworkElement>();
        if (!fe) {
            return false;
        }
#if DIMCHROME_DEBUG_LOG
        try {
            DumpBordered(fe);
        } catch (...) {
        }
#endif
        // Desktop and File Explorer right-click menus (and Explorer's own
        // dropdown menus) are WinUI 3 menu flyouts in windowed popups.
        if (g_noMenuBorder) {
            if (auto prop = MenuOutlineProperty(fe)) {
                g_applied.Set(fe, prop, winrt::box_value(mux::Thickness{0, 0, 0, 0}));
                return true;
            }
        }
        if (g_noMenuBorder && xaml::EndsWith(ClassOf(fe), L"FlyoutPresenter")) {
            DbgLog(L"exui menu presenter %s", ClassOf(fe).c_str());
            g_applied.Set(fe, mux::Controls::Control::BorderThicknessProperty(),
                          winrt::box_value(mux::Thickness{0, 0, 0, 0}));
            return true;
        }
        return g_enabled && ApplyToElement(fe, true);
    }

    static void RestoreAllForCurrentThread() {
        g_themeRevokers.clear();
        g_applied.RestoreAll([] { return mux::DependencyProperty::UnsetValue(); });
    }
};

using Hook = xaml::XamlHook<Traits>;

bool IsFileExplorerWindow(HWND hwnd) {
    // Control Panel uses the legacy frame (a WorkerW child), with no XAML.
    return xaml::ClassIs(hwnd, L"CabinetWClass") && !FindWindowEx(hwnd, nullptr, L"WorkerW", nullptr);
}

// Context menus open on the thread of the window they belong to: the desktop
// (Progman) or a File Explorer window. Their popup windows are created there.
bool IsMenuHostWindow(HWND hwnd) {
    return xaml::ClassIs(hwnd, L"Progman") || xaml::ClassIs(hwnd, L"Microsoft.UI.Content.PopupWindowSiteBridge");
}

bool IsHookWindow(HWND hwnd) {
    return ((g_enabled || g_noMenuBorder) && IsFileExplorerWindow(hwnd)) ||
           (g_noMenuBorder && IsMenuHostWindow(hwnd));
}

void OnWindowCreated(HWND hwnd) {
    if (IsHookWindow(hwnd)) {
        Hook::EnableCurrentThread();
    }
}

void AfterInit() {
    for (HWND hwnd : xaml::ProcessWindows(IsHookWindow)) {
        xaml::RunOnWindowThread(hwnd, [] { Hook::EnableCurrentThread(); });
    }
}

void Uninit() {
    for (HWND hwnd : xaml::ProcessWindows([](HWND h) { return IsFileExplorerWindow(h) || IsMenuHostWindow(h); })) {
        xaml::RunOnWindowThread(hwnd, [] {
            if (Hook::threadEnabled) {
                Hook::TeardownCurrentThread();
            }
        });
    }
    Hook::Detach();
}

}  // namespace exui

