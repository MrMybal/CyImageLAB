#pragma once

#include <cyimagelab/cyimagelab.hpp>

#include <chrono>

namespace cyimagelab {

struct ProcessRequest {
    std::filesystem::path executable;
    std::vector<std::filesystem::path> arguments;
    std::span<const std::uint8_t> input;
    std::chrono::milliseconds timeout = std::chrono::seconds(30);
    std::size_t max_output_bytes = 16 * 1024 * 1024;
};

struct ProcessResult {
    int exit_code = 0;
    std::vector<std::uint8_t> output;
    std::string diagnostic;
};

// Runners execute argv directly and enforce the timeout and output limits.
using ProcessRunner = std::function<ProcessResult(const ProcessRequest&)>;

// Built in on Windows and Linux. Other platforms can supply their own runner.
[[nodiscard]] ProcessRunner native_process_runner();
[[nodiscard]] ProcessRunner native_process_runner(std::function<bool()> cancelled);

[[nodiscard]] std::shared_ptr<const Analyzer> make_exiftool_analyzer(
    std::filesystem::path executable, ProcessRunner runner);
[[nodiscard]] std::shared_ptr<const Analyzer> make_c2pa_analyzer(
    std::filesystem::path executable, ProcessRunner runner, std::filesystem::path trust_list = {});
[[nodiscard]] std::shared_ptr<const Analyzer> make_tesseract_analyzer(
    std::filesystem::path executable, ProcessRunner runner, std::string languages = "eng",
    std::filesystem::path data_directory = {});
[[nodiscard]] std::shared_ptr<const Decoder> make_imagemagick_decoder(
    std::filesystem::path executable, ProcessRunner runner);

// Requires a build with CYIMAGELAB_WITH_ZXING enabled.
[[nodiscard]] std::shared_ptr<const Analyzer> make_barcode_analyzer();

// Uses the Windows HTTPS stack, or libcurl on Linux when CYIMAGELAB_WITH_CURL is enabled.
[[nodiscard]] ModelFetcher native_https_fetcher();

// Requires CYIMAGELAB_WITH_CURL and a libcurl shared library with TLS enabled.
[[nodiscard]] ModelFetcher make_curl_fetcher(
    std::filesystem::path runtime_library, std::filesystem::path ca_bundle = {});

} // namespace cyimagelab
