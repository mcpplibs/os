// Where the user is (0.4.9): the region of a locale's name, the zone of a TZ
// value or a zoneinfo path, and the answers of this machine, which agree with
// what its environment and files state.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
namespace locale = mcpplibs::os::locale;
using namespace mcpplibs::mtest;

UTest locale_tests{"locale", [] {
    // A locale's name: POSIX and BCP 47 spellings.
    expect(locale::region_of("zh_CN.UTF-8") == std::optional<std::string>("CN")) << "zh_CN.UTF-8";
    expect(locale::region_of("en_US") == std::optional<std::string>("US")) << "en_US";
    expect(locale::region_of("sr_RS@latin") == std::optional<std::string>("RS")) << "sr_RS@latin";
    expect(locale::region_of("zh-Hans-CN") == std::optional<std::string>("CN")) << "zh-Hans-CN";
    expect(locale::region_of("de-de") == std::optional<std::string>("DE")) << "de-de";
    for (std::string_view none : {"", "C", "POSIX", "C.UTF-8", "en", "zh_Hans"})
        expect(!locale::region_of(none).has_value()) << std::format("`{}' names no region", none).c_str();

    // A TZ value or a zoneinfo path.
    expect(locale::zone_of("Asia/Shanghai") == std::optional<std::string>("Asia/Shanghai")) << "a name";
    expect(locale::zone_of(":Asia/Shanghai") == std::optional<std::string>("Asia/Shanghai")) << "TZ's `:' form";
    expect(locale::zone_of("/usr/share/zoneinfo/Asia/Shanghai") == std::optional<std::string>("Asia/Shanghai"))
        << "a zoneinfo path";
    expect(locale::zone_of("/var/db/timezone/zoneinfo/America/New_York") == std::optional<std::string>("America/New_York"))
        << "macOS's zoneinfo";
    expect(locale::zone_of("../usr/share/zoneinfo/Etc/GMT-8") == std::optional<std::string>("Etc/GMT-8"))
        << "a relative link";
    expect(locale::zone_of("PRC\n") == std::optional<std::string>("PRC")) << "/etc/timezone's line";
    expect(locale::zone_of("UTC") == std::optional<std::string>("UTC")) << "UTC";
    for (std::string_view none : {"", "CST-8", "UTC0", "/etc/localtime", ":", "9/x"})
        expect(!locale::zone_of(none).has_value()) << std::format("`{}' names no zone", none).c_str();

    // This machine: a region is two capitals; the zone is what TZ, or the
    // link of /etc/localtime, names.
    const auto region = locale::region();
    const auto zone = locale::time_zone();
    std::printf("  note  region() = %s, time_zone() = %s\n", region ? region->c_str() : "(none)",
                zone ? zone->c_str() : "(none)");
    if (region)
        expect(region->size() == 2 && std::ranges::all_of(*region, [](char c) { return c >= 'A' && c <= 'Z'; }))
            << "a region is two capitals";
    if constexpr (!os::is_windows && !os::is_emscripten) {
        if (const auto tz = os::env::get("TZ"); tz && !tz->empty()) {
            expect(zone == locale::zone_of(*tz)) << "TZ governs";
        } else if (const auto link = os::fs::read_link("/etc/localtime"); link && locale::zone_of(*link)) {
            expect(zone == locale::zone_of(*link)) << "the zone /etc/localtime links to";
        }
        bool before = false;
        for (const auto* name : {"LC_ALL", "LC_MESSAGES"})
            if (const auto v = os::env::get(name); v && locale::region_of(*v)) before = true;
        if (const auto lang = os::env::get("LANG"); !before && lang)
            expect(region == locale::region_of(*lang)) << "LANG names the region";
    }
    if constexpr (os::is_windows) {
        if (os::env::get("GITHUB_ACTIONS")) expect(zone.has_value()) << "Windows names its time zone";
    }
}};
