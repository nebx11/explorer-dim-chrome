Explorer Dim Chrome - setup
===========================

Install:   double-click Install.cmd   (asks for admin rights)
Uninstall: double-click Uninstall.cmd (removes the mod, keeps Windhawk)

What Install does
  1. Installs Windhawk if it isn't installed: from windhawk_setup.exe if you put
     one next to Install.cmd, otherwise with winget (needs internet).
  2. Copies the mod into Windhawk (compiled DLL + source) and imports the
     settings in mod\explorer-dim-chrome.reg (edit that file, or change them
     later in Windhawk).
  3. Turns off mods this one replaces, if present: Windows 11 File Explorer
     Styler, Taskbar Styler, Start Menu Styler, Taskbar tray icon spacing.
  4. Restarts Windhawk, Explorer and the shell hosts.

Mod version: 2.10, built with Windhawk 1.7.3.
If the mod doesn't take effect on a newer Windhawk, open Windhawk >
Explorer Dim Chrome > Details > Edit > Compile Mod.