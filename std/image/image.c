#include "./qoi.c"
internal size_t img_channel_from_format(Img_Format format)
{
    size_t channel = 0;
    switch (format)
    {
        case Img_Format_Gray8: case Img_Format_Indexed8:
            channel = 1;
        case Img_Format_GrayAlpha8: case Img_Format_Gray16: case Img_Format_RGB565:
        case Img_Format_RGBA5551: case Img_Format_RGBA4444: case Img_Format_YUYV:
            channel = 2;
        case Img_Format_RGB8: case Img_Format_BGR8:
            channel = 3;
        case Img_Format_RGBA8: case Img_Format_BGRA8: case Img_Format_GrayF32:
            channel = 4;
        case Img_Format_RGB16:
            channel = 6;
        case Img_Format_RGBA16:
            channel = 8;
        case Img_Format_RGBF32:
            channel = 12;
        case Img_Format_RGBAF32:
            channel = 16;
    }
    return channel;
}

internal U8Array u8array_from_img(Img img)
{
    U8Array result = StructZeroType(U8Array);
    size_t pixel_count = (size_t)img.width * (size_t)img.height;
    size_t total_bytes = pixel_count * img_channel_from_format(img.format);
    if (img.pixels != NULL && total_bytes > 0)
    {
        result.v      = img.pixels;
        result.length = total_bytes;
        result.size   = total_bytes;
    }
    return result;
}

internal Img img_load(Str8 file_path, Arena *arena)
{
    Img img = STRUCT_ZERO;
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);
    U8Array file_data = fs_read_data_from_file_path(file_path, scratch.arena);
    if (file_data.v != NULL)
    {
        img = img_load_from_memory(str8_skip_last_dot(file_path), file_data, arena);
    }
    arena_scratch_end(scratch);
    return img;
}

internal Img img_load_from_memory(Str8 file_type, U8Array file_data, Arena *arena)
{
    Img img = STRUCT_ZERO;
    if (str8_match(file_type, str8("qoi"), Str_Match_Flag_CaseInsensitive))
    {
        img = qoi_decode(file_data, arena);
    }
    return img;
}

