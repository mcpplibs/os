# The system's store of secrets (`mcpplibs.os.keyring`, 0.4.10)

2026-12-06. Source: Sunrisepeak/gitany#26 (a CLI's token kept in the system's
keyring rather than in a file it writes). The interface beneath is openkal's
`openkal.secret` (openkal 0.26.2, mcpplibs/openkal#71); the decisions about
the store itself --- what "no store" and "a person is needed" mean, the two-part
name, the 1024 bytes kept everywhere, nobody waited for --- are its clause 11,
entry 67, and are not repeated here.

## What this module adds to openkal's five calls

| | openkal.secret | `os::keyring` |
| --- | --- | --- |
| the store | a handle, opened and closed | opened and closed inside each operation: nothing is kept between two, since a session's store may be locked or gone by the next |
| the name of the store | none (an environment's name does not cross openkal) | `store`: Keychain, Credential Manager, Secret Service, from the system the program runs upon (`host()`: when it is built, or for an ok image when it is loaded) |
| reading | the counting shape: a length and min(cap, length) bytes | `get` asks with 1024 bytes, then at the length; a `secret` that is moved and never copied, and overwritten when destroyed |
| no interface | a link error, or a zero weak import | `available()` answers `not_supported` |

## Three arrangements

| Target | Source | How the names are reached |
| --- | --- | --- |
| Linux, macOS, Windows (native and hosted) | `src/kal/keyring.cpp` | by name, as references the link must answer: a weak reference would leave the implementation's object in its archive and the name zero. The floors rise to the first releases with the interface: openkal-linux 0.27.4, openkal-macos 0.24.3, openkal-windows 0.23.3 |
| an ok image (`<arch>-openkal`) | `src/openkal/keyring.cpp` | weakly (SPEC 12.2): the image's note requires nothing for them, and on a loader that binds no openkal.secret (okrun before 0.7.4, or an implementation without a store) every name is zero and `open` answers `not_supported`. The five declarations are written there rather than imported, because an image is built against the openkal of its platform's version group, which may predate the interface; the global `openkal` range is unchanged |
| Emscripten | `src/emscripten/keyring.cpp` | none: openkal-emscripten has no store |

The calls of each are `keyring::detail` (declared in the interface unit, not
exported), so `src/keyring.cpp` --- the store's name, the buffer, the errors
and their context --- is one source for every target.

## Errors

`available()`, and every operation when the store does not open:
`not_found` (no store this session), `again` (needs a person: locked, no
collection yet), `permission`, `not_supported` (none this program can reach).
An operation adds `invalid` (a name the store does not admit), `no_space`,
`exists` (Windows: one target name already names another pair's secret) and,
for `get` and `remove`, `not_found` (no secret under the name). The context
names the key and the store: `reading the secret of svc/acct in the system's
store of secrets: not found`.

## Tests

`tests/keyring_test.cpp` never writes into a developer's store. Everywhere,
`available()` answers within six seconds and every operation agrees with it.
With `OS_KEYRING_WRITES=1` --- set by CI where the store is the run's own: a
private session bus with a scratch gnome-keyring on Linux (openkal-linux's
`tools/scratch-secret-service.sh`), the runner's keychain and credentials on
macOS and Windows --- the store must be there, and a secret is kept, read back
whole (text, a zero byte and 0xff, empty, 1024 bytes), replaced and removed
under an account no other run names. `OS_EXPECT_KEYRING` pins what
`available()` answers where a run knows it: the image rows run on
openkal-platform 0.24.4's runner, which binds no openkal.secret, and expect
`not_supported` --- the image loads, and is told. The same `keyring_test.oke`
then runs on each of the four hosts through okrun 0.7.4, the runner of
openkal-platform 0.32.3, with `OS_KEYRING_WRITES=1` and `OS_EXPECT_KEYRING=available`:
one image, told there is no store by the old runner and keeping a secret through
the new. The hosted rows build over openkal-platform 0.32.3, the first group
that holds the floors (0.32.2) with a C library whose program on macOS exports
nothing (0.32.3, openkal-musl 0.30.6).

THE HOSTED ROW ON macOS FOUND A DEFECT BENEATH (2026-12-06). Over 0.32.2 the
hosted `keyring_test` ended in openkal-musl's `__okm_get_tp` the moment it asked
for the store: openkal-macos loads Security.framework to ask whether the
keychain is locked, the framework sent a message through CoreAnalytics on a
dispatch worker, and that thread's `operator new` was the program's (the loader
coalesces weak definitions across images by name), so the C library's `malloc`
ran on a thread it never started. Measured under lldb on the runner, then with
`-no_exported_symbols` on the link: the test passes, writes included. The fix is
the C library's link line (mcpplibs/openkal-musl, 0.30.6), so every program of
the hosted arrangement on macOS has it, okrun among them.

Measured before release (Linux, 2026-12-06): the native build against a private
Secret Service; the same `keyring_test.oke` on okrun 0.7.3 (`not_supported`)
and on okrun 0.7.4 over openkal-linux 0.27.4 (the round trip; `not_found`
without a bus).
