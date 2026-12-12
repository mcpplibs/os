// mcpplibs.os.keyring on a system: openkal.secret of the implementation the
// program links (openkal 0.27's, the floors mcpp.toml states). Each name is a reference the
// link must answer: a weak one would leave the implementation's object in its
// archive and the name zero.
module mcpplibs.os.keyring;

import std;
import openkal.types;
import openkal.secret;

namespace mcpplibs::os::keyring::detail {

int open(std::uintptr_t& store) {
    kal_secret_store s{};
    const int rc = kal_secret_open(&s);
    if (rc == kal_ok) store = s.h;
    return rc;
}

void close(std::uintptr_t store) { kal::secret::close(kal_secret_store{ store }); }

int put(std::uintptr_t store, const key& k, const void* secret, std::size_t len) {
    return kal_secret_put(kal_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                          k.account.size(), secret, len);
}

std::intptr_t get(std::uintptr_t store, const key& k, void* out, std::size_t cap) {
    return kal_secret_get(kal_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                          k.account.size(), out, cap);
}

int remove(std::uintptr_t store, const key& k) {
    return kal_secret_remove(kal_secret_store{ store }, k.service.data(), k.service.size(), k.account.data(),
                             k.account.size());
}

}  // namespace mcpplibs::os::keyring::detail
