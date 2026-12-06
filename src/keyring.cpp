module mcpplibs.os.keyring;

import std;
import mcpplibs.os.error;
import mcpplibs.os.platform;

namespace mcpplibs::os::keyring {

namespace {

constexpr int kOk = 0;
constexpr int kNotSupported = 7;   // kal_err_not_supported

void wipe(char* p, std::size_t n) noexcept {
    volatile char* b = p;
    for (std::size_t i = 0; i < n; ++i) b[i] = 0;
}

// The store, opened for one operation and closed after it: nothing of it is
// kept between two (a session's store may be locked or gone by the next).
struct opened {
    std::uintptr_t handle = 0;
    int rc = kOk;
    opened() { rc = detail::open(handle); }
    ~opened() { if (rc == kOk) detail::close(handle); }
    opened(const opened&) = delete;
    opened& operator=(const opened&) = delete;
};

error none(int rc) {
    if (rc == kNotSupported)
        return error{ errc::not_supported,
                      "reaching the system's store of secrets (this program's openkal has no openkal.secret: "
                      "a target without a store, or a loader older than openkal 0.26.2)", rc };
    return from_kal(rc, "opening the system's store of secrets");
}

std::string about(std::string_view what, const key& k) {
    return std::format("{} {}/{} in the system's store of secrets", what, k.service, k.account);
}

}  // namespace

secret& secret::operator=(secret&& other) noexcept {
    if (this != &other) {
        if (bytes_ != nullptr) { wipe(bytes_, size_); delete[] bytes_; }
        bytes_ = std::exchange(other.bytes_, nullptr);
        size_ = std::exchange(other.size_, 0);
    }
    return *this;
}

secret::~secret() {
    if (bytes_ != nullptr) { wipe(bytes_, size_); delete[] bytes_; }
}

std::string_view name(store s) noexcept {
    switch (s) {
        case store::keychain:           return "Keychain";
        case store::credential_manager: return "Credential Manager";
        case store::secret_service:     return "Secret Service";
    }
    return "the system's store";
}

result<store> available() {
    const opened o;
    if (o.rc != kOk) return std::unexpected(none(o.rc));
    // The system the program runs upon: known when it is built, or for an ok
    // image when the image is loaded.
    switch (host()) {
        case platform::macos:   return store::keychain;
        case platform::windows: return store::credential_manager;
        case platform::linux:   return store::secret_service;
        default: break;
    }
    return std::unexpected(error{ errc::not_supported, "naming the system's store of secrets", 0 });
}

result<void> put(const key& k, std::string_view s) {
    const opened o;
    if (o.rc != kOk) return std::unexpected(none(o.rc));
    if (const int rc = detail::put(o.handle, k, s.data(), s.size()); rc != kOk)
        return std::unexpected(from_kal(rc, about("keeping the secret of", k)));
    return {};
}

// The length first fits in a buffer of the size every store keeps; a longer
// secret is asked for again at its length, and once more should it change
// between the two.
result<secret> get(const key& k) {
    const opened o;
    if (o.rc != kOk) return std::unexpected(none(o.rc));
    std::size_t cap = 1024;   // KAL_SECRET_MIN_CAPACITY
    for (int asked = 0; asked < 3; ++asked) {
        char* buf = new char[cap];
        const std::intptr_t n = detail::get(o.handle, k, buf, cap);
        if (n >= 0 && static_cast<std::size_t>(n) <= cap) return secret(buf, static_cast<std::size_t>(n));
        wipe(buf, cap);
        delete[] buf;
        if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), about("reading the secret of", k)));
        cap = static_cast<std::size_t>(n);
    }
    return std::unexpected(error{ errc::again, about("reading the secret of", k) + " (it changed while it was read)", 0 });
}

result<std::size_t> length(const key& k) {
    const opened o;
    if (o.rc != kOk) return std::unexpected(none(o.rc));
    const std::intptr_t n = detail::get(o.handle, k, nullptr, 0);
    if (n < 0) return std::unexpected(from_kal(static_cast<int>(-n), about("reading the length of the secret of", k)));
    return static_cast<std::size_t>(n);
}

result<void> remove(const key& k) {
    const opened o;
    if (o.rc != kOk) return std::unexpected(none(o.rc));
    if (const int rc = detail::remove(o.handle, k); rc != kOk)
        return std::unexpected(from_kal(rc, about("removing the secret of", k)));
    return {};
}

}  // namespace mcpplibs::os::keyring
