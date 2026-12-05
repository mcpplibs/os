module mcpplibs.os.locale;

import std;
import mcpplibs.os.env;

namespace mcpplibs::os::locale {

namespace {

bool alpha(char c) { return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'); }
bool digit(char c) { return c >= '0' && c <= '9'; }

}  // namespace

// `language[_territory][.codeset][@modifier]' (POSIX) or a BCP 47 tag
// (`zh-Hans-CN'): the territory is the first two-letter subtag after the
// language, before the codeset and the modifier.
std::optional<std::string> region_of(std::string_view locale) {
    locale = locale.substr(0, locale.find_first_of(".@"));
    if (locale.empty() || locale == "C" || locale == "POSIX") return std::nullopt;
    std::size_t at = locale.find_first_of("_-");
    while (at != std::string_view::npos) {
        const auto next = locale.find_first_of("_-", at + 1);
        const auto tag = locale.substr(at + 1, next == std::string_view::npos ? std::string_view::npos : next - at - 1);
        if (auto region = detail::region_code(tag)) return region;
        at = next;
    }
    return std::nullopt;
}

// A name is letters, digits and `/_-+', and begins with a letter; one with a
// digit and no `/' is a POSIX rule (`CST-8', `UTC0'), not a name.
std::optional<std::string> zone_of(std::string_view value) {
    if (value.starts_with(':')) value.remove_prefix(1);
    if (const auto at = value.rfind("zoneinfo/"); at != std::string_view::npos)
        value.remove_prefix(at + std::string_view("zoneinfo/").size());
    else if (value.starts_with('/'))
        return std::nullopt;
    while (!value.empty() && (value.back() == '\n' || value.back() == '\r' || value.back() == ' ')) value.remove_suffix(1);
    if (value.empty() || !alpha(value.front())) return std::nullopt;
    bool slash = false, digits = false;
    for (const char c : value) {
        if (c == '/') slash = true;
        else if (digit(c)) digits = true;
        else if (!alpha(c) && c != '_' && c != '-' && c != '+') return std::nullopt;
    }
    if (digits && !slash) return std::nullopt;
    return std::string(value);
}

namespace detail {

// LC_ALL=C is often stated for a program's output alone, with the user's
// locale in LANG: the first variable that names a region answers.
std::optional<std::string> region_code(std::string_view code) {
    if (code.size() != 2 || !alpha(code[0]) || !alpha(code[1])) return std::nullopt;
    std::string region(code);
    for (auto& c : region) c = static_cast<char>(c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c);
    return region;
}

std::optional<std::string> region_from_environment() {
    for (const auto* name : {"LC_ALL", "LC_MESSAGES", "LANG"})
        if (const auto value = os::env::get(name))
            if (auto region = region_of(*value)) return region;
    return std::nullopt;
}

}  // namespace detail

}  // namespace mcpplibs::os::locale
