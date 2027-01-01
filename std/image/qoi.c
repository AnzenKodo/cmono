#define QOI_HEADER_SIZE 14
#define QOI_MASK_2    0xc0 /* 11000000 */
#define QOI_OP_RGB    0xfe /* 11111110 */
#define QOI_OP_RGBA   0xff /* 11111111 */
#define QOI_OP_INDEX  0x00 /* 00xxxxxx */
#define QOI_OP_RUN    0xc0 /* 11xxxxxx */
#define QOI_OP_LUMA   0x80 /* 10xxxxxx */
#define QOI_OP_DIFF   0x40 /* 01xxxxxx */
#define QOI_MAGIC (((uint32_t)'q') << 24 | ((uint32_t)'o') << 16 | ((uint32_t)'i') <<  8 | ((uint32_t)'f'))
#define QOI_PIXELS_MAX ((uint32_t)400000000)
#define QOI_COLOR_HASH(C) (C.x*3 + C.y*5 + C.z*7 + C.w*11)

static const uint8_t qoi_padding[8] = {0,0,0,0,0,0,0,1};

internal int32_t qoi_read_32(const uint8_t *bytes, int32_t *p) {
    uint32_t a = bytes[(*p)++];
    uint32_t b = bytes[(*p)++];
    uint32_t c = bytes[(*p)++];
    uint32_t d = bytes[(*p)++];
    return a << 24 | b << 16 | c << 8 | d;
}

internal Img qoi_decode(U8Array file_data, Arena *arena)
{
    if (file_data.v == NULL || file_data.size < QOI_HEADER_SIZE + (int)sizeof(qoi_padding))
    {
        return StructZeroType(Img);
    }
    
    Img img = StructZeroType(Img);
    const uint8_t *bytes = file_data.v;
    
    int32_t p = 0;
    uint32_t header_magic = qoi_read_32(bytes, &p);
    uint32_t width = qoi_read_32(bytes, &p);
    uint32_t height = qoi_read_32(bytes, &p);
    uint8_t channels = bytes[p++];
    uint8_t colorspace = bytes[p++];
    
    if (width != 0 && height != 0 && channels >= 3 && channels <= 4 &&
        colorspace <= 1 && header_magic == QOI_MAGIC &&
        height < QOI_PIXELS_MAX / width)
    {
        size_t px_len = (size_t)width * height * channels;
        uint8_t *pixels = arena_push(arena, uint8_t, px_len);
        
        if (pixels)
        {
            Vec4_I32 index[64] = STRUCT_ZERO;
            Vec4_I32 px = { 0, 0, 0, 255 };
            
            size_t chunks_len = file_data.size - (int)sizeof(qoi_padding);
            int run = 0;
            for (size_t px_pos = 0; px_pos < px_len; px_pos += channels)
            {
                if (run > 0)
                {
                    run--;
                }
                else if (p < (int32_t)chunks_len)
                {
                    int b1 = bytes[p++];
                    
                    if (b1 == QOI_OP_RGB)
                    {
                        px.x = bytes[p++];
                        px.y = bytes[p++];
                        px.z = bytes[p++];
                    }
                    else if (b1 == QOI_OP_RGBA)
                    {
                        px.x = bytes[p++];
                        px.y = bytes[p++];
                        px.z = bytes[p++];
                        px.w = bytes[p++];
                    }
                    else if ((b1 & QOI_MASK_2) == QOI_OP_INDEX)
                    {
                        px = index[b1];
                    }
                    else if ((b1 & QOI_MASK_2) == QOI_OP_DIFF)
                    {
                        px.x += ((b1 >> 4) & 0x03) - 2;
                        px.y += ((b1 >> 2) & 0x03) - 2;
                        px.z += ( b1       & 0x03) - 2;
                    }
                    else if ((b1 & QOI_MASK_2) == QOI_OP_LUMA)
                    {
                        int b2 = bytes[p++];
                        int vg = (b1 & 0x3f) - 32;
                        px.x += vg - 8 + ((b2 >> 4) & 0x0f);
                        px.y += vg;
                        px.z += vg - 8 +  (b2       & 0x0f);
                    }
                    else if ((b1 & QOI_MASK_2) == QOI_OP_RUN)
                    {
                        run = (b1 & 0x3f);
                    }
                    
                    index[QOI_COLOR_HASH(px) & (64 - 1)] = px;
                }
                
                pixels[px_pos + 0] = px.x;
                pixels[px_pos + 1] = px.y;
                pixels[px_pos + 2] = px.z;
                
                if (channels == 4)
                {
                    pixels[px_pos + 3] = px.w;
                }
            }
            
            img.pixels = pixels;
            img.width  = width;
            img.height = height;
            img.format = (channels == 4) ? Img_Format_RGBA8 : Img_Format_RGB8;
        }
    }
    
    return img;
}
