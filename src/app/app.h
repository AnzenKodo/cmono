#ifndef APP_H
#define APP_H

#define APP_NAME              "UNO Pixel"
#define APP_CMD_NAME          "cmono"
#define APP_BACKGROUND_COLOR  0x10382eff
#define APP_FOREGROUND_COLOR  0xf5eed6ff

// Sprite sheet constants (must match assets/images/*.qoi)
#define UNO_CARD_SPR_W        36
#define UNO_CARD_SPR_H        52
#define UNO_CARD_BACK_COL     13
#define UNO_CARD_BACK_ROW     1
#define UNO_CARD_GLOW_COL     14
#define UNO_CARD_GLOW_ROW     1
#define UNO_CARD_HOVER_COL    13
#define UNO_CARD_HOVER_ROW    2
#define UNO_CARD_SHADOW_COL   14
#define UNO_CARD_SHADOW_ROW   2
#define UNO_CARD_DECKSIDE_COL 13
#define UNO_CARD_DECKSIDE_ROW 3

#define UNO_UI_SPR_W          32
#define UNO_UI_SPR_H          32

// Asset loading: direct disk in debug/dev, MetaDesk-embedded bytes in release
#if BUILD_DEBUG
    #define APP_LOAD_FILE(path, name, ext, arena) fs_read_data_from_file_path(str8(path #name "." #ext), (arena))
    #define APP_LOAD_QOI(path, name, arena)       img_load(str8(path #name ".qoi"), (arena))
#else
    #define APP_LOAD_FILE(path, name, ext, arena) (name##_##ext##__file)
    #define APP_LOAD_QOI(path, name, arena)       img_load_from_memory(str8("qoi"), (name##_qoi__file), (arena))
#endif

// FX limits
#define APP_MAX_FLYING_CARDS  24
#define APP_MAX_PARTICLES     140
#define APP_MAX_TOASTS        12
#define APP_MAX_DISCARD_VIS   6

#endif // APP_H
