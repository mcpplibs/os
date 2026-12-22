// A directory kept across runs (fs.cppm, `keep`): what changed is found by
// looking (each file's size and time against the last write), written whole to
// the store through the system's own (sys::keep_*), and told when written.
module mcpplibs.os.fs;

import std;
import mcpplibs.os.error;

namespace mcpplibs::os::fs {

struct kept::state {
    std::uint32_t id = 0;
    std::filesystem::path directory;
    std::string store, kind;
    std::chrono::milliseconds behind{ 250 };
    bool loaded = false, load_failed = false;
    std::uint64_t written = 0;      // completed writes
    std::uint64_t begun = 0;        // writes begun
    // What the store holds, as last written or loaded: a file's size and time.
    std::map<std::string, std::pair<std::uintmax_t, std::filesystem::file_time_type>> stored;
    std::function<void(result<void>)> loaded_told;
    std::function<void(std::uint64_t)> written_told;
};

namespace {

// Never destroyed: a kept directory held by a static of the program lets go of
// itself here after the statics of this unit are gone.
std::mutex& g_lock = *new std::mutex;
auto& g_kept = *new std::map<std::uint32_t, std::weak_ptr<kept::state>>;
std::uint32_t g_next = 1;

using listing = std::map<std::string, std::pair<std::uintmax_t, std::filesystem::file_time_type>>;

// Every file beneath the directory, by its path from it (`/`-separated).
listing look(const std::filesystem::path& directory) {
    listing out;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator walker(directory, error), end; !error && walker != end; walker.increment(error)) {
        std::error_code kind;
        if (!walker->is_regular_file(kind)) continue;
        std::error_code size_error, time_error;
        const auto size = walker->file_size(size_error);
        const auto time = walker->last_write_time(time_error);
        if (size_error || time_error) continue;
        out[walker->path().lexically_relative(directory).generic_string()] = { size, time };
    }
    return out;
}

std::shared_ptr<kept::state> find(std::uint32_t id) {
    std::lock_guard g(g_lock);
    const auto at = g_kept.find(id);
    return at == g_kept.end() ? nullptr : at->second.lock();
}

void told_written(const std::shared_ptr<kept::state>& s, std::uint64_t generation) {
    std::function<void(std::uint64_t)> told;
    {
        std::lock_guard g(g_lock);
        if (generation > s->written) s->written = generation;
        told = s->written_told;
    }
    if (told) told(generation);
}

void told_loaded(const std::shared_ptr<kept::state>& s, bool ok) {
    std::function<void(result<void>)> told;
    {
        std::lock_guard g(g_lock);
        s->loaded = ok;
        s->load_failed = !ok;
        // What the load put there is what the store holds.
        if (ok) s->stored = look(s->directory);
        told = s->loaded_told;
    }
    if (told) told(ok ? result<void>{} : result<void>(std::unexpected(error{ errc::io, "loading a kept directory from its store" })));
}

// Writes what changed since the last write: each changed file whole, each
// removed one removed, then the write committed.
result<void> write_changes(const std::shared_ptr<kept::state>& s) {
    if (s->kind.empty()) return {};
    listing now = look(s->directory);
    std::vector<std::string> put, dropped;
    std::uint64_t generation = 0;
    {
        std::lock_guard g(g_lock);
        if (!s->loaded) return {};   // what the store holds is not yet known
        for (const auto& [name, stamp] : now) {
            const auto was = s->stored.find(name);
            if (was == s->stored.end() || was->second != stamp) put.push_back(name);
        }
        for (const auto& [name, stamp] : s->stored)
            if (!now.contains(name)) dropped.push_back(name);
        if (put.empty() && dropped.empty()) return {};
        generation = ++s->begun;
        s->stored = std::move(now);
    }
    for (const auto& name : put) {
        std::ifstream in(s->directory / std::filesystem::path(name), std::ios::binary);
        const std::string bytes{ std::istreambuf_iterator<char>(in), {} };
        sys::keep_put(s->id, s->store, name, bytes);
    }
    for (const auto& name : dropped) sys::keep_drop(s->id, s->store, name);
    const int committed = sys::keep_commit(s->id, s->store, generation);
    if (committed < 0) return std::unexpected(error{ errc::io, std::format("writing {} to its store", s->directory.generic_string()) });
    if (committed > 0) told_written(s, generation);
    return {};
}

}  // namespace

namespace sys {
void keep_answer(std::uint32_t id, int what, std::uint64_t generation, bool ok) {
    const auto s = find(id);
    if (!s) return;
    if (what == 0) told_loaded(s, ok);
    else if (what == 1) {
        if (ok) told_written(s, generation);
    } else if (what == 2) {
        (void)write_changes(s);
    }
}
}  // namespace sys

kept::kept(std::shared_ptr<state> s) noexcept : s_(std::move(s)) {}
kept::kept(kept&&) noexcept = default;
kept& kept::operator=(kept&&) noexcept = default;
kept::~kept() {
    if (!s_) return;
    // Nothing is written on the way out: a page that ends does not wait, and a
    // kept directory let go keeps only what was written.
    sys::keep_schedule(s_->id, 0);
    std::lock_guard g(g_lock);
    g_kept.erase(s_->id);
}

const std::filesystem::path& kept::directory() const noexcept { return s_->directory; }
std::string_view kept::store_kind() const noexcept { return s_->kind.empty() ? std::string_view("disk") : std::string_view(s_->kind); }
bool kept::loaded() const noexcept {
    std::lock_guard g(g_lock);
    return s_->loaded;
}
std::uint64_t kept::written() const noexcept {
    std::lock_guard g(g_lock);
    return s_->written;
}
std::size_t kept::pending() const {
    if (s_->kind.empty()) return 0;
    const listing now = look(s_->directory);
    std::lock_guard g(g_lock);
    std::size_t count = 0;
    for (const auto& [name, stamp] : now) {
        const auto was = s_->stored.find(name);
        if (was == s_->stored.end() || was->second != stamp) ++count;
    }
    for (const auto& [name, stamp] : s_->stored)
        if (!now.contains(name)) ++count;
    return count;
}
result<void> kept::flush() {
    {
        std::lock_guard g(g_lock);
        if (!s_->kind.empty() && !s_->loaded)
            return std::unexpected(error{ s_->load_failed ? errc::io : errc::again,
                                          "a kept directory is written once what its store held is loaded (on_loaded)" });
    }
    return write_changes(s_);
}
void kept::on_loaded(std::function<void(result<void>)> told) {
    bool now = false, failed = false;
    {
        std::lock_guard g(g_lock);
        s_->loaded_told = told;
        now = s_->loaded;
        failed = s_->load_failed;
    }
    if (told && (now || failed)) told(now ? result<void>{} : result<void>(std::unexpected(error{ errc::io, "loading a kept directory from its store" })));
}
void kept::on_written(std::function<void(std::uint64_t)> told) {
    std::lock_guard g(g_lock);
    s_->written_told = std::move(told);
}

result<kept> keep(const std::filesystem::path& directory, const keep_options& options) {
    std::error_code error_code;
    std::filesystem::create_directories(directory, error_code);
    if (error_code) return std::unexpected(error{ errc::io, std::format("making {}", directory.generic_string()) });
    auto s = std::make_shared<kept::state>();
    s->directory = std::filesystem::absolute(directory, error_code).lexically_normal();
    if (s->directory.has_filename() == false) s->directory = s->directory.parent_path();
    s->store = options.store.empty() ? s->directory.filename().generic_string() : options.store;
    s->kind = sys::keep_store_kind();
    s->behind = options.behind;
    if (s->kind == "unavailable")
        return std::unexpected(error{ errc::not_supported,
                                      "this page has no store a directory is kept in (an origin-private file system with createWritable: Chromium, Firefox)" });
    if (s->store.empty() || s->store.find_first_of("/\\") != std::string::npos || s->store == "." || s->store == "..")
        return std::unexpected(error{ errc::invalid, std::format("a store is named by one name, not \"{}\"", s->store) });
    {
        std::lock_guard g(g_lock);
        s->id = g_next++;
        g_kept[s->id] = s;
    }
    if (s->kind.empty()) {
        // The system keeps the directory's files already.
        s->loaded = true;
        return kept(std::move(s));
    }
    const int loaded = sys::keep_load(s->id, s->store, s->directory.generic_string());
    if (loaded < 0) {
        std::lock_guard g(g_lock);
        g_kept.erase(s->id);
        return std::unexpected(error{ errc::io, std::format("opening the store {} for {}", s->store, s->directory.generic_string()) });
    }
    if (loaded > 0) told_loaded(s, true);
    const auto behind = std::clamp<std::int64_t>(options.behind.count(), 10, 60'000);
    sys::keep_schedule(s->id, static_cast<int>(behind));
    return kept(std::move(s));
}

}  // namespace mcpplibs::os::fs
