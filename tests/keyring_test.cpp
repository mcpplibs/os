// mcpplibs.os.keyring (0.4.10) --- a secret the system keeps for the user.
// Everywhere: `available()' answers at once, a store or why there is none, and
// every operation agrees with it. Where OS_KEYRING_WRITES=1 says the store this
// run sees is the run's own --- a private session bus on Linux, a CI runner's
// keychain or credentials --- a secret is kept, read back whole, replaced and
// removed, under an account no other run names; the store must then be there.
// No test writes into a developer's own store. OS_EXPECT_KEYRING names what
// `available()' must answer where a run knows it (`available', or a condition
// such as `not_supported' for an ok image whose loader binds no openkal.secret).
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
namespace keyring = mcpplibs::os::keyring;
using namespace mcpplibs::mtest;

namespace {

bool writes() { return os::env::get("OS_KEYRING_WRITES").value_or("") == "1"; }

std::string_view condition(os::errc c) {
    switch (c) {
        case os::errc::not_found:     return "not_found";
        case os::errc::again:         return "again";
        case os::errc::permission:    return "permission";
        case os::errc::not_supported: return "not_supported";
        default:                      return "other";
    }
}

std::optional<keyring::store> expected_store() {
    switch (os::host()) {
        case os::platform::macos:   return keyring::store::keychain;
        case os::platform::windows: return keyring::store::credential_manager;
        case os::platform::linux:   return keyring::store::secret_service;
        default:                    return std::nullopt;
    }
}

}  // namespace

UTest keyring_tests{"keyring", [] {
    "the stores are named as their systems name them"_test = [] {
        expect(keyring::name(keyring::store::keychain) == "Keychain");
        expect(keyring::name(keyring::store::credential_manager) == "Credential Manager");
        expect(keyring::name(keyring::store::secret_service) == "Secret Service");
    };

    "available() answers at once: the system's store, or why there is none"_test = [] {
        const auto t0 = std::chrono::steady_clock::now();
        const auto s = keyring::available();
        expect(std::chrono::steady_clock::now() - t0 < std::chrono::seconds(6)) << "nobody is waited for";
        if (s) {
            expect(expected_store() == *s) << "the store is the system's own";
        } else {
            const auto c = s.error().code;
            expect(c == os::errc::not_found || c == os::errc::again || c == os::errc::permission ||
                   c == os::errc::not_supported) << s.error().message();
            if constexpr (os::is_emscripten) expect(c == os::errc::not_supported) << "a wasm module has no store";
        }
        if (const auto want = os::env::get("OS_EXPECT_KEYRING"))
            expect((s ? std::string_view("available") : condition(s.error().code)) == *want)
                << "OS_EXPECT_KEYRING=" << *want << ": " << (s ? "available" : s.error().message());
        if (writes()) expect(s.has_value()) << "OS_KEYRING_WRITES=1 says this run has a store: "
                                            << (s ? "" : s.error().message());
    };

    "without a store every operation says why, and keeps nothing"_test = [] {
        const auto s = keyring::available();
        if (s) return;   // the round trip below
        const keyring::key k{"mcpplibs-os-test", "nobody"};
        const auto c = s.error().code;
        expect(!keyring::put(k, "x") && keyring::put(k, "x").error().code == c);
        expect(!keyring::get(k) && keyring::get(k).error().code == c);
        expect(!keyring::remove(k) && keyring::remove(k).error().code == c);
        expect(!keyring::length(k) && keyring::length(k).error().code == c);
    };

    "a secret is kept, read back whole, replaced and removed"_test = [] {
        if (!writes()) return;   // the store is a developer's own
        const auto tag = os::random::hex(8);
        expect(tag.has_value());
        if (!tag) return;
        const std::string account = "os-test-" + *tag;
        const keyring::key k{"mcpplibs-os-test", account};

        expect(keyring::put(k, "first").has_value()) << "a secret is kept";
        auto got = keyring::get(k);
        expect(got && got->view() == "first") << "and read back";

        const std::string binary("a\0b\n\xff\\\"", 7);
        expect(keyring::put(k, binary).has_value()) << "any bytes are kept";
        got = keyring::get(k);
        expect(got && got->view() == binary) << "a zero byte, a line break and 0xff come back as they went";

        expect(keyring::put(k, "").has_value()) << "an empty secret is kept";
        got = keyring::get(k);
        expect(got && got->empty()) << "and read back empty";

        std::string large(1024, '\0');
        for (std::size_t i = 0; i < large.size(); ++i) large[i] = static_cast<char>(i * 7 + 3);
        expect(keyring::put(k, large).has_value()) << "1024 bytes are kept on every system";
        got = keyring::get(k);
        expect(got && got->view() == large) << "and read back whole";
        const auto n = keyring::length(k);
        expect(n && *n == large.size()) << "its length is read without the secret";

        // A secret moves and is not copied.
        keyring::secret moved = std::move(*got);
        expect(moved.view() == large && got->empty());

        expect(keyring::remove(k).has_value()) << "the secret is removed";
        const auto gone = keyring::get(k);
        expect(!gone && gone.error().code == os::errc::not_found) << "and is not found";
        const auto none = keyring::length(k);
        expect(!none && none.error().code == os::errc::not_found) << "nor is its length";
        const auto again = keyring::remove(k);
        expect(!again && again.error().code == os::errc::not_found) << "a second removal finds nothing";
    };

    "a name the store does not admit is refused before the store is reached"_test = [] {
        if (!keyring::available()) return;
        for (const keyring::key k : {keyring::key{"", "a"}, keyring::key{"mcpplibs-os-test", ""},
                                     keyring::key{"mcpplibs-os-test", "a\nb"}}) {
            const auto p = keyring::put(k, "x");
            expect(!p && p.error().code == os::errc::invalid);
            const auto g = keyring::get(k);
            expect(!g && g.error().code == os::errc::invalid);
            const auto r = keyring::remove(k);
            expect(!r && r.error().code == os::errc::invalid);
        }
    };
}};
