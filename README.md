# mcpplibs.os

A C++ operating-system library over [openkal](https://github.com/openkal-org/openkal): processes,
files, the environment, terminals, conventional directories and local IPC, with compile-time
platform constants and a few platform modules. The kernel layer is openkal and only openkal; this
package composes it and keeps the conventions (PATH search, atomic publication, process trees,
directory conventions, colour policy).

```toml
[dependencies]
mcpplibs.os = "0.4.21"
```

```cpp
import std;
import mcpplibs.os;
namespace os = mcpplibs::os;

int main() {
    auto r = os::process::run({ .program = "git", .args = { "--version" } });
    if (r) std::print("{}", r->out);
    if constexpr (os::is_windows) { /* compiled only for Windows */ }
}
```

## Modules

| Module | What it holds |
|---|---|
| `platform` | `PLATFORM`, `ARCH`, `is_linux` ... `is_openkal`, `host()`, `can_run_on`, `on<P>` |
| `error` | `errc` (openkal's closed set), `error`, `result<T>` |
| `env` | variables, arguments, the program's image, lists of directories, PATH search |
| `fs` | atomic and non-replacing writes, locks, links, stamps, owners, what a volume does, names in the host's rules, a `watcher` |
| `process` | `spawn`, `run` with bounds, `exec`, pipes, units, declared units, bounded waits and reads, streams handed over, limits on memory and processor time |
| `interrupt` | a request to end, as a value and a `std::stop_token` |
| `stdio` | the three streams as bytes, output to the error stream for a while, `capture`, `end` |
| `text` | another program's text as UTF-8 |
| `terminal` | `interactive`, `size`, `color`, `raw_mode`, `foreground` |
| `dirs` | `home`, `config`, `data`, `state`, `cache`, `runtime`, `temp` |
| `file` | an open file, memory with no name, a mapping |
| `ipc` | a listener and a connection at a name; `single_instance`; a connection carrying handles |
| `event` | one thread waiting for many sources: reads, writes, receives, accepts and a program's end, each with its function (`run_for`, `post`, `cancel`) |
| `channel` | messages of bytes and handles, whole and in order |
| `net`, `machine`, `locale`, `random` | TCP at an IPv4 or IPv6 address, and the loopback's short forms; the machine; region and time zone; unpredictable bytes |
| `keyring` | a secret the system keeps for the user (Keychain, Credential Manager, the Secret Service) |
| `library` | shared libraries at run time |
| `linux`, `macos`, `windows`, `posix` | platform modules: what has no portable meaning, `windows::com`, `macos::objc` |

Every module is `mcpplibs.os.<name>`; `import mcpplibs.os;` brings them all.

## Rules

- What `std` does, this package does not repeat; a portable facility exists once, in `os::<area>`.
- A platform module holds only what has no portable meaning, and is declared on every target:
  a call outside `if constexpr` links only where it can be answered.
- `host()` is a constant expression on a native target and an ordinary function in an image.
- No native handle appears in a portable type; a name reaches the system and comes back as UTF-8.
- Interface units import `std` and hold no system header and no macro.

## Targets

Linux, macOS and Windows natively (gcc, LLVM, MSVC), an ok image (`<arch>-openkal`), and
Emscripten, where what openkal does not provide there is refused, not imitated.

## Documentation

- [Design notes](docs/design.md): the layers, declared process units, the program's C library,
  the directories a started program receives, the modules in full, the rules, a platform question
  in a native build and an image, ok images and Emscripten, and the notes on each facility.
- [Changelog](CHANGELOG.md).

## License

Apache-2.0.
