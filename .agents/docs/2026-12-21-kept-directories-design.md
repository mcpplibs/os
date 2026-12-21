# A directory kept across runs (`mcpplibs.os.fs`, 0.4.21)

2026-12-21. A program built for the Web has its files in memory: Emscripten's
file system is the page's, and a reload ends it. An editor in a page (its
history, its assets, its settings) needs what it wrote to be there when the page
is loaded again, and needs to know when that is so --- a person told "saved"
when it was not loses work. A program on a system has no such need: its
volume keeps every file.

## What is added

| | |
| --- | --- |
| `fs::keep(directory, keep_options)` | keeps a directory: loads what its store holds into it, then writes behind |
| `keep_options` | `store`, the store's name (a program's own; empty: the directory's name); `behind`, how soon after a change it is written (250 ms) |
| `kept` | `loaded()`, `written()` (writes completed), `pending()` (files changed or removed since the last write), `flush()`, `on_loaded`, `on_written`, `store_kind()` |

## How

The store's kind is the environment's: a page's origin-private file system
(`opfs`; asynchronous, each write told when complete), a directory of the host
under node (`node`; synchronous, for tests and tools), or none needed (`disk`:
the system keeps the files; keeping changes nothing). A page with no OPFS that
can write from its own thread (`createWritable`: Chromium, Firefox; Safari gives
only a worker's synchronous handle) is told `not_supported`.

What changed is found by looking: each file's size and time against what the
store last took. Each changed file is written whole, each removed file removed,
and the writes since the last are one commit, told by its generation. The look
runs `behind` after a change while the page is idle (a timer in the page), or at
once on `flush()`. A file is never half written in the store: a write that did
not complete leaves the store's previous copy, so a reload before a write
completes loses that write and nothing else. The load does not replace a file
the program wrote before it completed.

## Why not the alternatives

- **IDBFS** (Emscripten's IndexedDB file system, `FS.syncfs`): it writes the
  whole mount on every sync and keeps it in a database the browser may evict
  under pressure the same way; OPFS is the platform's file store, written per
  file, and the one the browsers grow.
- **WasmFS with its OPFS backend**: every file operation goes to OPFS through a
  worker and needs `-pthread` with cross-origin isolation, which a page
  embedding others cannot always have; reads stay in memory here, at memory's
  speed.

## Tests

`keep_test` (natively and under node, checks/emscripten): a store is one name;
written files come back when the directory is kept again after it was emptied
(the reload), an unwritten one does not; a removal is kept; the program's own
file written before the load is not replaced; an emptied store loads nothing.
Natively the directory is `disk`, loaded at once, nothing pending.
