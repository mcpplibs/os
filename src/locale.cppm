// mcpplibs.os.locale --- where the user is, as the system states it: the
// region of the user's locale and the system's time zone (0.4.9).
//
// Neither is a question of the kernel layer. Both are read without the network
// and without starting a program: the environment and the zoneinfo files on a
// POSIX system, the user's geographic location and the dynamic time zone on
// Windows; an image and a wasm module read what they can of the same. A
// program that chooses a default by them (a download mirror, a unit system)
// states the choice and keeps an explicit override: neither names where the
// machine is, only what its user set.
export module mcpplibs.os.locale;

import std;

export namespace mcpplibs::os::locale {

// The region of the user's locale, ISO 3166-1 alpha-2 in capitals (`CN',
// `US'): the first of LC_ALL, LC_MESSAGES and LANG that names one, and on
// Windows the user's geographic location before them. Nothing when none names
// a region (`C', `POSIX', a language alone).
std::optional<std::string> region();

// The system's time zone as the system names it: an IANA name on a POSIX
// system (`Asia/Shanghai'), from TZ, else from the zoneinfo file
// /etc/localtime links to, else /etc/timezone; the zone's key on Windows
// (`China Standard Time'). Nothing when none states one, and when TZ holds a
// rule rather than a name (`CST-8').
std::optional<std::string> time_zone();

// The region a locale's name states: `zh_CN.UTF-8', `sr_RS@latin' and
// `zh-Hans-CN' give `CN', `RS' and `CN'; `C', `POSIX' and `en' give nothing.
std::optional<std::string> region_of(std::string_view locale);

// The zone a TZ value or a zoneinfo path names: `Asia/Shanghai',
// `:Asia/Shanghai' and `/usr/share/zoneinfo/Asia/Shanghai' give
// `Asia/Shanghai'; a POSIX rule (`CST-8') and an empty value give nothing.
std::optional<std::string> zone_of(std::string_view value);

}  // namespace mcpplibs::os::locale

// What every system reads alike (src/locale.cpp): the region the locale
// variables of the environment state, and a code of two letters in capitals.
namespace mcpplibs::os::locale::detail {
std::optional<std::string> region_from_environment();
std::optional<std::string> region_code(std::string_view code);
}  // namespace mcpplibs::os::locale::detail
