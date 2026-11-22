#include "jpeg_bridge.h"

#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <jpeglib.h>

typedef struct {
    struct jpeg_error_mgr base;
    jmp_buf* jump;
    char message[JMSG_LENGTH_MAX];
} DecoderError;

typedef struct {
    struct jpeg_decompress_struct codec;
    DecoderError error;
} Decoder;

static void jpeg_error(j_common_ptr codec) {
    DecoderError* error = (DecoderError*)codec->err;
    (*codec->err->format_message)(codec, error->message);
    longjmp(*error->jump, 1);
}

static void jpeg_message(j_common_ptr codec, int level) {
    if (level < 0) jpeg_error(codec);
}

void cy_free_jpeg_coefficients(CyJpegCoefficients* coefficients) {
    size_t i;
    for (i = 0; i < 4; ++i) {
        free(coefficients->components[i].data);
        coefficients->components[i].data = NULL;
    }
}

static int read_components(Decoder* decoder, const uint8_t* source, unsigned long size, size_t max_pixels,
                           size_t max_coefficients, CyJpegCoefficients* output) {
    struct jpeg_decompress_struct* codec = &decoder->codec;
    size_t i, remaining = max_coefficients;
    jvirt_barray_ptr* arrays;
    jpeg_create_decompress(codec);
    jpeg_mem_src(codec, source, size);
    if (jpeg_read_header(codec, TRUE) != JPEG_HEADER_OK) return CY_JPEG_MALFORMED;
    if (!codec->image_width || !codec->image_height || codec->image_width > max_pixels / codec->image_height ||
        codec->num_components < 1 || codec->num_components > 4 || codec->max_h_samp_factor < 1 ||
        codec->max_v_samp_factor < 1) return CY_JPEG_LIMIT;

    output->width = codec->image_width;
    output->height = codec->image_height;
    output->count = (size_t)codec->num_components;
    output->luminance_first = codec->jpeg_color_space == JCS_GRAYSCALE || codec->jpeg_color_space == JCS_YCbCr;
    for (i = 0; i < output->count; ++i) {
        const jpeg_component_info* component = &codec->comp_info[i];
        const size_t width = component->width_in_blocks;
        const size_t height = component->height_in_blocks;
        if (!width || !height || width > remaining / 64 / height) return CY_JPEG_LIMIT;
        remaining -= width * height * 64;
    }

    arrays = jpeg_read_coefficients(codec);
    if (!arrays) return CY_JPEG_MALFORMED;
    for (i = 0; i < output->count; ++i) {
        const jpeg_component_info* component = &codec->comp_info[i];
        const JQUANT_TBL* quantization = component->quant_table;
        CyJpegComponent* entry = &output->components[i];
        size_t y, x, mode;
        if (!quantization) return CY_JPEG_MALFORMED;
        entry->width = component->width_in_blocks;
        entry->height = component->height_in_blocks;
        entry->sample_x = (unsigned)component->h_samp_factor;
        entry->sample_y = (unsigned)component->v_samp_factor;
        for (mode = 0; mode < 64; ++mode) entry->quantization[mode] = quantization->quantval[mode];
        if (entry->width * entry->height > SIZE_MAX / 64 / sizeof(int16_t)) return CY_JPEG_LIMIT;
        entry->data = malloc(entry->width * entry->height * 64 * sizeof(int16_t));
        if (!entry->data) return CY_JPEG_MEMORY;
        for (y = 0; y < entry->height; ++y) {
            const JBLOCKARRAY row = (*codec->mem->access_virt_barray)((j_common_ptr)codec, arrays[i], (JDIMENSION)y, 1, FALSE);
            for (x = 0; x < entry->width; ++x)
                for (mode = 0; mode < 64; ++mode)
                    entry->data[(y * entry->width + x) * 64 + mode] = (int16_t)row[0][x][mode];
        }
    }
    return jpeg_finish_decompress(codec) ? CY_JPEG_OK : CY_JPEG_MALFORMED;
}

int cy_read_jpeg_coefficients(const uint8_t* source, unsigned long source_size, size_t max_pixels,
                              size_t max_coefficients, CyJpegCoefficients* output, char* diagnostic, size_t diag_size) {
    Decoder* decoder = calloc(1, sizeof(*decoder));
    jmp_buf jump;
    int result;
    if (!decoder) return CY_JPEG_MEMORY;
    memset(output, 0, sizeof(*output));
    decoder->codec.err = jpeg_std_error(&decoder->error.base);
    decoder->error.base.error_exit = jpeg_error;
    decoder->error.base.emit_message = jpeg_message;
    decoder->error.jump = &jump;
    if (setjmp(jump)) {
        if (diag_size) {
            size_t length = strlen(decoder->error.message);
            if (length >= diag_size) length = diag_size - 1;
            memcpy(diagnostic, decoder->error.message, length);
            diagnostic[length] = '\0';
        }
        result = CY_JPEG_MALFORMED;
    } else {
        result = read_components(decoder, source, source_size, max_pixels, max_coefficients, output);
    }
    jpeg_destroy_decompress(&decoder->codec);
    free(decoder);
    if (result != CY_JPEG_OK) cy_free_jpeg_coefficients(output);
    return result;
}
