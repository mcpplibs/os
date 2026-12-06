// mcpplibs.os.keyring --- a secret the system keeps for the user the program
// runs as: the store every program of the user keeps its credentials in, not a
// file of the program's (openkal.secret, openkal 0.26.2).
//
//   using namespace mcpplibs::os;
//   if (auto s = keyring::available(); !s) fallback(s.error());     // why there is none
//   keyring::put({"my-tool", "alice"}, token);
//   auto t = keyring::get({"my-tool", "alice"});                    // t->view()
//   keyring::remove({"my-tool", "alice"});
//
// THE STORE IS THE SYSTEM'S: Keychain on macOS, Credential Manager on Windows,
// the Secret Service of the desktop session on Linux. Encrypted at rest and
// opened with the user's session, apart from the files a program writes; what it
// protects a secret from is another user and a reader of the disk, not another
// program of the same user, which reads it the same way. A secret is named by a
// service and an account, each 1 to 255 bytes of UTF-8 text without a control
// character; its bytes are not interpreted, and at least 1024 of them are kept
// on every system.
//
// NOTHING HERE WAITS FOR A PERSON. Where the store would ask one --- locked, no
// collection to keep a secret in yet, a dialog --- an operation answers
// errc::again and changes nothing; where the system cannot say, it is bounded
// (five seconds). A program that can ask its user does so and tries again; one
// that cannot uses something else.
//
// WHY THERE IS NONE is the error of `available()':
//   errc::not_found      this session keeps no store for the user now (no
//                        session bus, no Secret Service, a logon that keeps
//                        no credentials)
//   errc::again          the store needs a person first (locked)
//   errc::permission     the store refuses this program
//   errc::not_supported  this program reaches no store: built for a target
//                        without one (Emscripten), or an ok image run by a
//                        loader that binds no openkal.secret (one that
//                        predates openkal 0.26.2)
export module mcpplibs.os.keyring;

import std;
export import mcpplibs.os.error;

export namespace mcpplibs::os::keyring {

// The system's store, by what its system calls it.
enum class store { keychain, credential_manager, secret_service };

// "Keychain", "Credential Manager", "Secret Service".
std::string_view name(store s) noexcept;

// The name of a secret.
struct key {
    std::string_view service;
    std::string_view account;
};

// A secret's bytes, held once: moved and never copied, and overwritten when
// it is destroyed.
class secret {
public:
    secret() noexcept = default;
    secret(secret&& other) noexcept
        : bytes_(std::exchange(other.bytes_, nullptr)), size_(std::exchange(other.size_, 0)) {}
    secret& operator=(secret&& other) noexcept;
    secret(const secret&) = delete;
    secret& operator=(const secret&) = delete;
    ~secret();

    [[nodiscard]] std::string_view view() const noexcept { return {bytes_, size_}; }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] bool empty() const noexcept { return size_ == 0; }

    // For the implementation: takes `n' bytes obtained with `new char[n]'.
    secret(char* bytes, std::size_t n) noexcept : bytes_(bytes), size_(n) {}

private:
    char*       bytes_ = nullptr;
    std::size_t size_ = 0;
};

// The store this program can use now, or why there is none (above). Asks
// nobody and changes nothing.
result<store> available();

// Keeps `secret' under `k', replacing what `k' had.
//   errc::no_space  longer than the store keeps
//   errc::exists    a store that names a secret by one string already names
//                   another key's secret by the one `k' makes (Windows)
result<void> put(const key& k, std::string_view secret);

// The secret under `k'; errc::not_found when there is none.
result<secret> get(const key& k);

// The length of the secret under `k', without receiving it: whether a name
// has a secret, for a program that only reports it; errc::not_found when there
// is none.
result<std::size_t> length(const key& k);

// Removes the secret under `k'; errc::not_found when there is none.
result<void> remove(const key& k);

}  // namespace mcpplibs::os::keyring

// THE CALLS OF EACH TARGET (src/kal/keyring.cpp on a system, src/openkal on an
// ok image, src/emscripten where there is no store): openkal.secret's five,
// with its words. `open' answers kal_err_not_supported where the target or the
// loader has no openkal.secret.
namespace mcpplibs::os::keyring::detail {
int open(std::uintptr_t& store);
void close(std::uintptr_t store);
int put(std::uintptr_t store, const key& k, const void* secret, std::size_t len);
std::intptr_t get(std::uintptr_t store, const key& k, void* out, std::size_t cap);
int remove(std::uintptr_t store, const key& k);
}  // namespace mcpplibs::os::keyring::detail
