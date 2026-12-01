# Explorer Dim Chrome

A [Windhawk](https://windhawk.net) mod for a calmer dark Windows 11, in one small mod.

![File Explorer: even header colours, dimmed navigation pane, no window border](screenshots/file-explorer.png)

| Right-click menu | Start menu | Search |
|:---:|:---:|:---:|
| ![Desktop context menu without a border](screenshots/context-menu.png) | ![Start menu without a border](screenshots/start-menu.png) | ![Search panel without a border](screenshots/search.png) |

| Calendar | Tray overflow | Taskbar |
|:---:|:---:|:---:|
| ![Calendar flyout without a border](screenshots/calendar.png) | ![Tray overflow in a compact grid, no border](screenshots/tray-overflow.png) | ![Taskbar without the top line](screenshots/taskbar.png) |

**File Explorer**
- Header: the address bar row and the selected tab match the file list. The address and search boxes match the tab strip. Command bar separators and dividers are faded.
- Navigation pane and file list:
  - Scrollbars, tree chevrons, pin icons, separator lines and the pane splitter are dimmed.
  - In light mode, pins are drawn at 70% opacity, and thin lines (the colour of the line under the command bar) separate the navigation pane from the files and the status bar from the panes above it.
  - Hover and selection highlights are softer.

**Taskbar**
- The line along the top of the taskbar is hidden.
- No border on Quick Settings, notifications and calendar, toasts, the keyboard layout switcher or the tray overflow.
- Tray icons are laid out in a compact grid. Width, rows and the overflow layout are configurable.

**Start menu**
- No border.
- One even background, so the top area isn't lighter than the bottom bar.

**Windows Search**
- No border around the Search panel.

**Right-click menus**
- No border on desktop and File Explorer context menus (and their submenus).

**All windows**
- The 1px Windows 11 window border is removed.
- In dark mode, title bars use a flat colour that matches the window body.

Every part can be switched off in the settings, and colours follow the system theme.

## Install

**Setup zip (easiest):** download `ExplorerDimChrome-Setup.zip` from [Releases](https://github.com/nebx11/explorer-dim-chrome/releases), unzip it and double-click `Install.cmd`. It installs Windhawk if needed, adds the mod with the settings in `mod\explorer-dim-chrome.reg`, and restarts Explorer. `Uninstall.cmd` removes the mod and keeps Windhawk. The scripts are in [`installer/`](installer).

**By hand:**

1. Install [Windhawk](https://windhawk.net).
2. Windhawk → **Create a New Mod**, replace the template with the contents of [`explorer-dim-chrome.wh.cpp`](explorer-dim-chrome.wh.cpp), click **Compile Mod**, then **Exit Editing Mode**.
3. Restart Explorer (Task Manager → *Windows Explorer* → **Restart**).

Don't run it together with *Windows 11 File Explorer Styler*, *Windows 11 Taskbar Styler*, *Windows 11 Start Menu Styler*, *Windows 11 Notification Center Styler*, UWPSpy or TranslucentTB: they all use XAML diagnostics, and only one of them can attach to a XAML framework in a process. Turn off *Taskbar tray icon spacing and grid* too, since this mod includes its tray layout.

## Settings

| Setting | Default |
|---|---|
| Style the File Explorer header | on |
| Dimmed brightness / when hovered | 50% / 70% |
| Hover/selection highlight strength | 50% |
| Dim scrollbars, chevrons, pins, separators | on |
| Pin opacity in light mode | 70% |
| Pane divider lines in light mode | on |
| Remove window borders | on |
| Hide the taskbar top line / remove taskbar flyout borders | on |
| Remove context menu borders | on |
| Remove the Start menu border / even Start menu background | on |
| Remove the Search panel border | on |
| Custom tray icon layout | on: width 18, 2 rows, overflow 18 × 12 per row |
| Dark mode title bar colour | `#191919` (empty = Windows default) |

## How it works

| Part | Process | Technique |
|---|---|---|
| File Explorer header | explorer.exe | XAML diagnostics (TAP) on WinUI 3; sets a few properties directly |
| Taskbar line, flyout borders | explorer.exe | XAML diagnostics on system XAML |
| Quick Settings, notifications, toasts | ShellHost.exe, ShellExperienceHost.exe | XAML diagnostics on system XAML |
| Context menus | explorer.exe | XAML diagnostics on WinUI 3 |
| Start menu | StartMenuExperienceHost.exe | XAML diagnostics on system XAML |
| Search panel border | SearchHost.exe | XAML diagnostics on system XAML |
| Nav pane and file list dimming | explorer.exe | Hooks on uxtheme/GDI drawing (scrollbars, chevrons, pins, separators, highlights); the light-mode status bar line is drawn when the folder view finishes painting (`EndPaint`) |
| Tray icon layout | explorer.exe | Symbol hooks on the taskbar's tray code |
| Window borders, title bars | explorer.exe (the process that owns the taskbar) | `DwmSetWindowAttribute` on every top-level window |

Values the mod sets are "sticky": if Windows changes one back, the mod sets it again. Disabling the mod restores the original values.

## Building from source

`explorer-dim-chrome.wh.cpp` is generated from `src/`:

| File | Contents |
|---|---|
| `header.inc.cpp` | Mod metadata, readme and settings |
| `prelude.inc.cpp` | Includes and shared helpers |
| `dimchrome.inc.cpp` | Win32 dimming and window frames |
| `xaml_tap.inc.cpp` | Generic XAML attach (TAP), sticky property tracking |
| `explorer_xaml.inc.cpp` | File Explorer header rules |
| `taskbar_xaml.inc.cpp` | Taskbar and Start menu rules, shared window hooks, COM exports |
| `tray.inc.cpp` | Tray icon layout |
| `main.inc.cpp` | Windhawk entry points, per-process setup |

```powershell
.\build.ps1 -Compile
```

`-Compile` checks the build with the compiler bundled with Windhawk. The mod logs through Windhawk: turn on logging in the mod's Advanced tab to see it.

## Why one mod, and credits

The parts are bundled on purpose: the calm, borderless look only works when every surface changes together and shares the same few tones (`#191919` body, `#202020` header, `#262626` lines), tuned from one settings page. Some parts overlap with existing Windhawk mods, which are great choices if you only want one piece:

| Part | Related mod | Author |
|---|---|---|
| Tray icon layout (code included, GPL-3.0) | [Taskbar tray icon spacing and grid](https://windhawk.net/mods/taskbar-notification-icon-spacing) | [m417z](https://github.com/m417z) |
| XAML styling approach | Windows 11 [File Explorer](https://windhawk.net/mods/windows-11-file-explorer-styler), [Taskbar](https://windhawk.net/mods/windows-11-taskbar-styler), [Start Menu](https://windhawk.net/mods/windows-11-start-menu-styler) and [Notification Center](https://windhawk.net/mods/windows-11-notification-center-styler) Styler | [m417z](https://github.com/m417z) |
| Shell and window borders | [Windows Border Switch](https://windhawk.net/mods/windows-border-switch) | [CTravkin](https://github.com/CTravkin) |
| Window borders | [Invisible Window Borders](https://windhawk.net/mods/invisible-borders) | [Bo0ii](https://github.com/Bo0ii) |
| Title bar colours | [Windows 11 Custom Title Bar Colours](https://windhawk.net/mods/win11-custom-title-bar-colours) | [Th3Fanbus](https://github.com/Th3Fanbus) |
| Title bar colours | [Auto Custom Titlebar Colors](https://windhawk.net/mods/auto-custom-titlebar-colors) | [Lone](https://github.com/Louis047) |

New in this mod: the dimming of File Explorer's Win32 parts (scrollbars, tree chevrons, pins, separators, hover and selection highlights) and matching the File Explorer header to the window body.
## License

GPL-3.0. The tray layout code is from [Taskbar tray icon spacing and grid](https://github.com/ramensoftware/windhawk-mods/blob/main/mods/taskbar-notification-icon-spacing.wh.cpp) by [m417z](https://github.com/m417z). The XAML attach approach follows his Windows 11 File Explorer, Taskbar and Start Menu Styler mods. All of those are also GPL-3.0.
