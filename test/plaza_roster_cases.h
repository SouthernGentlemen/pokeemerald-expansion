// Roster fixtures shared by test/plaza_catalog.c and tools/host/host_catalog.py
// --fixtures, which writes them to build/e03/fixtures as v1 transport records.
// X(name, valid, preset, slot, field, index, value): start from the preset's
// transport record and set one field of one rental, or of every rental when the
// slot is ROSTER_ALL. COPY copies rental `index`; NAME_FILL fills the team name;
// PAD and TEAM_PAD are padding bytes. `valid` is whether STAGE_TEAM accepts it.
// Keep each X(...) on one line with a numeric or constant value.
#define ROSTER_ALL 0xFF
#define PLAZA_ROSTER_CASES(X) \
    X(preset_atlas, TRUE, 0, 0, NONE, 0, 0) \
    X(same_rental_in_every_slot, TRUE, 0, ROSTER_ALL, COPY, 0, 0) \
    X(same_item_in_two_slots, TRUE, 0, 1, ITEM, 0, ITEM_LEFTOVERS) \
    X(no_item, TRUE, 0, 0, ITEM, 0, ITEM_NONE) \
    X(mega_stone_of_another_species, TRUE, 0, 3, ITEM, 0, ITEM_LOPUNNITE) \
    X(z_crystal_on_nova_lead, TRUE, 1, 1, ITEM, 0, ITEM_WATERIUM_Z) \
    X(first_ability, TRUE, 0, 0, ABILITY, 0, 0) \
    X(ev_total_at_limit, TRUE, 0, 0, EV, 0, 2) \
    X(iv_zero, TRUE, 0, 0, IV, 1, 0) \
    X(last_nature, TRUE, 0, 0, NATURE, 0, 24) \
    X(level_up_move, TRUE, 0, 0, MOVE, 3, MOVE_HIGH_JUMP_KICK) \
    X(duplicate_moves, FALSE, 0, 0, MOVE, 1, MOVE_FAKE_OUT) \
    X(empty_move, FALSE, 0, 0, MOVE, 3, MOVE_NONE) \
    X(unlearnable_move, FALSE, 0, 0, MOVE, 3, MOVE_SPORE) \
    X(move_out_of_range, FALSE, 0, 0, MOVE, 3, MOVES_COUNT) \
    X(moves_of_another_rental, FALSE, 0, 0, SET, 0, 2) \
    X(unknown_rental, FALSE, 0, 0, SET, 0, 255) \
    X(unsupported_ability, FALSE, 0, 2, ABILITY, 0, 1) \
    X(ability_slot_out_of_range, FALSE, 0, 0, ABILITY, 0, 3) \
    X(unsold_item, FALSE, 0, 0, ITEM, 0, ITEM_POTION) \
    X(key_item, FALSE, 0, 0, ITEM, 0, ITEM_MACH_BIKE) \
    X(e_reader_berry, FALSE, 0, 0, ITEM, 0, ITEM_ENIGMA_BERRY_E_READER) \
    X(item_out_of_range, FALSE, 0, 0, ITEM, 0, ITEMS_COUNT) \
    X(ev_over_stat_limit, FALSE, 0, 0, EV, 1, 253) \
    X(ev_over_total, FALSE, 0, 0, EV, 0, 4) \
    X(iv_over_limit, FALSE, 0, 0, IV, 0, 32) \
    X(nature_out_of_range, FALSE, 0, 0, NATURE, 0, 25) \
    X(reserved_set, FALSE, 0, 0, RESERVED, 0, 1) \
    X(rental_padding_set, FALSE, 0, 5, PAD, 1, 1) \
    X(team_padding_set, FALSE, 0, 0, TEAM_PAD, 0, 1) \
    X(unterminated_name, FALSE, 0, 0, NAME_FILL, 0, CHAR_A)
