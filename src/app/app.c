// UNO Pixel — Application layer (window, QOI assets, audio SFX, animations, UI, rendering).
// Uses ONLY std/ (zero standard C library includes or calls).

// Application Types
//=============================================================================

typedef enum App_Sfx_Kind
{
    App_Sfx_Click = 0,
    App_Sfx_CardPlay,
    App_Sfx_CardDraw,
    App_Sfx_Action,
    App_Sfx_Wild,
    App_Sfx_Uno,
    App_Sfx_Caught,
    App_Sfx_Win,
    App_Sfx_Error,
    App_Sfx_COUNT
} App_Sfx_Kind;

typedef struct App_Flying_Card App_Flying_Card;
struct App_Flying_Card
{
    bool active;
    Uno_Card card;
    bool face_up;
    Vec2_F32 start_pos;
    Vec2_F32 end_pos;
    float start_angle;
    float end_angle;
    float start_scale;
    float end_scale;
    float t;
    float duration;
};

typedef struct App_Particle App_Particle;
struct App_Particle
{
    bool active;
    Vec2_F32 pos;
    Vec2_F32 vel;
    Vec4_F32 color;
    float size;
    float angle;
    float spin;
    float life;
    float max_life;
    bool is_sparkle;
};

typedef struct App_Toast App_Toast;
struct App_Toast
{
    bool active;
    uint8_t text_buf[48];
    size_t text_len;
    Vec2_F32 pos;
    Vec4_F32 color;
    float life;
    float max_life;
    float scale;
};

typedef struct App_Discard_Pose App_Discard_Pose;
struct App_Discard_Pose
{
    Uno_Card card;
    float angle;
    Vec2_F32 offset;
};

typedef struct App_Layout App_Layout;
struct App_Layout
{
    float w;
    float h;
    float card_scale;
    float card_w;
    float card_h;
    Vec2_F32 center;
    Vec2_F32 deck_pos;
    Vec2_F32 discard_pos;
    Rng2_F32 deck_rect;
    Rng2_F32 uno_btn_rect;
    Rng2_F32 pass_btn_rect;
    Vec2_F32 seat_pos[UNO_MAX_PLAYERS];
    Rng2_F32 hand_card_rects[UNO_MAX_HAND];
    int32_t hand_count;
};

typedef struct App_State App_State;
struct App_State
{
    Arena *arena;
    Wl_Window window;
    Render_Handle window_equip;
    Font_Tag font;

    // QOI textures
    Render_Handle tex_cards;
    Vec2_F32 tex_cards_size;
    Render_Handle tex_ui;
    Vec2_F32 tex_ui_size;
    Render_Handle tex_table;
    Vec2_F32 tex_table_size;
    Render_Handle tex_title;
    Vec2_F32 tex_title_size;
    Render_Handle tex_icon;

    // Audio
    bool audio_ready;
    bool muted;
    Audio_Sound sfx[App_Sfx_COUNT];

    // Game simulation
    Uno_State game;

    // Input state
    Vec2_F32 mouse_pos;
    bool mouse_down;
    bool mouse_pressed;
    int32_t hovered_card;
    int32_t selected_card;      // Keyboard selection index
    bool use_kb_selection;
    int32_t hovered_wild_color; // -1 or 0..3

    // Visual animation state
    float time;
    float ring_angle;
    float shake_timer;
    float shake_magnitude;
    float color_flash_timer;
    Uno_Color color_flash_color;
    float card_hover_lift[UNO_MAX_HAND];
    App_Discard_Pose discard_poses[APP_MAX_DISCARD_VIS];
    int32_t discard_pose_count;
    App_Flying_Card flying[APP_MAX_FLYING_CARDS];
    App_Particle particles[APP_MAX_PARTICLES];
    App_Toast toasts[APP_MAX_TOASTS];
    float confetti_timer;
    uint32_t fx_rng;

    // Timing
    uint64_t last_frame_us;
};

// Math & FX Helpers
//=============================================================================

internal float _app_wrap_angle(float a)
{
    while (a > PI_F32)  { a -= TAU_F32; }
    while (a < -PI_F32) { a += TAU_F32; }
    return a;
}

internal float _app_sin(float a)
{
    return sin_f32(_app_wrap_angle(a));
}

internal float _app_cos(float a)
{
    return cos_f32(_app_wrap_angle(a));
}

internal float _app_lerp(float a, float b, float t)
{
    return a + (b - a) * t;
}

internal float _app_ease_out_cubic(float t)
{
    float u = 1.0f - Clamp(0.0f, t, 1.0f);
    return 1.0f - u * u * u;
}

internal float _app_ease_out_back(float t)
{
    float x = Clamp(0.0f, t, 1.0f) - 1.0f;
    float s = 1.70158f;
    return 1.0f + (s + 1.0f) * x * x * x + s * x * x;
}

internal float _app_frand(App_State *app)
{
    app->fx_rng = (uint32_t)hash_split_mix_64((uint64_t)app->fx_rng + 0x9e3779b9ULL);
    return (float)(app->fx_rng & 0x00ffffffU) / (float)0x01000000U;
}

internal float _app_frand_range(App_State *app, float lo, float hi)
{
    return lo + (hi - lo) * _app_frand(app);
}

internal bool _app_point_in_rect(Vec2_F32 p, Rng2_F32 r)
{
    return (p.x >= r.x0 && p.x <= r.x1 && p.y >= r.y0 && p.y <= r.y1);
}

internal Vec4_F32 _app_col(uint32_t hex_rgba)
{
    return linear_from_srgba(rgba_from_u32(hex_rgba));
}

internal Vec4_F32 _app_col_a(uint32_t hex_rgb, float alpha)
{
    Vec4_F32 c = rgba_from_u32((hex_rgb & 0xffffff00U) | 0x000000ffU);
    c = linear_from_srgba(c);
    c.w = Clamp(0.0f, alpha, 1.0f);
    return c;
}

internal Vec4_F32 _app_uno_color_linear(Uno_Color color)
{
    switch (color)
    {
        case Uno_Color_Red:    return _app_col(0xe03c42ffU);
        case Uno_Color_Yellow: return _app_col(0xf2bf24ffU);
        case Uno_Color_Green:  return _app_col(0x2cb55dffU);
        case Uno_Color_Blue:   return _app_col(0x2c82dbffU);
        default:               return _app_col(0xf5be2effU);
    }
}

internal Vec4_F32 _app_uno_color_bright(Uno_Color color)
{
    switch (color)
    {
        case Uno_Color_Red:    return _app_col(0xff726bffU);
        case Uno_Color_Yellow: return _app_col(0xffe875ffU);
        case Uno_Color_Green:  return _app_col(0x6ef096ffU);
        case Uno_Color_Blue:   return _app_col(0x70c4ffffU);
        default:               return _app_col(0xfff29cffU);
    }
}

internal Mat3x3_F32 _app_xform_trs(Vec2_F32 pivot, float angle, float sx, float sy)
{
    float ca = _app_cos(angle);
    float sa = _app_sin(angle);
    float a = ca * sx;
    float b = sa * sx;
    float c = -sa * sy;
    float d = ca * sy;
    float tx = pivot.x - (a * pivot.x + c * pivot.y);
    float ty = pivot.y - (b * pivot.x + d * pivot.y);

    // GLSL mat3 reads v[0]=col0, v[1]=col1, v[2]=col2
    Mat3x3_F32 m = {
        {
            { a,  b,  0.0f },
            { c,  d,  0.0f },
            { tx, ty, 1.0f },
        }
    };
    return m;
}

internal void _app_xform_push(Draw_Bucket *bucket, Mat3x3_F32 m)
{
    _Draw_XForm_2D_Node *n = arena_push(_draw_context->arena, _Draw_XForm_2D_Node, 1);
    n->v = m;
    SLLStackPush(bucket->top_xform_2d, n);
    bucket->stack_gen += 1;
}

internal void _app_xform_pop(Draw_Bucket *bucket)
{
    if (bucket->top_xform_2d != &draw_nil_xform_2d)
    {
        SLLStackPop(bucket->top_xform_2d);
        bucket->stack_gen += 1;
    }
}

internal void _app_alpha_push(Draw_Bucket *bucket, float alpha)
{
    _Draw_Transparency_Node *n = arena_push(_draw_context->arena, _Draw_Transparency_Node, 1);
    n->v = Clamp(0.0f, 1.0f - alpha, 1.0f);
    SLLStackPush(bucket->top_transparency, n);
    bucket->stack_gen += 1;
}

internal void _app_alpha_pop(Draw_Bucket *bucket)
{
    if (bucket->top_transparency != &draw_nil_transparency)
    {
        SLLStackPop(bucket->top_transparency);
        bucket->stack_gen += 1;
    }
}

// Drawing Primitives
//=============================================================================

internal void _app_draw_text_shadow(App_State *app, Str8 text, float size, Vec2_F32 pos, Vec4_F32 color, float shadow_off)
{
    if (text.length == 0) { return; }
    size = floor_f32(size);
    Font_Raster_Flags flags = Font_Raster_Flag_Smooth | Font_Raster_Flag_Hinted;
    if (shadow_off > 0.0f)
    {
        Vec4_F32 sh = _app_col_a(0x14102000U, 0.85f * color.w);
        draw_text(app->font, size, 0.0f, 4.0f, flags, (Vec2_F32){ pos.x + shadow_off, pos.y + shadow_off }, sh, text);
    }
    draw_text(app->font, size, 0.0f, 4.0f, flags, pos, color, text);
}

internal void _app_draw_text_centered(App_State *app, Str8 text, float size, Vec2_F32 center, Vec4_F32 color, float shadow_off)
{
    if (text.length == 0) { return; }
    size = floor_f32(size);
    Vec2_F32 dim = font_dim_from_tag_size_string(app->font, size, 0.0f, 4.0f, text);
    Vec2_F32 pos = {
        floor_f32(center.x - dim.x * 0.5f),
        floor_f32(center.y + dim.y * 0.36f),
    };
    _app_draw_text_shadow(app, text, size, pos, color, shadow_off);
}

internal void _app_draw_panel(Rng2_F32 r, uint32_t bg_hex, uint32_t border_hex, float alpha)
{
    float radius = 6.0f;
    // Drop shadow
    Rng2_F32 sh = rng2p(r.x0 + 4.0f, r.y0 + 5.0f, r.x1 + 4.0f, r.y1 + 5.0f);
    draw_rect(sh, _app_col_a(0x0b0e1400U, 0.55f * alpha), radius, 0.0f, 0.5f);
    // Outer charcoal pixel border
    Rng2_F32 outer = rng2p(r.x0 - 2.0f, r.y0 - 2.0f, r.x1 + 2.0f, r.y1 + 2.0f);
    draw_rect(outer, _app_col_a(0x16122400U, alpha), radius + 1.0f, 0.0f, 0.5f);
    // Bevel border
    draw_rect(r, _app_col_a(border_hex, alpha), radius, 0.0f, 0.5f);
    // Inner face
    Rng2_F32 inner = rng2p(r.x0 + 3.0f, r.y0 + 3.0f, r.x1 - 3.0f, r.y1 - 3.0f);
    draw_rect(inner, _app_col_a(bg_hex, alpha), Max(0.0f, radius - 2.0f), 0.0f, 0.5f);
}

internal bool _app_draw_button(App_State *app, Rng2_F32 rect, Str8 label, float font_size, uint32_t base_hex, uint32_t hi_hex, uint32_t rim_hex, bool pulse)
{
    bool hover = _app_point_in_rect(app->mouse_pos, rect);
    float lift = hover ? -2.0f : 0.0f;
    if (pulse && !hover)
    {
        lift -= 1.5f * (0.5f + 0.5f * _app_sin(app->time * 6.0f));
    }
    Rng2_F32 r = rng2p(rect.x0, rect.y0 + lift, rect.x1, rect.y1 + lift);

    // Shadow
    draw_rect(rng2p(rect.x0 + 2.0f, rect.y0 + 5.0f, rect.x1 + 2.0f, rect.y1 + 5.0f),
        _app_col_a(0x0b0e1400U, hover ? 0.65f : 0.45f), 6.0f, 0.0f, 0.5f);
    // Dark outline
    draw_rect(rng2p(r.x0 - 2.0f, r.y0 - 2.0f, r.x1 + 2.0f, r.y1 + 2.0f),
        _app_col(0x161224ffU), 7.0f, 0.0f, 0.5f);
    // Rim
    draw_rect(r, _app_col(hover ? 0xfff29cffU : rim_hex), 5.0f, 0.0f, 0.5f);
    // Body
    Rng2_F32 body = rng2p(r.x0 + 3.0f, r.y0 + 3.0f, r.x1 - 3.0f, r.y1 - 3.0f);
    draw_rect(body, _app_col(hover ? hi_hex : base_hex), 3.0f, 0.0f, 0.5f);
    // Top specular strip
    draw_rect(rng2p(body.x0 + 4.0f, body.y0 + 2.0f, body.x1 - 4.0f, body.y0 + 5.0f),
        _app_col_a(0xfffbef00U, hover ? 0.35f : 0.20f), 2.0f, 0.0f, 0.5f);

    _app_draw_text_centered(app, label, font_size, center_rng2(r), _app_col(0xfffdf5ffU), 2.0f);
    return hover && app->mouse_pressed;
}

internal void _app_draw_card_sprite_colrow(Draw_Bucket *bucket, App_State *app, int32_t col, int32_t row, Vec2_F32 center, float w, float h, float angle, Vec4_F32 tint)
{
    if (render_handle_match(app->tex_cards, render_handle_zero())) { return; }
    Rng2_F32 src = rng2p(
        (float)(col * UNO_CARD_SPR_W),
        (float)(row * UNO_CARD_SPR_H),
        (float)((col + 1) * UNO_CARD_SPR_W),
        (float)((row + 1) * UNO_CARD_SPR_H)
    );
    Rng2_F32 dst = rng2p(center.x - w * 0.5f, center.y - h * 0.5f, center.x + w * 0.5f, center.y + h * 0.5f);

    bool need_xform = (Abs(angle) > 0.001f);
    if (need_xform)
    {
        _app_xform_push(bucket, _app_xform_trs(center, angle, 1.0f, 1.0f));
    }
    draw_img(dst, src, app->tex_cards, tint, 0.0f, 0.0f, 0.0f);
    if (need_xform)
    {
        _app_xform_pop(bucket);
    }
}

internal void _app_draw_card(Draw_Bucket *bucket, App_State *app, Uno_Card card, bool face_up, Vec2_F32 center, float w, float h, float angle, Vec4_F32 tint, bool draw_shadow)
{
    if (draw_shadow)
    {
        Vec2_F32 sh_ctr = { center.x + 4.0f, center.y + 6.0f };
        _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_SHADOW_COL, UNO_CARD_SHADOW_ROW, sh_ctr, w, h, angle, (Vec4_F32){1.0f, 1.0f, 1.0f, 0.75f});
    }

    int32_t col = UNO_CARD_BACK_COL;
    int32_t row = UNO_CARD_BACK_ROW;
    if (face_up)
    {
        if (card.color == Uno_Color_Wild)
        {
            col = (card.value == Uno_Value_Draw4) ? 14 : 13;
            row = 0;
        }
        else
        {
            col = (int32_t)card.value;
            row = (int32_t)card.color;
        }
    }
    _app_draw_card_sprite_colrow(bucket, app, col, row, center, w, h, angle, tint);
}

internal void _app_draw_ui_icon(Draw_Bucket *bucket, App_State *app, int32_t col, int32_t row, Vec2_F32 center, float size, float angle, Vec4_F32 tint)
{
    if (render_handle_match(app->tex_ui, render_handle_zero())) { return; }
    Rng2_F32 src = rng2p(
        (float)(col * UNO_UI_SPR_W),
        (float)(row * UNO_UI_SPR_H),
        (float)((col + 1) * UNO_UI_SPR_W),
        (float)((row + 1) * UNO_UI_SPR_H)
    );
    Rng2_F32 dst = rng2p(center.x - size * 0.5f, center.y - size * 0.5f, center.x + size * 0.5f, center.y + size * 0.5f);
    bool need_xform = (Abs(angle) > 0.001f);
    if (need_xform)
    {
        _app_xform_push(bucket, _app_xform_trs(center, angle, 1.0f, 1.0f));
    }
    draw_img(dst, src, app->tex_ui, tint, 0.0f, 0.0f, 0.0f);
    if (need_xform)
    {
        _app_xform_pop(bucket);
    }
}

internal bool _app_draw_icon_button(Draw_Bucket *bucket, App_State *app, Rng2_F32 rect, int32_t col, int32_t row)
{
    bool hover = _app_point_in_rect(app->mouse_pos, rect);
    float lift = hover ? -1.5f : 0.0f;
    Rng2_F32 r = rng2p(rect.x0, rect.y0 + lift, rect.x1, rect.y1 + lift);
    _app_draw_panel(r, hover ? 0x2c3c4800U : 0x1e2c3500U, hover ? 0xf5be2e00U : 0x6b7f7e00U, 0.95f);
    Vec2_F32 c = center_rng2(r);
    float icon_sz = Min(dim_rng2(r).x, dim_rng2(r).y) * 0.72f;
    _app_draw_ui_icon(bucket, app, col, row, c, icon_sz, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
    return hover && app->mouse_pressed;
}

// Texture & Audio Loading
//=============================================================================

internal Render_Handle _app_tex_from_img(Img img)
{
    if (img.pixels == NULL || img.width == 0 || img.height == 0)
    {
        return render_handle_zero();
    }
    Vec2_I32 sz = { (int32_t)img.width, (int32_t)img.height };
    return render_tex2d_alloc(Render_Resource_Kind_Static, Render_Tex_2D_Format_RGBA8, sz, img.pixels);
}

internal Audio_Sound _app_synth_tone_seq(Arena *scratch, const float *freqs, const float *durs, int32_t count, float vol, bool square_mix, bool noise_burst)
{
    const uint32_t sr = 44100;
    float total_dur = 0.0f;
    for (int32_t i = 0; i < count; i++) { total_dur += durs[i]; }
    uint64_t frames = (uint64_t)(total_dur * (float)sr);
    if (frames == 0) { return StructZeroType(Audio_Sound); }

    float *samples = arena_push(scratch, float, frames);
    uint64_t pos = 0;
    float phase = 0.0f;
    uint32_t nseed = 0x13579bdfU;

    for (int32_t s = 0; s < count; s++)
    {
        uint64_t seg_frames = (uint64_t)(durs[s] * (float)sr);
        float f = freqs[s];
        for (uint64_t i = 0; i < seg_frames && pos < frames; i++, pos++)
        {
            float t = (float)i / (float)(seg_frames > 0 ? seg_frames : 1);
            float env = (t < 0.05f ? (t / 0.05f) : (1.0f - (t - 0.05f) / 0.95f));
            env = env * env;
            phase += f / (float)sr;
            if (phase >= 1.0f) { phase -= 1.0f; }

            float wave = _app_sin(phase * TAU_F32);
            if (square_mix)
            {
                float sq = (phase < 0.5f) ? 1.0f : -1.0f;
                wave = wave * 0.55f + sq * 0.45f;
            }
            if (noise_burst)
            {
                nseed = nseed * 1664525U + 1013904223U;
                float ns = ((float)(nseed >> 16) / 32768.0f) - 1.0f;
                wave = wave * 0.45f + ns * 0.55f * (1.0f - t);
            }
            samples[pos] = wave * env * vol;
        }
    }

    Audio_Wave w = {
        .arena = scratch,
        .frame_count = frames,
        .sample_rate = sr,
        .sample_size = 32,
        .channels = 1,
        .data = samples,
    };
    return audio_sound_load_from_wave(w);
}

internal void _app_init_sfx(App_State *app)
{
    audio_init();
    if (_audio_state == NULL || _audio_state->system.device.sampleRate == 0)
    {
        app->audio_ready = false;
        return;
    }
    app->audio_ready = true;
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);

    { float f[] = { 760.f }; float d[] = { 0.045f }; app->sfx[App_Sfx_Click] = _app_synth_tone_seq(scratch.arena, f, d, 1, 0.16f, true, false); }
    { float f[] = { 210.f, 120.f }; float d[] = { 0.03f, 0.05f }; app->sfx[App_Sfx_CardPlay] = _app_synth_tone_seq(scratch.arena, f, d, 2, 0.25f, false, true); }
    { float f[] = { 480.f, 640.f }; float d[] = { 0.04f, 0.04f }; app->sfx[App_Sfx_CardDraw] = _app_synth_tone_seq(scratch.arena, f, d, 2, 0.16f, false, true); }
    { float f[] = { 440.f, 659.f }; float d[] = { 0.07f, 0.11f }; app->sfx[App_Sfx_Action] = _app_synth_tone_seq(scratch.arena, f, d, 2, 0.20f, true, false); }
    { float f[] = { 523.f, 659.f, 784.f, 1046.f }; float d[] = { 0.055f, 0.055f, 0.06f, 0.14f }; app->sfx[App_Sfx_Wild] = _app_synth_tone_seq(scratch.arena, f, d, 4, 0.20f, true, false); }
    { float f[] = { 587.f, 880.f, 1174.f }; float d[] = { 0.06f, 0.06f, 0.18f }; app->sfx[App_Sfx_Uno] = _app_synth_tone_seq(scratch.arena, f, d, 3, 0.25f, true, false); }
    { float f[] = { 320.f, 240.f, 170.f }; float d[] = { 0.08f, 0.08f, 0.14f }; app->sfx[App_Sfx_Caught] = _app_synth_tone_seq(scratch.arena, f, d, 3, 0.22f, true, false); }
    { float f[] = { 523.f, 659.f, 784.f, 1046.f, 1318.f }; float d[] = { 0.09f, 0.09f, 0.09f, 0.12f, 0.30f }; app->sfx[App_Sfx_Win] = _app_synth_tone_seq(scratch.arena, f, d, 5, 0.24f, true, false); }
    { float f[] = { 160.f, 120.f }; float d[] = { 0.06f, 0.08f }; app->sfx[App_Sfx_Error] = _app_synth_tone_seq(scratch.arena, f, d, 2, 0.18f, true, false); }

    arena_scratch_end(scratch);
}

internal void _app_play_sfx(App_State *app, App_Sfx_Kind kind)
{
    if (!app->audio_ready || app->muted) { return; }
    if (kind >= 0 && kind < App_Sfx_COUNT && audio_sound_is_valid(app->sfx[kind]))
    {
        audio_sound_play(app->sfx[kind]);
    }
}

// FX Spawners
//=============================================================================

internal void _app_spawn_toast(App_State *app, Str8 text, Vec2_F32 pos, Vec4_F32 color, float scale, float duration)
{
    for (int32_t i = 0; i < APP_MAX_TOASTS; i++)
    {
        if (!app->toasts[i].active)
        {
            App_Toast *t = &app->toasts[i];
            t->active = true;
            size_t len = Min(text.length, sizeof(t->text_buf) - 1);
            mem_copy(t->text_buf, text.cstr, len);
            t->text_buf[len] = 0;
            t->text_len = len;
            t->pos = pos;
            t->color = color;
            t->life = duration;
            t->max_life = duration;
            t->scale = scale;
            break;
        }
    }
}

internal void _app_spawn_burst(App_State *app, Vec2_F32 pos, int32_t count, Vec4_F32 color, bool rainbow)
{
    static const uint32_t confetti_hex[5] = { 0xff5e62ffU, 0xffe052ffU, 0x52e686ffU, 0x5cb3ffffU, 0xfff2b2ffU };
    int32_t spawned = 0;
    for (int32_t i = 0; i < APP_MAX_PARTICLES && spawned < count; i++)
    {
        if (!app->particles[i].active)
        {
            App_Particle *p = &app->particles[i];
            float ang = _app_frand_range(app, -PI_F32, PI_F32);
            float spd = _app_frand_range(app, 70.0f, 290.0f);
            p->active = true;
            p->pos = pos;
            p->vel = (Vec2_F32){ _app_cos(ang) * spd, _app_sin(ang) * spd - 90.0f };
            p->color = rainbow ? _app_col(confetti_hex[spawned % 5]) : color;
            p->size = _app_frand_range(app, 6.0f, 12.0f);
            p->angle = _app_frand_range(app, -PI_F32, PI_F32);
            p->spin = _app_frand_range(app, -8.0f, 8.0f);
            p->max_life = _app_frand_range(app, 0.55f, 1.25f);
            p->life = p->max_life;
            p->is_sparkle = (_app_frand(app) > 0.55f);
            spawned++;
        }
    }
}

internal void _app_spawn_flying_card(App_State *app, Uno_Card card, bool face_up, Vec2_F32 start, Vec2_F32 end, float start_ang, float end_ang, float dur)
{
    for (int32_t i = 0; i < APP_MAX_FLYING_CARDS; i++)
    {
        if (!app->flying[i].active)
        {
            App_Flying_Card *f = &app->flying[i];
            f->active = true;
            f->card = card;
            f->face_up = face_up;
            f->start_pos = start;
            f->end_pos = end;
            f->start_angle = start_ang;
            f->end_angle = end_ang;
            f->start_scale = 0.92f;
            f->end_scale = 1.0f;
            f->t = 0.0f;
            f->duration = dur;
            break;
        }
    }
}

internal void _app_push_discard_pose(App_State *app, Uno_Card card)
{
    if (app->discard_pose_count >= APP_MAX_DISCARD_VIS)
    {
        for (int32_t i = 0; i < APP_MAX_DISCARD_VIS - 1; i++)
        {
            app->discard_poses[i] = app->discard_poses[i + 1];
        }
        app->discard_pose_count = APP_MAX_DISCARD_VIS - 1;
    }
    App_Discard_Pose *p = &app->discard_poses[app->discard_pose_count++];
    p->card = card;
    p->angle = _app_frand_range(app, -0.26f, 0.26f);
    p->offset = (Vec2_F32){ _app_frand_range(app, -8.0f, 8.0f), _app_frand_range(app, -6.0f, 6.0f) };
}

internal void _app_shake(App_State *app, float mag, float dur)
{
    app->shake_magnitude = Max(app->shake_magnitude, mag);
    app->shake_timer = Max(app->shake_timer, dur);
}

// Responsive Layout
//=============================================================================

internal App_Layout _app_compute_layout(const App_State *app, Rng2_F32 canvas)
{
    App_Layout l = STRUCT_ZERO;
    Vec2_F32 dim = dim_rng2(canvas);
    l.w = Max(320.0f, dim.x);
    l.h = Max(240.0f, dim.y);

    // Pick crisp integer-ish card scale fitting any window nicely
    float scale_h = l.h / 260.0f;
    float scale_w = l.w / 460.0f;
    l.card_scale = Clamp(1.6f, Min(scale_h, scale_w), 2.8f);
    l.card_w = floor_f32((float)UNO_CARD_SPR_W * l.card_scale);
    l.card_h = floor_f32((float)UNO_CARD_SPR_H * l.card_scale);

    l.center = (Vec2_F32){ floor_f32(l.w * 0.5f), floor_f32(l.h * 0.45f) };
    float pile_gap = l.card_w * 0.78f;
    l.deck_pos = (Vec2_F32){ floor_f32(l.center.x - pile_gap), l.center.y };
    l.discard_pos = (Vec2_F32){ floor_f32(l.center.x + pile_gap), l.center.y };

    l.deck_rect = rng2p(
        l.deck_pos.x - l.card_w * 0.5f,
        l.deck_pos.y - l.card_h * 0.5f,
        l.deck_pos.x + l.card_w * 0.5f,
        l.deck_pos.y + l.card_h * 0.5f
    );

    // Player seat positions
    l.seat_pos[0] = (Vec2_F32){ l.center.x, l.h - l.card_h * 0.60f };
    l.seat_pos[1] = (Vec2_F32){ Max(92.0f, l.w * 0.10f), l.center.y };
    l.seat_pos[2] = (Vec2_F32){ l.center.x, Max(68.0f, l.h * 0.125f) };
    l.seat_pos[3] = (Vec2_F32){ Min(l.w - 92.0f, l.w * 0.90f), l.center.y };

    // UNO! button right beside player hand
    float uno_w = Clamp(96.0f, l.w * 0.095f, 132.0f);
    float uno_h = 52.0f;
    l.uno_btn_rect = rng2p(
        l.w - uno_w - 30.0f,
        l.h - uno_h - 36.0f,
        l.w - 30.0f,
        l.h - 36.0f
    );

    // PASS button near deck when PostDraw is active
    l.pass_btn_rect = rng2p(
        l.deck_pos.x - 58.0f,
        l.deck_pos.y + l.card_h * 0.5f + 22.0f,
        l.deck_pos.x + 58.0f,
        l.deck_pos.y + l.card_h * 0.5f + 62.0f
    );

    // Player hand fan rects
    int32_t hc = app->game.players[0].hand.count;
    l.hand_count = hc;
    if (hc > 0)
    {
        float max_span = l.w - Max(260.0f, uno_w * 2.4f);
        float ideal_step = l.card_w * 0.80f;
        float step = (hc > 1) ? Min(ideal_step, max_span / (float)(hc - 1)) : 0.0f;
        float total_w = l.card_w + step * (float)(hc - 1);
        float start_x = floor_f32((l.w - total_w) * 0.5f);
        float base_y = l.h - l.card_h - 24.0f;
        for (int32_t i = 0; i < hc; i++)
        {
            float x0 = floor_f32(start_x + step * (float)i);
            l.hand_card_rects[i] = rng2p(x0, base_y, x0 + l.card_w, base_y + l.card_h);
        }
    }

    return l;
}

// Event Consumption -> Visuals & SFX
//=============================================================================

internal void _app_process_game_events(App_State *app, const App_Layout *l)
{
    Uno_Event evs[UNO_MAX_EVENTS];
    int32_t count = uno_consume_events(&app->game, evs, UNO_MAX_EVENTS);
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);

    for (int32_t i = 0; i < count; i++)
    {
        Uno_Event e = evs[i];
        switch (e.kind)
        {
            case Uno_Event_GameStarted:
            {
                app->discard_pose_count = 0;
                _app_push_discard_pose(app, e.card);
                app->hovered_card = -1;
                app->selected_card = 0;
                app->use_kb_selection = false;
                app->confetti_timer = 0.0f;
                for (int32_t k = 0; k < APP_MAX_FLYING_CARDS; k++) { app->flying[k].active = false; }
                _app_spawn_toast(app, str8f(scratch.arena, "ROUND %d!", app->game.round_number), l->center, _app_col(0xfff29cffU), 1.35f, 1.3f);
                _app_play_sfx(app, App_Sfx_CardPlay);
            } break;

            case Uno_Event_CardPlayed:
            {
                Vec2_F32 from = l->seat_pos[Clamp(0, e.player, UNO_MAX_PLAYERS - 1)];
                _app_push_discard_pose(app, e.card);
                float end_ang = app->discard_poses[Max(0, app->discard_pose_count - 1)].angle;
                _app_spawn_flying_card(app, e.card, true, from, l->discard_pos, 0.0f, end_ang, 0.24f);
                if (e.card.color == Uno_Color_Wild)
                {
                    _app_play_sfx(app, App_Sfx_Wild);
                    _app_shake(app, 6.0f, 0.22f);
                    _app_spawn_burst(app, l->discard_pos, 22, _app_col(0xfff29cffU), true);
                }
                else if (e.card.value >= Uno_Value_Skip)
                {
                    _app_play_sfx(app, App_Sfx_Action);
                    _app_shake(app, 4.0f, 0.16f);
                    _app_spawn_burst(app, l->discard_pos, 12, _app_uno_color_bright((Uno_Color)e.card.color), false);
                }
                else
                {
                    _app_play_sfx(app, App_Sfx_CardPlay);
                }
            } break;

            case Uno_Event_CardDrawn:
            {
                Vec2_F32 to = l->seat_pos[Clamp(0, e.player, UNO_MAX_PLAYERS - 1)];
                _app_spawn_flying_card(app, e.card, (e.player == 0), l->deck_pos, to, -0.15f, 0.0f, 0.22f);
                _app_play_sfx(app, App_Sfx_CardDraw);
            } break;

            case Uno_Event_TurnSkipped:
            {
                Vec2_F32 pos = l->seat_pos[Clamp(0, e.target, UNO_MAX_PLAYERS - 1)];
                _app_spawn_toast(app, str8("SKIPPED!"), (Vec2_F32){ pos.x, pos.y - 36.0f }, _app_col(0xff726bffU), 1.1f, 1.15f);
            } break;

            case Uno_Event_DirectionReversed:
            {
                _app_spawn_toast(app, str8("REVERSE!"), (Vec2_F32){ l->center.x, l->center.y - 68.0f }, _app_col(0xffe875ffU), 1.2f, 1.2f);
                _app_shake(app, 4.0f, 0.18f);
            } break;

            case Uno_Event_ColorChanged:
            {
                app->color_flash_timer = 0.7f;
                app->color_flash_color = e.color;
                Str8 cname = uno_color_name(e.color);
                _app_spawn_toast(app, cname, (Vec2_F32){ l->discard_pos.x, l->discard_pos.y - 54.0f }, _app_uno_color_bright(e.color), 1.25f, 1.15f);
                _app_spawn_burst(app, l->discard_pos, 16, _app_uno_color_bright(e.color), false);
            } break;

            case Uno_Event_UnoCalled:
            {
                Vec2_F32 pos = l->seat_pos[Clamp(0, e.player, UNO_MAX_PLAYERS - 1)];
                _app_spawn_toast(app, str8("UNO!"), (Vec2_F32){ pos.x, pos.y - 46.0f }, _app_col(0xffe875ffU), 1.55f, 1.45f);
                _app_spawn_burst(app, pos, 24, _app_col(0xffe875ffU), true);
                _app_shake(app, 5.0f, 0.22f);
                _app_play_sfx(app, App_Sfx_Uno);
            } break;

            case Uno_Event_UnoCaught:
            {
                Vec2_F32 pos = l->seat_pos[Clamp(0, e.target, UNO_MAX_PLAYERS - 1)];
                _app_spawn_toast(app, str8("CAUGHT! +2"), (Vec2_F32){ pos.x, pos.y - 46.0f }, _app_col(0xff5e62ffU), 1.3f, 1.5f);
                _app_shake(app, 6.0f, 0.24f);
                _app_play_sfx(app, App_Sfx_Caught);
            } break;

            case Uno_Event_PenaltyDrawn:
            {
                Vec2_F32 pos = l->seat_pos[Clamp(0, e.target, UNO_MAX_PLAYERS - 1)];
                Str8 msg = str8f(scratch.arena, "+%d CARDS!", e.amount);
                _app_spawn_toast(app, msg, (Vec2_F32){ pos.x, pos.y - 16.0f }, _app_col(0xff9f5affU), 1.15f, 1.3f);
            } break;

            case Uno_Event_DeckReshuffled:
            {
                _app_spawn_toast(app, str8("DECK RESHUFFLED!"), (Vec2_F32){ l->deck_pos.x, l->deck_pos.y - 54.0f }, _app_col(0x70c4ffffU), 1.1f, 1.4f);
            } break;

            case Uno_Event_RoundWon:
            {
                app->confetti_timer = 4.0f;
                _app_spawn_burst(app, l->center, 48, _app_col(0xffe875ffU), true);
                _app_play_sfx(app, App_Sfx_Win);
            } break;

            case Uno_Event_InvalidPlay:
            {
                _app_play_sfx(app, App_Sfx_Error);
                _app_shake(app, 2.5f, 0.1f);
            } break;

            default: break;
        }
    }

    arena_scratch_end(scratch);
}

// Rendering Sections
//=============================================================================

internal void _app_draw_table_bg(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    // Base deep emerald fill
    Rng2_F32 full = rng2p(0.0f, 0.0f, l->w, l->h);
    draw_rect(full, _app_col(0x114538ffU), 0.0f, 0.0f, 0.0f);

    // Tiled seamless pixel-art felt (scaled 2x -> 128x128)
    if (!render_handle_match(app->tex_table, render_handle_zero()))
    {
        float tw = app->tex_table_size.x * 2.0f;
        float th = app->tex_table_size.y * 2.0f;
        Rng2_F32 src = rng2p(0.0f, 0.0f, app->tex_table_size.x, app->tex_table_size.y);
        for (float y = 0.0f; y < l->h; y += th)
        {
            for (float x = 0.0f; x < l->w; x += tw)
            {
                draw_img(rng2p(x, y, x + tw, y + th), src, app->tex_table, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}, 0.0f, 0.0f, 0.0f);
            }
        }
    }

    // Subtle soft corner vignette strips for theatrical depth
    draw_rect(rng2p(0.0f, 0.0f, l->w, 84.0f), _app_col_a(0x05141000U, 0.35f), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(0.0f, l->h - 90.0f, l->w, l->h), _app_col_a(0x05141000U, 0.40f), 0.0f, 0.0f, 0.0f);

    // Color-flash pulse after Wild color change
    if (app->color_flash_timer > 0.0f)
    {
        float t = Clamp(0.0f, app->color_flash_timer / 0.7f, 1.0f);
        Vec4_F32 fc = _app_uno_color_linear(app->color_flash_color);
        fc.w = t * 0.16f;
        draw_rect(full, fc, 0.0f, 0.0f, 0.0f);
    }

    // Rich mahogany pixel wood table frame around screen edges
    float b = 12.0f;
    uint32_t wood_dark = 0x291815ffU;
    uint32_t wood_mid  = 0x4f2c22ffU;
    uint32_t wood_hi   = 0x734231ffU;
    uint32_t brass     = 0xd9a743ffU;

    draw_rect(rng2p(0.0f, 0.0f, l->w, b), _app_col(wood_mid), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(0.0f, l->h - b, l->w, l->h), _app_col(wood_mid), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(0.0f, 0.0f, b, l->h), _app_col(wood_mid), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(l->w - b, 0.0f, l->w, l->h), _app_col(wood_mid), 0.0f, 0.0f, 0.0f);

    draw_rect(rng2p(0.0f, 0.0f, l->w, 3.0f), _app_col(wood_hi), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(b, b, l->w - b, b + 3.0f), _app_col(wood_dark), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(b, l->h - b - 3.0f, l->w - b, l->h - b), _app_col(wood_dark), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(b, b, b + 3.0f, l->h - b), _app_col(wood_dark), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(l->w - b - 3.0f, b, l->w - b, l->h - b), _app_col(wood_dark), 0.0f, 0.0f, 0.0f);

    // Subtle brass inner pin-line
    draw_rect(rng2p(b + 3.0f, b + 3.0f, l->w - b - 3.0f, b + 5.0f), _app_col_a(brass & 0xffffff00U, 0.45f), 0.0f, 0.0f, 0.0f);
    draw_rect(rng2p(b + 3.0f, l->h - b - 5.0f, l->w - b - 3.0f, l->h - b - 3.0f), _app_col_a(brass & 0xffffff00U, 0.45f), 0.0f, 0.0f, 0.0f);

    // Corner brass rivets
    float rv = 7.0f;
    Vec2_F32 corners[4] = { {rv, rv}, {l->w - rv, rv}, {rv, l->h - rv}, {l->w - rv, l->h - rv} };
    for (int32_t i = 0; i < 4; i++)
    {
        draw_rect(rng2p(corners[i].x - 3.5f, corners[i].y - 3.5f, corners[i].x + 3.5f, corners[i].y + 3.5f), _app_col(wood_dark), 2.0f, 0.0f, 0.0f);
        draw_rect(rng2p(corners[i].x - 2.0f, corners[i].y - 2.0f, corners[i].x + 2.0f, corners[i].y + 2.0f), _app_col(brass), 1.0f, 0.0f, 0.0f);
    }

    // Center table medallion ring (only during play)
    if (app->game.phase != Uno_Phase_Title)
    {
        float mw = l->card_w * 3.1f;
        float mh = l->card_h * 1.65f;
        Rng2_F32 med_outer = rng2p(l->center.x - mw * 0.5f, l->center.y - mh * 0.5f, l->center.x + mw * 0.5f, l->center.y + mh * 0.5f);
        draw_rect(med_outer, _app_col_a(0x0a2e2500U, 0.55f), 40.0f, 0.0f, 1.0f);
        Vec4_F32 ring_col = _app_uno_color_linear(app->game.active_color);
        ring_col.w = 0.72f;
        draw_rect(rng2p(med_outer.x0 + 4.0f, med_outer.y0 + 4.0f, med_outer.x1 - 4.0f, med_outer.y1 - 4.0f), ring_col, 36.0f, 3.0f, 0.6f);

        // Animated curved direction arrows flanking the centerpiece
        int32_t arrow_col = (app->game.direction > 0) ? 4 : 5;
        float bob = _app_sin(app->time * 2.5f) * 3.0f;
        Vec4_F32 atint = _app_uno_color_bright(app->game.active_color);
        atint.w = 0.90f;
        _app_draw_ui_icon(bucket, app, arrow_col, 1,
            (Vec2_F32){ l->center.x, l->center.y - mh * 0.5f - 18.0f + bob }, 34.0f,
            app->ring_angle * 0.0f, atint);
    }
}

internal void _app_draw_title_screen(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    // Orbiting decorative pixel-art UNO cards floating gently on the felt!
    static const Uno_Card demo_cards[8] = {
        { Uno_Color_Red,    Uno_Value_7,       0 },
        { Uno_Color_Blue,   Uno_Value_Reverse, 1 },
        { Uno_Color_Yellow, Uno_Value_Draw2,   2 },
        { Uno_Color_Green,  Uno_Value_Skip,    3 },
        { Uno_Color_Wild,   Uno_Value_Draw4,   4 },
        { Uno_Color_Red,    Uno_Value_0,       5 },
        { Uno_Color_Blue,   Uno_Value_9,       6 },
        { Uno_Color_Wild,   Uno_Value_Wild,    7 },
    };
    float rx = l->w * 0.37f;
    float ry = l->h * 0.30f;
    for (int32_t i = 0; i < 8; i++)
    {
        float a = (float)i * (TAU_F32 / 8.0f) + app->time * 0.22f;
        Vec2_F32 pos = {
            floor_f32(l->w * 0.5f + _app_cos(a) * rx),
            floor_f32(l->h * 0.48f + _app_sin(a) * ry + _app_sin(app->time * 1.8f + (float)i) * 8.0f),
        };
        float tilt = _app_sin(app->time * 1.2f + (float)i * 1.3f) * 0.28f;
        _app_draw_card(bucket, app, demo_cards[i], true, pos, l->card_w * 0.85f, l->card_h * 0.85f, tilt, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}, true);
    }

    // Center dark subtle backdrop card for logo readability
    float panel_w = Min(520.0f, l->w - 60.0f);
    float panel_h = Min(410.0f, l->h - 70.0f);
    Rng2_F32 card_panel = rng2p(
        l->w * 0.5f - panel_w * 0.5f,
        l->h * 0.5f - panel_h * 0.5f,
        l->w * 0.5f + panel_w * 0.5f,
        l->h * 0.5f + panel_h * 0.5f
    );
    _app_draw_panel(card_panel, 0x16292500U, 0xf5be2e00U, 0.90f);

    // Handcrafted pixel-art UNO! title logo
    if (!render_handle_match(app->tex_title, render_handle_zero()))
    {
        float logo_scale = Clamp(1.6f, (panel_w - 60.0f) / app->tex_title_size.x, 2.35f);
        float lw = floor_f32(app->tex_title_size.x * logo_scale);
        float lh = floor_f32(app->tex_title_size.y * logo_scale);
        float float_y = _app_sin(app->time * 2.4f) * 5.0f;
        Vec2_F32 lc = { floor_f32(l->w * 0.5f), floor_f32(card_panel.y0 + 104.0f + float_y) };
        Rng2_F32 ldst = rng2p(lc.x - lw * 0.5f, lc.y - lh * 0.5f, lc.x + lw * 0.5f, lc.y + lh * 0.5f);
        Rng2_F32 lsrc = rng2p(0.0f, 0.0f, app->tex_title_size.x, app->tex_title_size.y);
        draw_img(ldst, lsrc, app->tex_title, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}, 0.0f, 0.0f, 0.0f);
    }

    // Subtitle
    _app_draw_text_centered(app, str8("PIXEL TABLETOP EDITION"), 16.0f,
        (Vec2_F32){ l->w * 0.5f, card_panel.y0 + 194.0f }, _app_col(0xffe875ffU), 1.5f);

    // Main PLAY button
    Rng2_F32 play_rect = rng2p(l->w * 0.5f - 115.0f, card_panel.y0 + 220.0f, l->w * 0.5f + 115.0f, card_panel.y0 + 276.0f);
    if (_app_draw_button(app, play_rect, str8("PLAY"), 28.0f, 0xe03c42ffU, 0xff5a5fffU, 0xf5be2effU, true))
    {
        _app_play_sfx(app, App_Sfx_Click);
        uno_start_round(&app->game, true);
    }

    // Rule toggle pills side by side
    float pill_w = (panel_w - 72.0f) * 0.5f;
    Rng2_F32 stack_rect = rng2p(card_panel.x0 + 28.0f, card_panel.y0 + 298.0f, card_panel.x0 + 28.0f + pill_w, card_panel.y0 + 340.0f);
    Str8 stack_lbl = app->game.rules.stack_draw_cards ? str8("STACK +2/+4: ON") : str8("STACK +2/+4: OFF");
    if (_app_draw_button(app, stack_rect, stack_lbl, 14.0f,
        app->game.rules.stack_draw_cards ? 0x2cb55dffU : 0x3a4854ffU,
        app->game.rules.stack_draw_cards ? 0x42cf72ffU : 0x4f6170ffU,
        0xd9ceb0ffU, false))
    {
        app->game.rules.stack_draw_cards = !app->game.rules.stack_draw_cards;
        _app_play_sfx(app, App_Sfx_Click);
    }

    Rng2_F32 spd_rect = rng2p(stack_rect.x1 + 16.0f, stack_rect.y0, stack_rect.x1 + 16.0f + pill_w, stack_rect.y1);
    Str8 spd_lbl = str8("AI: NORMAL");
    if (app->game.rules.ai_speed == Uno_Speed_Chill) { spd_lbl = str8("AI: CHILL"); }
    else if (app->game.rules.ai_speed == Uno_Speed_Fast) { spd_lbl = str8("AI: FAST"); }
    if (_app_draw_button(app, spd_rect, spd_lbl, 14.0f, 0x2c82dbffU, 0x4a9cf0ffU, 0xd9ceb0ffU, false))
    {
        app->game.rules.ai_speed = (Uno_Speed)((app->game.rules.ai_speed + 1) % Uno_Speed_COUNT);
        _app_play_sfx(app, App_Sfx_Click);
    }

    // Compact controls legend
    _app_draw_text_centered(app, str8("Click or Arrows+Enter  |  D Draw  |  U UNO!  |  M Mute  |  F11 Fullscreen"),
        12.0f, (Vec2_F32){ l->w * 0.5f, card_panel.y1 - 24.0f }, _app_col(0xc9dfd2ffU), 1.0f);
}

internal void _app_draw_opponent_seat(Draw_Bucket *bucket, App_State *app, const App_Layout *l, int32_t seat)
{
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);
    const Uno_Player *p = &app->game.players[seat];
    Vec2_F32 pos = l->seat_pos[seat];
    bool is_turn = (app->game.current_player == seat && app->game.phase != Uno_Phase_RoundOver);

    // Mini fan of card backs behind/beside seat
    int32_t vis = Min(p->hand.count, 7);
    float mw = l->card_w * 0.42f;
    float mh = l->card_h * 0.42f;
    if (vis > 0)
    {
        Vec2_F32 fan_ctr = pos;
        if (seat == 1)      { fan_ctr.x += 78.0f; }
        else if (seat == 3) { fan_ctr.x -= 78.0f; }
        else if (seat == 2) { fan_ctr.y += 58.0f; }

        float step = (seat == 2) ? 14.0f : 11.0f;
        float start = -((float)(vis - 1) * step) * 0.5f;
        for (int32_t i = 0; i < vis; i++)
        {
            Vec2_F32 cpos = fan_ctr;
            float ang = 0.0f;
            if (seat == 2)
            {
                cpos.x += start + step * (float)i;
                ang = ((float)i - (float)(vis - 1) * 0.5f) * 0.06f;
            }
            else
            {
                cpos.y += start + step * (float)i;
                ang = (seat == 1 ? 1.57f : -1.57f) + ((float)i - (float)(vis - 1) * 0.5f) * 0.04f;
            }
            _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_BACK_COL, UNO_CARD_BACK_ROW, cpos, mw, mh, ang, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
        }
    }

    // Active turn golden pulsing halo behind portrait badge
    float box_w = 104.0f;
    float box_h = 92.0f;
    Rng2_F32 badge = rng2p(pos.x - box_w * 0.5f, pos.y - box_h * 0.5f, pos.x + box_w * 0.5f, pos.y + box_h * 0.5f);
    if (is_turn)
    {
        float pulse = 0.55f + 0.45f * _app_sin(app->time * 6.0f);
        draw_rect(rng2p(badge.x0 - 5.0f, badge.y0 - 5.0f, badge.x1 + 5.0f, badge.y1 + 5.0f),
            _app_col_a(0xffe87500U, 0.45f + 0.35f * pulse), 9.0f, 0.0f, 1.0f);
    }

    _app_draw_panel(badge, is_turn ? 0x243d3400U : 0x16242600U, is_turn ? 0xffe87500U : 0x4f686900U, 0.94f);

    // Avatar sprite
    float bob = is_turn ? _app_sin(app->time * 7.0f) * 2.5f : 0.0f;
    _app_draw_ui_icon(bucket, app, seat, 1, (Vec2_F32){ pos.x, badge.y0 + 27.0f + bob }, 44.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});

    // Name + Card Count
    _app_draw_text_centered(app, uno_player_name(seat), 14.0f,
        (Vec2_F32){ pos.x, badge.y0 + 60.0f }, is_turn ? _app_col(0xffe875ffU) : _app_col(0xf5eed6ffU), 1.5f);
    Str8 cstr = str8f(scratch.arena, "%d CARDS", p->hand.count);
    _app_draw_text_centered(app, cstr, 12.0f,
        (Vec2_F32){ pos.x, badge.y0 + 78.0f }, (p->hand.count <= 2) ? _app_col(0xff8078ffU) : _app_col(0xa8c9beffU), 1.0f);

    // UNO! speech badge OR clickable CATCH! button!
    if (p->hand.count == 1 && p->forgot_uno)
    {
        float cy = (seat == 2) ? (badge.y1 + 10.0f) : (badge.y0 - 42.0f);
        Rng2_F32 catch_rect = rng2p(pos.x - 46.0f, cy, pos.x + 46.0f, cy + 32.0f);
        if (_app_draw_button(app, catch_rect, str8("CATCH!"), 14.0f, 0xe03c42ffU, 0xff6b6bffU, 0xffe875ffU, true))
        {
            uno_action_catch_uno(&app->game, seat);
        }
    }
    else if (p->hand.count == 1 && p->called_uno)
    {
        float cy = (seat == 2) ? (badge.y1 + 10.0f) : (badge.y0 - 34.0f);
        Rng2_F32 ubadge = rng2p(pos.x - 32.0f, cy, pos.x + 32.0f, cy + 26.0f);
        _app_draw_panel(ubadge, 0xc7262e00U, 0xffe87500U, 0.96f);
        _app_draw_text_centered(app, str8("UNO!"), 14.0f, center_rng2(ubadge), _app_col(0xfff29cffU), 1.5f);
    }

    arena_scratch_end(scratch);
}

internal void _app_draw_center_piles(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);
    bool human_turn = (app->game.current_player == 0 && app->game.phase == Uno_Phase_Playing);
    bool hover_deck = human_turn && _app_point_in_rect(app->mouse_pos, l->deck_rect);

    // Draw Pile thick layered paper side stack underneath
    int32_t layers = Clamp(0, app->game.draw_count / 12, 4);
    for (int32_t i = layers; i >= 1; i--)
    {
        Vec2_F32 off = { l->deck_pos.x, l->deck_pos.y + (float)i * 3.0f };
        _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_DECKSIDE_COL, UNO_CARD_DECKSIDE_ROW, off, l->card_w, l->card_h, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
    }
    if (app->game.draw_count > 0)
    {
        float lift = hover_deck ? -6.0f : 0.0f;
        Vec2_F32 top_pos = { l->deck_pos.x, l->deck_pos.y + lift };
        _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_BACK_COL, UNO_CARD_BACK_ROW, top_pos, l->card_w, l->card_h, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
        if (hover_deck)
        {
            _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_HOVER_COL, UNO_CARD_HOVER_ROW, top_pos, l->card_w + 4.0f, l->card_h + 4.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
        }
        else if (human_turn && (!uno_player_has_playable_card(&app->game, 0) || app->game.pending_draw > 0))
        {
            float p = 0.55f + 0.45f * _app_sin(app->time * 6.0f);
            _app_draw_card_sprite_colrow(bucket, app, UNO_CARD_GLOW_COL, UNO_CARD_GLOW_ROW, top_pos, l->card_w + 4.0f, l->card_h + 4.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, p});
        }
    }

    // Draw pile label / penalty badge
    if (app->game.pending_draw > 0)
    {
        Str8 pen = str8f(scratch.arena, "TAKE +%d", app->game.pending_draw);
        Rng2_F32 pr = rng2p(l->deck_pos.x - 48.0f, l->deck_pos.y - l->card_h * 0.5f - 30.0f, l->deck_pos.x + 48.0f, l->deck_pos.y - l->card_h * 0.5f - 6.0f);
        _app_draw_panel(pr, 0xb8222a00U, 0xffe87500U, 0.96f);
        _app_draw_text_centered(app, pen, 14.0f, center_rng2(pr), _app_col(0xfff29cffU), 1.5f);
    }
    Str8 deck_cnt = str8f(scratch.arena, "DECK: %d", app->game.draw_count);
    _app_draw_text_centered(app, deck_cnt, 12.0f, (Vec2_F32){ l->deck_pos.x, l->deck_pos.y + l->card_h * 0.5f + 16.0f }, _app_col(0xdfefe6ffU), 1.5f);

    // Discard Pile (top few fanned cards)
    for (int32_t i = 0; i < app->discard_pose_count; i++)
    {
        const App_Discard_Pose *dp = &app->discard_poses[i];
        Vec2_F32 cpos = { l->discard_pos.x + dp->offset.x, l->discard_pos.y + dp->offset.y };
        _app_draw_card(bucket, app, dp->card, true, cpos, l->card_w, l->card_h, dp->angle, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}, (i == app->discard_pose_count - 1));
    }

    // Active Color Gem indicator right below discard pile
    Vec2_F32 gem_pos = { l->discard_pos.x - 28.0f, l->discard_pos.y + l->card_h * 0.5f + 18.0f };
    _app_draw_ui_icon(bucket, app, (int32_t)app->game.active_color, 0, gem_pos, 26.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
    _app_draw_text_centered(app, uno_color_name(app->game.active_color), 14.0f,
        (Vec2_F32){ l->discard_pos.x + 12.0f, gem_pos.y }, _app_uno_color_bright(app->game.active_color), 1.5f);

    // PASS button when human drew a playable card
    if (app->game.phase == Uno_Phase_PostDraw && app->game.current_player == 0)
    {
        if (_app_draw_button(app, l->pass_btn_rect, str8("PASS TURN"), 14.0f, 0x3b4d5affU, 0x526a7affU, 0xf5be2effU, false))
        {
            _app_play_sfx(app, App_Sfx_Click);
            uno_action_pass_turn(&app->game);
        }
    }

    // Click draw pile
    if (hover_deck && app->mouse_pressed)
    {
        uno_action_draw_card(&app->game);
    }

    arena_scratch_end(scratch);
}

internal void _app_draw_player_hand(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    const Uno_Player *human = &app->game.players[0];
    int32_t hc = human->hand.count;
    bool human_turn = (app->game.current_player == 0 &&
        (app->game.phase == Uno_Phase_Playing || app->game.phase == Uno_Phase_PostDraw));

    // Determine hovered card (rightmost overlapping card wins)
    app->hovered_card = -1;
    if (human_turn)
    {
        for (int32_t i = hc - 1; i >= 0; i--)
        {
            if (_app_point_in_rect(app->mouse_pos, l->hand_card_rects[i]))
            {
                app->hovered_card = i;
                app->use_kb_selection = false;
                break;
            }
        }
    }

    int32_t focus_idx = app->use_kb_selection ? app->selected_card : app->hovered_card;
    if (focus_idx >= hc) { focus_idx = hc - 1; }

    // Draw non-focused cards first, then draw focused card on top!
    for (int32_t pass = 0; pass < 2; pass++)
    {
        for (int32_t i = 0; i < hc; i++)
        {
            bool is_focus = (i == focus_idx && human_turn);
            if ((pass == 0 && is_focus) || (pass == 1 && !is_focus)) { continue; }

            Uno_Card card = human->hand.cards[i];
            bool playable = human_turn && uno_card_is_playable(&app->game, card);
            if (app->game.phase == Uno_Phase_PostDraw && i != app->game.drawn_card_index)
            {
                playable = false;
            }

            float target_lift = 0.0f;
            if (is_focus && playable)       { target_lift = 30.0f; }
            else if (is_focus)              { target_lift = 14.0f; }
            else if (playable)              { target_lift = 10.0f; }
            app->card_hover_lift[i] = _app_lerp(app->card_hover_lift[i], target_lift, 0.25f);

            Rng2_F32 r = l->hand_card_rects[i];
            float fan_t = (hc > 1) ? ((float)i / (float)(hc - 1) - 0.5f) : 0.0f;
            float arch_y = fan_t * fan_t * Min(22.0f, (float)hc * 2.2f);
            float ang = is_focus ? 0.0f : (fan_t * Min(0.16f, (float)hc * 0.018f));
            float scale_bump = is_focus ? 1.09f : 1.0f;

            Vec2_F32 c = {
                floor_f32((r.x0 + r.x1) * 0.5f),
                floor_f32((r.y0 + r.y1) * 0.5f - app->card_hover_lift[i] + arch_y),
            };
            Vec4_F32 tint = (playable || !human_turn)
                ? (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}
                : (Vec4_F32){0.62f, 0.65f, 0.68f, 1.0f};

            _app_draw_card(bucket, app, card, true, c, l->card_w * scale_bump, l->card_h * scale_bump, ang, tint, true);

            if (playable)
            {
                float p = 0.55f + 0.45f * _app_sin(app->time * 5.0f + (float)i * 0.4f);
                int32_t gcol = is_focus ? UNO_CARD_HOVER_COL : UNO_CARD_GLOW_COL;
                int32_t grow = is_focus ? UNO_CARD_HOVER_ROW : UNO_CARD_GLOW_ROW;
                _app_draw_card_sprite_colrow(bucket, app, gcol, grow, c, l->card_w * scale_bump + 4.0f, l->card_h * scale_bump + 4.0f, ang, (Vec4_F32){1.0f, 1.0f, 1.0f, is_focus ? 1.0f : p});
            }
        }
    }

    // Play clicked card
    if (human_turn && app->mouse_pressed && app->hovered_card >= 0)
    {
        uno_action_play_card(&app->game, app->hovered_card);
    }

    // Player "YOUR TURN" tag above hand
    if (human_turn)
    {
        Str8 tag = (app->game.phase == Uno_Phase_PostDraw)
            ? str8("PLAY DRAWN CARD OR PASS")
            : (app->game.pending_draw > 0 ? str8("STACK +2/+4 OR CLICK DECK") : str8("YOUR TURN"));
        Rng2_F32 tag_r = rng2p(l->center.x - 128.0f, l->h - l->card_h - 68.0f, l->center.x + 128.0f, l->h - l->card_h - 42.0f);
        _app_draw_panel(tag_r, 0x162d2600U, 0xffe87500U, 0.92f);
        _app_draw_text_centered(app, tag, 14.0f, center_rng2(tag_r), _app_col(0xffe875ffU), 1.5f);
    }

    // Dedicated glowing UNO! button
    int32_t catch_seat = -1;
    bool can_catch = uno_can_catch_anyone(&app->game, &catch_seat);
    bool urgent = can_catch || (human->hand.count == 1 && human->forgot_uno) || (human->hand.count == 2 && !app->game.human_uno_armed);
    Str8 uno_lbl = can_catch ? str8("CATCH!") : (app->game.human_uno_armed || (human->hand.count == 1 && human->called_uno) ? str8("SAFE!") : str8("UNO!"));
    uint32_t ubase = urgent ? 0xe03c42ffU : 0x453b4dffU;
    uint32_t uhi   = urgent ? 0xff6b6bffU : 0x5c4f66ffU;
    uint32_t urim  = urgent ? 0xffe875ffU : 0x998e7effU;
    if (_app_draw_button(app, l->uno_btn_rect, uno_lbl, 20.0f, ubase, uhi, urim, urgent))
    {
        if (!uno_action_call_uno(&app->game))
        {
            _app_play_sfx(app, App_Sfx_Error);
        }
    }
}

internal void _app_draw_hud(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);

    // Top-left compact match info pill
    Rng2_F32 info = rng2p(24.0f, 22.0f, 232.0f, 66.0f);
    _app_draw_panel(info, 0x16242600U, 0x4e6c6900U, 0.90f);
    _app_draw_ui_icon(bucket, app, 0, 1, (Vec2_F32){ info.x0 + 24.0f, (info.y0 + info.y1) * 0.5f }, 30.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
    Str8 score_txt = str8f(scratch.arena, "RND %d  |  %d PTS", app->game.round_number, app->game.players[0].score);
    _app_draw_text_centered(app, score_txt, 14.0f, (Vec2_F32){ info.x0 + 124.0f, (info.y0 + info.y1) * 0.5f }, _app_col(0xffe875ffU), 1.5f);

    // Top-right crisp icon buttons: Sound, Restart, Fullscreen, Home
    float bsz = 40.0f;
    float gap = 8.0f;
    float rx = l->w - 24.0f - bsz;
    float ry = 22.0f;

    if (_app_draw_icon_button(bucket, app, rng2p(rx, ry, rx + bsz, ry + bsz), 7, 1))
    {
        _app_play_sfx(app, App_Sfx_Click);
        uno_return_to_title(&app->game);
    }
    rx -= (bsz + gap);
    if (_app_draw_icon_button(bucket, app, rng2p(rx, ry, rx + bsz, ry + bsz), 4, 2))
    {
        _app_play_sfx(app, App_Sfx_Click);
        wl_window_set_fullscreen(app->window, !wl_window_is_fullscreen(app->window));
    }
    rx -= (bsz + gap);
    if (_app_draw_icon_button(bucket, app, rng2p(rx, ry, rx + bsz, ry + bsz), 7, 0))
    {
        _app_play_sfx(app, App_Sfx_Click);
        uno_start_round(&app->game, false);
    }
    rx -= (bsz + gap);
    if (_app_draw_icon_button(bucket, app, rng2p(rx, ry, rx + bsz, ry + bsz), app->muted ? 6 : 5, 0))
    {
        app->muted = !app->muted;
        if (!app->muted) { _app_play_sfx(app, App_Sfx_Click); }
    }

    arena_scratch_end(scratch);
}

internal void _app_draw_wild_picker(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    draw_rect(rng2p(0.0f, 0.0f, l->w, l->h), _app_col_a(0x070d1200U, 0.62f), 0.0f, 0.0f, 0.0f);

    float mw = 390.0f;
    float mh = 196.0f;
    Rng2_F32 box = rng2p(l->center.x - mw * 0.5f, l->center.y - mh * 0.5f, l->center.x + mw * 0.5f, l->center.y + mh * 0.5f);
    _app_draw_panel(box, 0x1a263000U, 0xf5be2e00U, 0.98f);

    _app_draw_text_centered(app, str8("CHOOSE COLOR"), 20.0f, (Vec2_F32){ l->center.x, box.y0 + 34.0f }, _app_col(0xffe875ffU), 2.0f);

    app->hovered_wild_color = -1;
    static const char *keys[4] = { "1/R", "2/Y", "3/G", "4/B" };
    float slot_w = 78.0f;
    float start_x = l->center.x - (slot_w * 4.0f + 12.0f * 3.0f) * 0.5f;
    float gy = box.y0 + 104.0f;

    for (int32_t c = 0; c < 4; c++)
    {
        float x0 = start_x + (slot_w + 12.0f) * (float)c;
        Rng2_F32 sr = rng2p(x0, gy - 44.0f, x0 + slot_w, gy + 44.0f);
        bool hover = _app_point_in_rect(app->mouse_pos, sr);
        if (hover) { app->hovered_wild_color = c; }
        float lift = hover ? -5.0f : 0.0f;

        Rng2_F32 br = rng2p(sr.x0, sr.y0 + lift, sr.x1, sr.y1 + lift);
        _app_draw_panel(br, hover ? 0x2c3c4800U : 0x16202800U, hover ? 0xffe87500U : 0x455a6400U, 0.96f);
        _app_draw_ui_icon(bucket, app, c, 0, (Vec2_F32){ center_rng2(br).x, br.y0 + 34.0f }, hover ? 50.0f : 44.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
        _app_draw_text_centered(app, str8_from_cstr((char *)keys[c]), 12.0f, (Vec2_F32){ center_rng2(br).x, br.y1 - 16.0f }, _app_uno_color_bright((Uno_Color)c), 1.0f);

        if (hover && app->mouse_pressed)
        {
            uno_action_pick_color(&app->game, (Uno_Color)c);
        }
    }
}

internal void _app_draw_round_over(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);
    draw_rect(rng2p(0.0f, 0.0f, l->w, l->h), _app_col_a(0x060b1000U, 0.65f), 0.0f, 0.0f, 0.0f);

    float mw = 460.0f;
    float mh = 390.0f;
    Rng2_F32 box = rng2p(l->w * 0.5f - mw * 0.5f, l->h * 0.5f - mh * 0.5f, l->w * 0.5f + mw * 0.5f, l->h * 0.5f + mh * 0.5f);
    _app_draw_panel(box, 0x16242800U, 0xffe87500U, 0.98f);

    int32_t wseat = Clamp(0, app->game.winner, UNO_MAX_PLAYERS - 1);
    float bob = _app_sin(app->time * 4.0f) * 3.0f;
    _app_draw_ui_icon(bucket, app, 4, 0, (Vec2_F32){ l->w * 0.5f - 106.0f, box.y0 + 48.0f + bob }, 44.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});
    _app_draw_ui_icon(bucket, app, 4, 0, (Vec2_F32){ l->w * 0.5f + 106.0f, box.y0 + 48.0f + bob }, 44.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});

    Str8 headline = (wseat == 0) ? str8("YOU WIN!") : str8f(scratch.arena, "%.*s WINS!", str8_varg(uno_player_name(wseat)));
    _app_draw_text_centered(app, headline, 28.0f, (Vec2_F32){ l->w * 0.5f, box.y0 + 48.0f }, _app_col(0xffe875ffU), 2.5f);

    // Table header
    float ry = box.y0 + 98.0f;
    _app_draw_text_shadow(app, str8("PLAYER"), 12.0f, (Vec2_F32){ box.x0 + 68.0f, ry }, _app_col(0x9fb8aeffU), 1.0f);
    _app_draw_text_shadow(app, str8("CARDS"),  12.0f, (Vec2_F32){ box.x0 + 215.0f, ry }, _app_col(0x9fb8aeffU), 1.0f);
    _app_draw_text_shadow(app, str8("ROUND"),  12.0f, (Vec2_F32){ box.x0 + 295.0f, ry }, _app_col(0x9fb8aeffU), 1.0f);
    _app_draw_text_shadow(app, str8("TOTAL"),  12.0f, (Vec2_F32){ box.x0 + 372.0f, ry }, _app_col(0x9fb8aeffU), 1.0f);
    ry += 12.0f;

    for (int32_t i = 0; i < app->game.player_count; i++)
    {
        const Uno_Player *p = &app->game.players[i];
        bool win = (i == wseat);
        Rng2_F32 row = rng2p(box.x0 + 20.0f, ry, box.x1 - 20.0f, ry + 42.0f);
        draw_rect(row, _app_col_a(win ? 0x2e4a3800U : 0x1c2e3300U, 0.92f), 4.0f, 0.0f, 0.5f);
        _app_draw_ui_icon(bucket, app, i, 1, (Vec2_F32){ row.x0 + 24.0f, (row.y0 + row.y1) * 0.5f }, 30.0f, 0.0f, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f});

        Vec4_F32 tc = win ? _app_col(0xffe875ffU) : _app_col(0xf5eed6ffU);
        float ty = (row.y0 + row.y1) * 0.5f + 5.0f;
        _app_draw_text_shadow(app, uno_player_name(i), 16.0f, (Vec2_F32){ box.x0 + 68.0f, ty }, tc, 1.5f);
        _app_draw_text_shadow(app, str8f(scratch.arena, "%d", p->hand.count), 16.0f, (Vec2_F32){ box.x0 + 225.0f, ty }, tc, 1.5f);
        Str8 rpts = win ? str8f(scratch.arena, "+%d", p->last_round_pts) : str8f(scratch.arena, "%d", p->last_round_pts);
        _app_draw_text_shadow(app, rpts, 16.0f, (Vec2_F32){ box.x0 + 300.0f, ty }, win ? _app_col(0x6ef096ffU) : _app_col(0xff9b93ffU), 1.5f);
        _app_draw_text_shadow(app, str8f(scratch.arena, "%d", p->score), 16.0f, (Vec2_F32){ box.x0 + 378.0f, ty }, _app_col(0xffe875ffU), 1.5f);
        ry += 48.0f;
    }

    Rng2_F32 next_btn = rng2p(box.x0 + 32.0f, box.y1 - 68.0f, l->w * 0.5f - 8.0f, box.y1 - 22.0f);
    Rng2_F32 menu_btn = rng2p(l->w * 0.5f + 8.0f, box.y1 - 68.0f, box.x1 - 32.0f, box.y1 - 22.0f);
    if (_app_draw_button(app, next_btn, str8("NEXT ROUND"), 16.0f, 0x2cb55dffU, 0x45d678ffU, 0xffe875ffU, true))
    {
        _app_play_sfx(app, App_Sfx_Click);
        uno_start_round(&app->game, false);
    }
    if (_app_draw_button(app, menu_btn, str8("MAIN MENU"), 16.0f, 0x3b4d5affU, 0x526a7affU, 0xd9ceb0ffU, false))
    {
        _app_play_sfx(app, App_Sfx_Click);
        uno_return_to_title(&app->game);
    }

    arena_scratch_end(scratch);
}

internal void _app_draw_fx(Draw_Bucket *bucket, App_State *app, const App_Layout *l)
{
    // Flying cards
    for (int32_t i = 0; i < APP_MAX_FLYING_CARDS; i++)
    {
        const App_Flying_Card *f = &app->flying[i];
        if (!f->active) { continue; }
        float u = _app_ease_out_cubic(f->t / f->duration);
        float arc = _app_sin(Clamp(0.0f, f->t / f->duration, 1.0f) * PI_F32) * 38.0f;
        Vec2_F32 pos = {
            _app_lerp(f->start_pos.x, f->end_pos.x, u),
            _app_lerp(f->start_pos.y, f->end_pos.y, u) - arc,
        };
        float ang = _app_lerp(f->start_angle, f->end_angle, u);
        float sc = _app_lerp(f->start_scale, f->end_scale, u) * (1.0f + 0.08f * _app_sin(u * PI_F32));
        _app_draw_card(bucket, app, f->card, f->face_up, pos, l->card_w * sc, l->card_h * sc, ang, (Vec4_F32){1.0f, 1.0f, 1.0f, 1.0f}, true);
    }

    // Particles & sparkles
    for (int32_t i = 0; i < APP_MAX_PARTICLES; i++)
    {
        const App_Particle *p = &app->particles[i];
        if (!p->active) { continue; }
        float a = Clamp(0.0f, p->life / p->max_life, 1.0f);
        Vec4_F32 c = p->color;
        c.w *= a;
        if (p->is_sparkle)
        {
            _app_draw_ui_icon(bucket, app, 6, 1, p->pos, p->size * 2.0f, p->angle, c);
        }
        else
        {
            float hs = p->size * 0.5f;
            _app_xform_push(bucket, _app_xform_trs(p->pos, p->angle, 1.0f, 1.0f));
            draw_rect(rng2p(p->pos.x - hs, p->pos.y - hs * 0.6f, p->pos.x + hs, p->pos.y + hs * 0.6f), c, 0.0f, 0.0f, 0.0f);
            _app_xform_pop(bucket);
        }
    }

    // Floating outlined action toasts (fixed raster size + GPU xform scale to avoid font atlas churn)
    for (int32_t i = 0; i < APP_MAX_TOASTS; i++)
    {
        const App_Toast *t = &app->toasts[i];
        if (!t->active) { continue; }
        float prog = 1.0f - Clamp(0.0f, t->life / t->max_life, 1.0f);
        float alpha = (prog < 0.72f) ? 1.0f : (1.0f - (prog - 0.72f) / 0.28f);
        float pop = _app_ease_out_back(Min(1.0f, prog * 4.5f));
        float zoom = t->scale * (0.85f + 0.15f * pop);
        Vec4_F32 c = t->color;
        c.w *= alpha;
        Str8 s = { (uint8_t *)t->text_buf, t->text_len, t->text_len };
        Vec2_F32 pos = { floor_f32(t->pos.x), floor_f32(t->pos.y - prog * 34.0f) };
        _app_xform_push(bucket, _app_xform_trs(pos, 0.0f, zoom, zoom));
        _app_draw_text_centered(app, s, 20.0f, pos, c, 2.0f);
        _app_xform_pop(bucket);
    }
}

// Public App Lifecycle
//=============================================================================

internal void app_init(App_State *app)
{
    wl_init();
    app->window = wl_window_open(str8(APP_NAME));

    // Open at crisp 1280x720 centered on primary monitor (responsive if resized!)
    _Wl_Window *win = HandleUnpack(_Wl_Window, app->window);
    if (win != NULL && win->rgfw_window != NULL)
    {
        Rng2_F32 disp = wl_display_rect();
        int32_t target_w = 1280;
        int32_t target_h = 720;
        if (disp.x1 > 0 && disp.y1 > 0)
        {
            target_w = (int32_t)Min((float)target_w, disp.x1 - 80.0f);
            target_h = (int32_t)Min((float)target_h, disp.y1 - 80.0f);
        }
        RGFW_window_resize(win->rgfw_window, target_w, target_h);
        if (disp.x1 > target_w && disp.y1 > target_h)
        {
            wl_window_pos_set(app->window,
                (size_t)((disp.x1 - (float)target_w) * 0.5f),
                (size_t)((disp.y1 - (float)target_h) * 0.5f));
        }
    }

    render_init();
    font_init();
    app->font = font_tag_from_static_data(APP_LOAD_FILE("assets/font/", font, ttf, app->arena));
    app->window_equip = render_window_equip(app->window);

    // Load QOI assets
    Img icon = APP_LOAD_QOI("assets/images/", logo, app->arena);
    wl_window_set_icon(app->window, icon);
    app->tex_icon = _app_tex_from_img(icon);

    Img cards = APP_LOAD_QOI("assets/images/", uno_cards, app->arena);
    app->tex_cards = _app_tex_from_img(cards);
    app->tex_cards_size = (Vec2_F32){ (float)cards.width, (float)cards.height };

    Img ui = APP_LOAD_QOI("assets/images/", uno_ui, app->arena);
    app->tex_ui = _app_tex_from_img(ui);
    app->tex_ui_size = (Vec2_F32){ (float)ui.width, (float)ui.height };

    Img table = APP_LOAD_QOI("assets/images/", uno_table, app->arena);
    app->tex_table = _app_tex_from_img(table);
    app->tex_table_size = (Vec2_F32){ (float)table.width, (float)table.height };

    Img title = APP_LOAD_QOI("assets/images/", uno_title, app->arena);
    app->tex_title = _app_tex_from_img(title);
    app->tex_title_size = (Vec2_F32){ (float)title.width, (float)title.height };

    // Audio SFX synthesis
    _app_init_sfx(app);

    // Seed RNG & initialize game state
    uint64_t seed = time_now_us();
    app->fx_rng = (uint32_t)(seed ^ (seed >> 16));
    uno_init(&app->game, seed);
    app->hovered_card = -1;
    app->hovered_wild_color = -1;
    app->last_frame_us = time_now_us();
}

internal void app_frame(App_State *app)
{
    font_frame();
    Arena_Temp scratch = arena_scratch_begin(NULL, 0);

    uint64_t now = time_now_us();
    float dt = (float)(now - app->last_frame_us) / 1000000.0f;
    app->last_frame_us = now;
    dt = Clamp(0.001f, dt, 0.05f);
    app->time += dt;

    app->mouse_pressed = false;
    Wl_Event_List events = wl_events_get(scratch.arena, false);
    for (Wl_Event *ev = events.first; ev != NULL; ev = ev->next)
    {
        if (ev->kind == Wl_Event_Kind_WindowClose)
        {
            wl_exit();
            break;
        }
        else if (ev->kind == Wl_Event_Kind_MouseMove)
        {
            app->mouse_pos = ev->pos;
        }
        else if (ev->kind == Wl_Event_Kind_Press && ev->key == Wl_Key_LeftMouseButton)
        {
            app->mouse_pos = ev->pos;
            app->mouse_down = true;
            app->mouse_pressed = true;
        }
        else if (ev->kind == Wl_Event_Kind_Release && ev->key == Wl_Key_LeftMouseButton)
        {
            app->mouse_down = false;
        }
        else if (ev->kind == Wl_Event_Kind_Press)
        {
            if (ev->key == Wl_Key_Esc)
            {
                if (app->game.phase == Uno_Phase_Title) { wl_exit(); break; }
                else { uno_return_to_title(&app->game); }
            }
            else if (ev->key == Wl_Key_F11)
            {
                wl_window_set_fullscreen(app->window, !wl_window_is_fullscreen(app->window));
            }
            else if (ev->key == Wl_Key_M)
            {
                app->muted = !app->muted;
            }
            else if (app->game.phase == Uno_Phase_Title)
            {
                if (ev->key == Wl_Key_Return || ev->key == Wl_Key_Space)
                {
                    _app_play_sfx(app, App_Sfx_Click);
                    uno_start_round(&app->game, true);
                }
            }
            else if (app->game.phase == Uno_Phase_PickColor)
            {
                if (ev->key == Wl_Key_1 || ev->key == Wl_Key_R) { uno_action_pick_color(&app->game, Uno_Color_Red); }
                else if (ev->key == Wl_Key_2 || ev->key == Wl_Key_Y) { uno_action_pick_color(&app->game, Uno_Color_Yellow); }
                else if (ev->key == Wl_Key_3 || ev->key == Wl_Key_G) { uno_action_pick_color(&app->game, Uno_Color_Green); }
                else if (ev->key == Wl_Key_4 || ev->key == Wl_Key_B) { uno_action_pick_color(&app->game, Uno_Color_Blue); }
            }
            else if (app->game.phase == Uno_Phase_RoundOver)
            {
                if (ev->key == Wl_Key_Return || ev->key == Wl_Key_Space || ev->key == Wl_Key_R)
                {
                    _app_play_sfx(app, App_Sfx_Click);
                    uno_start_round(&app->game, false);
                }
            }
            else
            {
                int32_t hc = app->game.players[0].hand.count;
                if (ev->key == Wl_Key_Left && hc > 0)
                {
                    app->use_kb_selection = true;
                    app->selected_card = (app->selected_card - 1 + hc) % hc;
                }
                else if (ev->key == Wl_Key_Right && hc > 0)
                {
                    app->use_kb_selection = true;
                    app->selected_card = (app->selected_card + 1) % hc;
                }
                else if ((ev->key == Wl_Key_Return || ev->key == Wl_Key_Space) && app->game.current_player == 0)
                {
                    if (app->use_kb_selection && app->selected_card >= 0 && app->selected_card < hc)
                    {
                        uno_action_play_card(&app->game, app->selected_card);
                    }
                    else if (app->game.phase == Uno_Phase_PostDraw)
                    {
                        uno_action_play_card(&app->game, app->game.drawn_card_index);
                    }
                    else
                    {
                        uno_action_draw_card(&app->game);
                    }
                }
                else if (ev->key == Wl_Key_D && app->game.current_player == 0)
                {
                    uno_action_draw_card(&app->game);
                }
                else if (ev->key == Wl_Key_P && app->game.phase == Uno_Phase_PostDraw)
                {
                    uno_action_pass_turn(&app->game);
                }
                else if (ev->key == Wl_Key_U)
                {
                    uno_action_call_uno(&app->game);
                }
                else if (ev->key == Wl_Key_R)
                {
                    uno_start_round(&app->game, false);
                }
            }
        }
    }

    Rng2_F32 canvas_rect = wl_canvas_rect_from_window(app->window);
    App_Layout layout = _app_compute_layout(app, canvas_rect);

    // Advance simulation & consume events into visuals/audio
    uno_update(&app->game, dt);
    _app_process_game_events(app, &layout);

    // Update FX animations
    app->ring_angle += (float)app->game.direction * dt * 0.9f;
    if (app->shake_timer > 0.0f) { app->shake_timer = Max(0.0f, app->shake_timer - dt); }
    if (app->color_flash_timer > 0.0f) { app->color_flash_timer = Max(0.0f, app->color_flash_timer - dt); }

    if (app->confetti_timer > 0.0f)
    {
        app->confetti_timer -= dt;
        if (_app_frand(app) < 0.45f)
        {
            Vec2_F32 cp = { _app_frand_range(app, 60.0f, layout.w - 60.0f), 20.0f };
            _app_spawn_burst(app, cp, 2, (Vec4_F32){1,1,1,1}, true);
        }
    }

    for (int32_t i = 0; i < APP_MAX_FLYING_CARDS; i++)
    {
        if (app->flying[i].active)
        {
            app->flying[i].t += dt;
            if (app->flying[i].t >= app->flying[i].duration)
            {
                app->flying[i].active = false;
            }
        }
    }
    for (int32_t i = 0; i < APP_MAX_PARTICLES; i++)
    {
        App_Particle *p = &app->particles[i];
        if (!p->active) { continue; }
        p->life -= dt;
        if (p->life <= 0.0f) { p->active = false; continue; }
        p->vel.y += 420.0f * dt;
        p->pos.x += p->vel.x * dt;
        p->pos.y += p->vel.y * dt;
        p->angle += p->spin * dt;
    }
    for (int32_t i = 0; i < APP_MAX_TOASTS; i++)
    {
        if (app->toasts[i].active)
        {
            app->toasts[i].life -= dt;
            if (app->toasts[i].life <= 0.0f) { app->toasts[i].active = false; }
        }
    }

    // Render frame
    render_begin_frame();
    render_window_begin_frame(app->window, app->window_equip);
    draw_begin_frame();
    Draw_Bucket *bucket = draw_bucket_make();
    DrawBucketScope(bucket)
    {
        bool shaking = (app->shake_timer > 0.0f);
        if (shaking)
        {
            float sx = _app_frand_range(app, -app->shake_magnitude, app->shake_magnitude) * (app->shake_timer / 0.2f);
            float sy = _app_frand_range(app, -app->shake_magnitude, app->shake_magnitude) * (app->shake_timer / 0.2f);
            Mat3x3_F32 sm = { { {1, 0, 0}, {0, 1, 0}, {sx, sy, 1} } };
            _app_xform_push(bucket, sm);
        }

        _app_draw_table_bg(bucket, app, &layout);

        if (app->game.phase == Uno_Phase_Title)
        {
            _app_draw_title_screen(bucket, app, &layout);
        }
        else
        {
            _app_draw_center_piles(bucket, app, &layout);
            for (int32_t s = 1; s < app->game.player_count; s++)
            {
                _app_draw_opponent_seat(bucket, app, &layout, s);
            }
            _app_draw_player_hand(bucket, app, &layout);
            _app_draw_hud(bucket, app, &layout);
            _app_draw_fx(bucket, app, &layout);

            if (app->game.phase == Uno_Phase_PickColor && app->game.current_player == 0)
            {
                _app_draw_wild_picker(bucket, app, &layout);
            }
            else if (app->game.phase == Uno_Phase_RoundOver)
            {
                _app_draw_round_over(bucket, app, &layout);
            }
        }

        if (shaking)
        {
            _app_xform_pop(bucket);
        }
    }
    draw_submit_bucket(app->window, app->window_equip, bucket);
    render_window_end_frame(app->window, app->window_equip);
    render_end_frame();

    arena_scratch_end(scratch);
}

internal void app_shutdown(App_State *app)
{
    if (app->audio_ready)
    {
        for (int32_t i = 0; i < App_Sfx_COUNT; i++)
        {
            if (audio_sound_is_valid(app->sfx[i]))
            {
                audio_sound_unload(app->sfx[i]);
            }
        }
        audio_uninit();
    }

    Render_Handle texs[5] = { app->tex_icon, app->tex_cards, app->tex_ui, app->tex_table, app->tex_title };
    for (int32_t i = 0; i < 5; i++)
    {
        if (!render_handle_match(texs[i], render_handle_zero()))
        {
            render_tex2d_free(texs[i]);
        }
    }
    render_window_unequip(app->window, app->window_equip);
    render_cleanup();
    wl_window_close(app->window);
    wl_uninit();
}
