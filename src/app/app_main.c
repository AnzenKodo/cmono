// ak: headers
#include "std/base/base_include.h"
#include "std/os/os_include.h"
#include "std/image/image.h"
#include "std/window_layer/window_layer.h"
#include "std/render/render_include.h"
#include "std/font/font.h"
#include "std/draw/draw_include.h"
#include "std/audio/audio.h"
#include "src/game/uno.h"
#include "./app.h"
#include "./generated/app.meta.h"
#include "std/ui/ui_include.h"
#include "std/metadesk/metadesk_utils.h"

// ak: implementation
#include "std/base/base_include.c"
#include "std/os/os_include.c"
#include "std/window_layer/window_layer.c"
#include "std/render/render_include.c"
#include "std/font/font.c"
#include "std/draw/draw_include.c"
#include "std/audio/audio.c"
#include "src/game/uno.c"
#include "./app.c"
#include "./generated/app.meta.c"
#include "std/ui/ui_include.c"
#include "std/metadesk/metadesk_utils.c"
#include "std/image/image.c"

internal int64_t base_main(void)
{
    Arena *arena = arena_alloc();
    App_State *app = arena_push(arena, App_State, 1);
    app->arena = arena;

    app_init(app);

    while (!wl_should_exit())
    {
        app_frame(app);
        wl_set_fps(60);
    }

    app_shutdown(app);
    arena_free(arena);
    return 0;
}
