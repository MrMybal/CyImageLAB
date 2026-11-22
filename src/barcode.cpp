#include <cyimagelab/tools.hpp>

#ifdef CYIMAGELAB_WITH_ZXING
#include "detail.hpp"

#include <ZXing/ReadBarcode.h>

#include <algorithm>
#include <limits>
#endif

namespace cyimagelab {
#ifdef CYIMAGELAB_WITH_ZXING
namespace {

class BarcodeAnalyzer final : public Analyzer {
public:
    std::string_view id() const noexcept override { return "zxing"; }
    Task task() const noexcept override { return Task::barcode; }
    bool needs_pixels() const noexcept override { return true; }

    AnalysisResult analyze(const AnalysisContext& context) const override {
        const auto& pixels = *context.pixels;
        if (pixels.width > static_cast<std::size_t>(std::numeric_limits<int>::max()) ||
            pixels.height > static_cast<std::size_t>(std::numeric_limits<int>::max())) {
            throw Error(ErrorCode::limit, "Image dimensions exceed ZXing limits.");
        }
        const auto width = static_cast<int>(pixels.width);
        const auto height = static_cast<int>(pixels.height);
        const auto gray = detail::grayscale8(pixels);
        const auto codes = ZXing::ReadBarcodes(ZXing::ImageView(gray.data(), width, height, ZXing::ImageFormat::Lum));
        AnalysisResult result;
        for (const auto& code : codes) {
            if (!code.isValid()) continue;
            int min_x = width - 1, min_y = height - 1, max_x = 0, max_y = 0;
            for (const auto& point : code.position()) {
                const auto x = std::clamp(point.x, 0, width - 1);
                const auto y = std::clamp(point.y, 0, height - 1);
                min_x = std::min(min_x, x);
                min_y = std::min(min_y, y);
                max_x = std::max(max_x, x);
                max_y = std::max(max_y, y);
            }
            const Region box{static_cast<std::size_t>(min_x), static_cast<std::size_t>(min_y),
                             static_cast<std::size_t>(max_x - min_x + 1), static_cast<std::size_t>(max_y - min_y + 1)};
            const auto number = std::to_string(result.findings.size());
            result.findings.push_back({"barcode." + number, code.text(), box, {}, {}});
            result.fields.push_back({"barcode." + number + ".format", ZXing::ToString(code.format()), {}});
            std::string hex;
            static constexpr std::string_view alphabet = "0123456789abcdef";
            for (const auto byte : code.bytes()) {
                hex += alphabet[byte >> 4];
                hex += alphabet[byte & 15];
            }
            result.fields.push_back({"barcode." + number + ".bytes_hex", std::move(hex), {}});
        }
        return result;
    }
};

} // namespace
#endif

std::shared_ptr<const Analyzer> make_barcode_analyzer() {
#ifdef CYIMAGELAB_WITH_ZXING
    return std::make_shared<BarcodeAnalyzer>();
#else
    throw Error(ErrorCode::unavailable, "Build CyImageLab with CYIMAGELAB_WITH_ZXING to use the barcode analyzer.");
#endif
}

} // namespace cyimagelab
