module mcpplibs.os.linux;

import std;
import mcpplibs.os.env;

namespace mcpplibs::os::linux {

namespace {
std::string read_small(const char* path) {
    std::ifstream in(path, std::ios::binary);
    std::string s((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return s;
}
}  // namespace

// The tracer's number in a status text: its `TracerPid:' line, or 0.
long tracer_of(std::string_view status) {
    const auto at = status.find("TracerPid:");
    if (at == std::string_view::npos) return 0;
    std::size_t i = at + 10;
    while (i < status.size() && (status[i] == ' ' || status[i] == '\t')) ++i;
    long v = 0;
    const auto [end, ec] = std::from_chars(status.data() + i, status.data() + status.size(), v);
    if (ec != std::errc{} || (end != status.data() + status.size() && *end != '\n' && *end != '\r')) return 0;
    return v > 0 ? v : 0;
}

std::optional<std::string> classify_translator(const translator_facts& facts) {
    std::string_view tracer = facts.tracer_name;
    while (!tracer.empty() && std::isspace(static_cast<unsigned char>(tracer.back()))) tracer.remove_suffix(1);
    while (!tracer.empty() && std::isspace(static_cast<unsigned char>(tracer.front()))) tracer.remove_prefix(1);
    if (tracer_of(facts.status) != 0) {
        if (tracer.starts_with("proot")) return std::string("proot");
        if (!tracer.empty()) return std::nullopt;       // another tracer, named: a debugger
    } else if (facts.status.find("TracerPid:") != std::string::npos) {
        return std::nullopt;                            // traced by nothing: a leaked PROOT_ means nothing
    }
    // The status or the tracer's name could not be read: the variables are what is left.
    for (const auto& v : facts.environment)
        if (v.starts_with("PROOT_")) return std::string("proot");
    return std::nullopt;
}

std::optional<std::string> translator() {
    translator_facts facts;
    facts.status = read_small("/proc/self/status");
    if (const long tracer = tracer_of(facts.status); tracer != 0)
        facts.tracer_name = read_small(std::format("/proc/{}/comm", tracer).c_str());
    facts.environment = env::variables();
    return classify_translator(facts);
}

// --- the resources allowed (0.4.18) ------------------------------------------

namespace {

// A number in a kernel file, its surrounding space trimmed; `max' (no limit)
// and anything else is nothing.
std::optional<std::uint64_t> number(std::string_view s) {
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
    while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
    std::uint64_t v = 0;
    const auto [end, ec] = std::from_chars(s.data(), s.data() + s.size(), v);
    if (s.empty() || ec != std::errc{} || end != s.data() + s.size()) return std::nullopt;
    return v;
}

// The value of the line `key value' (memory.stat) or `key: value kB' (/proc/meminfo).
std::optional<std::uint64_t> keyed(std::string_view text, std::string_view key) {
    for (std::size_t at = 0; at < text.size();) {
        const auto eol = std::min(text.find('\n', at), text.size());
        const auto line = text.substr(at, eol - at);
        at = eol + 1;
        if (!line.starts_with(key) || line.size() == key.size()) continue;
        if (line[key.size()] != ' ' && line[key.size()] != ':') continue;
        auto rest = line.substr(key.size() + (line[key.size()] == ':' ? 1 : 0));
        const bool kb = rest.ends_with(" kB");
        if (kb) rest.remove_suffix(3);
        const auto v = number(rest);
        return v && kb ? std::optional<std::uint64_t>(*v * 1024u) : v;
    }
    return std::nullopt;
}

std::vector<std::string_view> words(std::string_view line) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0; at <= line.size();) {
        const auto sp = std::min(line.find(' ', at), line.size());
        out.push_back(line.substr(at, sp - at));
        at = sp + 1;
    }
    return out;
}

// A mount's name as /proc/self/mountinfo spells it: a space, a tab, a line
// feed and a backslash as three octal digits.
std::string unescaped(std::string_view s) {
    std::string out;
    for (std::size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '\\' && i + 3 < s.size()) {
            int v = 0;
            const auto [end, ec] = std::from_chars(s.data() + i + 1, s.data() + i + 4, v, 8);
            if (ec == std::errc{} && end == s.data() + i + 4) { out += static_cast<char>(v); i += 3; continue; }
        }
        out += s[i];
    }
    return out;
}

bool listed(std::string_view list, std::string_view word) {
    for (std::size_t at = 0; at <= list.size();) {
        const auto comma = std::min(list.find(',', at), list.size());
        if (list.substr(at, comma - at) == word) return true;
        at = comma + 1;
    }
    return false;
}

// One hierarchy this program is in: the directory of its group beneath the
// mount, the mount itself (the last ancestor the program sees), and which
// controllers it accounts.
struct hierarchy {
    bool v2 = false;
    bool memory = false;
    bool cpu = false;
    std::string mount;
    std::string group;
};

// The program's group in a hierarchy: the line of /proc/self/cgroup whose
// controllers are `controller' (v1), or the unified line `0::' (v2).
std::optional<std::string> group_path(std::string_view cgroup, bool v2, std::string_view controller) {
    for (std::size_t at = 0; at < cgroup.size();) {
        const auto eol = std::min(cgroup.find('\n', at), cgroup.size());
        const auto line = cgroup.substr(at, eol - at);
        at = eol + 1;
        const auto c1 = line.find(':');
        const auto c2 = c1 == std::string_view::npos ? c1 : line.find(':', c1 + 1);
        if (c2 == std::string_view::npos) continue;
        const auto controllers = line.substr(c1 + 1, c2 - c1 - 1);
        if (v2 ? (line.substr(0, c1) == "0" && controllers.empty()) : listed(controllers, controller))
            return std::string(line.substr(c2 + 1));
    }
    return std::nullopt;
}

std::vector<hierarchy> hierarchies(std::string_view cgroup, std::string_view mountinfo) {
    std::vector<hierarchy> out;
    for (std::size_t at = 0; at < mountinfo.size();) {
        const auto eol = std::min(mountinfo.find('\n', at), mountinfo.size());
        const auto w = words(mountinfo.substr(at, eol - at));
        at = eol + 1;
        std::size_t dash = 6;
        while (dash < w.size() && w[dash] != "-") ++dash;
        if (dash + 3 >= w.size() || (w[dash + 1] != "cgroup2" && w[dash + 1] != "cgroup")) continue;
        hierarchy h;
        h.v2 = w[dash + 1] == "cgroup2";
        h.memory = h.v2 || listed(w[dash + 3], "memory");
        h.cpu = h.v2 || listed(w[dash + 3], "cpu");
        if (!h.memory && !h.cpu) continue;
        const auto path = group_path(cgroup, h.v2, h.memory && !h.v2 ? "memory" : "cpu");
        const std::string root = unescaped(w[3]);
        if (!path || !path->starts_with(root)) continue;   // a group outside the mount's view
        h.mount = unescaped(w[4]);
        std::string rest = path->substr(root == "/" ? 0 : root.size());
        while (rest.ends_with('/')) rest.pop_back();
        h.group = h.mount == "/" ? (rest.empty() ? "/" : rest) : h.mount + rest;
        const bool seen = std::ranges::any_of(out, [&](const hierarchy& o) { return o.group == h.group; });
        if (!seen) out.push_back(std::move(h));
    }
    return out;
}

// The group and its ancestors up to the mount, nearest first.
std::vector<std::string> levels(const hierarchy& h) {
    std::vector<std::string> out{ h.group };
    for (std::string d = h.group; d.size() > h.mount.size();) {
        d.resize(std::max<std::size_t>(d.rfind('/'), 1));
        if (d.size() < h.mount.size()) break;
        out.push_back(d);
    }
    return out;
}

std::optional<std::uint64_t> least(std::optional<std::uint64_t> a, std::optional<std::uint64_t> b) {
    if (!a) return b;
    if (!b) return a;
    return std::min(*a, *b);
}

// v1 states no limit as a number near 2^63.
std::optional<std::uint64_t> limit_v1(std::optional<std::uint64_t> v) {
    return v && *v < (std::uint64_t{1} << 60) ? v : std::nullopt;
}

// The processors a quota over a period allows, rounded up; at least one.
std::optional<std::uint64_t> quota_processors(std::optional<std::uint64_t> quota, std::optional<std::uint64_t> period) {
    if (!quota || !period || *quota == 0 || *period == 0) return std::nullopt;
    return std::max<std::uint64_t>(1, (*quota + *period - 1) / *period);
}

std::optional<std::uint64_t> read_number(const file_reader& read, const std::string& name) {
    const auto text = read(name);
    return text ? number(*text) : std::nullopt;
}

// What a limited group can still be given: its limit less its working set.
std::uint64_t headroom(std::uint64_t limit, std::optional<std::uint64_t> held, std::optional<std::uint64_t> inactive) {
    const std::uint64_t used = held.value_or(0) - std::min(inactive.value_or(0), held.value_or(0));
    return limit > used ? limit - used : 0;
}

}  // namespace

allowance account(const file_reader& read) {
    allowance a;
    const auto meminfo = read("/proc/meminfo").value_or("");
    a.memory = keyed(meminfo, "MemTotal");
    a.memory_available = keyed(meminfo, "MemAvailable");
    if (!a.memory_available) a.memory_available = keyed(meminfo, "MemFree");   // a kernel before 3.14
    std::optional<std::uint64_t> limit, room, cpus;
    const auto cgroup = read("/proc/self/cgroup").value_or("");
    const auto mountinfo = read("/proc/self/mountinfo").value_or("");
    for (const auto& h : hierarchies(cgroup, mountinfo)) {
        if (h.v2) {
            for (const auto& d : levels(h)) {
                const auto own = least(read_number(read, d + "/memory.max"), read_number(read, d + "/memory.high"));
                if (own) {
                    const auto stat = read(d + "/memory.stat").value_or("");
                    room = least(room, headroom(*own, read_number(read, d + "/memory.current"), keyed(stat, "inactive_file")));
                    limit = least(limit, own);
                }
                if (const auto text = read(d + "/cpu.max")) {
                    const auto w = words(*text);
                    if (w.size() >= 2) cpus = least(cpus, quota_processors(number(w[0]), number(w[1])));
                }
            }
            continue;
        }
        if (h.memory) {
            const auto stat = read(h.group + "/memory.stat").value_or("");
            const auto own = least(limit_v1(read_number(read, h.group + "/memory.limit_in_bytes")),
                                   limit_v1(keyed(stat, "hierarchical_memory_limit")));
            if (own) {
                room = least(room, headroom(*own, read_number(read, h.group + "/memory.usage_in_bytes"),
                                            keyed(stat, "total_inactive_file")));
                limit = least(limit, own);
            }
        }
        if (h.cpu)
            for (const auto& d : levels(h))
                cpus = least(cpus, quota_processors(read_number(read, d + "/cpu.cfs_quota_us"),
                                                    read_number(read, d + "/cpu.cfs_period_us")));
    }
    a.memory = least(a.memory, limit);
    a.memory_available = least(a.memory_available, room);
    if (a.memory && a.memory_available) a.memory_available = std::min(*a.memory_available, *a.memory);
    if (cpus) a.processor_quota = static_cast<std::uint32_t>(std::min<std::uint64_t>(*cpus, 0xffffffffu));
    return a;
}

allowance allowed() {
    // What changes while the program runs is read at each call; a group's
    // limits and its place are read once.
    static std::mutex m;
    static std::map<std::string, std::optional<std::string>> kept;
    const auto read = [](const std::string& name) -> std::optional<std::string> {
        const bool changes = name == "/proc/meminfo" || name.ends_with("/memory.current")
                          || name.ends_with("/memory.stat") || name.ends_with("/memory.usage_in_bytes");
        auto fresh = [&]() -> std::optional<std::string> {
            std::ifstream in(name, std::ios::binary);
            if (!in.is_open()) return std::nullopt;
            return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        };
        if (changes) return fresh();
        std::lock_guard lock(m);
        if (const auto it = kept.find(name); it != kept.end()) return it->second;
        return kept.emplace(name, fresh()).first->second;
    };
    return account(read);
}

}  // namespace mcpplibs::os::linux
