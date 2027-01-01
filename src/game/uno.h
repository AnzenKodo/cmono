#ifndef UNO_GAME_H
#define UNO_GAME_H

// Pure UNO game simulation using ONLY std/base types (zero libc, zero OS/render deps).

// Constants
//=============================================================================

#define UNO_DECK_SIZE       108
#define UNO_MAX_PLAYERS     4
#define UNO_MAX_HAND        64
#define UNO_MAX_EVENTS      64
#define UNO_INITIAL_HAND    7
#define UNO_UNO_WINDOW_SEC  2.8f

// Types
//=============================================================================

typedef enum Uno_Color
{
    Uno_Color_Red    = 0,
    Uno_Color_Yellow = 1,
    Uno_Color_Green  = 2,
    Uno_Color_Blue   = 3,
    Uno_Color_Wild   = 4,
    Uno_Color_COUNT
} Uno_Color;

typedef enum Uno_Value
{
    Uno_Value_0       = 0,
    Uno_Value_1       = 1,
    Uno_Value_2       = 2,
    Uno_Value_3       = 3,
    Uno_Value_4       = 4,
    Uno_Value_5       = 5,
    Uno_Value_6       = 6,
    Uno_Value_7       = 7,
    Uno_Value_8       = 8,
    Uno_Value_9       = 9,
    Uno_Value_Skip    = 10,
    Uno_Value_Reverse = 11,
    Uno_Value_Draw2   = 12,
    Uno_Value_Wild    = 13,
    Uno_Value_Draw4   = 14,
    Uno_Value_COUNT
} Uno_Value;

typedef struct Uno_Card Uno_Card;
struct Uno_Card
{
    uint8_t color; // Uno_Color
    uint8_t value; // Uno_Value
    uint16_t id;   // Unique card ID [0..107] for smooth animation tracking
};

typedef struct Uno_Hand Uno_Hand;
struct Uno_Hand
{
    Uno_Card cards[UNO_MAX_HAND];
    int32_t count;
};

typedef enum Uno_Phase
{
    Uno_Phase_Title = 0,
    Uno_Phase_Playing,
    Uno_Phase_PickColor,
    Uno_Phase_PostDraw,     // Human drew a playable card and may play it or pass
    Uno_Phase_RoundOver,
} Uno_Phase;

typedef enum Uno_Speed
{
    Uno_Speed_Chill  = 0,
    Uno_Speed_Normal = 1,
    Uno_Speed_Fast   = 2,
    Uno_Speed_COUNT
} Uno_Speed;

typedef struct Uno_Player Uno_Player;
struct Uno_Player
{
    Uno_Hand hand;
    bool is_human;
    bool called_uno;
    bool forgot_uno;        // Dropped to 1 card without calling UNO yet
    float uno_timer;        // Countdown before penalty / catch
    int32_t score;          // Cumulative score across rounds
    int32_t last_round_pts; // Points earned/left in last round
    int32_t rounds_won;
};

typedef enum Uno_Event_Kind
{
    Uno_Event_None = 0,
    Uno_Event_GameStarted,
    Uno_Event_CardPlayed,
    Uno_Event_CardDrawn,
    Uno_Event_TurnSkipped,
    Uno_Event_DirectionReversed,
    Uno_Event_ColorChanged,
    Uno_Event_UnoCalled,
    Uno_Event_UnoCaught,
    Uno_Event_PenaltyDrawn,
    Uno_Event_DeckReshuffled,
    Uno_Event_RoundWon,
    Uno_Event_InvalidPlay,
} Uno_Event_Kind;

typedef struct Uno_Event Uno_Event;
struct Uno_Event
{
    Uno_Event_Kind kind;
    int32_t player;
    int32_t target;     // e.g. skipped player / caught player / penalty target
    int32_t amount;     // e.g. cards drawn or points won
    Uno_Card card;
    Uno_Color color;
};

typedef struct Uno_Rules Uno_Rules;
struct Uno_Rules
{
    bool stack_draw_cards; // House rule: +2 on +2, +4 on +4/+2
    Uno_Speed ai_speed;
};

typedef struct Uno_State Uno_State;
struct Uno_State
{
    Uno_Phase phase;
    Uno_Rules rules;

    Uno_Player players[UNO_MAX_PLAYERS];
    int32_t player_count;

    Uno_Card draw_pile[UNO_DECK_SIZE];
    int32_t draw_count;

    Uno_Card discard_pile[UNO_DECK_SIZE];
    int32_t discard_count;

    Uno_Color active_color;
    int32_t current_player;
    int32_t direction;          // +1 clockwise (0->1->2->3), -1 counter-clockwise
    int32_t pending_draw;       // Stacked +2/+4 penalty waiting for next player
    bool pending_draw_is_wild4; // True when current stack is +4
    int32_t drawn_card_index;   // In Uno_Phase_PostDraw, index in human's hand

    bool human_uno_armed;       // Human clicked UNO! right before playing down to 1
    float ai_timer;             // Thinking delay before AI takes action
    float turn_elapsed;         // Seconds elapsed in current turn
    float match_time;           // Total seconds elapsed in current round

    int32_t round_number;
    int32_t winner;             // Seat index of round winner (-1 while active)
    int32_t last_actor;         // Player who last played a card

    uint64_t rng_state;

    // Event queue consumed by application layer each frame
    Uno_Event events[UNO_MAX_EVENTS];
    int32_t event_count;
};

// Public Game Logic API
//=============================================================================

internal void uno_init(Uno_State *game, uint64_t seed);
internal void uno_start_round(Uno_State *game, bool reset_scores);
internal void uno_return_to_title(Uno_State *game);
internal void uno_update(Uno_State *game, float dt);

// Queries
internal Uno_Card uno_top_card(const Uno_State *game);
internal bool uno_card_is_playable(const Uno_State *game, Uno_Card card);
internal bool uno_player_has_playable_card(const Uno_State *game, int32_t player_idx);
internal int32_t uno_card_points(Uno_Card card);
internal int32_t uno_hand_points(const Uno_Hand *hand);
internal Str8 uno_player_name(int32_t seat);
internal Str8 uno_color_name(Uno_Color color);
internal int32_t uno_next_player_idx(const Uno_State *game, int32_t from, int32_t steps);
internal bool uno_can_catch_anyone(const Uno_State *game, int32_t *out_seat);

// Player actions (return true if action succeeded)
internal bool uno_action_play_card(Uno_State *game, int32_t hand_index);
internal bool uno_action_draw_card(Uno_State *game);
internal bool uno_action_pass_turn(Uno_State *game);
internal bool uno_action_pick_color(Uno_State *game, Uno_Color color);
internal bool uno_action_call_uno(Uno_State *game);
internal bool uno_action_catch_uno(Uno_State *game, int32_t target_seat);

// Event consumption
internal int32_t uno_consume_events(Uno_State *game, Uno_Event *out_events, int32_t max_out);

#endif // UNO_GAME_H
