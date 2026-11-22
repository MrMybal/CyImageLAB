#ifndef CYIMAGELAB_PLUGIN_ABI_H
#define CYIMAGELAB_PLUGIN_ABI_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#if defined(_WIN32)
#define CYIL_PLUGIN_EXPORT __declspec(dllexport)
#define CYIL_PLUGIN_CALL __cdecl
#else
#define CYIL_PLUGIN_EXPORT __attribute__((visibility("default")))
#define CYIL_PLUGIN_CALL
#endif

#define CYIL_PLUGIN_ABI_V1 1u
#define CYIL_PLUGIN_ENTRY_V1 "cyimagelab_get_plugin_v1"

enum {
    CYIL_TASK_METADATA = 0, CYIL_TASK_PROVENANCE, CYIL_TASK_MANIPULATION,
    CYIL_TASK_CAMERA, CYIL_TASK_SYNTHETIC, CYIL_TASK_HIDDEN_DATA,
    CYIL_TASK_BARCODE, CYIL_TASK_OCR, CYIL_TASK_VISION, CYIL_TASK_FORENSIC
};
enum {
    CYIL_STATUS_COMPLETED = 0, CYIL_STATUS_UNAVAILABLE, CYIL_STATUS_UNSUPPORTED,
    CYIL_STATUS_INCONCLUSIVE, CYIL_STATUS_FAILED
};
enum { CYIL_SAMPLE_U8 = 1, CYIL_SAMPLE_U16, CYIL_SAMPLE_F32 };
enum { CYIL_NEEDS_PIXELS = 1u, CYIL_NEEDS_REFERENCE_PIXELS = 2u };

typedef struct cyil_string_v1 {
    const char* data;
    uint64_t size; /* UTF-8 bytes, excluding any terminating zero */
} cyil_string_v1;

typedef struct cyil_region_v1 { uint64_t x, y, width, height; } cyil_region_v1;
typedef struct cyil_byte_range_v1 { uint64_t offset, length; } cyil_byte_range_v1;

typedef struct cyil_pixels_v1 {
    uint64_t width, height, channels, frame;
    uint32_t sample_type;
    uint32_t reserved;
    const void* samples; /* interleaved, row-major, original sample type */
    uint64_t sample_count;
    const cyil_string_v1* channel_names; /* optional; channels entries when present */
} cyil_pixels_v1;

typedef struct cyil_image_v1 {
    cyil_string_v1 name, format, sha256;
    const uint8_t* bytes;
    uint64_t byte_count;
    const cyil_pixels_v1* pixels; /* null if unrequested or unavailable */
} cyil_image_v1;

typedef struct cyil_analysis_v1 {
    uint32_t struct_size;
    uint32_t reserved;
    const cyil_image_v1* image;
    const cyil_image_v1* reference; /* optional */
} cyil_analysis_v1;

typedef struct cyil_writer_v1 {
    uint32_t struct_size;
    uint32_t reserved;
    void* host;
    /* Optional metadata pointers may be null. Zero return indicates success. */
    int32_t (CYIL_PLUGIN_CALL *field)(void*, cyil_string_v1 name, cyil_string_v1 value, const cyil_byte_range_v1*);
    int32_t (CYIL_PLUGIN_CALL *finding)(void*, cyil_string_v1 id, cyil_string_v1 description,
                                      const cyil_region_v1*, const cyil_byte_range_v1*, const double* score);
    int32_t (CYIL_PLUGIN_CALL *map)(void*, cyil_string_v1 name, uint64_t width, uint64_t height,
                                  const float* row_major_values, uint64_t value_count);
    int32_t (CYIL_PLUGIN_CALL *diagnostic)(void*, cyil_string_v1 message);
} cyil_writer_v1;

typedef uint32_t (CYIL_PLUGIN_CALL *cyil_analyze_v1)(void* user, const cyil_analysis_v1*, const cyil_writer_v1*);

typedef struct cyil_analyzer_v1 {
    uint32_t struct_size;
    uint32_t task;
    uint32_t flags;
    uint32_t reserved;
    cyil_string_v1 id;
    void* user;
    cyil_analyze_v1 analyze;
} cyil_analyzer_v1;

typedef struct cyil_plugin_v1 {
    uint32_t struct_size;
    uint32_t abi_version;
    cyil_string_v1 id;
    const cyil_analyzer_v1* analyzers;
    uint64_t analyzer_count;
} cyil_plugin_v1;

typedef const cyil_plugin_v1* (CYIL_PLUGIN_CALL *cyil_get_plugin_fn_v1)(void);
/* Export this entry point from the plugin. Descriptors live until the module is unloaded. */
#if defined(CYIL_BUILD_PLUGIN)
CYIL_PLUGIN_EXPORT const cyil_plugin_v1* CYIL_PLUGIN_CALL cyimagelab_get_plugin_v1(void);
#endif

#ifdef __cplusplus
}
#endif
#endif
