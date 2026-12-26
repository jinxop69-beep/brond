#include "plugin/shell_win.h"
#include "core/text.h"
#include <cwchar>
#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlwapi.h>

namespace va {

std::string clipboard_text() {
    bool open = false;
    for (int i = 0; i < 5 && !(open = OpenClipboard(nullptr)); ++i) Sleep(20); // otro programa puede tenerlo un instante
    if (!open) return {};
    std::string s;
    if (const HANDLE h = GetClipboardData(CF_UNICODETEXT)) {
        if (const auto* w = static_cast<const wchar_t*>(GlobalLock(h))) {
            const size_t n = wcsnlen(w, GlobalSize(h) / sizeof(wchar_t));
            if (n < 2000) s = utf16_to_utf8(std::string_view(reinterpret_cast<const char*>(w), n * 2), false);
            GlobalUnlock(h);
        }
    }
    CloseClipboard();
    return s;
}

bool open_in_spotify(const std::string& uri) {
    if (uri.compare(0, 8, "spotify:") != 0) return false;
    for (char c : uri) if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == ':' || c == '%')) return false;
    wchar_t who[260];
    DWORD n = 260;
    // Sin esto, Windows abriría la tienda para buscar un programa.
    if (FAILED(AssocQueryStringW(ASSOCF(0x1000) /* ASSOCF_IS_PROTOCOL */, ASSOCSTR_FRIENDLYAPPNAME, L"spotify", nullptr, who, &n))) return false;
    const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    const std::wstring w(uri.begin(), uri.end());
    SHELLEXECUTEINFOW x{};
    x.cbSize = sizeof x;
    x.fMask = SEE_MASK_FLAG_NO_UI | SEE_MASK_NOASYNC;
    x.lpVerb = L"open";
    x.lpFile = w.c_str();
    x.nShow = SW_SHOWNORMAL;
    const bool ok = ShellExecuteExW(&x);
    if (com) CoUninitialize();
    return ok;
}

} // namespace va
