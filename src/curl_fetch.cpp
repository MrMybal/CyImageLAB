#include <cyimagelab/tools.hpp>

#ifdef CYIMAGELAB_WITH_CURL
#include "shared_library.hpp"

#define CURL_DISABLE_TYPECHECK
#include <curl/curl.h>

#include <array>
#include <exception>
#include <limits>

namespace cyimagelab {
namespace {

struct Download {
    const DownloadSink& sink;
    std::exception_ptr error;
};

std::size_t receive(char* data, std::size_t size, std::size_t count, void* argument) noexcept {
    auto& download = *static_cast<Download*>(argument);
    if (size != 0 && count > std::numeric_limits<std::size_t>::max() / size) return 0;
    const auto length = size * count;
    try {
        download.sink({reinterpret_cast<const std::uint8_t*>(data), length});
        return length;
    } catch (...) {
        download.error = std::current_exception();
        return 0;
    }
}

class Curl {
public:
    explicit Curl(const std::filesystem::path& file)
        : library_(file),
          global_init_(library_.symbol<decltype(&curl_global_init)>("curl_global_init")),
          global_cleanup_(library_.symbol<decltype(&curl_global_cleanup)>("curl_global_cleanup")),
          init_(library_.symbol<decltype(&curl_easy_init)>("curl_easy_init")),
          cleanup_(library_.symbol<decltype(&curl_easy_cleanup)>("curl_easy_cleanup")),
          set_(library_.symbol<decltype(&curl_easy_setopt)>("curl_easy_setopt")),
          perform_(library_.symbol<decltype(&curl_easy_perform)>("curl_easy_perform")),
          get_(library_.symbol<decltype(&curl_easy_getinfo)>("curl_easy_getinfo")),
          message_(library_.symbol<decltype(&curl_easy_strerror)>("curl_easy_strerror")) {
        check(global_init_(CURL_GLOBAL_DEFAULT));
    }
    Curl(const Curl&) = delete;
    Curl& operator=(const Curl&) = delete;
    ~Curl() { global_cleanup_(); }

    void get(std::string_view url, const DownloadSink& sink, const std::string& ca_bundle) const {
        if (!url.starts_with("https://") || url.find('\0') != std::string_view::npos || !sink) {
            throw Error(ErrorCode::invalid_argument, "The model downloader requires an HTTPS URL and a sink.");
        }
        const std::unique_ptr<CURL, decltype(cleanup_)> handle(init_(), cleanup_);
        if (!handle) throw Error(ErrorCode::io, "Cannot initialize a libcurl transfer.");
        const std::string address(url);
        Download download{sink, {}};
        std::array<char, CURL_ERROR_SIZE> error{};
        check(set_(handle.get(), CURLOPT_ERRORBUFFER, error.data()));
        check(set_(handle.get(), CURLOPT_URL, address.c_str()));
        check(set_(handle.get(), CURLOPT_PROTOCOLS_STR, "https"));
        check(set_(handle.get(), CURLOPT_REDIR_PROTOCOLS_STR, "https"));
        check(set_(handle.get(), CURLOPT_FOLLOWLOCATION, 1L));
        check(set_(handle.get(), CURLOPT_MAXREDIRS, 8L));
        check(set_(handle.get(), CURLOPT_SSL_VERIFYPEER, 1L));
        check(set_(handle.get(), CURLOPT_SSL_VERIFYHOST, 2L));
        check(set_(handle.get(), CURLOPT_NOSIGNAL, 1L));
        check(set_(handle.get(), CURLOPT_FAILONERROR, 1L));
        check(set_(handle.get(), CURLOPT_CONNECTTIMEOUT, 15L));
        check(set_(handle.get(), CURLOPT_LOW_SPEED_LIMIT, 1L));
        check(set_(handle.get(), CURLOPT_LOW_SPEED_TIME, 30L));
        check(set_(handle.get(), CURLOPT_USERAGENT, "CyImageLab/0.2.1"));
        check(set_(handle.get(), CURLOPT_WRITEFUNCTION, &receive));
        check(set_(handle.get(), CURLOPT_WRITEDATA, &download));
        if (!ca_bundle.empty()) check(set_(handle.get(), CURLOPT_CAINFO, ca_bundle.c_str()));
        const auto status = perform_(handle.get());
        if (download.error) std::rethrow_exception(download.error);
        if (status != CURLE_OK && error[0]) throw Error(ErrorCode::io, std::string(error.data()));
        check(status);
        long code = 0;
        check(get_(handle.get(), CURLINFO_RESPONSE_CODE, &code));
        if (code != 200) throw Error(ErrorCode::io, "Model server returned HTTP " + std::to_string(code) + ".");
    }

private:
    void check(CURLcode code) const {
        if (code != CURLE_OK) throw Error(ErrorCode::io, std::string("libcurl: ") + message_(code));
    }

    detail::SharedLibrary library_;
    decltype(&curl_global_init) global_init_;
    decltype(&curl_global_cleanup) global_cleanup_;
    decltype(&curl_easy_init) init_;
    decltype(&curl_easy_cleanup) cleanup_;
    decltype(&curl_easy_setopt) set_;
    decltype(&curl_easy_perform) perform_;
    decltype(&curl_easy_getinfo) get_;
    decltype(&curl_easy_strerror) message_;
};

} // namespace

ModelFetcher make_curl_fetcher(std::filesystem::path library, std::filesystem::path ca_bundle) {
    const auto runtime = std::make_shared<Curl>(library);
    const auto bundle = ca_bundle.empty() ? std::u8string{} : std::filesystem::absolute(ca_bundle).u8string();
    return [runtime, file = std::string(bundle.begin(), bundle.end())](std::string_view url, const DownloadSink& sink) {
        runtime->get(url, sink, file);
    };
}

} // namespace cyimagelab
#else
namespace cyimagelab {

ModelFetcher make_curl_fetcher(std::filesystem::path, std::filesystem::path) {
    throw Error(ErrorCode::unavailable, "Build CyImageLab with CYIMAGELAB_WITH_CURL to use libcurl.");
}

} // namespace cyimagelab
#endif
