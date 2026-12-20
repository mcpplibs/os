module mcpplibs.os.ipc;

import std;
import openkal.types;
import openkal.fs;
import openkal.stream;
import openkal.conn;
import openkal.timeout;
import mcpplibs.os.error;
import mcpplibs.os.fs;
import mcpplibs.os.dirs;
import mcpplibs.os.file;

namespace mcpplibs::os::ipc {

namespace {

struct place { kal_dir dir{}; bool owned = false; std::string doing; };

// The directory, opened, for a name to be bound in it.
result<place> directory_of(const std::filesystem::path& d, std::string_view name, std::string_view verb) {
    place p;
    p.doing = std::format("{} {} in {}", verb, name, fs::generic_utf8(d));
    auto l = fs::locate(d);
    if (!l) return std::unexpected(error{ errc::not_found, p.doing + ": beneath no directory this program was given" });
    p.dir = kal_dir{ static_cast<kal_uintptr>(l->directory) };
    if (l->relative != ".") {
        if (const int rc = kal_fs_open_dir(p.dir, l->relative.data(), l->relative.size(), &p.dir); rc != kal_ok)
            return std::unexpected(from_kal(rc, p.doing));
        p.owned = true;
    }
    return p;
}

void release(place& p) { if (p.owned) kal::fs::close(p.dir); p.owned = false; }

kal_u64 ns(std::chrono::milliseconds t) {
    const auto n = std::chrono::duration_cast<std::chrono::nanoseconds>(t).count();
    return static_cast<kal_u64>(n < 1 ? 1 : n);
}

}  // namespace

result<connection> connection::connect(const std::filesystem::path& directory, std::string_view name,
                                       carrying what) {
    auto p = directory_of(directory, name, "connecting to");
    if (!p) return std::unexpected(p.error());
    const bool handles = what == carrying::handles;
    const auto [c, rc] = kal::conn::open(handles ? kal::conn::handles : kal::conn::stream,
                                         kal::conn::at(p->dir, name.data(), name.size()));
    const std::string doing = p->doing;
    release(*p);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, doing));
    connection out;
    out.conn_ = static_cast<std::uintptr_t>(c.h);
    out.handles_ = handles;
    return out;
}

connection connection::adopt(std::uintptr_t c, carrying what) {
    connection out;
    out.conn_ = c;
    out.handles_ = what == carrying::handles;
    return out;
}

connection::connection(connection&& o) noexcept
    : conn_(std::exchange(o.conn_, 0)), handles_(std::exchange(o.handles_, false)) {}
connection& connection::operator=(connection&& o) noexcept {
    if (this != &o) { close(); conn_ = std::exchange(o.conn_, 0); handles_ = std::exchange(o.handles_, false); }
    return *this;
}
connection::~connection() { close(); }

result<std::string> connection::read(std::size_t at_most) {
    if (!conn_) return std::string{};
    std::string out(at_most, '\0');
    const kal_intptr n = kal_stream_read(kal::conn::stream_of(kal_conn{ conn_ }), out.data(), out.size());
    if (n < 0) {
        if (-n == kal_err_closed) return std::string{};
        return std::unexpected(from_kal(static_cast<int>(-n), "reading a local connection"));
    }
    out.resize(static_cast<std::size_t>(n));
    return out;
}

result<std::optional<std::string>> connection::read_for(std::chrono::milliseconds t, std::size_t at_most) {
    if (!conn_) return std::optional<std::string>{ std::string{} };
    std::string out(at_most, '\0');
    const kal_intptr n = kal_timeout_read(kal::conn::stream_of(kal_conn{ conn_ }), out.data(), out.size(), ns(t));
    if (n < 0) {
        if (-n == kal_err_again) return std::optional<std::string>{};
        if (-n == kal_err_closed) return std::optional<std::string>{ std::string{} };
        return std::unexpected(from_kal(static_cast<int>(-n), "reading a local connection"));
    }
    out.resize(static_cast<std::size_t>(n));
    return std::optional<std::string>{ std::move(out) };
}

result<void> connection::write(std::string_view bytes) {
    if (!conn_) return std::unexpected(error{ errc::closed, "writing a local connection" });
    std::lock_guard g(write_lock_);
    const kal_intptr n = kal_stream_write(kal::conn::stream_of(kal_conn{ conn_ }), bytes.data(), bytes.size());
    if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), "writing a local connection"));
    return {};
}

namespace {

// The handles beside the first byte; what a short send left goes after them, alone.
result<void> send_with(kal_uintptr conn, std::string_view bytes, const std::vector<kal_handle>& carried) {
    bool first = true;
    while (!bytes.empty() || first) {
        kal_message m{ sizeof(kal_message), const_cast<char*>(bytes.data()), bytes.size(),
                       first ? const_cast<kal_handle*>(carried.data()) : nullptr, first ? carried.size() : 0 };
        kal_uintptr sent = 0;
        if (const int rc = kal_conn_send(kal_conn{ conn }, &m, &sent); rc != kal_ok)
            return std::unexpected(from_kal(rc, "writing a local connection"));
        first = false;
        bytes.remove_prefix(std::min<std::size_t>(sent, bytes.size()));
    }
    return {};
}

}  // namespace

result<void> connection::write(std::string_view bytes, std::span<const file* const> files) {
    if (!conn_) return std::unexpected(error{ errc::closed, "writing a local connection" });
    if (!handles_ && !files.empty())
        return std::unexpected(error{ errc::invalid, "writing files on a connection that carries bytes alone" });
    std::vector<kal_handle> carried;
    carried.reserve(files.size());
    for (const file* f : files) {
        if (!f || !*f) return std::unexpected(error{ errc::invalid, "writing a file that is not open" });
        carried.push_back(kal_handle{ kal::kind::file, static_cast<kal_uintptr>(f->handle()) });
    }
    std::lock_guard g(write_lock_);
    return send_with(conn_, bytes, carried);
}

result<void> connection::write(std::string_view bytes, std::span<const channel::stream* const> streams) {
    if (!conn_) return std::unexpected(error{ errc::closed, "writing a local connection" });
    if (!handles_ && !streams.empty())
        return std::unexpected(error{ errc::invalid, "writing streams on a connection that carries bytes alone" });
    std::vector<kal_handle> carried;
    carried.reserve(streams.size());
    for (const channel::stream* s : streams) {
        if (!s || !s->handle()) return std::unexpected(error{ errc::invalid, "writing a stream that is not open" });
        carried.push_back(kal_handle{ kal::kind::stream, static_cast<kal_uintptr>(s->handle()) });   // as a channel sends one
    }
    std::lock_guard g(write_lock_);
    return send_with(conn_, bytes, carried);
}

result<received> connection::read_with(std::size_t at_most) {
    if (!conn_) return received{};
    if (!handles_) {
        auto r = read(at_most);
        if (!r) return std::unexpected(r.error());
        return received{ std::move(*r), {} };
    }
    kal_uintptr most_bytes = 0, most_handles = 0;
    if (const int rc = kal_conn_limits(kal::conn::handles.bits, &most_bytes, &most_handles); rc != kal_ok)
        return std::unexpected(from_kal(rc, "reading a local connection with handles"));
    std::string bytes(at_most, '\0');
    std::vector<kal_handle> slots(most_handles);
    kal_message m{ sizeof(kal_message), bytes.data(), bytes.size(), slots.data(), slots.size() };
    if (const int rc = kal_conn_recv(kal_conn{ conn_ }, &m); rc != kal_ok) {
        if (rc == kal_err_closed) return received{};
        return std::unexpected(from_kal(rc, "reading a local connection with handles"));
    }
    received out;
    bytes.resize(m.len);
    out.bytes = std::move(bytes);
    for (std::size_t i = 0; i < m.count; ++i) {
        if (slots[i].kind == kal::kind::file) out.files.push_back(file::adopt(static_cast<std::uintptr_t>(slots[i].h)));
        else kal_close(slots[i]);   // a stream with handles conveys files only (clause 7.22)
    }
    return out;
}

void connection::shutdown_write() {
    if (conn_) kal::conn::shutdown(kal_conn{ conn_ }, kal::conn::shut::write);
}

void connection::shutdown() {
    if (conn_) kal::conn::shutdown(kal_conn{ conn_ }, kal::conn::shut::both);
}

void connection::close() {
    if (conn_) { kal::conn::close(kal_conn{ conn_ }); conn_ = 0; }
}

result<listener> listener::listen(const std::filesystem::path& directory, std::string_view name,
                                   carrying what) {
    auto p = directory_of(directory, name, "listening at");
    if (!p) return std::unexpected(p.error());
    const kal_place at = kal::conn::at(p->dir, name.data(), name.size());
    const auto shape = what == carrying::handles ? kal::conn::handles : kal::conn::stream;
    auto [l, rc] = kal::conn::listen(shape, at);
    if (rc == kal_err_exists) {
        // Left behind, or in use: in use answers a connection.
        if (const auto probe = kal::conn::open(shape, at); probe.e == kal_ok) {
            kal::conn::close(probe.c);
        } else {
            kal_fs_remove(p->dir, name.data(), name.size());
            const auto again = kal::conn::listen(shape, at);
            l = again.l;
            rc = again.e;
        }
    }
    const std::string doing = p->doing;
    release(*p);
    if (rc != kal_ok) return std::unexpected(from_kal(rc, doing));
    listener out;
    out.listener_ = static_cast<std::uintptr_t>(l.h);
    out.handles_ = what == carrying::handles;
    out.where_ = directory / fs::from_utf8(name);
    return out;
}

listener::listener(listener&& o) noexcept
    : listener_(std::exchange(o.listener_, 0)), handles_(std::exchange(o.handles_, false)), where_(std::move(o.where_)) {}
listener& listener::operator=(listener&& o) noexcept {
    if (this != &o) {
        close();
        listener_ = std::exchange(o.listener_, 0);
        handles_ = std::exchange(o.handles_, false);
        where_ = std::move(o.where_);
    }
    return *this;
}
listener::~listener() { close(); }

result<connection> listener::accept() {
    if (!listener_) return std::unexpected(error{ errc::closed, "accepting on a closed listener" });
    const auto [c, rc] = kal::conn::accept(kal_listener{ listener_ });
    if (rc != kal_ok) return std::unexpected(from_kal(rc, where_.empty() ? "accepting a connection" : "accepting a local connection"));
    connection out;
    out.conn_ = static_cast<std::uintptr_t>(c.h);
    out.handles_ = handles_;
    return out;
}

result<std::optional<connection>> listener::accept_for(std::chrono::milliseconds t) {
    if (!listener_) return std::unexpected(error{ errc::closed, "accepting on a closed listener" });
    kal_conn c{};
    const int rc = kal_timeout_accept(kal_listener{ listener_ }, ns(t), &c);
    if (rc == kal_err_again) return std::optional<connection>{};
    if (rc != kal_ok) return std::unexpected(from_kal(rc, where_.empty() ? "accepting a connection" : "accepting a local connection"));
    connection out;
    out.conn_ = static_cast<std::uintptr_t>(c.h);
    out.handles_ = handles_;
    return std::optional<connection>{ std::move(out) };
}

listener listener::adopt(std::uintptr_t l, carrying what) {
    listener out;
    out.listener_ = l;
    out.handles_ = what == carrying::handles;
    return out;
}

void listener::close() {
    if (!listener_) return;
    kal::conn::close(kal_listener{ listener_ });
    listener_ = 0;
    if (where_.empty()) return;  // adopted: no name of its own
    if (auto l = fs::locate(where_)) {
        kal_fs_remove(kal_dir{ static_cast<kal_uintptr>(l->directory) }, l->relative.data(), l->relative.size());
    }
}

result<instance> single_instance(std::string_view name, std::filesystem::path directory) {
    if (directory.empty()) {
        auto r = dirs::runtime();
        if (!r) return std::unexpected(error{ errc::not_found, "no runtime directory" });
        directory = *r;
    }
    for (int attempt = 0; attempt < 3; ++attempt) {
        if (auto c = connection::connect(directory, name)) return instance{ std::move(*c) };
        auto l = listener::listen(directory, name);
        if (l) return instance{ std::move(*l) };
        if (l.error().code != errc::exists) return std::unexpected(l.error());
    }
    return std::unexpected(error{ errc::again, std::format("becoming or reaching the instance {}", name) });
}

}  // namespace mcpplibs::os::ipc
