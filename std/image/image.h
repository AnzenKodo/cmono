#ifndef IMAGE_H
#define IMAGE_H

typedef enum Img_Format
{
    /* 8-bit per channel (standard) */
    Img_Format_Gray8,       /* 1 byte/pixel:  Y (luminance) */
    Img_Format_GrayAlpha8,  /* 2 bytes/pixel: Y, A */
    Img_Format_RGB8,        /* 3 bytes/pixel: R, G, B */
    Img_Format_RGBA8,       /* 4 bytes/pixel: R, G, B, A */
    Img_Format_BGR8,        /* 3 bytes/pixel: B, G, R */
    Img_Format_BGRA8,       /* 4 bytes/pixel: B, G, R, A */

    /* 16-bit per channel */
    Img_Format_Gray16,      /* 2 bytes/pixel */
    Img_Format_RGB16,       /* 6 bytes/pixel */
    Img_Format_RGBA16,      /* 8 bytes/pixel */

    /* Packed 16-bit formats (common on embedded/mobile) */
    Img_Format_RGB565,      /* 2 bytes/pixel: 5R, 6G, 5B */
    Img_Format_RGBA5551,    /* 2 bytes/pixel: 5R, 5G, 5B, 1A */
    Img_Format_RGBA4444,    /* 2 bytes/pixel: 4R, 4G, 4B, 4A */

    /* Floating-point (HDR / image processing) */
    Img_Format_GrayF32,     /* 4 bytes/pixel: float */
    Img_Format_RGBF32,      /* 12 bytes/pixel: 3x float */
    Img_Format_RGBAF32,     /* 16 bytes/pixel: 4x float */

    /* Video / YUV planar & packed formats */
    Img_Format_YUYV,        /* Packed 4:2:2 (2 bytes/pixel avg) */

    /* Indexed */
    Img_Format_Indexed8,    /* 1 byte/pixel palette index */
} Img_Format;

typedef struct Img Img;
struct Img
{
    uint8_t *pixels;
    size_t width;
    size_t height;
    Img_Format format;
};

internal size_t img_channel_from_format(Img_Format format);
internal U8Array u8array_from_img(Img img);
internal Img img_load(Str8 file_path, Arena *arena);
internal Img img_load_from_memory(Str8 file_type, U8Array file_data, Arena *arena);

#endif // IMAGE_H
