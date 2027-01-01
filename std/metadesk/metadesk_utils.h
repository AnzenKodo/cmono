#ifndef METADESK_UTILS_H
#define METADESK_UTILS_H

//~ ak: Macro
//=============================================================================

#if BUILD_DEBUG
    #define MDUFileLoad(path, name, ext, arena) fs_read_data_from_file_path(str8(path#name"."#ext), arena)
    #define MDUImgLoad(path, name, ext, arena) img_load(str8(path#name"."#ext), arena)
#else
    #define MDUFileLoad(path, name, ext, arena) (name##_##ext)
    #define MDUImgLoad(path, name, ext, arena) (name##_##ext)
#endif

#endif // METADESK_UTILS_H
