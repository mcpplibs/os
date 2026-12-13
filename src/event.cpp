// mcpplibs.os.event: the queue, over the target's openkal.event (detail) where it completes a
// source, and a thread of the operation's own where it does not.
//
// ONE CORE, SHARED WITH THE THREADS. A thread performing an operation for a source the environment
// does not complete holds the core, not the queue: a queue closed while such a thread still waits
// leaves the core to the thread, which finds it closed and drops what it took (closing a
// connection it accepted, the files it received). The thread reads into its own buffer, and the
// bytes reach the caller's on the queue's thread, so a caller's buffer is never written after
// its operation's function ran or the queue closed.
module mcpplibs.os.event;

import std;
import openkal.types;
import openkal.stream;
import openkal.conn;
import openkal.process;
import openkal.event;
import mcpplibs.os.error;
import mcpplibs.os.file;
import mcpplibs.os.channel;
import mcpplibs.os.ipc;
import mcpplibs.os.process;

namespace mcpplibs::os::event {

namespace {

// The tag a post and a thread's hand-over carry: what wakes the queue's thread, and no operation.
constexpr std::uint64_t kWake = 0;

constexpr int kNotSupported = kal_err_not_supported;

std::size_t handle_room() {
    kal_uintptr bytes = 0, handles = 0;
    if (kal_conn_limits(kal::conn::handles.bits, &bytes, &handles) != kal_ok || handles == 0) return 0;
    return static_cast<std::size_t>(handles);
}

// The files that came beside a receive; any other kind is released (clause 7.22).
std::vector<file> files_of(std::span<const kal_handle> slots) {
    std::vector<file> out;
    for (const kal_handle& h : slots) {
        if (h.kind == kal::kind::file) out.push_back(file::adopt(static_cast<std::uintptr_t>(h.h)));
        else kal_close(h);
    }
    return out;
}

result<std::size_t> bytes_of(std::intptr_t r, std::string_view doing) {
    if (r >= 0) return static_cast<std::size_t>(r);
    return std::unexpected(from_kal(static_cast<int>(-r), doing));
}

}  // namespace

// An operation the environment completes: its function, with what it keeps until then (a
// receive's message and the room for its handles).
struct pending {
    std::function<void(const kal_completion&)> done;
    kal_message                                message{};
    std::vector<kal_handle>                    slots;
};

struct queue::core {
    std::mutex lock;
    std::uintptr_t q = 0;            // openkal.event's queue; 0 where there is none
    bool           closed = false;
    std::uint64_t  next = 1;
    std::unordered_map<std::uint64_t, std::unique_ptr<pending>> pendings;
    // What runs at the next `run_for': posts, and what threads handed over.
    std::deque<std::function<void()>> ready;
    // An operation a thread performs: whether it was cancelled, and what runs its function then.
    struct by_thread { std::shared_ptr<std::atomic<bool>> cancelled; std::function<void()> closed; };
    std::unordered_map<std::uint64_t, by_thread> threaded;
    std::condition_variable woken;   // where there is no openkal queue
    std::atomic<std::size_t> threads{ 0 };
    bool running = false;

    // Hands `fn' to the queue's thread; false when the queue has closed. Any thread.
    bool hand(std::function<void()> fn) {
        {
            std::lock_guard g(lock);
            if (closed) return false;
            ready.push_back(std::move(fn));
            if (q) detail::post(q, kWake);
        }
        woken.notify_one();
        return true;
    }
};

namespace {

using core = queue::core;

// AN OPERATION PERFORMED BY A THREAD OF ITS OWN. `work' runs on the thread, performs the blocking
// operation, and gives back what finishes it: called with `false' on the queue's thread, it runs
// the caller's function; called with `true' --- the operation was cancelled, or the queue closed ---
// it releases what the operation took (a connection accepted, files received) and runs nothing.
// `closed' runs the caller's function with errc::closed, at a cancel.
template <class Work>
result<ticket> threaded(const std::shared_ptr<core>& c, Work work, std::function<void()> closed) {
    std::uint64_t t;
    auto flag = std::make_shared<std::atomic<bool>>(false);
    {
        std::lock_guard g(c->lock);
        if (c->closed) return std::unexpected(error{ errc::invalid, "the event queue is closed" });
        t = c->next++;
        c->threaded.emplace(t, core::by_thread{ flag, std::move(closed) });
    }
    c->threads.fetch_add(1);
    std::thread([c, t, flag, work = std::move(work)]() mutable {
        std::function<void(bool)> finish = work();
        auto shared = std::make_shared<std::function<void(bool)>>(std::move(finish));
        const bool handed = c->hand([c, t, flag, shared] {
            {
                std::lock_guard g(c->lock);
                c->threaded.erase(t);
            }
            (*shared)(flag->load());
        });
        if (!handed) (*shared)(true);   // the queue closed: released here
    }).detach();
    return t;
}

}  // namespace

result<queue> queue::open() {
    queue out;
    out.core_ = std::make_shared<core>();
    std::uintptr_t q = 0;
    const int rc = detail::open(q);
    if (rc == kal_ok) out.core_->q = q;
    else if (rc != kNotSupported) return std::unexpected(from_kal(rc, "opening an event queue"));
    return out;
}

queue::queue() noexcept = default;
queue::queue(queue&&) noexcept = default;
queue& queue::operator=(queue&& o) noexcept {
    if (this != &o) {
        queue gone(std::move(*this));   // closed as it goes
        core_ = std::move(o.core_);
    }
    return *this;
}

queue::~queue() {
    if (!core_) return;
    std::uintptr_t q = 0;
    {
        std::lock_guard g(core_->lock);
        core_->closed = true;
        q = std::exchange(core_->q, 0);
        for (auto& [t, op] : core_->threaded) op.cancelled->store(true);
    }
    // What has not completed is cancelled, and its buffers are the caller's again (clause 7.24).
    if (q) detail::close(q);
    std::lock_guard g(core_->lock);
    core_->pendings.clear();
    core_->ready.clear();
}

namespace {

// Submits an operation the environment may complete. `submit' issues it with its tag; where the
// environment does not complete the source (kal_err_not_supported), `fallback' performs it on a
// thread of its own.
template <class Submit, class Fallback>
result<ticket> either(const std::shared_ptr<core>& c, std::unique_ptr<pending> p, Submit submit, Fallback fallback,
                      std::string_view doing) {
    if (!c) return std::unexpected(error{ errc::invalid, std::string(doing) + ": the queue is closed" });
    std::unique_lock g(c->lock);
    if (c->q) {
        const std::uint64_t t = c->next++;
        pending* raw = p.get();
        c->pendings.emplace(t, std::move(p));
        const int rc = submit(c->q, t, raw);
        if (rc == kal_ok) return t;
        c->pendings.erase(t);
        if (rc != kNotSupported) return std::unexpected(from_kal(rc, doing));
    }
    g.unlock();
    return fallback();
}

}  // namespace

result<ticket> queue::read(const channel::stream& s, std::span<char> into,
                           std::function<void(result<std::size_t>)> done) {
    if (!s) return std::unexpected(error{ errc::invalid, "reading a stream: none is held" });
    auto p = std::make_unique<pending>();
    p->done = [done](const kal_completion& k) mutable { done(bytes_of(k.result, "reading a stream")); };
    const std::uintptr_t h = s.handle();
    return either(core_, std::move(p),
        [h, into](std::uintptr_t q, std::uint64_t t, pending*) {
            return detail::read(q, h, into.data(), into.size(), t);
        },
        [this, h, into, done]() {
            return threaded(core_, [h, into, done]() {
                auto got = std::make_shared<std::string>(into.size(), '\0');
                const kal_intptr r = kal_stream_read(kal_stream{ h }, got->data(), got->size());
                return std::function<void(bool)>([r, got, into, done](bool dropped) mutable {
                    if (dropped) return;
                    if (r > 0) std::copy_n(got->data(), r, into.data());
                    done(bytes_of(r, "reading a stream"));
                });
            }, [done]() mutable { done(std::unexpected(error{ errc::closed, "reading a stream: cancelled" })); });
        }, "reading a stream");
}

result<ticket> queue::read(const ipc::connection& c, std::span<char> into,
                           std::function<void(result<std::size_t>)> done) {
    // A connection read as bytes alone: a file that came beside them is closed with `r'.
    return receive(c, into, [done](result<taken> r) mutable {
        if (!r) { done(std::unexpected(r.error())); return; }
        done(r->bytes);
    });
}

result<ticket> queue::write(const channel::stream& s, std::span<const char> bytes,
                            std::function<void(result<std::size_t>)> done) {
    if (!s) return std::unexpected(error{ errc::invalid, "writing a stream: none is held" });
    auto p = std::make_unique<pending>();
    p->done = [done](const kal_completion& k) mutable { done(bytes_of(k.result, "writing a stream")); };
    const std::uintptr_t h = s.handle();
    return either(core_, std::move(p),
        [h, bytes](std::uintptr_t q, std::uint64_t t, pending*) {
            return detail::write(q, h, bytes.data(), bytes.size(), t);
        },
        [this, h, bytes, done]() {
            auto copy = std::make_shared<std::string>(bytes.data(), bytes.size());
            return threaded(core_, [h, copy, done]() {
                const kal_intptr r = kal_stream_write(kal_stream{ h }, copy->data(), copy->size());
                return std::function<void(bool)>([r, done](bool dropped) mutable {
                    if (!dropped) done(bytes_of(r, "writing a stream"));
                });
            }, [done]() mutable { done(std::unexpected(error{ errc::closed, "writing a stream: cancelled" })); });
        }, "writing a stream");
}

result<ticket> queue::write(const ipc::connection& c, std::span<const char> bytes,
                            std::function<void(result<std::size_t>)> done) {
    const kal_stream s = kal_stream_of(kal_handle{ kal::kind::conn, c.link() });
    return write(channel::stream::view(s.h), bytes, std::move(done));
}

result<ticket> queue::receive(const ipc::connection& c, std::span<char> into,
                              std::function<void(result<taken>)> done) {
    const std::uintptr_t link = c.link();
    const std::size_t room = c.carries_handles() ? handle_room() : 0;
    auto p = std::make_unique<pending>();
    p->slots.resize(room);
    p->message = kal_message{ sizeof(kal_message), into.data(), into.size(), p->slots.data(), p->slots.size() };
    pending* raw = p.get();
    p->done = [done, raw](const kal_completion& k) mutable {
        if (k.result < 0) {
            if (k.result == -kal_err_closed) { done(taken{}); return; }   // the other end went: the end
            done(std::unexpected(from_kal(static_cast<int>(-k.result), "reading a local connection")));
            return;
        }
        taken t;
        t.bytes = static_cast<std::size_t>(k.result);
        t.files = files_of(std::span<const kal_handle>(raw->slots.data(), static_cast<std::size_t>(k.count)));
        done(std::move(t));
    };
    return either(core_, std::move(p),
        [link](std::uintptr_t q, std::uint64_t t, pending* pp) {
            return detail::recv(q, link, &pp->message, t);
        },
        [this, link, room, into, done]() {
            return threaded(core_, [link, room, into, done]() {
                auto got = std::make_shared<std::string>(into.size(), '\0');
                auto slots = std::make_shared<std::vector<kal_handle>>(room);
                kal_message m{ sizeof(kal_message), got->data(), got->size(), slots->data(), slots->size() };
                const int rc = kal_conn_recv(kal_conn{ link }, &m);
                const std::size_t len = m.len, count = rc == kal_ok ? m.count : 0;
                return std::function<void(bool)>([rc, len, count, got, slots, into, done](bool dropped) mutable {
                    auto files = files_of(std::span<const kal_handle>(slots->data(), count));
                    if (dropped) return;   // the files close with `files'
                    if (rc != kal_ok) {
                        if (rc == kal_err_closed) { done(taken{}); return; }
                        done(std::unexpected(from_kal(rc, "reading a local connection")));
                        return;
                    }
                    std::copy_n(got->data(), len, into.data());
                    done(taken{ len, std::move(files) });
                });
            }, [done]() mutable { done(std::unexpected(error{ errc::closed, "reading a local connection: cancelled" })); });
        }, "reading a local connection");
}

result<ticket> queue::accept(const ipc::listener& l, std::function<void(result<ipc::connection>)> done) {
    const std::uintptr_t link = l.link();
    const ipc::carrying what = l.carries_handles() ? ipc::carrying::handles : ipc::carrying::bytes;
    auto p = std::make_unique<pending>();
    p->done = [done, what](const kal_completion& k) mutable {
        if (k.result < 0) { done(std::unexpected(from_kal(static_cast<int>(-k.result), "accepting a connection"))); return; }
        done(ipc::connection::adopt(k.word, what));
    };
    return either(core_, std::move(p),
        [link](std::uintptr_t q, std::uint64_t t, pending*) { return detail::accept(q, link, t); },
        [this, link, what, done]() {
            return threaded(core_, [link, what, done]() {
                kal_conn c{};
                const int rc = kal_conn_accept(kal_listener{ link }, &c);
                return std::function<void(bool)>([rc, c, what, done](bool dropped) mutable {
                    auto conn = rc == kal_ok ? ipc::connection::adopt(c.h, what) : ipc::connection{};
                    if (dropped) return;   // closed with `conn'
                    if (rc != kal_ok) { done(std::unexpected(from_kal(rc, "accepting a connection"))); return; }
                    done(std::move(conn));
                });
            }, [done]() mutable { done(std::unexpected(error{ errc::closed, "accepting a connection: cancelled" })); });
        }, "accepting a connection");
}

result<ticket> queue::wait(const process::process& p, std::function<void(result<process::exit_status>)> done) {
    const std::uintptr_t link = p.link();
    auto pp = std::make_unique<pending>();
    pp->done = [done](const kal_completion& k) mutable {
        if (k.result < 0) { done(std::unexpected(from_kal(static_cast<int>(-k.result), "waiting for a program"))); return; }
        done(process::exit_status{ static_cast<int>(k.word), k.count != 0 });
    };
    return either(core_, std::move(pp),
        [link](std::uintptr_t q, std::uint64_t t, pending*) { return detail::exit(q, link, t); },
        [this, link, done]() {
            return threaded(core_, [link, done]() {
                int status = 0, terminated = 0;
                const int rc = kal_process_wait(kal_process{ link }, &status, &terminated);
                return std::function<void(bool)>([rc, status, terminated, done](bool dropped) mutable {
                    if (dropped) return;
                    if (rc != kal_ok) { done(std::unexpected(from_kal(rc, "waiting for a program"))); return; }
                    done(process::exit_status{ status, terminated != 0 });
                });
            }, [done]() mutable { done(std::unexpected(error{ errc::closed, "waiting for a program: cancelled" })); });
        }, "waiting for a program");
}

void queue::post(std::function<void()> fn) {
    if (core_) core_->hand(std::move(fn));
}

void queue::cancel(ticket t) {
    if (!core_) return;
    std::unique_lock g(core_->lock);
    if (core_->pendings.contains(t)) {
        const std::uintptr_t q = core_->q;
        g.unlock();
        if (q) detail::cancel(q, t);   // its completion comes back with kal_err_closed
        return;
    }
    auto it = core_->threaded.find(t);
    if (it == core_->threaded.end() || it->second.cancelled->exchange(true)) return;
    // The thread's result, when it comes, is released; the function runs now with errc::closed.
    auto closed = std::move(it->second.closed);
    g.unlock();
    core_->hand(std::move(closed));
}

result<std::size_t> queue::run_for(std::chrono::nanoseconds bound) {
    if (!core_) return std::unexpected(error{ errc::invalid, "running an event queue: it is closed" });
    auto c = core_;
    const auto until = std::chrono::steady_clock::now() + bound;
    std::size_t ran = 0;
    for (;;) {
        // What threads handed over and what was posted.
        std::deque<std::function<void()>> now;
        {
            std::lock_guard g(c->lock);
            now.swap(c->ready);
        }
        for (auto& fn : now) { fn(); ++ran; }
        if (ran) return ran;
        const auto left = until - std::chrono::steady_clock::now();
        const std::uint64_t ns = left.count() <= 0 ? 0 : static_cast<std::uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(left).count());
        std::uintptr_t q;
        {
            std::lock_guard g(c->lock);
            q = c->q;
        }
        if (q) {
            kal_completion got[16];
            for (auto& k : got) k = kal::event::blank();
            const std::intptr_t n = detail::wait(q, got, 16, ns);
            if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), "waiting upon an event queue"));
            for (std::intptr_t i = 0; i < n; ++i) {
                if (got[i].tag == kWake) continue;
                std::unique_ptr<pending> p;
                {
                    std::lock_guard g(c->lock);
                    auto it = c->pendings.find(got[i].tag);
                    if (it == c->pendings.end()) continue;
                    p = std::move(it->second);
                    c->pendings.erase(it);
                }
                p->done(got[i]);
                ++ran;
            }
            if (n == 0 && ns == 0) return ran;
        } else {
            std::unique_lock g(c->lock);
            if (c->ready.empty()) c->woken.wait_for(g, left);
            if (c->ready.empty() && std::chrono::steady_clock::now() >= until) return ran;
        }
        if (ran) return ran;
        if (std::chrono::steady_clock::now() >= until) {
            std::lock_guard g(c->lock);
            if (c->ready.empty()) return ran;
        }
    }
}

std::size_t queue::threads() const noexcept { return core_ ? core_->threads.load() : 0; }

}  // namespace mcpplibs::os::event
