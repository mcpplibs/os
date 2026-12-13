// mcpplibs.os.event on a system: openkal.event of the implementation the program links (openkal
// 0.27.1). An implementation that does not provide the interface answers `open' with
// kal_err_not_supported through kal_interfaces, and every operation is then performed by a
// thread of its own (src/event.cpp).
module mcpplibs.os.event;

import std;
import openkal.types;
import openkal.version;
import openkal.stream;
import openkal.conn;
import openkal.process;
import openkal.event;

namespace mcpplibs::os::event::detail {

int open(std::uintptr_t& q) {
    if (!kal::provides(kal::iface::event)) return kal_err_not_supported;
    kal_event e{};
    const int rc = kal_event_open(&e);
    if (rc == kal_ok) q = e.h;
    return rc;
}

void close(std::uintptr_t q) { kal::event::close(kal_event{ q }); }

int read(std::uintptr_t q, std::uintptr_t stream, void* buf, std::size_t len, std::uint64_t tag) {
    return kal_event_read(kal_event{ q }, kal_stream{ stream }, buf, len, tag);
}

int write(std::uintptr_t q, std::uintptr_t stream, const void* buf, std::size_t len, std::uint64_t tag) {
    return kal_event_write(kal_event{ q }, kal_stream{ stream }, buf, len, tag);
}

int recv(std::uintptr_t q, std::uintptr_t conn, void* message, std::uint64_t tag) {
    return kal_event_recv(kal_event{ q }, kal_conn{ conn }, static_cast<kal_message*>(message), tag);
}

int accept(std::uintptr_t q, std::uintptr_t listener, std::uint64_t tag) {
    return kal_event_accept(kal_event{ q }, kal_listener{ listener }, tag);
}

int exit(std::uintptr_t q, std::uintptr_t process, std::uint64_t tag) {
    return kal_event_exit(kal_event{ q }, kal_process{ process }, tag);
}

int post(std::uintptr_t q, std::uint64_t tag) { return kal_event_post(kal_event{ q }, tag); }

int cancel(std::uintptr_t q, std::uint64_t tag) { return kal_event_cancel(kal_event{ q }, tag); }

std::intptr_t wait(std::uintptr_t q, void* out, std::size_t count, std::uint64_t timeout_ns) {
    return kal_event_wait(kal_event{ q }, static_cast<kal_completion*>(out), count, timeout_ns);
}

}  // namespace mcpplibs::os::event::detail
