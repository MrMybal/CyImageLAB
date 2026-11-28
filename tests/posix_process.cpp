#include <cyimagelab/tools.hpp>
#include <chrono>
#include <iostream>
#include <thread>

using namespace std::chrono_literals;
int main(int argc, char** argv) {
    if (argc > 1) {
        const std::string mode = argv[1];
        if (mode == "--echo") { std::cout << argv[2]; return 7; }
        if (mode == "--wait") { std::this_thread::sleep_for(5s); return 0; }
        if (mode == "--duplex") {
            std::cout << std::string(128 * 1024, 'p') << std::flush;
            std::cerr << "diagnostic" << std::flush;
            std::cout << std::cin.rdbuf();
            return 0;
        }
        return 2;
    }
    try {
        const auto check = [](bool condition, const char* message) { if (!condition) throw std::runtime_error(message); };
        auto runner = cyimagelab::native_process_runner();
        cyimagelab::ProcessRequest request;
        request.executable = std::filesystem::canonical("/proc/self/exe");
        const std::string literal = "spaces 'quotes' ; $(printf unexpected) \"é\"";
        request.arguments = {"--echo", literal};
        auto result = runner(request);
        check(result.exit_code == 7 && std::string(result.output.begin(), result.output.end()) == literal,
              "Arguments were altered or passed through a shell.");
        std::vector<std::uint8_t> input(1024 * 1024);
        for (std::size_t i = 0; i < input.size(); ++i) input[i] = static_cast<std::uint8_t>(i);
        request.arguments = {"--duplex"}; request.input = input;
        result = runner(request);
        check(result.exit_code == 0 && result.output.size() == input.size() + 128 * 1024 && result.diagnostic == "diagnostic",
              "Concurrent stdin/stdout/stderr handling failed.");
        check(std::equal(input.begin(), input.end(), result.output.begin() + 128 * 1024), "Binary stdin changed.");
        request.max_output_bytes = 100;
        bool limited = false;
        try { (void)runner(request); } catch (const cyimagelab::Error& error) { limited = error.code() == cyimagelab::ErrorCode::limit; }
        check(limited, "Output limit was not enforced.");
        request.arguments = {"--wait"}; request.input = {}; request.timeout = 150ms;
        const auto start = std::chrono::steady_clock::now();
        limited = false;
        try { (void)runner(request); } catch (const cyimagelab::Error& error) { limited = error.code() == cyimagelab::ErrorCode::limit; }
        check(limited && std::chrono::steady_clock::now() - start < 2s, "Timeout did not terminate the child.");
        request.timeout = 3s;
        const auto cancel_start = std::chrono::steady_clock::now();
        bool cancelled = false;
        try { (void)cyimagelab::native_process_runner([&] { return std::chrono::steady_clock::now() - cancel_start > 50ms; })(request); }
        catch (const cyimagelab::Error& error) { cancelled = error.code() == cyimagelab::ErrorCode::unavailable; }
        check(cancelled && std::chrono::steady_clock::now() - cancel_start < 2s, "Cancellation did not terminate the child.");
        std::cout << "POSIX arguments, binary duplex I/O, exit status, output limit, timeout and cancellation passed.\n";
        return 0;
    } catch (const std::exception& error) { std::cerr << error.what() << '\n'; return 1; }
}
