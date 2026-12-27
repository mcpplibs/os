// mcpplibs.os.fs --- what std::filesystem does not say.
//
// std::filesystem names, creates, enumerates and removes, and this module does
// not repeat it (R0). What is here is what it cannot express: a write that is
// all or nothing, a publication that does not replace, an exclusion that ends
// with its holder, what a volume can do, links on every system, whether a node
// may be started, a copy that keeps it, and the identity of a node. Every
// operation reaches the kernel through openkal, upon the supplied directory an
// absolute name lies beneath (`locate').
export module mcpplibs.os.fs;

import std;
export import mcpplibs.os.error;

export namespace mcpplibs::os::fs {

// Where a name lies, in openkal's terms: a supplied directory (`kal_dir', a
// borrowed handle carried as its word) and the remainder beneath it, without a
// leading separator; "." for the directory itself. For a program that also
// calls openkal itself.
struct located {
    std::uintptr_t directory = 0;
    std::string    preopen;
    std::string    relative;
};

// The supplied directory a name lies beneath: the longest whose name is a
// prefix of the name made absolute against the working directory, compared
// without case where the host's names are. Nothing, for a name beneath none.
std::optional<located> locate(const std::filesystem::path& name);

// The supplied directories' names, in openkal's order.
std::vector<std::string> preopens();

// A name made absolute in the host's spelling: one absolute already is kept (on
// Windows a drive and a separator, or two separators; elsewhere a leading `/'),
// and another is joined to the working directory. Asked of `host()' and not of
// the standard library, whose answer in an ok image is POSIX's whatever system
// the image runs upon.
std::filesystem::path absolute(const std::filesystem::path& name);

// A name's text in UTF-8 and back, never through the process's code page.
// UTF-8 is what openkal's names are on every system; `path::string()` and
// `path(std::string)` use the ANSI code page on Windows, where a name it
// cannot spell throws and one it can is not UTF-8.
std::string utf8(const std::filesystem::path& name);
std::string generic_utf8(const std::filesystem::path& name);  // with '/' separators
std::filesystem::path from_utf8(std::string_view text);

// NAMES IN THE HOST'S RULES, AND WITHOUT ASKING THE FILE SYSTEM. Each is lexical:
// it reads the name and never the node, so a link is not followed and a name
// that does not exist is answered as well as one that does (`identity_of' says
// whether two names reach one node). All ask `host()'.
//
// `generic': the spelling every interface here reads --- `/' between
// components, `\' read as one on Windows, `.' and `..' resolved, no trailing
// separator; the root kept as written (`/', `C:/', `//server/share/').
// `native': the same in the host's own separator, for a program's argument
// vector or a person (`C:\Users\x').
// `is_absolute': begins with a root (on Windows a drive and a separator, or
// `//server/share'; `C:x' is relative to the drive's current directory).
// `same': one spelling, compared without case where the host's names are.
// `within': the name is the directory or beneath it, by components.
// `root' (0.4.19): the root the generic spelling begins with (`/', `C:/', `C:',
// `//server/share/'), or empty for a relative name. `parent' (0.4.19): the
// generic spelling without its last component; a root is its own parent and a
// name of one relative component has the empty one. The standard library's
// `root_path' and `parent_path' answer by the rules the library was built for,
// which in an ok image are POSIX's on every system: there `C:/a' has no root
// and its parents end at `C:'.
std::string generic(const std::filesystem::path& name);
std::string native(const std::filesystem::path& name);
bool is_absolute(const std::filesystem::path& name);
bool same(const std::filesystem::path& a, const std::filesystem::path& b);
bool within(const std::filesystem::path& name, const std::filesystem::path& directory);
std::string root(const std::filesystem::path& name);
std::string parent(const std::filesystem::path& name);

// THE NAME A NODE IS KNOWN BY, ASKING THE FILE SYSTEM (0.2.1): the absolute
// name with every link followed and, on Windows, every short (8.3) component
// replaced by its long name, so that two names of one node are one text. The
// part that does not exist is kept as written. In the generic spelling.
std::filesystem::path canonical(const std::filesystem::path& name);

// Whether a name says where a file is, rather than naming one to look for on a
// list of directories: it holds a separator in the host's spelling (on Windows
// `\' as well as `/', or a drive). Asked of `host()' for the reason above.
bool names_a_place(std::string_view name);

// --- contents --------------------------------------------------------------

result<std::string> read(const std::filesystem::path& file);

// AT MOST `at_most' BYTES (0.2.1): errc::too_large when the file holds more,
// having read no more than one byte past the bound --- also of a file that
// grows while it is read.
result<std::string> read(const std::filesystem::path& file, std::size_t at_most);

// Written in place: created, or truncated and rewritten.
result<void> write(const std::filesystem::path& file, std::string_view bytes);

// ALL OR NOTHING. Written beside the name, made durable, then renamed over it:
// a reader sees the old content or the new and never part of either.
result<void> write_atomic(const std::filesystem::path& file, std::string_view bytes);

// WRITTEN UNDER A NAME ONLY IF NOBODY HAS: fails with errc::exists, changing
// nothing, when the name is there. On a volume that renames without replacing
// (openkal's KAL_FS_PROP_RENAME_NO_REPLACE) it is all or nothing as well; on
// one that cannot --- NFS version 3 among them --- the name is created
// exclusively and then written, so a reader may see it empty, and
// `published::atomic' says which happened.
struct published { bool atomic = false; };
result<published> publish(const std::filesystem::path& file, std::string_view bytes);

// Appended in one write that another program appending to the same file cannot
// split; the file is created when it is not there.
result<void> append(const std::filesystem::path& file, std::string_view bytes);

// What was written to the file, or to the directory's entries, is durable: it
// survives the machine stopping. A volume that keeps nothing durable (a
// directory on Windows, an image's preopened tree) has nothing to do.
result<void> sync(const std::filesystem::path& node);

// The name in the spelling that reaches past the system's limit on a name's
// length: `\\?\' (or `\\?\UNC\') before an absolute name on Windows, with `.'
// and `..' resolved because that spelling no longer resolves them; the name
// itself everywhere else, and for a name that is not absolute.
std::filesystem::path extended(const std::filesystem::path& name);
// The Windows rule of `extended', of an absolute name in either separator, so
// that it is a fact on every system.
std::string windows_extended(std::string_view absolute_name);

// --- what a volume can do ----------------------------------------------------

struct capabilities {
    bool case_sensitive    = false;
    bool links             = false;  // nodes whose content is another name are met
    bool make_links        = false;  // and are made
    bool rename_no_replace = false;  // `publish' is all or nothing
    bool local_endpoint    = false;  // an `ipc::local' name may be here
    bool locks             = false;
    bool executable        = false;  // whether a node may be started is recorded
    bool atomic_rename     = false;
    bool remove_open       = false;  // a name held open is removed at once
};

// Of the volume the directory is on.
result<capabilities> caps(const std::filesystem::path& directory);

// WHAT THE VOLUME DOES, MEASURED (0.2.0). A volume is whatever a person has
// --- ext4, APFS, NTFS, and NFSv3, SMB, FAT, a FUSE mount, WSL's drvfs --- and
// what it claims is not always what it does: NFSv3 answers a rename that may
// not replace with EINVAL. Measured once per volume per program, with a
// scratch directory in `directory' that is removed after; `measured' false
// when the directory cannot be written, and the system's own answers stand.
struct behaviour {
    std::string type;                 // "ext4", "nfs", "apfs", "NTFS", ...; "" unknown
    bool rename_no_replace = true;    // a rename that refuses an existing name, atomically
    bool exchange          = true;    // two entries swapped atomically
    bool hard_links        = true;
    bool symbolic_links    = true;
    bool case_sensitive    = true;
    bool measured          = false;
    // Whether every operation below is the volume's own.
    bool native() const { return rename_no_replace && exchange && hard_links && symbolic_links; }
};
behaviour measure(const std::filesystem::path& directory);
// The same, measured now and not remembered.
behaviour measure_now(const std::filesystem::path& directory);
// The volume's kind, as the system names it; "" where it does not.
std::string volume_type(const std::filesystem::path& directory);

// Who owns a node: this program's user, the system (the superuser; on Windows
// SYSTEM or the Administrators), or another user.
enum class owner { this_user, system, another_user, unknown };
owner owner_of(const std::filesystem::path& node);
// Whether this program's user may write the node (POSIX `access(W_OK)';
// elsewhere what the system's own rules decide when the write is made, so
// true).
bool writable(const std::filesystem::path& node);

// An entry made beside `to' (on its volume) published under `to', never over an
// entry there: by a rename that refuses replacement where the volume has one;
// else by a hard link (a file) or the same symbolic link again, each refused
// as atomically when the name exists, the scratch name then removed; else, for
// a directory, by a rename onto a name that is not there --- the one window, a
// name made in between, is the caller's under its own exclusion.
result<void> place(const std::filesystem::path& from, const std::filesystem::path& to);

// `a' and `b' (both present, on one volume) trade places: atomically where the
// volume exchanges; else `b' is moved aside, `a' renamed onto `b''s name and the
// old `b' put at `a' --- a reader of `b' meets the name missing for that moment,
// never a half of either.
result<void> exchange(const std::filesystem::path& a, const std::filesystem::path& b);

// --- exclusion -----------------------------------------------------------------

// A lock upon a file, held until released or until the holder ends however it
// ends. The file is created if it is not there.
class lock {
public:
    enum class kind { shared, exclusive };
    static result<lock> acquire(const std::filesystem::path& file, kind k, bool wait);

    lock() = default;
    lock(lock&&) noexcept;
    lock& operator=(lock&&) noexcept;
    lock(const lock&) = delete;
    lock& operator=(const lock&) = delete;
    ~lock();

    bool held() const noexcept { return file_ != 0; }
    void release() noexcept;

private:
    std::uintptr_t file_ = 0;
};

// --- links, programs, identity ------------------------------------------------

// A node at `link' whose content is `target'. `directory' says the target is a
// directory, which one system must be told; there a directory's link that a
// symbolic link cannot be is a junction, whose content is the absolute name.
result<void> create_link(const std::filesystem::path& target, const std::filesystem::path& link,
                         bool directory);
result<std::string> read_link(const std::filesystem::path& link);

// Whether the node may be started, on a volume that records it.
result<void> set_executable(const std::filesystem::path& file, bool executable);

struct stamp {
    std::uint64_t size = 0;
    std::uint64_t modified_ns = 0;
    auto operator<=>(const stamp&) const = default;
};
// `resolve' false: the stamp of the name itself where it is a link --- the
// link's own size and modification time --- and not of the node it finally
// refers to. A program that keeps links as records (a store's roots, whose
// time is when their owner last used the payload) reads them so; a dangling
// link has a stamp of its own.
result<stamp> stamp_of(const std::filesystem::path& node, bool resolve = true);

// Two names are one node exactly when their identities are equal.
struct identity {
    std::uint64_t volume = 0;
    std::uint64_t index = 0;
    auto operator<=>(const identity&) const = default;
};
result<identity> identity_of(const std::filesystem::path& node);

// A rename; `replace' false fails with errc::exists when `to' is there.
result<void> rename(const std::filesystem::path& from, const std::filesystem::path& to,
                    bool replace = true);

// --- copies (0.4.19) -----------------------------------------------------------

// A COPY THAT KEEPS WHETHER THE FILE MAY BE STARTED, in the shape of `rename'.
// The bytes are written beside `to', under `<name>.tmp-<16 hex digits>' taken
// exclusively, and that name is renamed onto `to': a reader meets the old file
// or the whole new one, and an entry already there is replaced as a name ---
// the other names of a file linked there keep their content, and a link there
// is replaced, not the node it reaches. `replace' false fails with
// errc::exists when `to' is there (by `place'). Where `from' may be started
// and `to''s volume records it (`capabilities::executable'), `to' may be
// started; where the volume does not, nothing is marked and the copy succeeds.
// A link at `from' is followed. `to' is writable whatever `from' is, and its
// modification time is the copy's, as the standard library's.
//
// Nothing is made durable: a caller that needs the copy on the disk calls
// `sync' after it, as `write_atomic' and `publish' do themselves. A scratch name
// left by a program ended mid-copy is matched by no source pattern and taken
// by no later copy. Blocks are not shared with the source on a volume that
// could (a reflink); the standard library's copy may share them.
//
// The standard library's copy carries a POSIX mode, which an ok image does not
// keep: there its copy is not executable, and it fails over an existing file,
// since it changes the mode of the file it opened (`fchmod', which an image's C
// library refuses).
result<void> copy_file(const std::filesystem::path& from, const std::filesystem::path& to,
                       bool replace = true);

// A node copied to `to', whatever its kind, as the standard library's `copy'
// does: a directory's entries beneath `to', which is made when absent
// (directories made, one already there kept), files copied by `copy_file',
// links made again with the same content (`follow_links' false) or the nodes
// they reach copied (true); a file is copied by `copy_file', and a link at
// `from' is made again or followed by the same rule. A file or link already
// there is replaced, or with `replace' false the copy stops with errc::exists.
struct tree_options {
    bool replace = true;
    bool follow_links = false;
};
result<void> copy_tree(const std::filesystem::path& from, const std::filesystem::path& to,
                       tree_options options = {});

// A TREE REMOVED WHATEVER ITS NODES' WRITABILITY (0.4.19). The standard
// library's removal stops at a node the system will not remove: on POSIX an
// entry of a directory without its owner's write (a payload unpacked with
// its modes), on Windows a read-only file under a library that does not clear
// the attribute (a git pack file). Then every directory beneath `tree' is
// made its owner's to change and every read-only file's attribute cleared, and
// the removal made again: natively through the system's own calls (the
// kernel's `chmod', kernel32's attributes), which a C library on openkal does
// not make, and in an image through the system's own program (`chmod',
// `attrib'), since openkal has no setter for writability. A tree that is not
// there is removed.
result<void> remove_tree(const std::filesystem::path& tree);

// --- changes -------------------------------------------------------------------

// TOLD WHICH NAMES CHANGED (0.4.2). A watcher holds names --- files and
// directories, which need not exist yet --- and answers which of them changed
// since it last answered: a file's content, its kind or its node (a file
// replaced by a rename over it, as editors save), a name created or removed, a
// directory's entries made, removed or renamed. A directory's entries are not
// watched below it, nor their content: a file to be watched is added itself.
//
// THE SYSTEM'S NOTICE SAYS WHEN TO LOOK; THE NAMES' OWN STATE SAYS WHAT
// CHANGED: a name's stamp (size and time of its last write), its kind and its
// node. Where the system gives notice (inotify, kqueue, ReadDirectoryChangesW)
// the watcher sleeps until it does, and a notice of another name, or one write
// told as several notices, reports nothing more; every system answers alike.
// Where it gives none (an ok image, Emscripten) the watcher looks when asked,
// and a wait looks every `kPollInterval'. A write that leaves the size, and the
// time within the volume's resolution (FAT's two seconds), as they were is not
// told.
class watcher {
public:
    static result<watcher> open();

    watcher(watcher&&) noexcept;
    watcher& operator=(watcher&&) noexcept;
    watcher(const watcher&) = delete;
    watcher& operator=(const watcher&) = delete;
    ~watcher();

    // A name watched from now; one added again is kept once. Its directory
    // need not exist: the nearest that does is watched until it does.
    result<void> add(const std::filesystem::path& name);
    void remove(const std::filesystem::path& name);

    // The names added that changed since the last answer, each once and as it
    // was added, in the order added; waiting at most `wait' for the first.
    std::vector<std::filesystem::path> changed(std::chrono::milliseconds wait = std::chrono::milliseconds{0});

    // Whether the system gives notice; false: the watcher looks when asked.
    bool notified() const noexcept;
    // What an event loop waits upon, readable when the system has a notice and
    // `changed()' has something to look at: a descriptor on Linux and macOS;
    // nothing elsewhere.
    std::optional<std::intptr_t> native_handle() const noexcept;

    static constexpr std::chrono::milliseconds kPollInterval{50};

private:
    struct state;
    explicit watcher(std::unique_ptr<state> s) noexcept;
    std::unique_ptr<state> s_;
};

// A DIRECTORY KEPT ACROSS RUNS (0.4.21): where a program's files are in memory
// and gone when it ends (a page: Emscripten's file system), what it writes in a
// kept directory is written behind to a store that outlives it, and what the
// store holds is put back when the directory is kept again --- the next time
// the page is loaded. Where the system keeps a directory's files already (every
// system's own volume), keeping one changes nothing: it is loaded at once and
// every write is already where it lasts.
//
// A store is named (`keep_options::store`, a program's own: "mstudio"); its
// kind is the environment's: `opfs`, a page's origin-private file system;
// `node`, a directory of the host under node (`MCPPLIBS_OS_KEEP`, else the host's
// temporary directory); `disk`, the system's own. Writing is behind: a change
// is written `behind` after it is seen (the page looks while it is idle), or
// at once with `flush`; `written()` counts the writes that completed and
// `on_written` tells each. What was not yet written when the page ended is not
// kept, and nothing more is lost: each file is written whole, a removed file
// removed. A file the program writes before the load completes is its, and
// the store's copy does not replace it.
struct keep_options {
    std::string store;                                   // empty: the directory's own name
    std::chrono::milliseconds behind{ 250 };
};

class kept {
public:
    kept(kept&&) noexcept;
    kept& operator=(kept&&) noexcept;
    kept(const kept&) = delete;
    kept& operator=(const kept&) = delete;
    ~kept();

    const std::filesystem::path& directory() const noexcept;
    // "disk", "opfs" or "node".
    std::string_view store_kind() const noexcept;
    // What the store held is in the directory (at once on a synchronous store).
    bool loaded() const noexcept;
    // The writes completed so far; the first is 1.
    std::uint64_t written() const noexcept;
    // The files the store does not hold as they are now, by looking: changed or
    // removed, their write not completed (0.4.24: one begun counts until it has;
    // one that failed counts, and is written again). 0: a page closed now loses
    // nothing.
    std::size_t pending() const;
    // Writes what changed now. A synchronous store has written it when this
    // returns; an asynchronous one tells it through `written()` and `on_written`.
    result<void> flush();
    // Told once the load completes (at once where it has), and each write.
    void on_loaded(std::function<void(result<void>)> told);
    void on_written(std::function<void(std::uint64_t written)> told);

    struct state;

private:
    explicit kept(std::shared_ptr<state> s) noexcept;
    std::shared_ptr<state> s_;
    friend result<kept> keep(const std::filesystem::path& directory, const keep_options& options);
};

// Keeps `directory` (made if absent): loads what its store holds, then writes behind.
result<kept> keep(const std::filesystem::path& directory, const keep_options& options = {});

}  // namespace mcpplibs::os::fs

// Each system's own (src/<os>/fs.cpp).
namespace mcpplibs::os::fs::sys {
result<void> sync(const std::filesystem::path& node);
// Of a file, by openkal: what `sync' is of one in an image.
result<void> flush(const std::filesystem::path& file);
// Of a directory, in an image: false where the loader, the system or the user's rights leave
// it to be done otherwise. `commit' is openkal's operation, which answers `otherwise' where the
// loader is older than it (src/openkal/names.cpp).
result<bool> flush_names(const std::filesystem::path& directory, int (*commit)(std::uintptr_t, int otherwise));
int commit_names(std::uintptr_t directory, int otherwise);
result<void> flush_by_a_file(const std::filesystem::path& directory);
// 0, or the system's condition; `exchange_unsupported' says the volume declined.
int exchange(const std::filesystem::path& a, const std::filesystem::path& b);
bool exchange_unsupported(int condition);
std::string volume_type(const std::filesystem::path& directory);
owner owner_of(const std::filesystem::path& node);
bool writable(const std::filesystem::path& node);
// Every node beneath `tree', and `tree', made one its owner may remove entries of:
// each directory the owner's to change (POSIX), each read-only file's attribute
// cleared (Windows); for `remove_tree'.
result<void> make_removable(const std::filesystem::path& tree);

// THE SYSTEM'S NOTICE OF CHANGE, for `watcher' (src/<os>/watch.cpp; none in an
// ok image and on Emscripten, src/watch/none.cpp): when to look, not what
// changed.
struct notifier;
// Null where the system gives no notice, or it cannot be had now.
notifier* notifier_open();
void notifier_close(notifier* n) noexcept;
// Notices of a node from now (generic spelling): a directory's entries and
// theirs, or a file itself, which a system that watches its directory needs
// nothing more for. Watched again, the node is watched afresh (a node replaced
// under its name).
bool notifier_watch(notifier& n, const std::string& node, bool directory);
void notifier_unwatch(notifier& n, const std::string& node);
// Whether a notice is there, or arrives within `wait'; those there are read.
bool notifier_wait(notifier& n, std::chrono::milliseconds wait);
std::optional<std::intptr_t> notifier_handle(const notifier& n) noexcept;

// A KEPT DIRECTORY'S STORE (src/emscripten/keep.cpp; src/keep/none.cpp where
// the system keeps files already). `keep_store_kind' is empty where none is
// needed. Each call names the kept directory by `id'; an asynchronous store
// answers through `keep_answer' (src/keep.cpp).
std::string keep_store_kind();
// 1 loaded, 0 loading (told later), -1 failed.
int keep_load(std::uint32_t id, const std::string& store, const std::string& directory);
void keep_put(std::uint32_t id, const std::string& store, const std::string& relative, std::span<const char> bytes);
void keep_drop(std::uint32_t id, const std::string& store, const std::string& relative);
// The puts and drops since the last commit are one write: 1 written, 0 writing
// (told later), -1 failed.
int keep_commit(std::uint32_t id, const std::string& store, std::uint64_t generation);
// Looks for changes every `milliseconds' while idle (0: stops).
void keep_schedule(std::uint32_t id, int milliseconds);
// What an asynchronous store tells: 0 the load completed, 1 a write completed,
// 2 time to look; `ok' false where it failed.
void keep_answer(std::uint32_t id, int what, std::uint64_t generation, bool ok);
}  // namespace mcpplibs::os::fs::sys
