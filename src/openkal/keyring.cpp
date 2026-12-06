// mcpplibs.os.keyring in an ok image: openkal.secret imported WEAKLY (openkal
// SPEC 12.2). A weak import is bound where the loader's implementation provides
// the interface and is zero otherwise, and the image's requirements are derived
// from the names it imports other than weakly: the image runs on a loader that
// binds no openkal.secret --- one older than openkal 0.26.2, or over an
// implementation without a store --- and there `open' answers not_supported.
//
// The five names are declared here rather than imported from openkal.secret:
// an image is built against the openkal of its platform's version group, which
// may predate the interface. The declarations are clause 3's, with the store's
// one word passed as the specification passes it.
module;

extern "C" {
struct okos_secret_store { __UINTPTR_TYPE__ h; };
int  kal_secret_open(okos_secret_store* out) __attribute__((weak));
void kal_secret_close(okos_secret_store s) __attribute__((weak));
int  kal_secret_put(okos_secret_store s, const char* service, __UINTPTR_TYPE__ service_len, const char* account,
                    __UINTPTR_TYPE__ account_len, const void* secret, __UINTPTR_TYPE__ len) __attribute__((weak));
__INTPTR_TYPE__ kal_secret_get(okos_secret_store s, const char* service, __UINTPTR_TYPE__ service_len,
                               const char* account, __UINTPTR_TYPE__ account_len, void* out, __UINTPTR_TYPE__ cap)
    __attribute__((weak));
int  kal_secret_remove(okos_secret_store s, const char* service, __UINTPTR_TYPE__ service_len, const char* account,
                       __UINTPTR_TYPE__ account_len) __attribute__((weak));
}

module mcpplibs.os.keyring;

import std;

namespace mcpplibs::os::keyring::detail {

namespace {
constexpr int kNotSupported = 7;   // kal_err_not_supported
bool bound() {
    return kal_secret_open != nullptr && kal_secret_close != nullptr && kal_secret_put != nullptr &&
           kal_secret_get != nullptr && kal_secret_remove != nullptr;
}
}  // namespace

int open(std::uintptr_t& store) {
    if (!bound()) return kNotSupported;
    okos_secret_store s{};
    const int rc = kal_secret_open(&s);
    if (rc == 0) store = s.h;
    return rc;
}

void close(std::uintptr_t store) {
    if (bound()) kal_secret_close(okos_secret_store{ store });
}

int put(std::uintptr_t store, const key& k, const void* secret, std::size_t len) {
    if (!bound()) return kNotSupported;
    return kal_secret_put(okos_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                          k.account.size(), secret, len);
}

std::intptr_t get(std::uintptr_t store, const key& k, void* out, std::size_t cap) {
    if (!bound()) return -kNotSupported;
    return kal_secret_get(okos_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                          k.account.size(), out, cap);
}

int remove(std::uintptr_t store, const key& k) {
    if (!bound()) return kNotSupported;
    return kal_secret_remove(okos_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                             k.account.size());
}

}  // namespace mcpplibs::os::keyring::detail
