#include <cyimagelab/cyimagelab.hpp>
#include <cyimagelab/embedded.hpp>
#include <cyimagelab/forensic.hpp>
#include <cyimagelab/jpeg_forensic.hpp>
#include <cyimagelab/onnx.hpp>
#include <cyimagelab/sensor.hpp>
#include <cyimagelab/vision.hpp>
#include <cyimagelab/visual_index.hpp>
#include <cyimagelab/tools.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numbers>
#include <random>
#include <thread>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace {

using namespace cyimagelab;

void require(bool condition, std::string_view message) {
    if (!condition) throw std::runtime_error(std::string(message));
}

template<class Function>
void expect(ErrorCode code, Function run) {
    try {
        run();
    } catch (const Error& error) {
        if (error.code() == code) return;
        throw;
    }
    throw std::runtime_error("Expected a CyImageLab error.");
}

std::vector<std::uint8_t> png() {
    return {
        0x89, 0x50, 0x4e, 0x47, 0x0d, 0x0a, 0x1a, 0x0a, 0x00, 0x00, 0x00, 0x0d, 0x49, 0x48, 0x44, 0x52,
        0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x00, 0x01, 0x08, 0x00, 0x00, 0x00, 0x00, 0xc6, 0x6b, 0xb0,
        0x9f, 0x00, 0x00, 0x00, 0x0e, 0x74, 0x45, 0x58, 0x74, 0x43, 0x6f, 0x6d, 0x6d, 0x65, 0x6e, 0x74,
        0x00, 0x73, 0x61, 0x6d, 0x70, 0x6c, 0x65, 0xc9, 0x03, 0x5b, 0x0f, 0x00, 0x00, 0x00, 0x0e, 0x49,
        0x44, 0x41, 0x54, 0x78, 0x9c, 0x63, 0x10, 0x11, 0x15, 0x01, 0x01, 0x51, 0x00, 0x02, 0xe1, 0x00,
        0xa3, 0xe7, 0x31, 0x53, 0x69, 0x00, 0x00, 0x00, 0x00, 0x49, 0x45, 0x4e, 0x44, 0xae, 0x42, 0x60,
        0x82
    };
}

const AnalysisResult& find_result(const Report& report, Task task) {
    const auto result = std::ranges::find(report.results, task, &AnalysisResult::task);
    require(result != report.results.end(), "Missing analysis result.");
    return *result;
}

void test_image() {
    const std::array<std::uint8_t, 3> abc{'a', 'b', 'c'};
    require(sha256(abc) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", "SHA-256 known vector.");
    auto bytes = png();
    const auto end = bytes.size();
    bytes.insert(bytes.end(), {0x50, 0x4b, 0x05, 0x06});
    const Image image(std::move(bytes), "misleading.jpg");
    require(image.format() == ImageFormat::png, "Identify by signature.");
    const auto inspection = inspect_file(image);
    require(inspection.warnings.empty() && inspection.trailing && inspection.trailing->offset == end &&
            inspection.trailing->length == 4, "PNG structure and byte trailer.");
    require(inspection.fields.back().value == "sample", "PNG textual metadata.");
    auto changed = png();
    changed[49] ^= 1;
    require(!inspect_file(Image(std::move(changed))).warnings.empty(), "Detect checksum mismatch.");

    const Engine engine;
    const auto pixels = engine.decode(image);
    require(pixels.width == 8 && pixels.height == 1 && pixels.channels == 1, "Decode PNG.");
    require(extract_bits(pixels, 0, 0) == std::vector<std::uint8_t>{0x41}, "Recover LSB byte.");
    BitStreamOptions bit_options;
    bit_options.packing = BitPacking::least_significant_first;
    require(extract_bits(pixels, bit_options) == std::vector<std::uint8_t>{0x82}, "Reverse bit packing.");
    ImageTensorOptions input;
    input.width = 8;
    input.height = 1;
    const auto tensor = prepare_image_tensor(pixels, input);
    require(tensor.shape == std::vector<std::int64_t>{1, 3, 1, 8} &&
            tensor.values[1] == tensor.values[9] && tensor.values[1] == tensor.values[17],
            "Expand grayscale to an RGB model tensor.");
    require(noise_residual(pixels).values.size() == 8 && jpeg_error_levels(pixels).values.size() == 8,
            "Generate forensic maps.");
    require(std::ranges::all_of(difference(pixels, pixels).values, [](float value) { return value == 0.0f; }),
            "Identical pixels produce zero differences.");
    const auto report = engine.analyze(image);
    require(find_result(report, Task::synthetic).status == Status::unavailable, "Expose a missing provider.");
    require(find_result(report, Task::metadata).findings.front().bytes.has_value(), "Preserve byte-range evidence.");
    const auto json = report_json(report, false);
    require(json.find("\"schema_version\":1") != std::string::npos && json.find("\"values\"") == std::string::npos,
            "Serialize report without map samples.");
    DecodeOptions limited;
    limited.limits.max_pixels = 7;
    expect(ErrorCode::limit, [&] { (void)engine.decode(image, limited); });

    const Image jpeg({0xff, 0xd8, 0xff, 0xfe, 0, 4, 'O', 'K', 0xff, 0xd9, 'A'});
    const auto jpeg_info = inspect_file(jpeg);
    require(jpeg_info.trailing && jpeg_info.trailing->offset == 10 && jpeg_info.fields.front().value == "OK",
            "JPEG comment and trailer.");
    const auto scans = inspect_file(Image({0xff, 0xd8, 0xff, 0xda, 0, 2, 0x55, 0xff, 0,
                                           0xff, 0xd0, 0x66, 0xff, 0xd9}));
    const auto scan = std::ranges::find(scans.segments, "JPEG scan data", &Segment::type);
    require(scan != scans.segments.end() && scan->bytes.offset == 6 && scan->bytes.length == 6,
            "Expose JPEG entropy data, including stuffed bytes and restart markers.");

    const Image webp({'R','I','F','F',24,0,0,0,'W','E','B','P','V','P','8','X',10,0,0,0,
                      0,0,0,0,63,0,0,31,0,0,0x3d,0x10,0x11});
    const auto riff = inspect_file(webp);
    require(riff.segments.size() == 2 && riff.warnings.size() == 1 && riff.fields[1].value == "64"
            && riff.trailing && riff.trailing->offset == 32 && riff.trailing->length == 1,
            "Parse WebP RIFF bounds, canvas width, truncated chunk header and appended bytes.");
    const Image gif({'G','I','F','8','9','a',1,0,1,0,0x80,0,0,0,0,0,0xff,0xff,0xff,
                     0x21,0xfe,1,'x',0,0x2c,0,0,0,0,1,0,1,0,0,2,2,0x44,0x01,0,0x3b,'x'});
    const auto blocks = inspect_file(gif);
    require(blocks.warnings.empty() && blocks.trailing && blocks.trailing->length == 1
            && std::ranges::any_of(blocks.segments, [](const auto& segment) { return segment.type == "GIF image data"; }),
            "Parse GIF subblocks, an LZW stream and extra data after the trailer.");
}

void test_pixels() {
    Pixels pixels;
    pixels.width = 16;
    pixels.height = 8;
    pixels.channels = 1;
    std::vector<std::uint8_t> data(128);
    for (std::size_t y = 0; y < 8; ++y) {
        for (std::size_t x = 0; x < 16; ++x) data[y * 16 + x] = static_cast<std::uint8_t>(60 + (x % 8 * 37 + y * 19) % 125);
    }
    pixels.samples = std::move(data);
    require(repeated_blocks(pixels).size() == 1, "Exact duplicate region detected.");
    const std::array references{pixels, pixels};
    const auto fingerprint = estimate_camera_fingerprint(references);
    require(fingerprint.reference_count == 2 && camera_correlation(pixels, fingerprint) > 0.8,
            "Correlate a controlled aligned signal.");
}

void test_advanced_forensic() {
    Pixels pixels;
    pixels.width = pixels.height = 64;
    pixels.channels = 1;
    std::vector<float> samples(64 * 64);
    for (std::size_t i = 0; i < samples.size(); ++i)
        samples[i] = static_cast<float>(0.5 + 0.3 * std::cos(2 * std::numbers::pi * static_cast<double>(i % 64) / 8));
    pixels.samples = samples;
    const auto spectrum = analyze_frequency(pixels);
    require(spectrum.source.width == 64 && !spectrum.peaks.empty() &&
            std::abs(spectrum.peaks.front().x_cycles_per_pixel - 0.125) < 0.001 &&
            spectrum.peaks.front().y_cycles_per_pixel == 0, "Recover a known Fourier frequency.");
    const auto periodicity = measure_resampling_periodicity(pixels);
    require(std::ranges::any_of(periodicity, [](const auto& signal) {
        return signal.across_columns && signal.period == 4 && signal.correlation > 0.99;
    }), "Measure the known energy periodicity.");
    for (std::size_t i = 0; i < samples.size(); ++i) samples[i] = (i / 8 % 2) ? 0.8f : 0.2f;
    pixels.samples = samples;
    const auto grid = measure_block_grid(pixels);
    require(grid.horizontal[0] > 0.5 && grid.horizontal[1] == 0, "Find the origin of the eight-pixel grid.");
    const std::array qualities{75, 90};
    const auto sweep = sweep_jpeg_recompression(pixels, qualities);
    require(sweep.mean_error.size() == 2 && sweep.best_quality.values.size() == 4096 &&
            std::ranges::all_of(sweep.error_spread.values, [](auto value) { return value >= 0; }), "JPEG quality sweep.");
    expect(ErrorCode::invalid_argument, [&] { (void)sweep_jpeg_recompression(pixels, std::array{90, 75}); });
}

void test_camera_pce() {
    std::mt19937 random(8410);
    const auto sample = [&](std::size_t side) {
        Pixels image;
        image.width = image.height = side;
        image.channels = 1;
        std::vector<float> values(side * side);
        for (auto& value : values) value = 0.4f + static_cast<float>(random() % 100) / 500.0f;
        image.samples = std::move(values);
        return image;
    };
    const auto enrolled = sample(112);
    const auto unrelated = sample(112);
    const auto fingerprint = estimate_camera_fingerprint(std::array{enrolled, enrolled});
    const auto other = estimate_camera_fingerprint(std::array{unrelated, unrelated});
    auto query = sample(88);
    const auto& original = std::get<std::vector<float>>(enrolled.samples);
    auto& cropped = std::get<std::vector<float>>(query.samples);
    for (std::size_t y = 0; y < 88; ++y) {
        std::copy_n(original.begin() + (y + 9) * 112 + 16, 88, cropped.begin() + y * 88);
    }
    const PceOptions options{64, 8};
    const auto matching = match_camera_pce(query, fingerprint, options);
    require(matching.shift_x == 4 && matching.shift_y == -3 && matching.correlation > 0.95 &&
            matching.pce > 10 * std::abs(match_camera_pce(query, other, options).pce),
            "PCE localizes a known crop and separates independent patterns.");
}

void test_jpeg_forensics(const std::filesystem::path& work) {
    JpegComponent component{3, 3, 1, 1, {}, std::vector<std::int16_t>(3 * 3 * 64)};
    component.quantization.fill(3);
    JpegCoefficients jpeg{24, 24, true, {component}};
    const auto blank = extract_dctr(jpeg, 2.0);
    require(blank.windows == 17 * 17 && blank.values.size() == dctr_feature_count, "DCTR dimensions.");
    for (std::size_t i = 0; i < blank.values.size(); ++i) {
        require(blank.values[i] == (i % 5 == 0 ? 1.0f : 0.0f), "Zero JPEG coefficients occupy bin zero.");
    }
    auto& blocks = jpeg.components.front().coefficients;
    for (std::size_t i = 1; i < blocks.size(); i += 64) blocks[i] = 8;
    const auto signal = extract_dctr(jpeg, 2.0);
    const std::array cover{blank, blank}, stego{signal, signal};
    const auto detector = fit_dctr_detector(cover, stego, "controlled-coefficient-test");
    require(score_dctr(blank, detector) < 0 && score_dctr(signal, detector) > 0,
            "DCTR classifier responds to a controlled coefficient change.");
    const auto file = work / "dctr-test.json";
    std::ofstream(file) << dctr_detector_json(detector);
    const auto restored = load_dctr_detector(file);
    require(score_dctr(signal, restored) == score_dctr(signal, detector), "DCTR model round trip.");
    require(analyze_double_jpeg(jpeg).shifted_grid_strength.values.size() == 1, "JPEG grid dimensions.");

    const Image invalid({0xff, 0xd8, 0xff, 0xd9});
#ifdef CYIMAGELAB_TEST_JPEG
    expect(ErrorCode::malformed, [&] { (void)read_jpeg_coefficients(invalid); });
#else
    expect(ErrorCode::unavailable, [&] { (void)read_jpeg_coefficients(invalid); });
#endif
}

void test_registration() {
    Pixels reference;
    reference.width = reference.height = 128;
    reference.channels = 4;
    reference.channel_names = {"R", "G", "B", "A"};
    reference.samples = std::vector<std::uint8_t>(128 * 128 * 4, 200);
#ifdef CYIMAGELAB_TEST_OPENCV
    auto edited = reference;
    auto& values = std::get<std::vector<std::uint8_t>>(edited.samples);
    values[3] = 150;
    const auto comparison = compare_aligned(edited, reference);
    require(comparison.overlap.values.front() == 1 && comparison.difference.values.front() > 0.04f &&
            comparison.difference.values[1] == 0.0f && comparison.aligned_reference.values.front() > 0.7f,
            "Register an identical luminance raster and report the changed channel.");
#else
    expect(ErrorCode::unavailable, [&] { (void)compare_aligned(reference, reference); });
#endif
}

void test_sensor_consistency() {
    constexpr std::size_t side = 192;
    auto rgb = Pixels{side, side, 3, std::vector<float>(side * side * 3), {"R", "G", "B"}};
    auto& samples = std::get<std::vector<float>>(rgb.samples);
    std::mt19937 random(249);
    std::vector<float> scene(side * side);
    for (auto& value : scene) value = 0.25f + static_cast<float>(random() % 1000) / 2000;
    for (std::size_t y = 1; y + 1 < side; ++y) {
        for (std::size_t x = 1; x + 1 < side; ++x) {
            const auto i = y * side + x;
            const bool sampled = (x + y) % 2 == (x < 96 ? 0 : 1);
            samples[3 * i + 1] = sampled ? scene[i] :
                (scene[i - 1] + scene[i + 1] + scene[i - side] + scene[i + side]) * 0.25f;
        }
    }
    const auto bayer = analyze_bayer_consistency(rgb);
    require(bayer.green_phase.width == 3 && bayer.green_phase.values[3] > 0.5f &&
        bayer.green_phase.values[5] < -0.5f && bayer.support.values[5] > 0.5f,
        "Detect a controlled Bayer interpolation phase change.");

    for (std::size_t y = 1; y + 1 < side; ++y) {
        for (std::size_t x = 1; x + 1 < side; ++x) {
            const auto i = y * side + x;
            samples[3 * i] = scene[i - 1];
            samples[3 * i + 1] = scene[i];
            samples[3 * i + 2] = (x >= 128 && y >= 128) ? scene[i] : scene[i + side];
        }
    }
    const auto optics = analyze_chromatic_consistency(rgb);
    require(optics.support.values[4] == 1 && std::abs(optics.red_shift_x.values[4] - 1.0f) < 0.1f &&
        std::abs(optics.blue_shift_y.values[4] + 1.0f) < 0.1f && optics.model_residual.values[8] > 0.5f,
        "Recover subchannel offsets and an inconsistent optical tile.");
}

void test_previews_and_hash() {
    const Image image(png());
    const ProcessRunner tool = [&](const ProcessRequest& request) {
        require(std::ranges::equal(request.input, image.bytes()), "The preview tool receives original bytes.");
        const std::string json = R"([{"IFD1:ThumbnailImage":"base64:/9j/2Q=="}])";
        return ProcessResult{0, {json.begin(), json.end()}, {}};
    };
    const auto entries = read_embedded_previews(image, "fake-exiftool", tool);
    require(entries.size() == 1 && entries.front().kind == EmbeddedKind::thumbnail &&
            entries.front().encoded && entries.front().encoded->format() == ImageFormat::jpeg,
            "Import an embedded preview without replacing the source image.");

    Pixels pixels;
    pixels.width = pixels.height = 64;
    pixels.channels = 1;
    std::vector<std::uint8_t> data(64 * 64);
    for (std::size_t y = 0; y < 64; ++y) {
        for (std::size_t x = 0; x < 64; ++x) {
            data[y * 64 + x] = static_cast<std::uint8_t>(30 + ((x * x + 31 * y) % 180));
        }
    }
    pixels.samples = std::move(data);
    const auto pdq = perceptual_hash(pixels);
    require(pdq.quality > 20 && perceptual_distance(pdq, pdq) == 0, "PDQ hash and quality.");
    VisualIndex index;
    index.add("original", pixels);
    const auto matches = index.search(pixels);
    require(matches.size() == 1 && matches.front().id == "original" && matches.front().distance == 0, "Search an in-memory index.");
    require(compare_embedded_preview(pixels, pixels).mean_difference == 0, "Preview comparison on the same grid.");
}

void test_vision(const std::filesystem::path& cache) {
    const std::array<std::uint8_t, 3> bytes{1, 7, 3};
    const ModelArtifact artifact{"test-vision", "1", "weights", "https://example.invalid/weights", sha256(bytes),
                                 bytes.size(), "MIT"};
    const ModelStore models(cache);
    (void)models.install(artifact, [&](auto, const auto& sink) { sink(bytes); });
    const LocalModelProfile primary{artifact.id, "1", LocalModelBackend::florence2, {artifact}};
    const LocalModelProfile sam{"test-sam", "1", LocalModelBackend::sam2, {artifact}};
    auto calls = 0;
    const LocalModelRuntime runtime{"python.exe", "worker.py", [&](const auto& process) {
        require(process.input[0] == 'P' && process.input[1] == '6', "Use an RGB raster on the worker boundary.");
        const std::string output = (calls++ == 0) ?
            R"({"schema_version":1,"caption":"A scene","annotations":[{"label":"object","bbox":[-1,0,6.2,1]}]})" :
            R"({"schema_version":1,"annotations":[{"label":"object","bbox":[0,0,7,1],"mask_rle":[2,3,3]}]})";
        return ProcessResult{0, {output.begin(), output.end()}, {}};
    }};
    Engine engine;
    engine.add_analyzer(make_vision_analyzer(primary, runtime, {}, sam));
    const auto report = engine.analyze(Image(png()), {.tasks = {Task::vision}, .models = &models});
    const auto& result = find_result(report, Task::vision);
    require(result.status == Status::completed && result.vision && result.vision->caption == "A scene", "Import caption.");
    const auto& annotation = result.vision->annotations.front();
    require(annotation.region->width == 7 && annotation.mask && annotation.mask->runs.size() == 3, "Clamp box and attach mask.");
    require(report_json(report).find("rle-row-major-background-first") != std::string::npos &&
            report_json(report, false).find("\"runs\"") == std::string::npos, "Control mask serialization.");
}

void test_models(const std::filesystem::path& path) {
    const auto payload = std::array<std::uint8_t, 4>{42, 18, 13, 19};
    ModelArtifact artifact{"test-model", "1", "weights.onnx", "https://example.invalid/weights.onnx",
                           sha256(payload), payload.size(), "MIT"};
    const ModelStore store(path);
    expect(ErrorCode::integrity, [&] {
        (void)store.install(artifact, [](auto, const auto& sink) {
            const std::array<std::uint8_t, 4> invalid{};
            sink(invalid);
        });
    });
    require(!store.locate(artifact), "Reject an invalid model download.");

    Engine engine;
    engine.add_analyzer(make_model_analyzer("test-inference", Task::synthetic, {artifact}, [](const auto& ctx, auto files) {
        require(ctx.pixels && files.size() == 1 && std::filesystem::is_regular_file(files.front()), "Verified model context.");
        AnalysisResult result;
        result.findings.push_back({"test-score", "Test score", {}, {}, 0.25});
        return result;
    }));
    AnalysisOptions options;
    options.models = &store;
    options.tasks = {Task::synthetic};
    const Image image(png());
    require(find_result(engine.analyze(image, options), Task::synthetic).status == Status::unavailable,
            "Analysis never downloads implicitly.");
    const auto installed = store.install(artifact, [&](auto, const auto& sink) {
        sink(std::span(payload).first(2));
        sink(std::span(payload).last(2));
    });
    require(store.locate(artifact) == installed && store.install(artifact, {}) == installed, "Reuse verified cache.");
    require(find_result(engine.analyze(image, options), Task::synthetic).findings.front().score == 0.25,
            "Invoke inference with verified external model.");
    std::ofstream(installed, std::ios::binary).write("xxxx", 4);
    require(!store.locate(artifact), "Detect corrupted cached artifact.");
    require(store.install(artifact, [&](auto, const auto& sink) { sink(payload); }) == installed,
            "Repair corrupted cached artifact.");
}

void test_adapters() {
    const Image image(png());
    Engine engine;
    engine.add_analyzer(make_exiftool_analyzer("exiftool.exe", [&](const auto& request) {
        require(std::ranges::equal(request.input, image.bytes()), "ExifTool receives original bytes.");
        const std::string output = R"([{"SourceFile":"-","IFD0:Make":"CyImageLab fixture"}])";
        return ProcessResult{0, {output.begin(), output.end()}, {}};
    }));
    engine.add_analyzer(make_tesseract_analyzer("tesseract.exe", [&](const auto& request) {
        require(request.input.size() > 2 && request.input[0] == 'P' && request.input[1] == '5', "Tesseract input is rasterized.");
        const std::string output = "level\tpage_num\n5\t1\t1\t1\t1\t1\t0\t0\t6\t1\t98.5\tCyImageLab\n";
        return ProcessResult{0, {output.begin(), output.end()}, {}};
    }));
    engine.add_analyzer(make_c2pa_analyzer("c2patool.exe", [](const auto&) {
        const std::string output = R"({
          "active_manifest":"m","validation_state":"Trusted",
          "manifests":{"m":{"assertions":[{"label":"c2pa.actions.v2","data":{
            "actions":[{"action":"c2pa.created","digitalSourceType":"http://cv.iptc.org/newscodes/digitalsourcetype/trainedAlgorithmicMedia"}]
          }}]}}
        })";
        return ProcessResult{0, {output.begin(), output.end()}, {}};
    }));
    const auto report = engine.analyze(image);
    require(std::ranges::any_of(report.results, [](const auto& result) {
        return result.analyzer == "exiftool" && result.fields.front().value == "CyImageLab fixture";
    }), "Import ExifTool JSON.");
    require(find_result(report, Task::ocr).findings.front().region->width == 6, "Import OCR bounding box.");
    const auto& provenance = find_result(report, Task::provenance);
    require(std::ranges::any_of(provenance.fields, [](const auto& field) {
        return field.name == "manifest.declared_source_type" && field.value.ends_with("trainedAlgorithmicMedia");
    }), "Expose the source type declared by the active manifest.");
    auto summary = summarize_origin(report);
    require(summary.credential == CredentialStatus::trusted && summary.verdict == OriginVerdict::declared_generation,
            "Only report an authenticated generation declaration with a verified C2PA action.");
    auto invalid = report;
    for (auto& result : invalid.results) {
        if (result.analyzer != "c2patool") continue;
        for (auto& field : result.fields) if (field.name == "validation_state") field.value = "Invalid";
    }
    summary = summarize_origin(invalid);
    require(summary.credential == CredentialStatus::invalid && summary.verdict == OriginVerdict::insufficient,
            "An invalid credential cannot establish AI generation.");
    AnalysisOptions individual;
    individual.analyzers = {"c2patool"};
    const auto one = engine.analyze(image, individual);
    require(one.results.size() == 1 && one.results.front().analyzer == "c2patool",
            "Select an individual analyzer by ID without running a full task or unrelated analyzers.");
}

#ifdef _WIN32
void test_long_image_path(const std::filesystem::path& work) {
    auto directory = work;
    while (directory.native().size() < 280) directory /= "portable-workspace-component";
    auto extended = std::filesystem::path(L"\\\\?\\" + directory.native());
    std::filesystem::create_directories(extended);
    const auto filename = std::filesystem::path(std::u8string(u8"image référence.png"));
    const auto bytes = png();
    { std::ofstream file(extended / filename, std::ios::binary);
      file.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size())); }
    const auto image = Image::open(directory / filename);
    require(image.digest() == sha256(bytes), "Read images from a relocated portable workspace beyond MAX_PATH.");
    const auto expected_name = filename.u8string();
    require(image.name() == std::string(expected_name.begin(), expected_name.end()), "Preserve UTF-8 filenames in long-path reports.");
    std::filesystem::remove_all(std::filesystem::path(L"\\\\?\\" + work.native()));
}

void test_native(const std::filesystem::path& executable) {
    const auto runner = native_process_runner();
    const std::array<std::uint8_t, 5> bytes{0, 13, 10, 26, 255};
    const ProcessRequest echo{executable, {"--echo", "a b", "quoted\"value", "trailing\\"}, bytes};
    const auto response = runner(echo);
    require(response.exit_code == 0 && std::ranges::equal(response.output, bytes), "Native command argv and binary streams.");
    ProcessRequest timeout{executable, {"--slow"}, {}};
    timeout.timeout = std::chrono::milliseconds(30);
    expect(ErrorCode::limit, [&] { (void)runner(timeout); });
    const auto cancelled = native_process_runner([] { return true; });
    expect(ErrorCode::unavailable, [&] { (void)cancelled({executable, {"--slow"}, {}}); });
}
#endif

} // namespace

int main(int argc, char** argv) {
#ifdef _WIN32
    if (argc > 1 && std::string_view(argv[1]) == "--echo") {
        if (argc != 5 || std::string_view(argv[2]) != "a b" || std::string_view(argv[3]) != "quoted\"value" ||
            std::string_view(argv[4]) != "trailing\\") return 2;
        _setmode(_fileno(stdin), _O_BINARY);
        _setmode(_fileno(stdout), _O_BINARY);
        std::cout << std::cin.rdbuf();
        return 0;
    }
    if (argc > 1 && std::string_view(argv[1]) == "--slow") {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        return 0;
    }
#endif
    const auto work = std::filesystem::current_path() / ("cyimagelab-test-" + std::to_string(std::random_device{}()));
    bool created = false;
    try {
        created = std::filesystem::create_directory(work);
        require(created, "Create temporary model store.");
        test_image();
        test_pixels();
        test_advanced_forensic();
        test_camera_pce();
        test_jpeg_forensics(work);
        test_registration();
        test_sensor_consistency();
        test_previews_and_hash();
        test_models(work);
        test_vision(work);
        test_adapters();
#ifdef CYIMAGELAB_TEST_CURL
        const auto fetch = native_https_fetcher();
        expect(ErrorCode::invalid_argument, [&] { fetch("http://127.0.0.1/model", [](auto) {}); });
#endif
#ifdef _WIN32
        test_native(std::filesystem::absolute(argv[0]));
        test_long_image_path(work);
#endif
        std::filesystem::remove_all(work);
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        std::error_code ignored;
        if (created) std::filesystem::remove_all(work, ignored);
        return 1;
    }
}
