// mcpplibs.os.locale on every system but Windows: the environment, then the
// zoneinfo file /etc/localtime links to, then /etc/timezone, where a Debian
// system keeps the name when /etc/localtime is a copy. An image reads its
// host's files through openkal, and a wasm module what its host gives it.
module mcpplibs.os.locale;

import std;
import mcpplibs.os.env;
import mcpplibs.os.fs;

namespace mcpplibs::os::locale {

std::optional<std::string> region() { return detail::region_from_environment(); }

// TZ governs when it is set, named or not: a rule (`CST-8') names no zone, and
// the files would name another.
std::optional<std::string> time_zone() {
    if (const auto tz = os::env::get("TZ"); tz && !tz->empty()) return zone_of(*tz);
    if (const auto target = os::fs::read_link("/etc/localtime"))
        if (auto zone = zone_of(*target)) return zone;
    if (const auto text = os::fs::read("/etc/timezone", 256))
        return zone_of(std::string_view(*text).substr(0, text->find('\n')));
    return std::nullopt;
}

}  // namespace mcpplibs::os::locale
