# mcpplibs.os: design notes

How this package is built and why: the details the README points to.

## Layers

| Layer | What it is | Where it is |
|---|---|---|
| openkal | the kernel ABI: minimal composable atoms, one implementation per system | `mcpplibs/openkal`, `openkal-<os>` |
| **mcpplibs.os** | composition and conventions: PATH search, atomic and non-replacing publication, process trees, directory conventions, colour policy, local IPC | this package |
| a program | its domain | — |

The kernel layer is openkal and only openkal. Native code in this package serves only
what is not a kernel question: the machine beneath the system (`machine`), the dynamic
loader (`library`: the C library's on Linux and macOS, kernel32's on Windows), and the
platform modules.

## Declared process units

Version 0.3.0 provides `process::owned_unit` and the observation-only
`process::unit_observer`. Create an owned unit before starting its external
members, retain `reference()` in the supervising invocation, and pass the unit
through `spawn_options::declared_unit`. The existing `process::spawn` performs
the start. The creating program is a member; `terminate()` can end it too.
`own_unit` and `declared_unit` are mutually exclusive.

An observer opens that opaque reference and reports `unit_state::occupied`,
`empty` or `unknown`. Its type exposes neither admission nor termination.
Closing it terminates nothing. Missing native identity, including loss of all
native reference holders on a system that requires them, remains `unknown`.
`process::units_observable()` answers whether a unit can be declared where the
program runs. `unit_observer::open` reports `errc::not_supported` for a unit
this program can never observe --- a reference made in another process space,
or a unit whose identity the system did not keep once its last holder was
lost: that answer does not change by waiting, where `unknown` may (0.4.5,
openkal 0.26).

`owned_unit::retire(continuation)` seals admission before observing the end of
external members. The continuation identifies the surviving supervising
program outside the helper's unit, obtained from `self` or `describe` with
both identifier and birth retained. A dead, reused or
unreachable continuation does not authorize membership migration. The caller
can finish its bookkeeping after successful retirement. Retirement does not
grant control of the continuation's unit. Output recovery requires a positive
`empty` observation; leader termination alone is insufficient.

## The program's C library

A program over this package chooses its C library. It can be the system's own (glibc,
libSystem, the Microsoft C runtime), or one that sits on openkal on the system's own
triple: openkal-musl with openkal-llvm-runtime (mcpp `docs/24`). The package behaves the
same under either.

Native code beside openkal reaches each system through that system's stable interface,
never through the C library, because a C library on openkal presents POSIX and openkal
rather than the system:

| System | How native code reaches it |
|---|---|
| Linux | the kernel's calls, one trap per architecture (`src/linux/kernel.h`) |
| macOS | the kernel's calls (`src/macos/kernel.h`), and the libSystem names no C library defines (`src/macos/darwin.h`) |
| Windows | kernel32 and advapi32, with DWORD as 32 bits and WCHAR as UTF-16 under every C environment (`src/windows/win32.h`) |

The standard output's diversion and the ending for a closed reader act on the process
itself: the kernel's descriptors and dispositions, or on Windows the process's standard
handles. `checks/hosted` runs the tests under openkal-musl and openkal-llvm-runtime on
every system in CI.

## A program's stream that goes nowhere

`process::stdio::null` gives a started program the system's null device at that
position --- `/dev/null` on Linux and macOS, `NUL` on Windows --- through the start
itself (openkal 0.22, `KAL_SPAWN_NULL_IN`, `_OUT`, `_ERR`), so this program holds
no pipe and no thread for it (0.2.8). An implementation before openkal 0.22 is
given a file of the system's own where there is one, or a pipe this program
closes (input) or drains (output), as before.

## The directories a started program receives

`spawn_options::grants` names the directories a started program receives, each
under the name it knows it by, the first being the one it regards as the one it
was started in; each may be read-only, stated unchanging (the implementation may
keep what it read beneath it) and recorded (each name the program reaches,
and whether it was there, is appended to a file) --- openkal 0.23's
`kal_fs_dir_attenuate`, whose rights pass with the handle to every program the
started one starts. `confine` asks the system to hold the program to its
grants as well (Landlock on Linux, the sandbox on macOS), and `preference`
states what it spends resources for (balanced, performance, economy). Each is
refused with `errc::not_supported` where the system cannot give it, never
dropped (0.2.8).

## Modules

| Module | Contents |
|---|---|
| `mcpplibs.os.platform` | `PLATFORM`, `ARCH`, `is_linux` / `is_macos` / `is_windows` / `is_posix` / `is_openkal` / `is_emscripten`, `exe_suffix`, `path_list_separator`; `host()`, a constant expression on a native target; `can_run_on(p)` and `on<P>(f)`, a platform question that holds in a native build and an image alike |
| `mcpplibs.os.error` | `errc` (openkal's closed set of conditions), `error`, `result<T>` |
| `mcpplibs.os.env` | variables (names without case on Windows), `NAME=value` entries as overrides (`assignments`), arguments, the program's own image, lists of directories in the host's separator (`split_list`, `join_list`), PATH search with PATHEXT, the kernel layer's version (`kernel_layer`) |
| `mcpplibs.os.fs` | `write_atomic`, `publish` (no replace), `append`, `sync`, `caps`, `lock`, links, `set_executable`, `copy_file` and `copy_tree`, which keep whether a file may be started and replace by a rename, `remove_tree`, whatever the nodes' writability (0.4.19), `stamp_of` (of a node, or of a link itself), `identity_of`, `owner_of`, `writable`, `locate`, `absolute`, `names_a_place`, `canonical`, a bounded `read`; what a volume does, measured (`measure`, `volume_type`), and the operations that follow it (`place`, `exchange`); names in the host's rules without the file system: `generic`, `native`, `extended`, `is_absolute`, `same`, `within`, `root` and `parent` (0.4.19); which names changed (`watcher`: inotify, kqueue, `ReadDirectoryChangesW`; a look when asked in an image and on Emscripten) |
| `mcpplibs.os.process` | `spawn`, `run` (and with bounds: a hard bound, a grace, a drain, output limits), `exec` (where no image is replaced, its unit holds the terminal's foreground and is passed a request to end, 0.4.15, and this program ends as it ended, 0.4.17), a command line joined as it is for the command interpreter (`one_string`), pipes, both outputs on one pipe, output onto this program's error output, units and `end_unit`, declared units, observation and retirement, bound lifetime, bounded waits and reads, streams handed over at a program's positions (0.4.13); `self`, `describe`, `alive`, `threads` |
| `mcpplibs.os.interrupt` | `requested`, `wait`, `token` (a `std::stop_token`), `end_as_requested`, `end_as_output_closed` |
| `mcpplibs.os.stdio` | the three streams as bytes; a bounded read of input; the output sent to the error stream for a while (`output_to_error`); what a stream is written, kept and taken in parts (`capture`) |
| `mcpplibs.os.text` | the text another program writes, as UTF-8: `decoder` for an `encoding` (`utf8`, or `console`, the convention of Windows console programs), `valid_utf8` |
| `mcpplibs.os.terminal` | `interactive`, `size`, `sequences`, `color`, `raw_mode` (with or without the interrupting keystroke; output passed as written, 0.4.12), `foreground` |
| `mcpplibs.os.dirs` | `home`, `config`, `data`, `state`, `cache`, `runtime`, `temp` |
| `mcpplibs.os.file` | an open file this program holds (`file::open`, with `open_mode`), memory with no name (`file::anonymous`, openkal 0.27's `KAL_OPEN_ANONYMOUS`), its stream as a view (`file::stream`, for `spawn_options::out_stream`), and its first bytes mapped and shared (`mapping::map`; not supported where openkal.map is absent: Emscripten, a loader without it) (0.4.14) |
| `mcpplibs.os.ipc` | a listener and a connection at a name in a directory; `single_instance`; a connection carrying handles beside its bytes (`carrying::handles`, `write(bytes, files)`, `write(bytes, streams)`, `read_with`), for a protocol another program defines that passes descriptors, such as Wayland's (openkal.conn's `KAL_CONN_HANDLES`; not supported on Windows) (0.4.14) |
| `mcpplibs.os.event` | one thread waits for many sources: a `queue` of reads, writes, receives (with the files beside the bytes), accepts and a started program's end, each with the function run on the queue's thread when it completes (`run_for`), `post` from any thread, `cancel`; the environment completes what it can (openkal.event), and a source it does not is read by a thread of its own (`threads()` says how many) (0.4.14) |
| `mcpplibs.os.channel` | a pair of endpoints that carries messages of bytes and handles (channels, streams), whole and in order; an end placed at a started program's input (`spawn_options::input_channel`, `endpoint::from_input`); a channel reached by a name in a directory (`listener::listen` / `accept`, `endpoint::connect`); `available` says why there is none (openkal.conn's message shape with handles; openkal.channel before 0.4.14); this program's standard streams as views to send (`stream::standard`, 0.4.12), and a view of a stream another object holds (`stream::view`, 0.4.14) |
| `mcpplibs.os.net` | TCP at any address: `address` (IPv4, IPv6 with its scope; `parse` and RFC 5952's `to_string`), `endpoint`, `listen` and `connect` giving `ipc`'s listener and connection, `local` and `peer`, `ipv6`; no name resolution, as openkal has no resolver; `loopback_listener` and `connect_loopback` (0.4.19, [design](../.agents/docs/2026-12-21-net-addresses-design.md)) |
| `mcpplibs.os.machine` | the machine's architecture (through Rosetta and WoW64), the memory and processors this program is allowed and the memory available now, one definition natively and in an image (0.4.19, the host contract below), processors (logical, physical, of differing speed), the processor's model |
| `mcpplibs.os.locale` | where the user is, as the system states it: the region of the user's locale (`region`, `region_of`) and the system's time zone (`time_zone`, `zone_of`), read without the network or a started program |
| `mcpplibs.os.random` | bytes from the system's source of unpredictable bytes; `hex` |
| `mcpplibs.os.keyring` | a secret the system keeps for the user (Keychain, Credential Manager, the Secret Service): `available` (the store, or why there is none: no store this session, locked, refused, or none this program can reach), `put`, `get` (a `secret` that is moved, never copied, and overwritten when destroyed), `length` (without the secret), `remove`; nobody is waited for (openkal.secret, 0.4.10) |
| `mcpplibs.os.library` | shared libraries at run time: `open` (a path or a name the system searches for), `loaded` (one the process has, without loading it), `loaded_files` (the files of all of them, 0.4.23), a handle's `symbol` / `function<F>`, `process_symbol` (as the loader resolves one), `suffix` |
| `mcpplibs.os.linux` / `.macos` / `.windows` / `.posix` | platform modules: declared on every target, defined on their own and, where an image can answer, in an image; the system's object models, through which its services that are not functions are reached: `windows::com` (COM and the Windows Runtime) and `macos::objc` (the Objective-C runtime) |

## The host contract (0.4.19)

A program asks the host a closed set of questions, and each has one definition and
one answerer, this package, with the same answer natively and in an image. A
question whose answer the standard library gives differently in an image (a copy's
mode, a node's writability) is answered here; one it answers the same (a name's
status, a directory's entries) is not repeated (R0). The rows written so far:

| Question | Definition | Linux | macOS | Windows |
|---|---|---|---|---|
| `machine::processors()` | the processors this program may run on | the affinity mask, bounded by the control groups' `cpu.max` (v1: CFS) quota, rounded up | `hw.activecpu` | the active processors |
| `machine::memory()` | the most the environment lets this program use | `MemTotal`, or the least limit of its groups: `memory.max` and `memory.high` of the group and each ancestor (v1: the hierarchical limit) | `hw.memsize` | the physical memory |
| `machine::memory_available()` | what it can be given now without displacing another program or its own working set | `MemAvailable`, or a limited group's room where smaller: its limit less the memory it holds (`memory.current`) less its inactive file cache (`memory.stat`) | the memory-pressure level (`kern.memorystatus_level`) of the memory | the available physical memory |
| `fs::copy_file`, `fs::copy_tree` | the bytes, whether the file may be started, a rename onto the name; a node of any kind (`copy_tree`) | one implementation, over openkal | the same | the same |
| `fs::remove_tree` | the tree removed whatever its nodes' writability | the standard library, then each directory made writable by the kernel's `chmod` (an image: `chmod -R u+w`) | the same | read-only attributes cleared by kernel32 (an image: `attrib -R /S /D`) |
| `fs::set_executable` | whether a node may be started | openkal's property | the same | the same |
| `fs::root`, `fs::parent` | the root a name begins with; the name without its last component, a root its own parent | `/` | `/` | a drive with or without its separator, or `//server/share/` |

On Linux the accounting is one pure function of the kernel's files
(`linux::account`), which a native build and an image both call: an image reads the
files as a program on Linux does, so its answer does not depend on the okrun that
loads it. A group's limits are read once per program and its use at each call, and
only where a limit is set. The working set excludes the inactive file cache because
a group's cache is reclaimed only when the group reaches its limit: `memory.max −
memory.current` falls towards nothing as files are read, and a program that sized
its work by it ran one compiler at a time. The CI states each host's own answer
(`OS_EXPECT_PROCESSORS` from `nproc`, `OS_EXPECT_MEMORY`), and the same tests hold a
native build and an image to it, again under an affinity mask.

## Rules

- **R0.** What std does, this package does not repeat.
- **R1.** A portable facility exists once, in `os::<area>`.
- **R2.** A platform module holds only what has no portable meaning. Each of its declarations
  says why.
- **R3.** Compile-time platform constants are first-class. `host()` names the running system:
  - on a native target it equals `PLATFORM` and is a constant expression;
  - in an image (`<arch>-openkal`) it is an ordinary function, and using it in a constant
    expression is a compile error.
- **R4.** A native handle does not appear in a portable type.
- **R5.** A platform module is declared on every target and defined where it can be answered: in
  a native build of its own platform, and in an image where the image can ask the system it runs
  upon (0.4.0). Elsewhere a call outside `if constexpr` is a link error. The same call in a
  discarded branch is not an odr-use, so it links. CI asserts both.
- **R6.** Where openkal is not in its shared form, this package's resources do not cross a
  shared-object boundary.
- **R7.** A name reaches the system as UTF-8 and comes back as UTF-8 on every host, never
  through the process's code page. `path::string()` and `path(std::string)` use the ANSI code
  page on Windows, where a name the code page cannot spell throws and one it can is not UTF-8.
  `os::fs::utf8()`, `generic_utf8()` and `from_utf8()` are the conversions, and the package uses
  nothing else. The tests write, read and rename names in four scripts.

Interface units import `std` and contain no system header and no macro. Implementation units
on openkal import only `openkal.*` and this package's own modules. The Windows and macOS units declare the functions they
call themselves (`src/windows/win32.h`, `src/macos/darwin.h`). Linux's and macOS's kernel
calls are in `src/linux/arch/` and `src/macos/arch/`, which the manifest selects by
architecture.

## A platform question, in a native build and an image

Two questions are asked of the platform, and each has its form:

| Question | Form | Native build | Image |
|---|---|---|---|
| Is this a native build for the platform? | `if constexpr (os::is_windows)` | a constant | `false` |
| Does this build run on the platform now? | `if constexpr (os::can_run_on(P))` with `if (os::host() == P)`, or `os::on<P>([&](auto) { ... })` | a constant; another system's branch is discarded | known when the image is loaded |

The first is right for code that belongs to a native build alone: a console's code page set
for the C library's narrow functions has no meaning in an image, whose streams okrun carries.
The second is right for code that is to take effect wherever the program runs, which is what a
program shipped as an image needs:

```cpp
if constexpr (os::can_run_on(os::platform::windows))
    if (os::host() == os::platform::windows)
        onDevDrive = os::windows::on_dev_drive(cache);

os::on<os::platform::linux>([&](auto) { sandbox = os::linux::translator().value_or(""); });
```

`on<P>` takes the platform as a parameter, so the body is a template and a build that cannot
run on `P` never instantiates it; a lambda without the parameter is refused, because its body
would name another system's module on every build. The platform modules in an image:

| Function | In an image |
|---|---|
| `linux::translator()` | `/proc/self/status`, the tracer's `comm` and the environment, as on Linux |
| `windows::elevated()` | the integrity level `whoami /groups` lists (SID `S-1-16-12288` or `S-1-16-16384`) |
| `windows::on_dev_drive()` | `fsutil devdrv query <volume>`; not known when the tool answers in another language or refuses |
| `posix::effective_user()` | `/proc/self/status` on Linux, `/usr/bin/id -u` on macOS; the largest number when neither answers |
| `fs::owner_of()` (0.4.16) | `stat -L -c %u` on Linux, `stat -L -f %u` on macOS, compared with the effective user; on Windows the owner's SID that PowerShell's `Get-Acl` reads, compared with the user's SID `whoami /user` prints; not known when the program does not answer. openkal defines no owner (its SPEC clause 11 item 6) |
| `fs::writable()` (0.4.16) | `test -w` on Linux and macOS; true on Windows, as in a native build |
| `macos::translated()` | `false`: macOS runs images through an aarch64 okrun only |
| `windows::code_page()`, `console_output_code_page()`, `long_paths_enabled()`, `machine_registry_path()`, `writable_fixed_drive()`, `posix::set_creation_mask()` | not defined: okrun carries an image's streams and names, and the others belong to a native installation |
| `windows::com`, `macos::objc` | not defined: an image loads no library of the system; ask `if constexpr (os::is_windows)` / `os::is_macos` |

The system's programs are started by absolute name (`%SystemRoot%\System32`, `/usr/bin`), with a
bound of ten seconds, and each answer about the process is asked once per process; an answer
about a node is asked at each call. `host()` decides which system's
question applies, which is that system's convention; whether a program can be started is
openkal's capability and is answered by the start itself (openkal SPEC clause 30).

## As an ok image

Built for `<arch>-openkal` (openkal SPEC clause 12), a program over this library
is one image per architecture that `okrun` runs on Linux, macOS and Windows.
`os::PLATFORM` is `platform::openkal` and `os::is_openkal` is true; `os::host()`
is an ordinary function there, answered when the image is loaded, and
`os::conventions()` follows it; `exe_suffix` and `path_list_separator` are not
provided, so code that reads them is a compile error rather than a wrong answer
on another system. `os::env::loader()` names the program that runs the image,
and `os::env::self_command()` is what starts the same program again --- a
loader and an image, or the image alone when it is built for its system. A
name's spelling is the host's as well: `os::fs::absolute()` and
`os::fs::names_a_place()` read `C:\x` and `bin\x` as Windows does when the
image runs there, where the standard library inside an image reads names as
POSIX does. The
image carries its C library and C++ run-time, which with the loader are the
image's platform's (openkal-platform, selected by mcpp 2026.10.27.1 and later
for `<arch>-openkal`; this package declares none of them); the tests are built
as images in CI and run through okrun on four systems, and
`checks/constants` holds the compile-time facts of a native target.

## On Emscripten

Built for `wasm32-emscripten`, a program over this library is a wasm module
that runs under node or in a page, over Emscripten's C library and
openkal-emscripten. `os::PLATFORM` is `platform::emscripten`, `os::ARCH` is
`architecture::wasm32`, and `os::host()` is a constant expression, as on a
native target. Files are the module's own file system (MEMFS, one supplied
directory at `/`); `os::fs::caps()` says what it does: no locks, and no rename
that refuses to replace, so `publish` takes the name exclusively and
`rename(…, false)` is refused rather than tested and then done. A program is
not started and a library is not loaded: openkal-emscripten provides no
`openkal.process`, so a program that starts one, or names itself
(`process::self`), fails at link naming the symbol (`checks/absent`), and
`library::supported()` is false. No request to end is delivered
(`interrupt::available()` is false). The machine is named `wasm32` and its
memory is not known. The tests that do not start programs are built for the
target in CI and run under node (`checks/emscripten`).

## Linux confinement in 0.2.9

The Linux backend is openkal-linux 0.24.1. It requires Landlock ABI 3 before
claiming confinement, which protects read-only grants against raw file
truncation. Older ABIs refuse a confinement request before starting a program.
The backend's ABI probe cache uses atomic accesses during concurrent first
queries. Hosted and image CI select the openkal-platform 0.24.2 group.
The library's own implementation is unchanged.

## The text another program writes (0.4.6)

This package's text is UTF-8, and so is a program's on every system but one
convention: a Windows console program writes its text to a pipe or a file in
the output code page of the console it is attached to, and in the system's ANSI
code page when it is attached to none. Measured with cl.exe and link.exe
(mcpp-community/mcpp#970, windows-2022): under consoles in code pages 437, 1252,
936 and 65001 each wrote in the console's page, and with no console in the
system's. `text::decoder(text::encoding::console)` reads that page when it is
made, in the program that starts the other --- which inherits its console or
the absence of one --- and converts what it reads to UTF-8, a line at a time;
a sequence that is no character of the page becomes a replacement character.
On every other system `console` is UTF-8, and the decoder replaces each
sequence that is not UTF-8 with U+FFFD (`text::valid_utf8`, a maximal subpart
at a time). `windows::console_text_code_page()` and
`windows::utf8_from_code_page()` are the two facts beneath it.

## Running a program on streams handed over (0.4.13)

`spawn_options::in_stream`, `out_stream` and `err_stream` place streams this program holds
at a started program's input, output and error --- the terminal or pipes another program
sent on a channel, to run a command on them --- each whatever `stdio` says at its position;
they stay the caller's. A program waited for in one thread is ended from another
(`terminate`, `kill`) without that call waiting for the end it asks for: `wait` waits in
slices and gives the program up between them.

## Relaying a terminal (0.4.12)

A program that runs a command on a terminal of its own and relays it to the person's
needs two things. `terminal::raw_options::pass_output` asks, beside raw input, that what
it writes reach the display as written --- a line feed not made a carriage return and a
line feed --- and `raw_mode::passes_output()` says whether the environment gave it
(openkal 0.26.4). `channel::stream::standard(which)` is a view of this program's own
standard input, output or error that can be sent on a channel without giving it up, so a
caller hands its terminal to the program that runs the command. `terminal::kept_mode::keep()`
puts the terminal's modes back as they were found, for the program that starts the one that
makes it raw and must leave it as found even where that one was ended first.

## A terminal's foreground, and none (0.4.11)

`spawn_options::foreground` gives the started program's unit the foreground of its
terminal from its first instruction, where this program holds it: a program run in
a unit of its own (`own_unit`, to be ended whole after a deadline) is not stopped the
first time it reads the terminal, and `process::take_foreground()` takes the
foreground back once it has ended --- never from a unit that still has a member.
`spawn_options::no_terminal` starts a program without a controlling terminal, so a
question it would ask a person fails at once instead of waiting where nobody answers;
a terminal among its streams, the foreground beside it and a declared unit that has
members are refused. Both are openkal 0.26.3 (clauses 7.20, 7.21); a system that cannot
do them says `errc::not_supported`.

A program started without `spawn_options::cwd` runs in this program's working directory; where
that directory has been removed (a step's scratch directory, gone), it runs at the root of the
program's file system instead of being refused as not found (0.4.11).

`interrupt::token()` is a `std::stop_token` asked to stop when a request to end this program arrives
(0.4.11): a wait takes it (`std::condition_variable_any`, `std::stop_callback`) and wakes at once,
without polling the stop word. Taking it takes the stop word over, as `interrupt::requested()` does.

A command script (`.bat`, `.cmd`) started on Windows runs through the system's own cmd.exe, and an
argument cmd would read as its own syntax (`%^&|<>"`, a line break) is refused as `errc::invalid`
rather than escaped (0.4.11); `process::script` states the rule and the line on every host.

## The system's object models (0.4.4)

Some of a system's services are not functions but objects: the shell's dialogs, notifications,
the Windows Runtime's classes, AppKit and the frameworks above Foundation. `windows::com` and
`macos::objc` are how they are reached, and nothing more: a program states the interfaces it
calls (a method by its slot in COM, a message by its selector and its types in Objective-C), as
it would from the system's headers, which this package does not include. What a service *is*
belongs to the library above (a notification's contract, a file dialog's).

| `windows::com` | `macos::objc` |
|---|---|
| `apartment::enter` (CoInitializeEx), `object` (one reference: AddRef and Release paired), `object::call(slot, args...)`, `query` (QueryInterface), `create` (CoCreateInstance) | `id` (one reference: objc_retain and objc_release paired), `send<R>(receiver, selector, args...)` (objc_msgSend typed as the method is), `autorelease_pool`, `class_named`, `selector` |
| `hstring` (UTF-8 there and back, R7), `activate` (RoActivateInstance), `factory` (RoGetActivationFactory) | `string` and `utf8` (NSString, R7), `load_framework` |
| `delegate(interface, invoked)`: an object the system calls back (`Invoke(sender, args)`, the shape of every Windows Runtime event handler), agile | `define_class` (a delegate's methods), `block(function)`: a block the runtime holds, released with its last reference |
| `id("…")`: an interface's identity at compile time; `checked(HRESULT)`: E_NOINTERFACE is `not_supported`, a class not registered `not_found` | `available()`: `not_supported` in a program that loads no library |

The libraries are loaded when first used (ole32 and combase; libobjc and libSystem's blocks,
through `os::library`), so a program links nothing for them and a toolchain without the
system's import libraries builds them unchanged.
