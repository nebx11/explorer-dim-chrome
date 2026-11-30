// ==WindhawkMod==
// @id              explorer-dim-chrome
// @name            Explorer Dim Chrome
// @description     A calmer dark Windows 11: quieter File Explorer, no borders on windows, taskbar flyouts, Start, Search and context menus, compact tray
// @version         2.8
// @author          nebx11
// @github          https://github.com/nebx11
// @include         explorer.exe
// @include         StartMenuExperienceHost.exe
// @include         SearchHost.exe
// @include         ShellExperienceHost.exe
// @include         ShellHost.exe
// @architecture    x86-64
// @compilerOptions -ladvapi32 -ldwmapi -lgdi32 -lole32 -loleaut32 -lruntimeobject -luxtheme -lversion
// ==/WindhawkMod==

// Source code is published under The GNU General Public License v3.0.
//
// Built on work by m417z, also GPL-3.0
// (https://github.com/ramensoftware/windhawk-mods):
// - Tray icon layout code: "Taskbar tray icon spacing and grid".
// - File Explorer XAML attach (TAP) approach: "Windows 11 File Explorer Styler".

// ==WindhawkModReadme==
/*
# Explorer Dim Chrome

A quieter dark mode for Windows 11, as one small mod.

![File Explorer](https://raw.githubusercontent.com/nebx11/explorer-dim-chrome/271b56ef284c8498b1e57e86950ee4ef1fd053e2/screenshots/file-explorer.png)

![Context menu](https://raw.githubusercontent.com/nebx11/explorer-dim-chrome/271b56ef284c8498b1e57e86950ee4ef1fd053e2/screenshots/context-menu.png)
![Calendar flyout](https://raw.githubusercontent.com/nebx11/explorer-dim-chrome/271b56ef284c8498b1e57e86950ee4ef1fd053e2/screenshots/calendar.png)
![Tray overflow](https://raw.githubusercontent.com/nebx11/explorer-dim-chrome/271b56ef284c8498b1e57e86950ee4ef1fd053e2/screenshots/tray-overflow.png)

**File Explorer header**
- Address bar row and selected tab match the file list background.
- Address box and search box match the tab strip.
- Command bar separators and dividers are faded.

**Navigation pane and file list**
- Scrollbars, tree chevrons and pin icons are dimmed.
- Separator lines and the pane splitter are dimmed.
- Hover and selection highlights are softer.

**Taskbar**
- The line along the top of the taskbar is hidden.
- Taskbar flyouts (Quick Settings, notifications and calendar, toasts, keyboard layout, tray overflow) have no border.
- Tray icons in a compact grid (width, rows and overflow layout are
  configurable).

**Start menu**
- No border around the Start menu.
- One even background (no lighter top area).
- No border around the Windows Search panel.

**Right-click menus**
- No border on desktop and File Explorer context menus and their submenus.

**All windows**
- The 1px window border is removed.
- In dark mode, title bars use a flat colour matching the window body (light
  mode keeps the Windows default).

Colours follow the system theme.

Open a new File Explorer window after enabling the mod. The tab strip colour
comes from the Windows Mica backdrop and can't be changed without covering the
window buttons, so the other header parts are matched to it.

Don't run this together with Windows 11 File Explorer Styler, Windows 11 Taskbar
Styler, Windows 11 Start Menu Styler or Windows 11 Notification Center Styler:
only one mod at a time can attach to a XAML framework in a process. This mod
also includes the tray layout from "Taskbar tray icon spacing and grid", so turn
that one off too.

Source, screenshots and a one-click installer:
[github.com/nebx11/explorer-dim-chrome](https://github.com/nebx11/explorer-dim-chrome).
*/
// ==/WindhawkModReadme==

// ==WindhawkModSettings==
/*
- styleExplorerHeader: true
  $name: Style the File Explorer header
  $description: Even out header colours and fade the command bar lines.
- dimStrength: 50
  $name: Dimmed brightness (%)
  $description: >-
    Brightness of scrollbars, chevrons, pins, separators and the pane splitter.
    0 = invisible, 100 = unchanged.
- dimHoverStrength: 70
  $name: Dimmed brightness when hovered (%)
  $description: Brightness of hovered or pressed scrollbars and chevrons.
- highlightStrength: 50
  $name: Hover/selection highlight strength (%)
  $description: >-
    Strength of the highlight behind hovered and selected items in the
    navigation pane and file list. 100 = unchanged.
- dimScrollbars: true
  $name: Dim scrollbars
- dimChevrons: true
  $name: Dim tree chevrons
- dimPins: true
  $name: Dim pin icons
- dimSeparators: true
  $name: Dim separator lines and pane splitter
- removeWindowBorders: true
  $name: Remove window borders
  $description: Removes the 1px border Windows 11 draws around every window.
- hideTaskbarTopLine: true
  $name: Hide the taskbar top line
- noTaskbarFlyoutBorders: true
  $name: Remove taskbar flyout borders
  $description: Quick Settings, notifications and calendar, toasts, keyboard layout and tray overflow.
- noStartMenuBorder: true
  $name: Remove the Start menu border
- evenStartMenuBackground: true
  $name: Even Start menu background
  $description: Removes the lighter overlay so the whole Start menu matches the bottom bar.
- noSearchBorder: true
  $name: Remove the Search panel border
- noContextMenuBorder: true
  $name: Remove context menu borders
  $description: Right-click menus on the desktop and in File Explorer.
- trayLayout: true
  $name: Custom tray icon layout
  $description: Use the tray icon width, rows and overflow settings below.
- notificationIconWidth: 18
  $name: Tray icon width
  $description: Windows 11 default is 32.
- notificationIconRows: 2
  $name: Tray icon rows
- gridArrangement: rowFirstLeftToRight
  $name: Tray grid arrangement
  $options:
  - rowFirstLeftToRight: Row-first, left-to-right
  - columnFirstTopToBottom: Column-first, top-to-bottom
  - rowFirstBottomRowFirst: Row-first, bottom row first
  - columnFirstBottomToTop: Column-first, bottom-to-top
  - columnFirstBottomToTopRightToLeft: Column-first, bottom-to-top, right-to-left
- overflowIconWidth: 18
  $name: Tray overflow icon width
  $description: Icon width in the overflow popup. Windows 11 default is 40.
- overflowIconsPerRow: 12
  $name: Tray overflow icons per row
  $description: Windows 11 default is 5.
- darkTitleBarColor: "#191919"
  $name: Dark mode title bar colour
  $description: >-
    Title bar colour for all windows in dark mode, as #RRGGBB. Leave empty to
    keep the Windows default. Light mode always uses the default.
*/
// ==/WindhawkModSettings==

