# Changelog

## 0.4.28

- **On a system that starts images itself the memory is known.** Such a system
  has Linux's conventions and none of the kernel's files, and `memory` and
  `memory_available` answered nothing in an image there; openkal's
  `kal_memory_info` is asked where the files say nothing. In the system of a
  page, mcpp started as many compilers as there are processors and said on every
  build that the memory is not known.

## 0.4.27

- **In an ok image `fs::sync` makes durable what it is asked to.** It answered
  success there and did nothing, for a file and for a directory. `write_atomic`
  flushes what it writes and then renames it, so after a loss of power the file
  could be whole beneath its scratch name while its own name led to the one
  before it, though `sync` of the directory had succeeded: 15 of 15 cuts in a
  machine with an ext4, and none of 15 now. A directory is asked for by
  openkal's `kal_fs_flush_dir` (0.27.6), imported weakly: the image runs on a
  loader that is older, and there a file is made in the directory, removed and
  flushed, which brings the names with it on a volume with one log for all that
  changes (ext4, XFS and btrfs, and not F2FS) and is promised by none. A native program is as it
  was.

## 0.4.26

- **The root of a drive is located.** `fs::locate` took the last separator of a
  name away before it made the name absolute, and `C:/` became `C:`, a name in
  the working directory. No program was started in the root of a drive, and none
  by a program whose own working directory is one: `starting ... in C:/: invalid
  argument`.

## 0.4.25

- **A tree that holds a link to nothing is copied.** `fs::copy_tree` asked what a
  link reaches, to make the right kind of link on Windows, and took "nothing" for
  the failure of the copy: the tree was copied up to that link and the call
  answered `io`. The link is made again as it is. Toolchains hold such links (a
  loader's path on the system they are made for).

## 0.4.24

- **A kept directory's file is pending until its write has completed.**
  `fs::kept::pending` counted a file as held from the moment its write began, so
  a page closed on `pending() == 0` could lose it: a page's store
  (origin-private file system) completes a write later, seconds later on a busy
  machine. It counts until the store has it now.
- **A write that failed is made again.** A file whose write the store refused
  (its quota, a store that went away) was held as written until its next change.
  It stays pending, and the next look writes it.

## 0.4.23

- **The files of the libraries a program has loaded** (`library::loaded_files`).
  A program that must know which C library or which graphics driver it runs with
  read `/proc/self/maps`, which only Linux has and which names every mapped file.
  The loader is asked instead: `dl_iterate_phdr` on Linux, dyld's list on macOS,
  the process's modules on Windows. Each file is absolute with its links
  resolved, in the loader's order, the program's own file left out; empty where
  a program loads no library (a static program, an ok image, Emscripten).

## 0.4.22

- **What the library keeps for a program is kept until the process has ended.**
  The table of supplied directories, the measured volumes, the kept directories
  and the source of a request to end were destroyed with the program's statics.
  A thread that still ran then read freed memory as it named a file, a channel's
  listener that closed among them. None of the four is destroyed now.

## 0.4.21

- **A started program off the network, and a unit's processor time** (openkal
  0.27.2, clause 7.25).
  - `spawn_options::no_network`: the program, and every program it starts, opens
    no network endpoint --- no IPv4 or IPv6 socket, the loopback's included; a
    named connection (`channel`), a pipe and a file stay. Held by the system from
    the program's first instruction: a filter of its calls on Linux
    (openkal-linux 0.28.6), the sandbox on macOS (openkal-macos 0.25.2). Windows
    does not claim it, and a start that asks is refused with
    `errc::not_supported`; `can_hold_off_network()` says so beforehand.
  - `unit_usage::processor`: the processor time of every program a unit has
    held, those that ended included, where the system tells it (`unit_time()`:
    Linux, macOS, Windows).
  - `limits::processor` now covers the whole unit where the program runs in one
    and the system tells a unit's time: the programs it starts are counted, and
    the unit is ended past the limit. Elsewhere it is the program's own time, as
    in 0.4.20. Still supervised here every 20 ms (`wait` reports
    `limit_kind::processor` either way).
  - The manifest asks for the implementations that provide it (openkal-linux
    0.28.6, openkal-macos 0.25.2, openkal-windows 0.24.3). openkal itself stays
    at 0.27.1 or later: an image's platform group may still name 0.27.1, so the
    new positions are used by value and claimed by no implementation there.
- **A directory kept across runs** (`fs::keep`). Where a program's files are in
  memory --- a page: Emscripten's file system --- what it writes in a kept
  directory is written behind to a store that outlives it, and put back when
  the directory is kept again on the next load. The store is a page's
  origin-private file system (OPFS), or a host directory under node; each
  changed file is written whole, each removal removed, one commit per
  generation (`written()`, `on_written`), at once with `flush()`; what was not
  yet written when the page ended is all that is lost. A system's own volume
  keeps files already: there it is loaded at once and nothing is pending. A page
  whose OPFS cannot be written from its own thread (Safari) is told
  `not_supported`. (.agents/docs/2026-12-21-kept-directories-design.md)

## 0.4.20

- **What a started program may use: memory and processor time.**
  `spawn_options::limit` (`process::limits`) holds a program to a memory ceiling
  and a processor time; `exit_status::limit` says which ended it.
  - Memory is a unit's: the ceiling is placed on the program's unit through
    openkal's unit limit (0.20, clause 11 entry 43). When the unit passes it,
    the whole unit is ended, and `wait` reports `limit_kind::memory`. A ceiling
    without a unit (`own_unit` or `declared_unit`) is refused with
    `errc::invalid`, never started unbounded.
  - Processor time is the program's own, supervised here: one thread reads
    each limited program's time every 20 ms and ends it (its unit, where it has
    one) once past the limit.
  - `owned_unit::limit_memory` and `owned_unit::usage` (its members and their
    memory) act on a declared unit.
  - `how_limited(kind)` says how this system holds each limit (`held`,
    `supervised` or `none`), and a start that asks for one it cannot hold is
    refused.
  - Linux and macOS supervise the memory ceiling (openkal), Windows holds it (a
    job object's), and all three supervise processor time. An image and the Web
    hold neither.
  - A program's network reach is not limited yet: that needs an openkal start
    flag, and comes with one (.agents/docs/2026-12-21-process-limits-design.md;
    done in 0.4.21).

## 0.4.19

- **The resources a program is allowed, one definition in both forms.** On Linux
  `machine::processors()` counts the processors this program may run on (its
  affinity mask) bounded by its control groups' CPU quota, rounded up;
  `machine::memory()` is the machine's memory or a smaller limit of its groups
  (`memory.max`, `memory.high`, over every ancestor its mount shows; cgroup v1's
  limits); `machine::memory_available()` is the kernel's estimate, or less where a
  limited group's room is smaller: its limit less its working set, the memory it
  holds less its inactive file cache. The accounting is `linux::account`, a pure
  function of the kernel's files, and `linux::allowed`; a native build and an ok
  image on Linux both make it. Before, the native build counted every processor
  online and no group's limit, and an image answered the memory "not known",
  which mcpp took for none: its image ran one compiler at a time (33 translation
  units in 48 s, against 6.7 s natively on 16 processors). openkal-linux's
  `kal_memory_info` counts a group's file cache as used, so its answer falls
  towards nothing as files are read; it is not asked on Linux. On macOS the
  memory available is the memory-pressure level of the memory
  (`kern.memorystatus_level`), as an image is told it there.
- **A copy that keeps whether the file may be started.** `fs::copy_file(from, to,
  replace = true)`, in the shape of `rename`, writes the bytes beside `to` under a
  scratch name taken exclusively, marks it executable where the source is and the
  volume records it, and renames it onto `to`: a reader meets the old file or the
  whole new one, and an entry there is replaced as a name (a hard link's other
  names keep their content; a link is replaced, not the node it reaches). Without
  replacing it publishes by `place`. Nothing is made durable: a copy synchronised
  file by file took 22 times as long. `fs::copy_tree` copies a node of any kind
  so, as the standard library's `copy` does: a directory's entries, a file, and
  a link made again or followed. The standard library's copy carries a
  POSIX mode, which an ok image does not keep: there the copy of a program could
  not be started, and a copy over an existing file failed, since it changes the
  mode of the file it opened (`fchmod`, which the image's C library refuses).
  mcpp's packages lost the loader's execute bit so, and failed on Windows over a
  previous package (mcpp#1113).
- **A tree removed whatever its nodes' writability.** `fs::remove_tree` removes
  the tree, and where the standard library's removal stops at a node the system
  will not remove (an entry of a directory without its owner's write; a read-only
  file on Windows) makes every node writable and removes it again: natively
  through the system's own calls (the kernel's `chmod`, kernel32's attributes),
  which a C library on openkal does not make, in an image through the system's
  own `chmod` or `attrib`, since openkal has no setter for writability. Measured
  on Linux, the standard library's removal of a tree with a read-only directory
  fails natively and in an image.
- **A name's root and parent in the host's rules.** `fs::root` and `fs::parent`
  answer as `generic` reads a name: on Windows a drive with or without its
  separator and a share are roots, and a name's parents end at its root. The
  standard library's `root_path` and `parent_path` answer by the rules it was
  built for, which in an ok image are POSIX's on every system: there `C:/a` has
  no root and its parents end at `C:`, and mcpp, asking whether one directory
  lay within another, asked about a name without its drive (mcpp#1115).
- **TCP at any address.** `net` reached the loopback alone. `net::listen(endpoint)`
  and `net::connect(endpoint)` take any IPv4 or IPv6 address and port, and give
  `ipc`'s listener and connection, so reads, writes, bounded accepts and `event`'s
  queue work on them unchanged; `net::local` and `net::peer` say where each end
  is. `net::address` reads what an address is written as (RFC 4291's forms, a
  decimal scope, no leading zero in an IPv4 part) and writes RFC 5952's form;
  `net::endpoint` adds the port (`[2001:db8::1]:443`). `ipc::listener::adopt`
  takes a listener openkal made elsewhere. Names are not resolved, as openkal has
  no resolver, and a connect is bounded only by the system. Tested on every
  target with two programs off the loopback, at an address each CI runner finds
  for itself ([design](.agents/docs/2026-12-21-net-addresses-design.md)).

## 0.4.17

- **`exec` where no image is replaced ends as the program ended.** In an ok image
  (and on Windows) the program runs bound to this one, and this one ended with
  the program's bare status: a program a signal ended gave its number, so a
  shell read an interrupt as 2 and a termination as 15, both ordinary failures.
  A request to end this one that it passed on now ends it as the request ends a
  program (130 or 143 to a shell, an end by request to a waiting starter), and a
  program a signal ended otherwise reads 128 + n. A Windows program's status is
  its code, as before. Measured through xlings' image, whose shims now become
  their programs (xim-pkgindex#2172).

## 0.4.16

- **Who owns a node, in an ok image.** `fs::owner_of` answered "not known" in an
  image for every node, since openkal defines no owner (its SPEC clause 11 item 6
  leaves ownership to the environment), and a program that decides by the owner
  whether to run from a directory refused every one: mcpp's image never reused a
  machine's xlings home ("its owner cannot be read"). The image now asks the
  system's own program, as it asks for the effective user: `stat` on Linux and
  macOS, PowerShell's `Get-Acl` and `whoami` on Windows. `fs::writable` asks
  `test -w` on Linux and macOS. A program that does not answer leaves the owner
  not known, as before.

## 0.4.15

- **`exec` where no image is replaced keeps what a replaced image keeps.** An ok
  image, and Windows, start the program in a unit bound to this one and end as it
  ended. The unit now holds the terminal's foreground where this program holds it,
  so the program reads the terminal without being stopped and the terminal's
  interrupt reaches it; and a request to end this program (Ctrl-C to its group, a
  termination of it alone) is passed on to the program. Before, on macOS, whose
  kernel binds no lifetime (`KAL_SPAWN_BOUND_LIFETIME` is refused there), the
  program outlived both (measured with mcpp's ok image on macos-15). An end this
  program cannot observe, a kill, is passed on only where the system binds the
  lifetime.

## 0.4.14

- **openkal 0.27, the converged surface, on every target.** The public API is
  unchanged; what is beneath it moves to the general operations: a release is
  `kal_close`, a pipe is `kal_process_pipe` with its ends released as owned
  streams, an interface's properties are `kal_props`, and `channel`, `ipc` and
  `net` are `openkal.conn` in its message, local-stream and address shapes. A
  stream received on a channel arrives as an owned stream (`KAL_KIND_STREAM_OWNED`)
  and is taken as one. An ok image still imports the optional `openkal.conn` and
  `openkal.secret` weakly; the terminal's foreground is `openkal.process`'s and is
  no longer weak. The implementations are the first of each written against
  openkal 0.27: openkal-linux 0.28, openkal-macos 0.25, openkal-windows 0.24 and
  openkal-emscripten 0.16.
- **A file, memory with no name, and a connection that carries handles** --- what a
  program needs to speak another program's protocol itself (Wayland's shared-memory
  buffers and keymaps), through openkal alone:
  - `mcpplibs.os.file`: `file::open` (with `open_mode`: read, write, create, truncate,
    append), `file::anonymous(size)` (openkal 0.27's `KAL_OPEN_ANONYMOUS`), `read`,
    `write`, `size`, and `file::stream()`, a view a started program's output can be
    given (`spawn_options::out_stream`); `mapping::map(file, size)`, the file's first
    bytes shared with every program that maps it (openkal.map: bound on a system,
    weakly in an image, not supported on Emscripten).
  - `ipc::carrying::handles`: a listener and a connection of openkal.conn's
    `KAL_CONN_HANDLES` shape; `write(bytes, files)` sends files beside the first byte,
    `write(bytes, streams)` a pipe's end for the other program to write into or read
    from (a protocol's data transfer), and `read_with` returns the bytes and the files
    that came beside them (a stream arrives as a file, clause 7.22). Not supported
    where the environment has no such convention (Windows).
  - `channel::stream::view`, a stream another object holds, closed by that object.
  No native value is handed out: a program that gives a C library a descriptor makes
  it in that library's binding.
- **One thread waits for many sources** (`mcpplibs.os.event`, openkal 0.27.1's
  `openkal.event`): a `queue` takes a read into a buffer the caller gives, a write, a
  receive with the files beside it, an accept, and the wait for a started program's
  end, each with the function to run when it is done; `run_for` runs those functions as
  the operations complete, and `post` hands a function to the queue's thread from any
  other. The environment completes what it can (epoll, kqueue, a completion port); a
  source it does not --- an implementation without the interface, a console, a
  message-shaped connection on Windows --- is read by a thread of its own, and the
  function still runs on the queue's thread. A buffer is the queue's until its function
  runs; `cancel`, or releasing the source, completes the operation with
  `errc::closed`. `ipc::connection` and `ipc::listener` state their word and what they
  carry (`link`, `carries_handles`), `connection::adopt` takes what it carries, and
  `process` states its word (`link`) and gives its output and error as views (`output_view`, `error_view`), for the queue. openkal-linux 0.28.1,
  openkal-macos 0.25.1 and openkal-windows 0.24.1 provide the interface; an ok image
  imports it weakly.
- **A program ends its standard output** (`stdio::end`): what reads it sees the end, and what is
  written after goes to the null device rather than to a descriptor a later open would reuse --
  how a program speaking a protocol on its standard streams ends the conversation. Not supported
  in an ok image.

## 0.4.13

- **A program started on streams handed over (`spawn_options::in_stream`,
  `out_stream`, `err_stream`).** Streams this program holds --- the terminal or
  pipes another program sent on a channel, an end of a `pipe()` --- placed at
  the started program's input, output and error, each whatever `stdio` says at
  its position; they stay the caller's. An input stream beside `input_channel`
  is refused, as is a stream that is not held.
- **A program ended while another thread waits for it.** `process::wait` held
  the process while it waited, so `terminate` and `kill` from another thread
  waited for the very end they asked for. It now waits in slices and gives the
  program up between them; where the system cannot wait with a bound, it waits
  once as before.

## 0.4.12

- **This program's standard streams, to hand to another
  (`channel::stream::standard(which)`).** A view of standard input, output or
  error (0, 1, 2) that can be sent on a channel and is not closed when the view
  goes: a program that hands its terminal to another --- a session's caller, a
  broker's --- sends its own three streams and keeps them.
- **What is written reaches the display as written
  (`terminal::raw_options::pass_output`).** Raw mode asks as well, on the stream
  this program writes, that a line feed not be made a carriage return and a line
  feed, for a program that relays another terminal's output;
  `raw_mode::passes_output()` says whether the environment gave it. openkal
  0.26.4's `KAL_TERM_PASS_OUTPUT`, written as its value so the package keeps its
  openkal range: an implementation that predates it reads it back as clear.
- **The terminal's modes kept (`terminal::kept_mode::keep()`).** The modes as
  they are now, put back when the object goes whatever changed them meanwhile:
  a program that starts another which makes the terminal raw leaves it as it
  found it even where the other was ended before it could put it back.

## 0.4.11

- **A channel that carries handles (`channel`).** `channel::endpoint::pair()`
  makes two ends of a channel; `send` a message of bytes with channels and
  streams, `receive` the next one whole, in the order sent, and `errc::closed`
  once the other end has gone. A handle sent stays the sender's; the receiver
  gets one of its own. `channel::stream` is a stream this program holds (a
  `pipe()`, or one received). `process::spawn_options::input_channel` places an
  end at a started program's input, which takes it with
  `endpoint::from_input()`; every further handle reaches it as a message. A
  program reaches one it did not start at a name in a directory both hold:
  `channel::listener::listen(dir, name)` and `accept()`, and
  `endpoint::connect(dir, name)`, which may send before it is accepted. Over
  openkal.channel (openkal 0.26.3): a native build names the implementation's
  calls, so its floors rise to openkal-linux 0.27.5, openkal-macos 0.24.4 and
  openkal-windows 0.23.5; an ok image imports them weakly and is told
  `not_supported` by a loader without them; Emscripten has none.
- **A terminal's foreground, and a program without a controlling terminal.**
  `spawn_options::foreground` gives a program run in a unit of its own the
  terminal's foreground from its first instruction, and `take_foreground()`
  takes it back once the program has ended; `spawn_options::no_terminal` starts
  a program whose question to a person fails at once (openkal 0.26.3, clauses
  7.20 and 7.21; an ok image imports the act weakly).
- **The foreground of the terminal a stream is (`terminal::foreground(stream)`).**
  A program that writes a sequence or changes a mode asks of the stream it would
  use: false where it is not a terminal, true where the terminal cannot stop it
  (not its controlling terminal, or a system without process groups).
- **A stop token (`interrupt::token()`).** A `std::stop_token` requested when
  the program is asked to end, woken by the request itself.
- **Windows' command scripts (`process::script`).** A `.bat` or `.cmd` file is
  started through the system's cmd.exe with its arguments held to cmd's rule:
  an argument cmd would read as syntax is `errc::invalid` and nothing runs.
- **A program started from a removed directory** runs at the root of the file
  system instead of failing as not found.

## 0.4.10

- **A secret the system keeps for the user (`keyring`).** `keyring::available()`
  is the store the system keeps the user's credentials in --- Keychain,
  Credential Manager, the Secret Service of the session --- or why there is
  none: `not_found` (no store this session: no session bus, no Secret Service,
  a logon that keeps no credentials), `again` (it needs a person first: locked),
  `permission`, `not_supported` (no store this program can reach: Emscripten, or
  an ok image whose loader binds no openkal.secret). `put`, `get` and `remove`
  name a secret by a service and an account (`length` says whether one has a
  secret without reading it); its bytes are not interpreted, and
  1024 of them are kept everywhere. Nothing waits for a person: where the store
  would ask one, the answer is `again` and nothing changes. `get` returns a
  `secret` that is moved and never copied, and is overwritten when destroyed.
  Over openkal.secret (openkal 0.26.2): a native build names the
  implementation's calls, so its floors rise to openkal-linux 0.27.4,
  openkal-macos 0.24.3 and openkal-windows 0.23.3; an ok image imports them
  weakly and runs on a loader without them.

## 0.4.9

- **Where the user is (`locale`).** `locale::region()` is the region of the
  user's locale, ISO 3166-1 alpha-2 in capitals: the first of `LC_ALL`,
  `LC_MESSAGES` and `LANG` that names one, and on Windows the user's geographic
  location before them. `locale::time_zone()` is the system's time zone as the
  system names it: an IANA name from `TZ`, else from the zoneinfo file
  `/etc/localtime` links to, else `/etc/timezone`; the zone's key on Windows.
  Both are read without the network and without starting a program; an image
  and a wasm module read what they can of the same. `region_of` and `zone_of`
  read a locale's name and a TZ value or zoneinfo path. A program that chooses
  a default by them states the choice and keeps an override: neither names
  where the machine is, only what its user set (mcpp's download mirror).

## 0.4.8

- **A link's own stamp (`fs::stamp_of(node, false)`).** With `resolve` false
  the stamp is the link's own size and modification time, read without
  following it (openkal's `KAL_FS_NO_RESOLVE`), and a dangling link has one. A
  program that keeps links as records reads them so: a store's roots, whose
  time is when their owner last used the payload they name (xlings'
  store-roots specification). The default is unchanged.

## 0.4.7

- **The processor's model (`machine::processor_model`).** The model as the
  system names it: `model name` of `/proc/cpuinfo` on Linux, where a kernel
  that names no model (most aarch64 and riscv64 processors) gives the
  implementer and part, `0x41:0xd0c`; `machdep.cpu.brand_string` on macOS; the
  registry's `ProcessorNameString` on Windows. An image and a wasm module are
  told nothing. Machines of one architecture and one count of processors
  differ in speed by up to 1.6 times on one class of hosted runner, and a
  measurement compared across them is compared by this name.
- **A capture is taken in parts and is not made durable
  (`stdio::capture::take`).** `take` gives what was written since `begin` or
  the last `take`, and the stream stays diverted, so a test framework keeps one
  capture for a program and takes each case's part from it. A capture no
  longer flushes openkal's stream when it begins and ends: openkal buffers
  nothing, and its flush of a file is the kernel's synchronisation (`fsync`),
  which made a program of 510 cases take one second instead of three
  hundredths under a runner that keeps each case's output.

## 0.4.6

- **The text another program writes, as UTF-8 (`mcpplibs.os.text`).** A
  `decoder` for an `encoding`: `utf8`, or `console`, in which a Windows console
  program writes its text to a pipe or a file --- the output code page of the
  console it is attached to, else the system's ANSI code page, as measured with
  cl.exe and link.exe (mcpp-community/mcpp#970). The page is read when the
  decoder is made, in the program that starts the other; a sequence that is no
  character of the page becomes a replacement character. Elsewhere `console`
  is UTF-8, and `valid_utf8` replaces each sequence that is not UTF-8 with
  U+FFFD, a maximal subpart at a time.
- **`windows::console_text_code_page` and `windows::utf8_from_code_page`.** The
  page of the console this program is attached to, whatever its own streams
  are, or the system's ANSI code page from the registry, which `GetACP` answers
  only to a program that declares no code page of its own; and text of a code
  page as UTF-8.

## 0.4.5

- **A start refused for its size says so.** Where the system refuses a start
  for the size of what it was given, `process::spawn` reports `errc::no_space`,
  and the error's context states the number and the bytes of the arguments and
  of the variables (openkal 0.26, clause 7.6). An implementation of the 0.26
  family keeps no bound of its own, so two thousand arguments or variables
  reach a started program wherever the system admits them; under the 0.25
  family a start of more than 512 of either was reported as out of memory.
- **Whether a unit can be declared is a property (`process::units_observable`).**
  False where the system gives a program nothing to make a reference from;
  `owned_unit::create` is then `errc::not_supported`, and a caller learns it
  before it starts anything. `unit_observer::open` reports
  `errc::not_supported` for a unit the program can never observe --- a
  reference made in another process space, or a unit whose identity the system
  did not keep once its last holder was lost --- an answer that does not change
  by waiting, where `unit_state::unknown` and any other error may pass (openkal
  0.26, clause 7.18).
- **The kernel layer's version (`env::kernel_layer`).** The version of openkal's
  specification the implementation beneath the program answers for, as
  `layer_version{major, minor, patch}`: what a report states beside the system.
- **openkal 0.26 and the implementations of its family are admitted.** openkal
  `>=0.24.0, <0.27.0`, openkal-linux `>=0.25.0, <0.28.0`, openkal-macos
  `>=0.22.0, <0.25.0`, openkal-windows `>=0.20.0, <0.24.0` (0.22 and 0.23),
  openkal-emscripten `>=0.13.0, <0.16.0`. A graph that holds an earlier family
  builds as before.

## 0.4.4

- **The system's object models: `windows::com` and `macos::objc`.** A system's
  services that are objects rather than functions --- toast notifications, the
  shell's dialogs, the Windows Runtime's classes; Foundation, AppKit,
  UserNotifications --- are reached through them. On Windows: an apartment, one
  reference to an object (`object`, AddRef and Release paired), a method called
  by its slot, `query`, `create`, `hstring` (UTF-8 there and back), `activate`,
  `factory`, and `delegate`, an object of the program's own that the system
  calls back (IUnknown, IAgileObject and an interface whose method is
  `Invoke(sender, args)`); an HRESULT becomes an `errc`. On macOS: `id` (one
  reference), `send<R>` (objc_msgSend typed as the method), an autorelease pool,
  classes and selectors by name, frameworks loaded by name, NSString from and to
  UTF-8, a class defined at run time (a delegate), and `block`, a block the
  runtime holds and releases. Both are platform modules (R2, R5): declared on
  every target, defined on their own platform, not defined in an image, which
  loads no library of the system. The libraries are found when first used
  (ole32, combase; libobjc, libSystem's blocks through `os::library`), so
  nothing is added to a program's link. The tests make a Windows Runtime
  `Uri`, call its methods, refuse an interface it lacks and are called back by
  a delegate; on macOS they send NSProcessInfo a message, define a class that
  receives messages and enumerate an NSArray with a block, each released after;
  strings in four scripts go through the system and back on both. The R5 check
  covers a member template in a discarded branch.

## 0.4.3

- **openkal 0.25 and the implementations of its family are admitted.** The
  requirements are ranges over both families: openkal `>=0.24.0, <0.26.0`,
  openkal-linux `>=0.25.0, <0.27.0`, openkal-macos `>=0.22.0, <0.24.0`,
  openkal-windows `>=0.20.0, <0.22.0`, openkal-emscripten `>=0.13.0, <0.15.0`.
  A graph that holds the 0.24 family builds as before, and one that holds the
  0.25 family --- the implementations' own tests, which reach this package
  through mtest while the package under test stands for itself --- resolves too.
  Nothing this library calls changed; it states no newer mcpp than before.

## 0.4.2

- **Which names changed (`fs::watcher`).** A watcher holds names --- files and
  directories, which need not exist yet --- and `changed(wait)` answers which
  of them changed since it last answered, each once and as it was added: a
  file's content, kind or node (a file replaced by a rename over it, as editors
  save), a name made or removed, a directory's entries. The system's notice says
  when to look --- inotify on Linux and kqueue on macOS by the kernel's calls,
  `ReadDirectoryChangesW` on Windows --- and each name's stamp, kind and
  identity say what changed, so every system answers alike: a notice of another
  name, or one write a system tells as several notices, tells nothing more. A
  write that leaves the size, and the time within the volume's resolution, as
  they were is not told. An ok image and Emscripten have no notice, and the
  watcher looks when asked (`notified()` false). `native_handle()` is the descriptor an event
  loop waits upon on Linux and macOS (mcpplibs/os#21).
- **The tests are mtest's.** Each test file declares an object of
  `mcpplibs.mtest` (0.5.2, a `[dev-dependencies]` entry) and no `main`; a test
  that starts copies of itself declares what a copy does (`child`), and its
  cases are reported, listed and selected as mtest's. The suites of
  `checks/hosted` and `checks/emscripten` include the same files. Built with
  mcpp 2026.11.9.1, under which the package being built stands for itself in its
  tests' graph: mtest, which uses mcpplibs.os, is built against the os under
  test.

## 0.4.1

- **A standard stream kept (`stdio::capture`).** `capture::begin(stream::error)`
  (or `stream::output`) makes the stream a file until `text()` or destruction puts
  it back, and `text()` gives what was written meanwhile: through openkal, through
  the C library and the C++ streams, and by the programs started meanwhile. A
  test reads what a program prints with it. Each system rearranges its own
  descriptor (the kernel's on Linux and macOS, the C runtime's and the standard
  handle on Windows, the C library's under Emscripten); an image answers
  `not_supported`, as it does for `output_to_error`.
- **What a program used (`process::resources`).** `resources(of::self)` gives
  this program's user and system processor time, its largest resident set and
  the bytes its reads and writes moved; `resources(of::children)` the same of
  the programs it started, waited for and whose handles it closed (which reaps
  them), together, as the kernel accounts them
  (Linux and macOS, by `getrusage`). A field the system does not tell is absent;
  Windows tells a program's own use and not its children's; an image and the Web
  answer `not_supported`. A test runner measures a program by starting it from a
  process of its own and asking for that process's children.

## 0.4.0

- **`is_openkal`, named as its platform is.** A build for the openkal target
  (`<arch>-openkal`, mcpp's `cfg(os = "openkal")`), whose artifact is an ok
  image, is `is_openkal`, as a build for Linux is `is_linux`: each
  `is_<platform>` names the target of the build, and `platform::openkal` is
  this one's. `is_image`, its name since 0.1.0, read as though it named a
  container's or a disk's image, and as though only it were over openkal, which
  every build of this package is. It remains, deprecated, as the same constant.
- **A platform question for a native build and an image alike.** `can_run_on(p)`
  says whether this build can run on `p` (a native build on its own system, an
  image on every system a loader runs upon), and `on<P>(f)` runs `f` when the
  build runs on `P` now. `if constexpr (can_run_on(P))` keeps another system's
  platform module out of a native build, as `if constexpr (is_<platform>)` does;
  `host()` then decides in an image, where `is_<platform>` is false and a branch
  under it never runs. `on<P>` takes the platform as an argument, so its body is
  a template a build that cannot run on `P` never instantiates; a lambda without
  the parameter is refused. `is_<platform>` keeps its meaning: a native build of
  that platform (README, "A platform question").
- **The platform modules in an image (R5 as revised).** A platform module is
  defined where it can be answered: in a native build of its platform, and in an
  image where the image can ask the system it runs upon. `linux::translator()`
  reads /proc as on Linux; `windows::elevated()` reads the integrity level
  `whoami /groups` lists, by SID; `windows::on_dev_drive()` asks `fsutil devdrv
  query`; `posix::effective_user()` reads /proc on Linux and `/usr/bin/id -u` on
  macOS; `macos::translated()` is `false`, since macOS runs images through an
  aarch64 okrun only. The system's programs are started by absolute name with a
  bound of ten seconds, and each answer is asked once. The code pages, long
  names, the registry, the writable drives and the creation mask remain
  undefined in an image: okrun carries an image's streams and names, and the
  others belong to a native installation. Before 0.4.0 an image defined no
  platform module, and a program shipped as an image that guarded them with
  `if constexpr (is_<platform>)` lost them without a word (mcpp-community/mcpp
  design 2026-11-08, S2 and S3).
- **The user and the creation mask are the kernel's.** On Linux and macOS
  `posix::effective_user()` and `posix::set_creation_mask()` make the kernel's
  own calls (src/posix/kernel.h), as the descriptors and the signals already
  did. In the hosted arrangement the C library is openkal-musl, which sits on
  openkal: openkal names no user, so its `geteuid` answers the constant 1000,
  and it has no `umask`. The answer was then 1000 for every user, and a mask
  was set nowhere; it is now the process's under every C library. Measured on
  the CI runners (user 1001) and under `unshare -r` (user 0).

## 0.3.1

- **A name in the long spelling is the name it spells.** `fs::extended` writes
  `\\?\C:\...` and `\\?\UNC\server\share\...` on Windows. `locate` compared that
  spelling as written: the leading `//` matched the supplied directory of shares
  and the remainder kept `?/C:`, whose colon openkal refuses, so `read`, `write`,
  `rename`, `stamp_of`, `identity_of` and every other located operation upon such a
  name failed with `errc::invalid` (mcpp-community/mcpp#889). The long spelling is
  now read as the plain name it denotes, before the name is normalized (a C++
  library with POSIX's rules reads the leading `//` as `/`). `fs::extended` makes a
  name absolute by this library's own reading of a Windows name: over the hosted
  arrangement `std::filesystem::absolute` took `C:\Users\...` for a relative name
  and put the working directory before it. The Windows test writes, reads,
  stamps, identifies and renames a file through both spellings, natively and over
  the hosted arrangement (openkal-platform 0.24.2, whose C++ runtime keeps the
  volume of a normalized name, openkal-llvm-runtime#68).
- **The kernel layer is a compatible range.** openkal `^0.24.0` and its
  implementations `^0.25.0` (Linux), `^0.22.0` (macOS), `^0.20.0` (Windows) and
  `^0.13.0` (Emscripten). A target that selects openkal-platform receives the
  versions of its version group; any other build receives the newest compatible
  releases, recorded in `mcpp.lock`.

## 0.2.7

- **openkal 0.21.** The implementations of openkal 0.21 (openkal-linux 0.22.0,
  openkal-macos 0.19.0, openkal-windows 0.17.0, openkal-emscripten 0.10.0). This
  library's interface is unchanged. An ok image over this release selects
  openkal-platform 0.21.0, whose loader maps an image's instructions from its
  file and whose C library's allocator is mimalloc; `checks/hosted` and the
  image checks take theirs from it, built with mcpp 2026.11.2.1.

## 0.2.6

- **openkal-macos 0.17.1**, whose `kal_task_current` reads the thread's
  identifier from the record the system's library keeps instead of a system
  call per answer. This library's interface is unchanged; an ok image over this
  release selects openkal-platform 0.20.1, which `checks/hosted` and the image
  checks take.

## 0.2.5

- **openkal 0.19.** The implementations of openkal 0.19 (openkal-linux 0.20.0,
  openkal-macos 0.17.0, openkal-windows 0.15.0, openkal-emscripten 0.8.0), which
  state the physical cores and set a context's claim on the processors
  (`kal_task_cores`, `kal_task_set_priority`). This library's own interface is
  unchanged: no program above it needs either yet, and os grows by its
  consumers.
- **An ok image over this release selects openkal-platform 0.20.0** or a later
  group naming openkal 0.19; `checks/hosted` and the image checks take theirs
  from 0.20.0.

## 0.2.4

- **openkal 0.18.** The implementations of openkal 0.18 (openkal-linux 0.19.0,
  openkal-macos 0.16.0, openkal-windows 0.14.0), which provide `openkal.map`;
  `checks/hosted` takes its C library and C++ run-time from openkal-platform
  0.19.0, whose okrun maps the image it runs. Emscripten takes
  openkal-emscripten 0.7.0, written against openkal 0.18.0, which leaves
  `openkal.map` absent.
- **An ok image over this release selects openkal-platform 0.19.0** or a
  later group naming openkal 0.18 (`platform = "openkal-platform@0.19.0"` under
  the `openkal` target, or `--platform`): the openkal rows of mcpp 2026.10.31.2
  pin 0.18.0, whose group names openkal 0.17.1.

## 0.2.3

- **openkal-linux 0.18.3.** Every directory handle is opened with `O_PATH`, so a
  program started by absolute name is found in a directory the process may
  search but not read. In the Android app sandbox (`run-as`, SELinux
  `runas_app`) the root directory could not be opened for reading, and every
  `process::spawn` by absolute path failed as not found (mcpp-community/mcpp#857).

## 0.2.2

- **Emscripten (`wasm32-emscripten`).** The package builds for a wasm module
  over Emscripten's C library and openkal-emscripten 0.6.0, under node or in a
  page. It adds `platform::emscripten`, `architecture::wasm32` and
  `is_emscripten`, and selects `src/targets/emscripten.cppm`,
  `src/arch/wasm32.cppm`, `src/emscripten/` and the C library's part of
  `src/posix/fs.cpp`. No platform module is defined. A program that starts
  another fails at link, naming the openkal symbol (`checks/absent`).
  - `interrupt` reports that no request to end is delivered. Its
    implementation over openkal's stop word moves to `src/kal/interrupt.cpp`,
    which every other target selects.
  - `machine` names `wasm32`, reports the processors Emscripten counts and
    does not know the memory.
  - A volume's kind is the file system Emscripten mounted there (`memfs`,
    `nodefs`, …). Standard output is diverted with the C library's
    descriptors, which openkal-emscripten's streams are.
  - CI builds the tests that do not start programs for the target and runs them
    under node (`checks/emscripten`, debug and release), along with the
    compile-time constants and the R5 checks.
- **`fs::read` reads into the string, not through a 64 KiB array on the
  stack.** That array was all of a wasm module's default stack (65536 bytes)
  and overflowed it.
- **An enquiry asks for the kind it reads absence from.** `stamp_of` and
  `identity_of` asked openkal for the size, the time or the identity, and then
  read the kind. An implementation fills only the fields it is asked for
  (openkal-emscripten does), so the kind stayed zero, which is
  `kal_node_absent`, and an existing file was reported not found.
- **The tests ask the volume before taking a lock or renaming without
  replacing,** and on a volume that does neither they check that the request is
  refused and changes nothing. A test that names its scratch directory after
  the program uses random bytes where no program is named.

## 0.2.1

- **The ok-image targets take their C library, C++ run-time and loader from
  their platform.** `[target.'cfg(os = "openkal")']` no longer declares
  openkal-llvm-runtime or openkal-tools: mcpp 2026.10.27.1 selects
  openkal-platform for `<arch>-openkal` (mcpp SPEC-013). CI finds the runner
  through `mcpp toolchain install --target` and `mcpp self env --target`.

The package builds and its tests pass in every arrangement of the program's C
library on Linux, macOS and Windows: the system's own (glibc, libSystem, the
Microsoft C runtime), and a C library that sits on openkal (openkal-musl with
openkal-llvm-runtime, mcpp docs/24) on the system's own triple. Under the
second, a C library presents POSIX and openkal, not the system: its headers are
not the SDK's, on Windows its data model is LP64 and its `wchar_t` 32 bits, and
its descriptors, signals, `uname`, `sysinfo` and `syscall` are its own.

- **The units beside openkal reach each system through that system's stable
  interface, not through the C library.**
  - **Linux:** the kernel's calls, one trap per architecture
    (`src/linux/kernel.h`, `src/linux/arch/`). These cover the machine's name
    and memory, a volume's kind and an exchange of two entries. In the second
    arrangement the C library had answered `openkal` for the machine, had no
    `sysinfo`, and turned `renameat2(RENAME_EXCHANGE)` into a plain rename that
    replaced the second entry.
  - **macOS:** the kernel's calls for a volume's kind and an exchange
    (`src/macos/kernel.h`, as openkal-macos itself does), and the libSystem
    names no C library defines for sysctl and the host's statistics
    (`src/macos/darwin.h`). These are declared rather than included from the
    SDK. A link whose libSystem is openkal-macos's stub binds them when the
    program is loaded (`-U`).
  - **Windows:** `src/windows/win32.h` declares DWORD as 32 bits and WCHAR as
    UTF-16 (`char16_t`) under every C environment. Names reach the system as
    UTF-8 converted to UTF-16, never through `path::c_str()` (R7). The
    kernel32 names that openkal-windows does not itself call are found when
    first called, so a toolchain without the system's import libraries links
    the package.
- **The process's output and its ending for a closed reader are changed where
  the process keeps them.**
  - On Linux and macOS, the diversion of the standard output (`output_to_error`),
    the reset of SIGPIPE before `exec` and `end_as_output_closed` use the
    kernel's descriptors and dispositions (`src/posix/kernel.h`): what openkal's
    standard output, the C library's and a started program all use.
  - On Windows the diversion moves the Microsoft C runtime's descriptor, as
    before (`src/windows/crt/stdio.cpp`). For a C library on openkal it moves
    that library's descriptor and the process's standard handle, each apart
    (`src/windows/posix/stdio.cpp`). The manifest selects the form by
    `cfg(c-abi = "musl")`.
- **`checks/hosted`** builds the package's tests over openkal-musl and
  openkal-llvm-runtime. CI runs them on Linux, macOS and Windows, beside the
  native rows and the ok images. Locally, the native and hosted suites pass on
  Linux x86_64 (gcc 16.1.0 and llvm 23.1.3, dev and release) and on aarch64
  under qemu. The Windows and macOS builds are cross-linked from Linux.
- **What mcpp-language-server's operating-system layer carried** (its
  `modules/os` and `modules/platform`, removed in its 0.0.18):
  - `process::run(options, bounds, input)`: a run with a hard bound, a grace
    and a drain, and limits on what each output keeps. It reports a timeout,
    an output a descendant held open, and an output it cut.
  - `process::threads(id)`: the threads of a program and the processor time of
    each (Linux; none elsewhere).
  - `env::assignments(entries)`: `NAME=value` entries as the overrides of a
    started program's environment.
  - `fs::read(file, at_most)`: a bounded read, `errc::too_large` past the
    bound (new error condition).
  - `fs::canonical(name)`: the name a node is known by, with links followed
    and, on Windows, short (8.3) components replaced by their long names.
- Tests: `platform_test` asserts that Linux names the machine as the processor
  the program runs on. `fs_test` asserts that a volume's kind is named.
  `process_test` makes a file executable with `os::fs::set_executable` rather
  than with `std::filesystem::permissions`, which a C library on openkal
  refuses. `process_test` covers the bounded run (a cut output, a hard bound,
  an output held open), the threads of this program and environment entries;
  `fs_test` covers the bounded read and the canonical name.

## 0.2.0

What mcpp's operating-system layer carried: `exec`; both outputs on one pipe;
appending and durability; measured volumes; place and exchange; owners,
processors and available memory; a bounded read of input; output sent to the
error stream; raw mode that keeps the interrupt; Windows facts. Over openkal
0.17.1 (openkal-linux 0.18.2, openkal-macos 0.15.1, openkal-windows 0.13.3); ok
images over openkal-llvm-runtime 0.16.3 and openkal-tools 0.1.1 (#3).

## 0.1.2

Shared libraries at run time (`mcpplibs.os.library`) (#5).

## 0.1.1

Names reach the system as UTF-8 and come back as UTF-8 on every host, never
through the process's code page (R7) (#4).

## 0.1.0

A C++ operating-system library over openkal 0.17 (#1, #2).
