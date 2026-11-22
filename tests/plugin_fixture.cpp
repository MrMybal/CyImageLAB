#include <cyimagelab/plugin_abi.h>

#define TEXT(value) cyil_string_v1{value, sizeof(value) - 1}

static uint32_t CYIL_PLUGIN_CALL inspect(void*, const cyil_analysis_v1* input, const cyil_writer_v1* out) {
    if (!input || !input->image || !input->image->pixels || !input->reference || !input->reference->pixels) {
        out->diagnostic(out->host, TEXT("Decoded original and reference required."));
        return CYIL_STATUS_INCONCLUSIVE;
    }
    const auto original = input->image->pixels;
    const auto reference = input->reference->pixels;
    if (original->sample_type != CYIL_SAMPLE_U8 || reference->sample_type != CYIL_SAMPLE_U8 ||
        original->sample_count != 4 || reference->sample_count != 4) return CYIL_STATUS_UNSUPPORTED;
    const auto* first = static_cast<const uint8_t*>(original->samples);
    const auto* second = static_cast<const uint8_t*>(reference->samples);
    float values[4]{};
    for (uint64_t i = 0; i < 4; ++i) values[i] = static_cast<float>(first[i]) - second[i];
    const cyil_byte_range_v1 header{0, 2};
    const cyil_region_v1 region{0, 0, 2, 2};
    const double score = 1.0;
    if (out->field(out->host, TEXT("test.format"), input->image->format, &header) ||
        out->finding(out->host, TEXT("test.finding"), TEXT("ABI fixture"), &region, nullptr, &score) ||
        out->map(out->host, TEXT("test.difference"), 2, 2, values, 4)) return CYIL_STATUS_FAILED;
    return CYIL_STATUS_COMPLETED;
}

static uint32_t CYIL_PLUGIN_CALL invalid_output(void*, const cyil_analysis_v1*, const cyil_writer_v1* out) {
    const float value = 1.0f;
    out->map(out->host, TEXT("test.invalid"), 2, 2, &value, 1);
    return CYIL_STATUS_COMPLETED;
}

extern "C" CYIL_PLUGIN_EXPORT const cyil_plugin_v1* CYIL_PLUGIN_CALL cyimagelab_get_plugin_v1(void) {
    static const cyil_analyzer_v1 tools[]{
        {sizeof(cyil_analyzer_v1), CYIL_TASK_FORENSIC, CYIL_NEEDS_PIXELS | CYIL_NEEDS_REFERENCE_PIXELS,
         0, TEXT("fixture-difference"), nullptr, inspect},
        {sizeof(cyil_analyzer_v1), CYIL_TASK_FORENSIC, 0, 0, TEXT("fixture-invalid"), nullptr, invalid_output}
    };
    static const cyil_plugin_v1 plugin{sizeof(cyil_plugin_v1), CYIL_PLUGIN_ABI_V1, TEXT("abi-fixture"), tools, 2};
    return &plugin;
}
