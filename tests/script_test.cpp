// Windows' command scripts (0.4.11): what a start through cmd.exe refuses and the
// line it hands cmd, stated by Windows' rules on every host; on Windows, a script
// started with plain arguments runs and one with interpreter syntax does not.
import std;
import mcpplibs.os;
import mcpplibs.mtest;

using namespace mcpplibs::mtest;
namespace os = mcpplibs::os;
namespace script = mcpplibs::os::process::script;

UTest script_rules_test{"script_rules", [] {
    using V = std::vector<std::string>;
    expect(script::is_script("C:\\x\\run.bat")) << ".bat is a script";
    expect(script::is_script("C:\\x\\RUN.CMD")) << "of any case";
    expect(!script::is_script("C:\\x\\run.exe")) << "a program is not";
    expect(!script::is_script("run")) << "nor a name without a suffix";
    expect(script::problem(V{ "C:\\x\\run.exe", "a&b", "%x%" }).empty()) << "a program is not held to the rule";
    expect(script::problem(V{ "C:\\x\\run.bat", "two words", "a=b", "trail\\", "!x!" }).empty())
        << "what cmd does not read as syntax passes";
    for (const auto* bad : { "a&b", "50%", "x^y", "a|b", "a<b", "a>b", "say \"hi\"", "line\nbreak", "cr\rx" }) {
        const auto problem = script::problem(V{ "C:\\x\\run.cmd", "fine", bad });
        expect(problem.find("argument 2") != std::string::npos && problem.find("run.cmd") != std::string::npos)
            << bad << " is refused, naming the argument and the script: " << problem;
    }
    expect(script::interpreter_problem(V{ "ok", "a&b" }).find("`&`") != std::string::npos) << "the character is named";
    expect(script::interpreter_problem(V{ "ok", "two words" }).empty());
    expect(script::command_line(V{ "C:\\x y\\run.bat", "a", "b c", "d=e", "t\\", "" })
           == "/d /v:off /s /c \"\"C:\\x y\\run.bat\" a \"b c\" \"d=e\" t\\ \"\"\"")
        << "the line cmd reads: the script and the arguments that need it quoted, backslashes as they are";
}};

UTest script_start_test{"script_start", [] {
    if (os::host() != os::platform::windows) return;
    const auto dir = std::filesystem::temp_directory_path() / "mcpplibs-os-script";
    std::filesystem::create_directories(dir);
    const auto out = dir / "out.txt";
    const auto cmd = dir / "probe.cmd";
    std::ofstream(cmd) << "@echo off\r\n>\"" << out.string() << "\" echo [%~1][%~2]\r\nexit /b 7\r\n";
    os::process::spawn_options o;
    o.program = cmd;
    o.args = { "plain", "two words" };
    auto r = os::process::run(o);
    expect(r && r->status.code == 7) << "a script with plain arguments runs through cmd.exe and its status is its own"
                                     << (r ? "" : ": " + r.error().message());
    std::ifstream in(out);
    std::string line;
    std::getline(in, line);
    expect(line.starts_with("[plain][two words]")) << "and receives them as given: " << line;
    o.args = { "plain", "a&echo injected>" + (dir / "marker").string() };
    auto refused = os::process::run(o);
    expect(!refused && refused.error().code == os::errc::invalid) << "interpreter syntax is refused";
    expect(!std::filesystem::exists(dir / "marker")) << "and nothing ran";
    o.program = dir / "absent.cmd";
    o.args = {};
    auto absent = os::process::run(o);
    expect(!absent && absent.error().code == os::errc::not_found) << "a script that is not there is not found";
}};
