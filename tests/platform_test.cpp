// The platform a program is built for and the host it runs upon (R3; part 2
// E29). Built for a system the host is a constant expression; built as an ok
// image it is known when the image is loaded. The native rows also build
// checks/constants, where the compile-time facts are static assertions.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

namespace os = mcpplibs::os;
using namespace mcpplibs::mtest;

static_assert(os::is_linux + os::is_macos + os::is_windows + os::is_openkal + os::is_emscripten == 1);
static_assert(os::is_posix == (os::is_linux || os::is_macos));
static_assert(os::name(os::ARCH) == "x86_64" || os::name(os::ARCH) == "aarch64" || os::name(os::ARCH) == "riscv64"
              || os::name(os::ARCH) == "wasm32");
static_assert(os::is_emscripten == (os::name(os::ARCH) == "wasm32"));

UTest platform_tests{"platform", [] {
    const auto host = os::host();
    expect(host != os::platform::openkal) << "the host is a system, whatever the target";
    if constexpr (!os::is_openkal) expect(host == os::PLATFORM) << "built for a system, the host is that system";
    else expect(os::env::loader().has_value()) << "an image is told the program that runs it";
    expect(os::conventions().exe_suffix == (host == os::platform::windows ? ".exe" : "")) << "the host's conventions are the host's";
    const auto system = os::env::system();
    expect(system && *system == os::name(host)) << "openkal names the system the program runs upon";
    expect(!os::machine::arch().empty()) << "the machine's architecture is named";
    // Linux translates no program to another processor's instructions: the
    // machine is named as the processor this program runs on, whichever C
    // library answers the program's other questions.
    if constexpr (os::is_linux)
        expect(os::machine::arch() == os::name(os::ARCH)) << "Linux: the machine is the processor the program runs on";
    // A wasm module is told nothing of the machine beneath its host but the
    // number of processors, and it runs the instructions it was built for.
    if constexpr (os::is_emscripten) {
        expect(os::machine::arch() == "wasm32") << "Emscripten: the machine is the module's";
        expect(!os::machine::memory() && !os::machine::memory_available()) << "Emscripten: the machine's memory is not known";
    }
    // An image is told the memory by openkal (kal_memory_info), which every system okrun runs on
    // states (0.4.18).
    if constexpr (!os::is_emscripten)
        expect(os::machine::memory().value_or(0) > 0) << "the machine's memory is known";
    const auto a = os::random::hex(16), b = os::random::hex(16);
    expect(a && a->size() == 32 && b && *a != *b) << "the system's source gives bytes that differ from call to call";
        {
        const auto p = os::machine::processors();
        expect(p.logical >= 1 && p.physical >= 1 && p.physical <= p.logical) << "processors: logical and physical counted";
        if (!os::is_emscripten)
            expect(os::machine::memory_available().value_or(0) > 0) << "and the memory available now";
        // ONE DEFINITION IN BOTH FORMS (0.4.18): CI states what the host's own
        // tools answer --- the processors this program may run on (`nproc'
        // under the same affinity), the memory it is allowed --- and a native
        // build and an image are held to the same.
        if (const auto want = os::env::get("OS_EXPECT_PROCESSORS"))
            expect(std::to_string(p.logical) == *want)
                << "the processors are those the host's tools count: " << p.logical << ", expected " << *want;
        if (const auto want = os::env::get("OS_EXPECT_MEMORY"))
            expect(std::to_string(os::machine::memory().value_or(0)) == *want)
                << "the memory is what the host's tools state: " << os::machine::memory().value_or(0) << ", expected " << *want;
        if (const auto m = os::machine::memory(), avail = os::machine::memory_available(); m && avail)
            expect(*avail <= *m) << "no more is available than the memory allowed";
        std::printf("  note  processors %u (physical %u), memory %llu, available %llu\n", p.logical, p.physical,
                    static_cast<unsigned long long>(os::machine::memory().value_or(0)),
                    static_cast<unsigned long long>(os::machine::memory_available().value_or(0)));
    }
    {
        // Every system this library defines names its processor; an image
        // and a wasm module are told nothing of the machine beneath them.
        const auto model = os::machine::processor_model();
        if constexpr (os::is_openkal || os::is_emscripten)
            expect(!model) << "an image is not told the processor's model";
        else
            expect(model && !model->empty() && model->front() != ' ' && model->back() != ' ')
                << "the processor's model is named, without the spaces around it";
    }
    if constexpr (os::is_windows) {
        expect(os::windows::code_page() != 0) << "Windows: the ANSI code page is known";
        (void)os::windows::long_paths_enabled();
    }
}};
