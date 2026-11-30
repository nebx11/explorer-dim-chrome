#include <windows.h>

#include <dwmapi.h>
#include <uxtheme.h>
#include <vssym32.h>
#include <xamlom.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <functional>
#include <list>
#include <optional>
#include <cwctype>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#undef GetCurrentTime

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.System.h>
#include <winrt/Windows.UI.h>
#include <winrt/Windows.UI.Core.h>
#include <winrt/Windows.UI.Xaml.h>
#include <winrt/Windows.UI.Xaml.Controls.h>
#include <winrt/Windows.UI.Xaml.Media.h>
#include <winrt/Windows.UI.Xaml.Shapes.h>
#include <winrt/Microsoft.UI.Dispatching.h>
#include <winrt/Microsoft.UI.Xaml.h>
#include <winrt/Microsoft.UI.Xaml.Controls.h>
#include <winrt/Microsoft.UI.Xaml.Media.h>
#include <winrt/Microsoft.UI.Xaml.Shapes.h>

#include <windhawk_utils.h>

HMODULE GetCurrentModuleHandle() {
    HMODULE module;
    if (!GetModuleHandleEx(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
                               GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                           L"", &module)) {
        return nullptr;
    }
    return module;
}

// Diagnostic log to %TEMP%\explorer-dim-chrome.log (debug builds only).
#ifndef DIMCHROME_DEBUG_LOG
#define DIMCHROME_DEBUG_LOG 0
#endif
void DbgLog(const wchar_t* fmt, ...) {
    if (!DIMCHROME_DEBUG_LOG) {
        return;
    }
    wchar_t msg[512];
    va_list args;
    va_start(args, fmt);
    int len = _vsnwprintf_s(msg, _TRUNCATE, fmt, args);
    va_end(args);
    if (len < 0) {
        len = (int)wcslen(msg);
    }
    wchar_t exe[MAX_PATH] = L"?";
    GetModuleFileName(nullptr, exe, MAX_PATH);
    const wchar_t* exeName = wcsrchr(exe, L'\\') ? wcsrchr(exe, L'\\') + 1 : exe;
    wchar_t line[700];
    int n = swprintf_s(line, L"[%s %u/%u] %s\r\n", exeName, GetCurrentProcessId(), GetCurrentThreadId(), msg);
    wchar_t path[MAX_PATH];
    DWORD p = GetTempPath(MAX_PATH, path);
    if (!p || p > MAX_PATH - 32) {
        return;
    }
    wcscat_s(path, L"explorer-dim-chrome.log");
    HANDLE f = CreateFile(path, FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                          FILE_ATTRIBUTE_NORMAL, nullptr);
    if (f == INVALID_HANDLE_VALUE) {
        return;
    }
    char utf8[2100];
    int bytes = WideCharToMultiByte(CP_UTF8, 0, line, n, utf8, sizeof(utf8), nullptr, nullptr);
    DWORD written;
    WriteFile(f, utf8, bytes, &written, nullptr);
    CloseHandle(f);
}
