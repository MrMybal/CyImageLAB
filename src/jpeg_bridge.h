#ifndef CYIMAGELAB_JPEG_BRIDGE_H
#define CYIMAGELAB_JPEG_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { CY_JPEG_OK, CY_JPEG_MALFORMED, CY_JPEG_LIMIT, CY_JPEG_MEMORY };

typedef struct {
    size_t width;
    size_t height;
    unsigned sample_x;
    unsigned sample_y;
    uint16_t quantization[64];
    int16_t* data;
} CyJpegComponent;

typedef struct {
    size_t width;
    size_t height;
    size_t count;
    int luminance_first;
    CyJpegComponent components[4];
} CyJpegCoefficients;

int cy_read_jpeg_coefficients(const uint8_t* source, unsigned long source_size, size_t max_pixels,
                              size_t max_coefficients, CyJpegCoefficients* output, char* diagnostic, size_t diag_size);
void cy_free_jpeg_coefficients(CyJpegCoefficients* coefficients);

#ifdef __cplusplus
}
#endif
#endif
