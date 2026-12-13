// mcpplibs.os.stdio --- this program's own three streams, as bytes.
//
// openkal's streams are bytes on every system, so a protocol framed by
// lengths (a language server's Content-Length) reads and writes exactly what
// it means; nothing translates line ends. A write to a stream whose reader is
// gone is errc::closed, which a program reports or treats as the end of its
// output --- it is not ended by the system for it (part 2 §6.4).
export module mcpplibs.os.stdio;

import std;
export import mcpplibs.os.error;

export namespace mcpplibs::os::stdio {

// One chunk of input; empty at the end.
result<std::string> read_input(std::size_t at_most = 65536);
// Exactly `n' bytes, or fewer at the end of input.
result<std::string> read_exactly(std::size_t n);

result<void> write_output(std::string_view bytes);
result<void> write_error(std::string_view bytes);
result<void> flush_output();

// One chunk of input that arrives within `timeout'; nothing when none did,
// empty at the end of input (0.2.0). A zero timeout asks without waiting.
// errc::not_supported where the input cannot be read with a bound.
result<std::optional<std::string>> read_input_for(std::chrono::milliseconds timeout,
                                                  std::size_t at_most = 65536);

// THIS PROGRAM'S STANDARD OUTPUT IS ITS STANDARD ERROR UNTIL THIS IS DESTROYED
// (0.2.0): what it writes there, and what the programs it starts meanwhile
// write, reaches standard error, and `write_original' reaches the output as it
// was. A program whose output is a document narrates on standard error while
// it works and writes the document alone. The saved output is not inherited by
// the programs it starts. errc::not_supported where the streams cannot be
// rearranged (an image).
class output_to_error {
public:
    static result<output_to_error> begin();
    output_to_error() = default;
    output_to_error(output_to_error&&) noexcept;
    output_to_error& operator=(output_to_error&&) noexcept;
    output_to_error(const output_to_error&) = delete;
    output_to_error& operator=(const output_to_error&) = delete;
    ~output_to_error();
    result<void> write_original(std::string_view bytes);
private:
    int saved_ = -1;
};

// WHAT THIS PROGRAM WRITES TO ONE OF ITS STANDARD STREAMS, KEPT (0.4.1): from
// `begin' the stream is a file, so what the program writes there -- through
// openkal, its C library or the C++ streams -- and what the programs it starts
// meanwhile write is kept; `take' gives what was written since `begin' or the
// last `take' and keeps the stream diverted (0.4.7); `text' (or destruction)
// puts the stream back and gives the rest. A test reads what a program prints
// with it; a test framework takes each case's output from one capture.
// Neither makes the file durable: what is kept is read back by this process.
// errc::not_supported where the streams cannot be rearranged (an image).
enum class stream { output, error };

class capture {
public:
    static result<capture> begin(stream which);
    capture() = default;
    capture(capture&&) noexcept;
    capture& operator=(capture&&) noexcept;
    capture(const capture&) = delete;
    capture& operator=(const capture&) = delete;
    ~capture();
    // What was written since `begin' or the last `take'; the stream stays diverted.
    std::string take();
    // The stream put back, and what was written to it since the last `take';
    // empty after the first call.
    std::string text();
private:
    void end();
    std::string read_rest();
    int descriptor_ = -1;
    int saved_ = -1;
    std::filesystem::path file_;
    std::uintmax_t taken_ = 0;
};

// THIS PROGRAM WRITES NO MORE TO ITS STANDARD OUTPUT (or error), for good: the program
// reading it sees its end, and what is written after goes to the null device rather than to a
// descriptor a later open would reuse. A program that speaks a protocol on its standard streams
// ends the conversation so (a display that went, 0.4.14). errc::not_supported where the streams
// cannot be rearranged (an ok image).
result<void> end(stream which);

}  // namespace mcpplibs::os::stdio

// Each system's own (src/<os>/stdio.cpp): the output descriptor saved and
// replaced by the error one (-1 when not possible), put back, and written.
namespace mcpplibs::os::stdio::sys {
int divert_output();
void restore_output(int saved);
bool write_descriptor(int descriptor, std::string_view bytes);
// `descriptor' (1 or 2) saved (-1 when not possible) and made one for writing
// `file', created or emptied; put back.
int divert_to_file(int descriptor, const std::filesystem::path& file);
void restore_descriptor(int descriptor, int saved);
// A saved descriptor let go without being put back.
void release_descriptor(int saved);
}  // namespace mcpplibs::os::stdio::sys
