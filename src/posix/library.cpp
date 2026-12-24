// mcpplibs.os.library on Linux and macOS: the dynamic loader of the C library.
module;
#include <dlfcn.h>

module mcpplibs.os.library;

import std;
import mcpplibs.os.error;
import mcpplibs.os.fs;
import mcpplibs.os.platform;

namespace mcpplibs::os::library {

handle& handle::operator=(handle&& other) noexcept {
    if (this != &other) {
        if (owned_ && native_) ::dlclose(native_);
        native_ = std::exchange(other.native_, nullptr);
        owned_ = std::exchange(other.owned_, false);
    }
    return *this;
}

handle::~handle() {
    if (owned_ && native_) ::dlclose(native_);
}

void* handle::symbol(std::string_view name) const {
    if (!native_) return nullptr;
    const std::string n(name);
    return ::dlsym(native_, n.c_str());
}

bool supported() noexcept {
    // A static program's loader is a stub: it gives no handle, not even the program's own.
    static const bool answer = [] {
        void* self = ::dlopen(nullptr, RTLD_NOW);
        if (self) ::dlclose(self);
        return self != nullptr;
    }();
    return answer;
}

result<handle> open(const std::filesystem::path& file) {
    const std::string name = fs::utf8(file);
    if (!supported()) return std::unexpected(error{errc::not_supported, std::format("loading {}: the program is linked statically", name), 0});
    void* h = ::dlopen(name.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (!h) {
        const char* why = ::dlerror();
        return std::unexpected(error{errc::not_found, std::format("loading {}: {}", name, why ? why : "not loaded"), 0});
    }
    return handle(h, true);
}

std::optional<handle> loaded(std::string_view name) {
    const std::string n(name);
    void* h = ::dlopen(n.c_str(), RTLD_NOW | RTLD_NOLOAD);
    if (!h) return std::nullopt;
    // RTLD_NOLOAD counts a reference all the same: this handle gives it back.
    return handle(h, true);
}

namespace {

// The loader's list is asked of the loader itself, found as any symbol: under a C
// library on openkal the headers are not the system's, and a static program has
// no list. Of Linux's `dl_phdr_info' the first two members, the same in every
// C library; its size and the rest are not read.
struct listed {
    std::uintptr_t address;
    const char*    name;
};
using each_listed = int (*)(const listed*, std::size_t, void*);

std::vector<std::string> names_listed() {
    std::vector<std::string> out;
    if constexpr (is_macos) {
        const auto count = reinterpret_cast<std::uint32_t (*)()>(process_symbol("_dyld_image_count"));
        const auto name = reinterpret_cast<const char* (*)(std::uint32_t)>(process_symbol("_dyld_get_image_name"));
        if (!count || !name) return out;
        for (std::uint32_t i = 1; i < count(); ++i)  // the first is the program's
            if (const char* one = name(i)) out.emplace_back(one);  // none: unloaded meanwhile
    } else {
        const auto iterate = reinterpret_cast<int (*)(each_listed, void*)>(process_symbol("dl_iterate_phdr"));
        if (!iterate) return out;
        iterate([](const listed* one, std::size_t, void* into) {
            // (The program has no name, and what the kernel maps in is no file.)
            if (one->name && std::string_view(one->name).contains('/')) static_cast<std::vector<std::string>*>(into)->emplace_back(one->name);
            return 0;
        }, &out);
    }
    return out;
}

}  // namespace

std::vector<std::filesystem::path> loaded_files() {
    std::vector<std::filesystem::path> out;
    if (!supported()) return out;
    for (const std::string& name : names_listed()) {
        std::filesystem::path file = fs::from_utf8(name);
        std::error_code unresolved;
        auto resolved = std::filesystem::canonical(file, unresolved);
        out.push_back(!unresolved ? std::move(resolved) : file.is_absolute() ? std::move(file) : std::filesystem::absolute(file, unresolved));
    }
    return out;
}

void* process_symbol(std::string_view name) {
    const std::string n(name);
    return ::dlsym(RTLD_DEFAULT, n.c_str());
}

std::string_view suffix() noexcept { return is_macos ? ".dylib" : ".so"; }

}  // namespace mcpplibs::os::library
