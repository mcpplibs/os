// mcpplibs.os.locale on Windows: the user's geographic location and the
// system's dynamic time zone, from kernel32 at run time (src/windows/win32.h).
module;
#include "win32.h"

module mcpplibs.os.locale;

import std;

namespace mcpplibs::os::locale {

namespace {

std::string narrow(std::u16string_view wide) {
    const int n = WideCharToMultiByte(65001, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
    if (n <= 0) return {};
    std::string text(static_cast<std::size_t>(n), '\0');
    WideCharToMultiByte(65001, 0, wide.data(), static_cast<int>(wide.size()), text.data(), n, nullptr, nullptr);
    return text;
}

}  // namespace

// GetUserDefaultGeoName (Windows 10 1709): the ISO 3166-1 code of the location
// the user set; a UN M.49 number, for a location without a code, names no
// region here. The locale variables answer where it gives none (a shell that
// states LANG).
std::optional<std::string> region() {
    if (const auto get = late::find<int(__stdcall*)(okos_wchar*, int)>("GetUserDefaultGeoName")) {
        okos_wchar name[16] = {};
        if (get(name, 16) > 0)
            if (auto region = detail::region_code(narrow(std::u16string_view(name)))) return region;
    }
    return detail::region_from_environment();
}

// DYNAMIC_TIME_ZONE_INFORMATION is 432 bytes: the bias, the standard and
// daylight names, dates and biases (172 bytes), then TimeZoneKeyName, 128
// UTF-16 units, the name the registry keys the zone by.
std::optional<std::string> time_zone() {
    const auto get = late::find<okos_dword(__stdcall*)(void*)>("GetDynamicTimeZoneInformation");
    if (!get) return std::nullopt;
    alignas(4) unsigned char info[432] = {};
    if (get(info) == 0xFFFFFFFFu /* TIME_ZONE_ID_INVALID */) return std::nullopt;
    okos_wchar key[128] = {};
    std::memcpy(key, info + 172, sizeof key);
    key[127] = 0;
    auto name = narrow(std::u16string_view(key));
    if (name.empty()) return std::nullopt;
    return name;
}

}  // namespace mcpplibs::os::locale
