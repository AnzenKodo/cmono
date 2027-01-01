// Pure UNO game logic implementation — zero libc, zero OS/render dependencies.

// Internal helpers
//=============================================================================

internal uint64_t _uno_rng_next(Uno_State *game)
{
    game->rng_state = hash_split_mix_64(game->rng_state + 0x9e3779b97f4a7c15ULL);
    return game->rng_state;
}

internal int32_t _uno_rng_range(Uno_State *game, int32_t min_val, int32_t max_exclusive)
{
    if (max_exclusive <= min_val) { return min_val; }
    uint64_t span = (uint64_t)(max_exclusive - min_val);
    return min_val + (int32_t)(_uno_rng_next(game) % span);
}

internal void _uno_push_event(Uno_State *game, Uno_Event ev)
{
    if (game->event_count < UNO_MAX_EVENTS)
    {
        game->events[game->event_count++] = ev;
    }
}

internal float _uno_ai_delay(const Uno_State *game)
{
    switch (game->rules.ai_speed)
    {
        case Uno_Speed_Chill:  return 1.25f;
        case Uno_Speed_Fast:   return 0.42f;
        case Uno_Speed_Normal:
        default:               return 0.78f;
    }
}

internal void _uno_build_deck(Uno_State *game)
{
    int32_t idx = 0;
    uint16_t id = 0;

    for (int32_t c = 0; c < 4; c++)
    {
        // One 0
        game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)Uno_Value_0, id++ };
        // Two each of 1..9
        for (int32_t v = 1; v <= 9; v++)
        {
            game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)v, id++ };
            game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)v, id++ };
        }
        // Two Skip, two Reverse, two Draw Two
        for (int32_t k = 0; k < 2; k++)
        {
            game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)Uno_Value_Skip, id++ };
            game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)Uno_Value_Reverse, id++ };
            game->draw_pile[idx++] = (Uno_Card){ (uint8_t)c, (uint8_t)Uno_Value_Draw2, id++ };
        }
    }
    // Four Wild & Four Wild Draw Four
    for (int32_t k = 0; k < 4; k++)
    {
        game->draw_pile[idx++] = (Uno_Card){ (uint8_t)Uno_Color_Wild, (uint8_t)Uno_Value_Wild, id++ };
        game->draw_pile[idx++] = (Uno_Card){ (uint8_t)Uno_Color_Wild, (uint8_t)Uno_Value_Draw4, id++ };
    }
    game->draw_count = idx;
}

internal void _uno_shuffle_pile(Uno_State *game, Uno_Card *cards, int32_t count)
{
    for (int32_t i = count - 1; i > 0; i--)
    {
        int32_t j = _uno_rng_range(game, 0, i + 1);
        Uno_Card tmp = cards[i];
        cards[i] = cards[j];
        cards[j] = tmp;
    }
}

internal bool _uno_reshuffle_discard_into_draw(Uno_State *game)
{
    if (game->discard_count <= 1) { return false; }
    Uno_Card top = game->discard_pile[game->discard_count - 1];
    int32_t move_count = game->discard_count - 1;
    for (int32_t i = 0; i < move_count; i++)
    {
        game->draw_pile[i] = game->discard_pile[i];
    }
    game->draw_count = move_count;
    game->discard_pile[0] = top;
    game->discard_count = 1;
    _uno_shuffle_pile(game, game->draw_pile, game->draw_count);

    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_DeckReshuffled,
        .player = game->current_player,
    });
    return true;
}

internal bool _uno_give_card_from_deck(Uno_State *game, int32_t player_idx, bool emit_event, int32_t *out_hand_idx)
{
    Uno_Player *p = &game->players[player_idx];
    if (p->hand.count >= UNO_MAX_HAND) { return false; }

    if (game->draw_count <= 0)
    {
        if (!_uno_reshuffle_discard_into_draw(game))
        {
            return false;
        }
    }

    Uno_Card card = game->draw_pile[--game->draw_count];
    int32_t slot = p->hand.count++;
    p->hand.cards[slot] = card;
    if (p->hand.count > 1)
    {
        p->called_uno = false;
        p->forgot_uno = false;
        p->uno_timer = 0.0f;
    }
    if (out_hand_idx != NULL)
    {
        *out_hand_idx = slot;
    }
    if (emit_event)
    {
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_CardDrawn,
            .player = player_idx,
            .card = card,
            .amount = 1,
        });
    }
    return true;
}

internal Uno_Card _uno_remove_card(Uno_Hand *hand, int32_t index)
{
    Uno_Card c = hand->cards[index];
    for (int32_t i = index; i < hand->count - 1; i++)
    {
        hand->cards[i] = hand->cards[i + 1];
    }
    hand->count--;
    return c;
}

internal void _uno_advance_turn(Uno_State *game, int32_t steps)
{
    game->current_player = uno_next_player_idx(game, game->current_player, steps);
    game->turn_elapsed = 0.0f;
    game->drawn_card_index = -1;
    game->ai_timer = _uno_ai_delay(game) * (0.85f + 0.30f * (float)(_uno_rng_next(game) & 1023) / 1023.0f);
}

internal void _uno_finish_round(Uno_State *game, int32_t winner_seat)
{
    game->phase = Uno_Phase_RoundOver;
    game->winner = winner_seat;
    game->pending_draw = 0;
    game->pending_draw_is_wild4 = false;

    int32_t total_earned = 0;
    for (int32_t i = 0; i < game->player_count; i++)
    {
        if (i == winner_seat)
        {
            game->players[i].last_round_pts = 0;
        }
        else
        {
            int32_t pts = uno_hand_points(&game->players[i].hand);
            game->players[i].last_round_pts = pts;
            total_earned += pts;
        }
    }
    game->players[winner_seat].last_round_pts = total_earned;
    game->players[winner_seat].score += total_earned;
    game->players[winner_seat].rounds_won += 1;

    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_RoundWon,
        .player = winner_seat,
        .amount = total_earned,
    });
}

internal void _uno_apply_penalty_draw(Uno_State *game, int32_t target_seat, int32_t count)
{
    for (int32_t i = 0; i < count; i++)
    {
        _uno_give_card_from_deck(game, target_seat, true, NULL);
    }
    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_PenaltyDrawn,
        .player = target_seat,
        .target = target_seat,
        .amount = count,
    });
}

internal void _uno_check_uno_after_play(Uno_State *game, int32_t player_idx)
{
    Uno_Player *p = &game->players[player_idx];
    if (p->hand.count == 1)
    {
        if (p->is_human)
        {
            if (game->human_uno_armed)
            {
                p->called_uno = true;
                p->forgot_uno = false;
                p->uno_timer = 0.0f;
                game->human_uno_armed = false;
                _uno_push_event(game, (Uno_Event){
                    .kind = Uno_Event_UnoCalled,
                    .player = player_idx,
                });
            }
            else
            {
                p->called_uno = false;
                p->forgot_uno = true;
                p->uno_timer = UNO_UNO_WINDOW_SEC;
            }
        }
        else
        {
            // AI calls UNO 75% of the time; 25% forgets so player can CATCH them!
            if (_uno_rng_range(game, 0, 100) < 75)
            {
                p->called_uno = true;
                p->forgot_uno = false;
                p->uno_timer = 0.0f;
                _uno_push_event(game, (Uno_Event){
                    .kind = Uno_Event_UnoCalled,
                    .player = player_idx,
                });
            }
            else
            {
                p->called_uno = false;
                p->forgot_uno = true;
                p->uno_timer = UNO_UNO_WINDOW_SEC + 1.2f;
            }
        }
    }
    else
    {
        if (p->is_human) { game->human_uno_armed = false; }
        p->called_uno = false;
        p->forgot_uno = false;
        p->uno_timer = 0.0f;
    }
}

internal void _uno_resolve_card_effect(Uno_State *game, int32_t actor, Uno_Card card)
{
    if (game->players[actor].hand.count == 0)
    {
        _uno_finish_round(game, actor);
        return;
    }

    _uno_check_uno_after_play(game, actor);

    if (card.value == Uno_Value_Skip)
    {
        int32_t skipped = uno_next_player_idx(game, actor, 1);
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_TurnSkipped,
            .player = actor,
            .target = skipped,
        });
        _uno_advance_turn(game, 2);
    }
    else if (card.value == Uno_Value_Reverse)
    {
        game->direction = -game->direction;
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_DirectionReversed,
            .player = actor,
            .amount = game->direction,
        });
        if (game->player_count == 2)
        {
            _uno_advance_turn(game, 2);
        }
        else
        {
            _uno_advance_turn(game, 1);
        }
    }
    else if (card.value == Uno_Value_Draw2)
    {
        if (game->rules.stack_draw_cards)
        {
            game->pending_draw += 2;
            game->pending_draw_is_wild4 = false;
            _uno_advance_turn(game, 1);
        }
        else
        {
            int32_t victim = uno_next_player_idx(game, actor, 1);
            _uno_apply_penalty_draw(game, victim, 2);
            _uno_push_event(game, (Uno_Event){
                .kind = Uno_Event_TurnSkipped,
                .player = actor,
                .target = victim,
            });
            _uno_advance_turn(game, 2);
        }
    }
    else if (card.value == Uno_Value_Draw4)
    {
        if (game->rules.stack_draw_cards)
        {
            game->pending_draw += 4;
            game->pending_draw_is_wild4 = true;
            _uno_advance_turn(game, 1);
        }
        else
        {
            int32_t victim = uno_next_player_idx(game, actor, 1);
            _uno_apply_penalty_draw(game, victim, 4);
            _uno_push_event(game, (Uno_Event){
                .kind = Uno_Event_TurnSkipped,
                .player = actor,
                .target = victim,
            });
            _uno_advance_turn(game, 2);
        }
    }
    else
    {
        _uno_advance_turn(game, 1);
    }
}

internal Uno_Color _uno_ai_pick_best_color(const Uno_State *game, int32_t player_idx)
{
    int32_t counts[4] = {0, 0, 0, 0};
    const Uno_Hand *hand = &game->players[player_idx].hand;
    for (int32_t i = 0; i < hand->count; i++)
    {
        if (hand->cards[i].color < 4)
        {
            counts[hand->cards[i].color]++;
        }
    }
    int32_t best = 0;
    for (int32_t c = 1; c < 4; c++)
    {
        if (counts[c] > counts[best])
        {
            best = c;
        }
    }
    return (Uno_Color)best;
}

internal int32_t _uno_ai_choose_card(const Uno_State *game, int32_t player_idx)
{
    const Uno_Hand *hand = &game->players[player_idx].hand;
    int32_t color_counts[4] = {0, 0, 0, 0};
    for (int32_t i = 0; i < hand->count; i++)
    {
        if (hand->cards[i].color < 4)
        {
            color_counts[hand->cards[i].color]++;
        }
    }

    int32_t next_seat = uno_next_player_idx(game, player_idx, 1);
    bool danger_next = (game->players[next_seat].hand.count <= 2);

    int32_t best_idx = -1;
    int32_t best_score = -10000;

    for (int32_t i = 0; i < hand->count; i++)
    {
        Uno_Card c = hand->cards[i];
        if (!uno_card_is_playable(game, c)) { continue; }

        int32_t score = 0;
        if (c.color < 4)
        {
            score += 40 + color_counts[c.color] * 8;
        }
        else
        {
            // Save wilds slightly unless hand is small or danger
            score += (hand->count <= 3) ? 45 : 10;
        }

        if (c.value == Uno_Value_Draw4)
        {
            score += danger_next ? 85 : 5;
            if (game->pending_draw > 0) { score += 120; }
        }
        else if (c.value == Uno_Value_Draw2)
        {
            score += danger_next ? 70 : 28;
            if (game->pending_draw > 0) { score += 120; }
        }
        else if (c.value == Uno_Value_Skip)
        {
            score += danger_next ? 60 : 24;
        }
        else if (c.value == Uno_Value_Reverse)
        {
            score += danger_next ? 35 : 20;
        }
        else
        {
            // Prefer shedding higher number cards first
            score += (int32_t)c.value * 2;
        }

        if (score > best_score)
        {
            best_score = score;
            best_idx = i;
        }
    }

    return best_idx;
}

internal void _uno_ai_step(Uno_State *game)
{
    int32_t seat = game->current_player;
    int32_t choice = _uno_ai_choose_card(game, seat);
    if (choice >= 0)
    {
        Uno_Card card = game->players[seat].hand.cards[choice];
        uno_action_play_card(game, choice);
        if (game->phase == Uno_Phase_PickColor && game->current_player == seat)
        {
            Uno_Color best_color = _uno_ai_pick_best_color(game, seat);
            uno_action_pick_color(game, best_color);
        }
        Unused(card);
    }
    else
    {
        uno_action_draw_card(game);
    }
}

// Public API
//=============================================================================

internal void uno_init(Uno_State *game, uint64_t seed)
{
    MemSetZeroStruct(game);
    game->phase = Uno_Phase_Title;
    game->player_count = UNO_MAX_PLAYERS;
    game->players[0].is_human = true;
    game->direction = 1;
    game->winner = -1;
    game->last_actor = -1;
    game->drawn_card_index = -1;
    game->rules.stack_draw_cards = true;
    game->rules.ai_speed = Uno_Speed_Normal;
    game->rng_state = seed ? seed : 0x51a9c3e7d12f8b41ULL;
    _uno_rng_next(game);
}

internal void uno_start_round(Uno_State *game, bool reset_scores)
{
    if (reset_scores)
    {
        game->round_number = 0;
        for (int32_t i = 0; i < UNO_MAX_PLAYERS; i++)
        {
            game->players[i].score = 0;
            game->players[i].rounds_won = 0;
            game->players[i].last_round_pts = 0;
        }
    }

    game->round_number += 1;
    game->phase = Uno_Phase_Playing;
    game->draw_count = 0;
    game->discard_count = 0;
    game->direction = 1;
    game->pending_draw = 0;
    game->pending_draw_is_wild4 = false;
    game->drawn_card_index = -1;
    game->human_uno_armed = false;
    game->winner = -1;
    game->last_actor = -1;
    game->turn_elapsed = 0.0f;
    game->match_time = 0.0f;
    game->event_count = 0;

    for (int32_t i = 0; i < game->player_count; i++)
    {
        game->players[i].hand.count = 0;
        game->players[i].called_uno = false;
        game->players[i].forgot_uno = false;
        game->players[i].uno_timer = 0.0f;
        game->players[i].last_round_pts = 0;
    }

    _uno_build_deck(game);
    _uno_shuffle_pile(game, game->draw_pile, game->draw_count);

    // Deal 7 cards to each player
    for (int32_t r = 0; r < UNO_INITIAL_HAND; r++)
    {
        for (int32_t p = 0; p < game->player_count; p++)
        {
            _uno_give_card_from_deck(game, p, false, NULL);
        }
    }

    // Flip first non-Wild-Draw-4 card onto discard pile
    Uno_Card starter = STRUCT_ZERO;
    for (int32_t tries = 0; tries < 20; tries++)
    {
        starter = game->draw_pile[--game->draw_count];
        if (starter.value == Uno_Value_Draw4)
        {
            // Tuck back into draw pile and reshuffle
            game->draw_pile[game->draw_count++] = starter;
            _uno_shuffle_pile(game, game->draw_pile, game->draw_count);
            continue;
        }
        break;
    }
    game->discard_pile[game->discard_count++] = starter;
    game->active_color = (starter.color < 4)
        ? (Uno_Color)starter.color
        : (Uno_Color)_uno_rng_range(game, 0, 4);

    // Start on player 0 (You) for instant gratifying opening play!
    game->current_player = 0;
    game->ai_timer = _uno_ai_delay(game);

    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_GameStarted,
        .player = game->current_player,
        .card = starter,
        .color = game->active_color,
    });
}

internal void uno_return_to_title(Uno_State *game)
{
    game->phase = Uno_Phase_Title;
    game->winner = -1;
    game->pending_draw = 0;
    game->pending_draw_is_wild4 = false;
    game->human_uno_armed = false;
    game->event_count = 0;
}

internal void uno_update(Uno_State *game, float dt)
{
    if (game->phase != Uno_Phase_Playing &&
        game->phase != Uno_Phase_PickColor &&
        game->phase != Uno_Phase_PostDraw)
    {
        return;
    }

    game->match_time += dt;
    game->turn_elapsed += dt;

    // Update UNO! catch/penalty timers
    for (int32_t i = 0; i < game->player_count; i++)
    {
        Uno_Player *p = &game->players[i];
        if (p->forgot_uno && p->hand.count == 1)
        {
            p->uno_timer -= dt;
            if (p->uno_timer <= 0.0f)
            {
                if (p->is_human)
                {
                    // Auto-caught by an AI after window expires!
                    int32_t catcher = uno_next_player_idx(game, i, 1);
                    p->forgot_uno = false;
                    p->uno_timer = 0.0f;
                    _uno_push_event(game, (Uno_Event){
                        .kind = Uno_Event_UnoCaught,
                        .player = catcher,
                        .target = i,
                        .amount = 2,
                    });
                    _uno_apply_penalty_draw(game, i, 2);
                }
                else
                {
                    // AI quietly remembered before you clicked CATCH
                    p->forgot_uno = false;
                    p->called_uno = true;
                    p->uno_timer = 0.0f;
                    _uno_push_event(game, (Uno_Event){
                        .kind = Uno_Event_UnoCalled,
                        .player = i,
                    });
                }
            }
        }
    }

    // AI turn logic
    if (game->phase == Uno_Phase_Playing && !game->players[game->current_player].is_human)
    {
        game->ai_timer -= dt;
        if (game->ai_timer <= 0.0f)
        {
            _uno_ai_step(game);
        }
    }
}

// Queries
//=============================================================================

internal Uno_Card uno_top_card(const Uno_State *game)
{
    if (game->discard_count <= 0)
    {
        return (Uno_Card){ Uno_Color_Red, Uno_Value_0, 0 };
    }
    return game->discard_pile[game->discard_count - 1];
}

internal bool uno_card_is_playable(const Uno_State *game, Uno_Card card)
{
    if (game->discard_count <= 0) { return true; }

    // If a draw penalty stack is active under stacking rules, only matching draw cards can stack
    if (game->pending_draw > 0 && game->rules.stack_draw_cards)
    {
        if (game->pending_draw_is_wild4)
        {
            return card.value == Uno_Value_Draw4;
        }
        return (card.value == Uno_Value_Draw2 || card.value == Uno_Value_Draw4);
    }

    Uno_Card top = uno_top_card(game);
    if (card.color == Uno_Color_Wild) { return true; }
    if ((Uno_Color)card.color == game->active_color) { return true; }
    if (card.value == top.value) { return true; }
    return false;
}

internal bool uno_player_has_playable_card(const Uno_State *game, int32_t player_idx)
{
    const Uno_Hand *hand = &game->players[player_idx].hand;
    for (int32_t i = 0; i < hand->count; i++)
    {
        if (uno_card_is_playable(game, hand->cards[i]))
        {
            return true;
        }
    }
    return false;
}

internal int32_t uno_card_points(Uno_Card card)
{
    if (card.value <= Uno_Value_9) { return (int32_t)card.value; }
    if (card.value == Uno_Value_Skip || card.value == Uno_Value_Reverse || card.value == Uno_Value_Draw2)
    {
        return 20;
    }
    return 50;
}

internal int32_t uno_hand_points(const Uno_Hand *hand)
{
    int32_t total = 0;
    for (int32_t i = 0; i < hand->count; i++)
    {
        total += uno_card_points(hand->cards[i]);
    }
    return total;
}

internal Str8 uno_player_name(int32_t seat)
{
    switch (seat)
    {
        case 0: return str8("YOU");
        case 1: return str8("MIRA");
        case 2: return str8("KAI");
        case 3: return str8("NOVA");
        default: return str8("CPU");
    }
}

internal Str8 uno_color_name(Uno_Color color)
{
    switch (color)
    {
        case Uno_Color_Red:    return str8("RED");
        case Uno_Color_Yellow: return str8("YELLOW");
        case Uno_Color_Green:  return str8("GREEN");
        case Uno_Color_Blue:   return str8("BLUE");
        default:               return str8("WILD");
    }
}

internal int32_t uno_next_player_idx(const Uno_State *game, int32_t from, int32_t steps)
{
    int32_t n = game->player_count;
    if (n <= 0) { return 0; }
    int32_t idx = (from + game->direction * steps) % n;
    if (idx < 0) { idx += n; }
    return idx;
}

internal bool uno_can_catch_anyone(const Uno_State *game, int32_t *out_seat)
{
    for (int32_t i = 1; i < game->player_count; i++)
    {
        if (game->players[i].forgot_uno && game->players[i].hand.count == 1)
        {
            if (out_seat != NULL) { *out_seat = i; }
            return true;
        }
    }
    return false;
}

// Actions
//=============================================================================

internal bool uno_action_play_card(Uno_State *game, int32_t hand_index)
{
    if (game->phase != Uno_Phase_Playing && game->phase != Uno_Phase_PostDraw)
    {
        return false;
    }

    int32_t seat = game->current_player;
    Uno_Player *p = &game->players[seat];
    if (hand_index < 0 || hand_index >= p->hand.count)
    {
        return false;
    }

    // In PostDraw, human may only play the newly drawn card
    if (game->phase == Uno_Phase_PostDraw && p->is_human && hand_index != game->drawn_card_index)
    {
        return false;
    }

    Uno_Card card = p->hand.cards[hand_index];
    if (!uno_card_is_playable(game, card))
    {
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_InvalidPlay,
            .player = seat,
            .card = card,
        });
        return false;
    }

    card = _uno_remove_card(&p->hand, hand_index);
    game->discard_pile[game->discard_count++] = card;
    game->last_actor = seat;
    game->drawn_card_index = -1;

    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_CardPlayed,
        .player = seat,
        .card = card,
    });

    if (card.color == Uno_Color_Wild)
    {
        if (p->hand.count == 0)
        {
            _uno_finish_round(game, seat);
            return true;
        }
        game->phase = Uno_Phase_PickColor;
        return true;
    }

    game->active_color = (Uno_Color)card.color;
    game->phase = Uno_Phase_Playing;
    _uno_resolve_card_effect(game, seat, card);
    return true;
}

internal bool uno_action_pick_color(Uno_State *game, Uno_Color color)
{
    if (game->phase != Uno_Phase_PickColor) { return false; }
    if (color > Uno_Color_Blue) { return false; }

    int32_t seat = game->current_player;
    game->active_color = color;
    game->phase = Uno_Phase_Playing;

    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_ColorChanged,
        .player = seat,
        .color = color,
    });

    Uno_Card top = uno_top_card(game);
    _uno_resolve_card_effect(game, seat, top);
    return true;
}

internal bool uno_action_draw_card(Uno_State *game)
{
    if (game->phase != Uno_Phase_Playing) { return false; }

    int32_t seat = game->current_player;
    Uno_Player *p = &game->players[seat];

    // If a draw penalty stack is pending, player absorbs the entire stack and loses turn
    if (game->pending_draw > 0)
    {
        int32_t count = game->pending_draw;
        game->pending_draw = 0;
        game->pending_draw_is_wild4 = false;
        _uno_apply_penalty_draw(game, seat, count);
        _uno_advance_turn(game, 1);
        return true;
    }

    int32_t drawn_idx = -1;
    if (!_uno_give_card_from_deck(game, seat, true, &drawn_idx))
    {
        // Deck completely exhausted — just pass
        _uno_advance_turn(game, 1);
        return true;
    }

    Uno_Card drawn = p->hand.cards[drawn_idx];
    if (uno_card_is_playable(game, drawn))
    {
        if (p->is_human)
        {
            game->phase = Uno_Phase_PostDraw;
            game->drawn_card_index = drawn_idx;
        }
        else
        {
            // AI immediately plays the playable card it just drew
            uno_action_play_card(game, drawn_idx);
            if (game->phase == Uno_Phase_PickColor && game->current_player == seat)
            {
                uno_action_pick_color(game, _uno_ai_pick_best_color(game, seat));
            }
        }
    }
    else
    {
        _uno_advance_turn(game, 1);
    }
    return true;
}

internal bool uno_action_pass_turn(Uno_State *game)
{
    if (game->phase != Uno_Phase_PostDraw) { return false; }
    if (!game->players[game->current_player].is_human) { return false; }
    game->phase = Uno_Phase_Playing;
    _uno_advance_turn(game, 1);
    return true;
}

internal bool uno_action_call_uno(Uno_State *game)
{
    if (game->phase != Uno_Phase_Playing && game->phase != Uno_Phase_PickColor && game->phase != Uno_Phase_PostDraw)
    {
        return false;
    }

    Uno_Player *human = &game->players[0];
    // Case 1: Human forgot to call UNO on 1 card — save themselves before penalty!
    if (human->hand.count == 1 && human->forgot_uno)
    {
        human->forgot_uno = false;
        human->called_uno = true;
        human->uno_timer = 0.0f;
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_UnoCalled,
            .player = 0,
        });
        return true;
    }

    // Case 2: Catch any AI opponent who forgot to call UNO!
    int32_t target = -1;
    if (uno_can_catch_anyone(game, &target))
    {
        return uno_action_catch_uno(game, target);
    }

    // Case 3: Human has 2 cards and arms UNO before playing down to 1!
    if (human->hand.count == 2 && !game->human_uno_armed)
    {
        game->human_uno_armed = true;
        _uno_push_event(game, (Uno_Event){
            .kind = Uno_Event_UnoCalled,
            .player = 0,
        });
        return true;
    }

    return false;
}

internal bool uno_action_catch_uno(Uno_State *game, int32_t target_seat)
{
    if (target_seat <= 0 || target_seat >= game->player_count) { return false; }
    Uno_Player *t = &game->players[target_seat];
    if (!t->forgot_uno || t->hand.count != 1) { return false; }

    t->forgot_uno = false;
    t->uno_timer = 0.0f;
    _uno_push_event(game, (Uno_Event){
        .kind = Uno_Event_UnoCaught,
        .player = 0,
        .target = target_seat,
        .amount = 2,
    });
    _uno_apply_penalty_draw(game, target_seat, 2);
    return true;
}

internal int32_t uno_consume_events(Uno_State *game, Uno_Event *out_events, int32_t max_out)
{
    int32_t n = Min(game->event_count, max_out);
    for (int32_t i = 0; i < n; i++)
    {
        out_events[i] = game->events[i];
    }
    int32_t remaining = game->event_count - n;
    for (int32_t i = 0; i < remaining; i++)
    {
        game->events[i] = game->events[i + n];
    }
    game->event_count = remaining;
    return n;
}
