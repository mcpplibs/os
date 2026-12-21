// A kept directory's store on Emscripten (fs.cppm, `keep`): a page's
// origin-private file system (OPFS, asynchronous: a load and each write are
// told through `mcpplibs_os_keep_answer`), or, under node, a directory of the
// host (synchronous). Emscripten's file system is in memory, so the store is
// what outlives the page; a page with neither cannot keep a directory.
//
// The store's files are under `mcpplibs-os-keep/<store>/` of the OPFS root, or
// of `MCPPLIBS_OS_KEEP` (else the host's temporary directory) under node; each
// file whole, at its path from the kept directory. A file is written with
// `createWritable`, which Chromium gives a page's own thread (Safari, only a
// worker's synchronous handle: a page there keeps nothing, and `keep` says so).
module;
#include <emscripten/em_js.h>
#include <emscripten/emscripten.h>

module mcpplibs.os.fs;

import std;

// clang-format off
EM_JS(int, mcpplibs_os_keep_kind, (), {
    if (typeof navigator !== 'undefined' && navigator.storage && navigator.storage.getDirectory
        && typeof FileSystemFileHandle !== 'undefined' && FileSystemFileHandle.prototype.createWritable) return 1;
    if (typeof process !== 'undefined' && process.versions && process.versions.node) return 2;
    return 0;
});

EM_JS(int, mcpplibs_os_keep_open, (unsigned id, const char* store_text, const char* directory_text), {
    var keep = Module.mcpplibsKeep || (Module.mcpplibsKeep = {});
    var store = UTF8ToString(store_text), directory = UTF8ToString(directory_text);
    var answer = function(what, generation, ok) {
        var call = Module['_mcpplibs_os_keep_answer'] || (typeof _mcpplibs_os_keep_answer !== 'undefined' ? _mcpplibs_os_keep_answer : null);
        if (call) call(id, what, generation, ok ? 1 : 0);
    };
    var place = function(relative, bytes) {
        var target = directory + '/' + relative;
        if (FS.analyzePath(target).exists) return;   // the program's own, written before the load completed
        var slash = target.lastIndexOf('/');
        if (slash > 0) FS.mkdirTree(target.substring(0, slash));
        FS.writeFile(target, bytes);
    };
    var entry = { store: store, directory: directory, ops: [], timer: 0, answer: answer, chain: Promise.resolve() };
    keep[id] = entry;
    if (typeof process !== 'undefined' && process.versions && process.versions.node
        && !(typeof navigator !== 'undefined' && navigator.storage && navigator.storage.getDirectory)) {
        var take = typeof require === 'function' ? require : (process.getBuiltinModule ? process.getBuiltinModule.bind(process) : null);
        if (!take) return -1;
        var fs = take('fs'), path = take('path'), os = take('os');
        var root = process.env.MCPPLIBS_OS_KEEP || path.join(os.tmpdir(), 'mcpplibs-os-keep');
        entry.node = { fs: fs, path: path, dir: path.join(root, store) };
        try {
            var walk = function(at, prefix) {
                fs.readdirSync(at, { withFileTypes: true }).forEach(function(d) {
                    var relative = prefix ? prefix + '/' + d.name : d.name;
                    if (d.isDirectory()) walk(path.join(at, d.name), relative);
                    else if (d.isFile()) place(relative, new Uint8Array(fs.readFileSync(path.join(at, d.name))));
                });
            };
            if (fs.existsSync(entry.node.dir)) walk(entry.node.dir, '');
        } catch (e) { return -1; }
        return 1;
    }
    entry.opfs = navigator.storage.getDirectory()
        .then(function(root) { return root.getDirectoryHandle('mcpplibs-os-keep', { create: true }); })
        .then(function(all) { return all.getDirectoryHandle(store, { create: true }); });
    var load = async function(handle, prefix) {
        for await (const [name, child] of handle.entries()) {
            var relative = prefix ? prefix + '/' + name : name;
            if (child.kind === 'directory') await load(child, relative);
            else place(relative, new Uint8Array(await (await child.getFile()).arrayBuffer()));
        }
    };
    entry.chain = entry.opfs.then(function(dir) { return load(dir, ''); })
        .then(function() { answer(0, 0, true); }, function() { answer(0, 0, false); });
    return 0;
});

EM_JS(void, mcpplibs_os_keep_op, (unsigned id, int put, const char* relative_text, const char* bytes, double size), {
    var entry = (Module.mcpplibsKeep || {})[id];
    if (!entry) return;
    entry.ops.push({ put: put !== 0, relative: UTF8ToString(relative_text), bytes: put ? HEAPU8.slice(bytes, bytes + size) : null });
});

EM_JS(int, mcpplibs_os_keep_commit, (unsigned id, double generation), {
    var entry = (Module.mcpplibsKeep || {})[id];
    if (!entry) return -1;
    var ops = entry.ops;
    entry.ops = [];
    if (entry.node) {
        var fs = entry.node.fs, path = entry.node.path;
        try {
            ops.forEach(function(op) {
                var target = path.join(entry.node.dir, op.relative);
                if (op.put) {
                    fs.mkdirSync(path.dirname(target), { recursive: true });
                    fs.writeFileSync(target, op.bytes);
                } else {
                    fs.rmSync(target, { force: true });
                    // Directories left empty go, the store's own too: an emptied store leaves nothing.
                    for (var up = path.dirname(target); up.length >= entry.node.dir.length; up = path.dirname(up)) {
                        try { if (fs.readdirSync(up).length) break; fs.rmdirSync(up); } catch (e) { break; }
                        if (up === entry.node.dir) break;
                    }
                }
            });
        } catch (e) { return -1; }
        return 1;
    }
    var within = async function(dir, parts, create) {
        for (var i = 0; i < parts.length; ++i) dir = await dir.getDirectoryHandle(parts[i], { create: create });
        return dir;
    };
    var run = async function(dir) {
        for (var i = 0; i < ops.length; ++i) {
            var op = ops[i], parts = op.relative.split('/'), name = parts.pop();
            if (op.put) {
                var file = await (await within(dir, parts, true)).getFileHandle(name, { create: true });
                var writable = await file.createWritable();
                await writable.write(op.bytes);
                await writable.close();
            } else {
                try { await (await within(dir, parts, false)).removeEntry(name); } catch (e) {}
            }
        }
    };
    entry.chain = entry.chain.then(function() { return entry.opfs; }).then(run)
        .then(function() { entry.answer(1, generation, true); }, function() { entry.answer(1, generation, false); });
    return 0;
});

EM_JS(void, mcpplibs_os_keep_schedule, (unsigned id, int milliseconds), {
    var entry = (Module.mcpplibsKeep || {})[id];
    if (!entry) return;
    if (entry.timer) { clearInterval(entry.timer); entry.timer = 0; }
    if (milliseconds > 0) {
        entry.timer = setInterval(function() { entry.answer(2, 0, true); }, milliseconds);
        // A page's timer does not keep node waiting for it.
        if (entry.timer && entry.timer.unref) entry.timer.unref();
    } else {
        delete Module.mcpplibsKeep[id];
    }
});
// clang-format on

extern "C" EMSCRIPTEN_KEEPALIVE void mcpplibs_os_keep_answer(unsigned id, int what, double generation, int ok) {
    mcpplibs::os::fs::sys::keep_answer(id, what, static_cast<std::uint64_t>(generation), ok != 0);
}

namespace mcpplibs::os::fs::sys {

std::string keep_store_kind() {
    switch (mcpplibs_os_keep_kind()) {
        case 1: return "opfs";
        case 2: return "node";
    }
    return "unavailable";
}
int keep_load(std::uint32_t id, const std::string& store, const std::string& directory) {
    return mcpplibs_os_keep_open(id, store.c_str(), directory.c_str());
}
void keep_put(std::uint32_t id, const std::string&, const std::string& relative, std::span<const char> bytes) {
    mcpplibs_os_keep_op(id, 1, relative.c_str(), bytes.data(), static_cast<double>(bytes.size()));
}
void keep_drop(std::uint32_t id, const std::string&, const std::string& relative) {
    mcpplibs_os_keep_op(id, 0, relative.c_str(), nullptr, 0);
}
int keep_commit(std::uint32_t id, const std::string&, std::uint64_t generation) {
    return mcpplibs_os_keep_commit(id, static_cast<double>(generation));
}
void keep_schedule(std::uint32_t id, int milliseconds) { mcpplibs_os_keep_schedule(id, milliseconds); }

}  // namespace mcpplibs::os::fs::sys
