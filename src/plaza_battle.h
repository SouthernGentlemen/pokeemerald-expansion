// Native battle decisions, E05 (include/plaza_exhibition.h). src/plaza.c includes
// this after plaza_match.h in host and test builds only, so the standalone
// cartridge links none of it. Seats are absolute sides; a seat's battler is the
// player battler when the seat is localSide. Battle slots 0-2 are party indexes
// in LINEUP pick order: the engine never reorders gParties during a battle.
#include "battle.h"
#include "battle_controllers.h"
#include "battle_gimmick.h"
#include "battle_setup.h"
#include "battle_util.h"
#include "battle_z_move.h"
#include "data.h"
#include "constants/battle_ai.h"
#include "constants/party_menu.h"
#include "constants/hold_effects.h"
#include "constants/trainers.h"

#define BATTLE (EX.battle)
#define PLAZA_TRAINER_ID 1 // any ordinary ID: PlazaBattleTrainer answers for it while the battle runs

static EWRAM_DATA MainCallback sBattleAfter = NULL;
static EWRAM_DATA struct Trainer sBattleTrainer = {0};

bool32 PlazaBattleActive(void);
#include "plaza_field.h"

bool32 PlazaBattleActive(void)
{
    return EX.state == PLAZA_EXHIBITION_ACTIVE && BATTLE.phase == PLAZA_BATTLE_RUNNING;
}

bool32 PlazaExhibitionBattlePending(void)
{
    return EX.state == PLAZA_EXHIBITION_ACTIVE && BATTLE.phase == PLAZA_BATTLE_PENDING;
}

const struct Trainer *PlazaBattleTrainer(u16 trainerId)
{
    if (!PlazaBattleActive() || trainerId != PLAZA_TRAINER_ID)
        return NULL;
    return &sBattleTrainer;
}

// Co-op seats are the two player positions; the CPU side has no seat (PLAZA_SIDES).
static u32 SeatOf(u32 battler)
{
    if (FIELD_COOP)
        return !IsOnPlayerSide(battler) ? PLAZA_SIDES : GetBattlerPosition(battler) == B_POSITION_PLAYER_LEFT ? 0 : 1;
    return IsOnPlayerSide(battler) ? EX.localSide : EX.localSide ^ 1;
}

// Duel prompts both seats. Plaza mode prompts the local seat and the opposing
// battler is the native AI (seat 1 whenever localSide is 0). Co-op has no native
// battle until Sync 05 agrees how two allies are prompted.
static bool32 SeatPrompts(u32 seat)
{
    return EX.mode == PLAZA_MODE_DUEL || (EX.mode == PLAZA_MODE_PLAZA && seat == EX.localSide)
        || (FIELD_COOP && seat < PLAZA_SIDES);
}

static void AddLegal(struct PlazaPrompt *p, u32 type, u32 arg)
{
    if (p->count < PLAZA_LEGAL_MAX)
    {
        p->legal[p->count][0] = type;
        p->legal[p->count][1] = arg;
        p->count++;
    }
}

// The engine's own switch rule from HandleTurnActionSelectionState (B_ACTION_SWITCH).
static bool32 Trapped(u32 battler)
{
    if (gBattleStruct->battlerState[battler].commanderSpecies != SPECIES_NONE)
        return TRUE;
    if (!CanBattlerEscape(battler) && GetBattlerHoldEffect(battler) != HOLD_EFFECT_SHED_SHELL)
        return TRUE;
    return GetItemHoldEffect(gBattleMons[battler].item) != HOLD_EFFECT_SHED_SHELL && IsAbilityPreventingEscape(battler);
}

// Enumerate from the live battle state, sorted by type then arg.
static void Enumerate(struct PlazaPrompt *p)
{
    u32 battler = p->battler;
    struct Pokemon *party = gParties[GetBattlerTrainer(battler)];
    bool32 fainted = p->kind == PLAZA_PROMPT_REPLACE
                  && gBattleResources->bufferA[battler][1] == PARTY_ACTION_CHOOSE_FAINTED_MON;

    p->count = p->flags = 0;
    p->active = gBattlerPartyIndexes[battler];
    p->turn = gBattleResults.battleTurnCounter + 1;
    if (p->kind == PLAZA_PROMPT_ACTION)
    {
        u32 unusable = CheckMoveLimitations(battler, 0, MOVE_LIMITATIONS_ALL) & ((1 << MAX_MON_MOVES) - 1);
        enum Gimmick gimmick = gBattleStruct->gimmick.usableGimmick[battler];
        bool32 struggle = unusable == (1 << MAX_MON_MOVES) - 1;

        if (!struggle && FIELD.on)
        {
            for (u32 slot = 0; slot < MAX_MON_MOVES; slot++)
                if (!(unusable & (1 << slot)))
                    AddLegal(p, PLAZA_CHOICE_MOVE, slot);
        }
        else if (!struggle)
        {
            for (u32 slot = 0; slot < MAX_MON_MOVES; slot++)
                if (!(unusable & (1 << slot)))
                    AddLegal(p, PLAZA_CHOICE_MOVE, slot);
            if (gimmick == GIMMICK_MEGA && CanActivateGimmick(battler, GIMMICK_MEGA))
            {
                for (u32 slot = 0; slot < MAX_MON_MOVES; slot++)
                    if (!(unusable & (1 << slot)))
                        AddLegal(p, PLAZA_CHOICE_MEGA, slot);
                p->flags |= PLAZA_PROMPT_MEGA;
            }
            if (gimmick == GIMMICK_Z_MOVE && CanActivateGimmick(battler, GIMMICK_Z_MOVE))
            {
                for (u32 slot = 0; slot < MAX_MON_MOVES; slot++)
                {
                    if (!(unusable & (1 << slot)) && IsViableZMove(battler, gBattleMons[battler].moves[slot]))
                    {
                        AddLegal(p, PLAZA_CHOICE_Z, slot);
                        p->flags |= PLAZA_PROMPT_Z;
                    }
                }
            }
        }
        if (!FIELD.on && Trapped(battler))
            p->flags |= PLAZA_PROMPT_TRAPPED;
    }
    if (!FIELD.on && !(p->flags & PLAZA_PROMPT_TRAPPED)) // one lead per trainer: nothing to switch to
    {
        for (u32 slot = 0; slot < PLAZA_PICKS; slot++)
        {
            if (slot == p->active)
                continue;
            if (fainted ? (GetMonData(&party[slot], MON_DATA_SPECIES) != SPECIES_NONE && !GetMonData(&party[slot], MON_DATA_HP))
                        : IsMonValidAndAliveForBattle(&party[slot]))
                AddLegal(p, PLAZA_CHOICE_SWITCH, slot);
        }
    }
    if (p->kind == PLAZA_PROMPT_ACTION
     && (CheckMoveLimitations(battler, 0, MOVE_LIMITATIONS_ALL) & ((1 << MAX_MON_MOVES) - 1)) == (1 << MAX_MON_MOVES) - 1)
        AddLegal(p, PLAZA_CHOICE_STRUGGLE, 0);
}

// Answer the engine's request from the accepted ACTION, as the controller's own UI would.
static void Answer(u32 battler, struct PlazaPrompt *p, u32 command)
{
    switch (command)
    {
    case CONTROLLER_CHOOSEACTION:
        if (p->choice == PLAZA_CHOICE_SWITCH)
        {
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_SWITCH, 0);
            p->followUp = CONTROLLER_CHOOSEPOKEMON;
        }
        else
        {
            // Struggle is B_ACTION_USE_MOVE with no usable move: the engine asks no move.
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_USE_MOVE, 0);
            p->followUp = p->choice == PLAZA_CHOICE_STRUGGLE ? 0 : CONTROLLER_CHOOSEMOVE;
        }
        break;
    case CONTROLLER_CHOOSEMOVE:
        if (p->choice == PLAZA_CHOICE_SWITCH || p->choice == PLAZA_CHOICE_STRUGGLE)
        {
            // A move request opened on its own: back out to the action menu, as B does.
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_EXEC_SCRIPT, 0xFFFF);
            p->followUp = CONTROLLER_CHOOSEACTION;
        }
        else
        {
            enum Move move = gBattleMons[battler].moves[p->arg];
            u32 target = GetDefaultSelectionTarget(battler, GetBattlerMoveSelectionTargetType(battler, move));
            u32 gimmick = p->choice == PLAZA_CHOICE_MEGA || p->choice == PLAZA_CHOICE_Z ? RET_GIMMICK : 0;
            BtlController_EmitTwoReturnValues(battler, B_COMM_TO_ENGINE, B_ACTION_EXEC_SCRIPT, p->arg | gimmick | (target << 8));
        }
        break;
    case CONTROLLER_CHOOSEPOKEMON:
        if (IsOnPlayerSide(battler))
        {
            BtlController_EmitChosenMonReturnValue(battler, B_COMM_TO_ENGINE, p->arg, gBattleStruct->battlerPartyOrders[battler]);
        }
        else
        {
            gBattleStruct->monToSwitchIntoId[battler] = p->arg;
            BtlController_EmitChosenMonReturnValue(battler, B_COMM_TO_ENGINE, p->arg, NULL);
        }
        break;
    }
    BtlController_Complete(battler);
}

// Called by Player/OpponentBufferRunCommand every frame its battler has a request.
bool32 PlazaBattleTakeCommand(u32 battler)
{
    u32 command, seat;
    struct PlazaPrompt *p;

    if (!PlazaBattleActive() || !IsBattleControllerActiveOnLocal(battler))
        return FALSE;
    command = gBattleResources->bufferA[battler][0];
    if (command != CONTROLLER_CHOOSEACTION && command != CONTROLLER_CHOOSEMOVE && command != CONTROLLER_CHOOSEPOKEMON)
        return FALSE;
    seat = SeatOf(battler);
    if (!SeatPrompts(seat))
        return FALSE;
    p = &BATTLE.prompts[seat];
    if (BATTLE.forfeit)
        return TRUE; // a seat forfeited: no request is answered again
    if (!p->pending)
    {
        if (p->followUp == command)
        {
            p->followUp = 0;
            Answer(battler, p, command);
            return TRUE;
        }
        p->followUp = 0;
        p->pending = command;
        p->battler = battler;
        p->kind = command == CONTROLLER_CHOOSEPOKEMON ? PLAZA_PROMPT_REPLACE : PLAZA_PROMPT_ACTION;
        p->waiting = TRUE; // the ID comes next frame, in seat order
        return TRUE;
    }
    if (p->answered)
    {
        p->answered = FALSE;
        p->pending = 0;
        Answer(battler, p, command);
    }
    return TRUE;
}

static void ClosePrompt(struct PlazaPrompt *p)
{
    p->requestId = 0;
    p->waiting = p->answered = p->followUp = 0;
}

static u32 Remaining(u32 trainer)
{
    u32 n = 0;
    for (u32 i = 0; i < PLAZA_PICKS; i++)
        if (IsMonValidAndAliveForBattle(&gParties[trainer][i]))
            n++;
    return n;
}

// Counted when the outcome is decided: the battle's exit zeroes the opponent's
// party (ZeroEnemyPartyMons) before CB2_PlazaBattleEnd runs.
// Co-op counts by side: the players, then the CPU.
static void CountRemaining(void)
{
    u32 players = FIELD_COOP ? 0 : EX.localSide;
    BATTLE.remaining[players] = Remaining(B_TRAINER_PLAYER);
    BATTLE.remaining[players ^ 1] = Remaining(B_TRAINER_OPPONENT_A);
    if (FIELD.on)
        FieldAlive();
}

void PlazaBattleFrame(void)
{
    if (!PlazaBattleActive())
        return;
    if (BATTLE.forfeit && BATTLE.endReason == PLAZA_END_NONE)
    {
        u32 loser = BATTLE.forfeit - 1;
        for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
        {
            struct PlazaPrompt *p = &BATTLE.prompts[seat];
            if (p->pending)
                BtlController_Complete(p->battler);
            ClosePrompt(p);
            p->pending = 0;
        }
        BATTLE.endReason = PLAZA_END_FORFEIT;
        // A co-op forfeit by either ally loses for the whole player side.
        gBattleOutcome = FIELD_COOP || loser == EX.localSide ? B_OUTCOME_LOST : B_OUTCOME_WON;
        CountRemaining();
        PlazaBattleEndNow();
        return;
    }
    if (gBattleOutcome != 0 && BATTLE.endReason == PLAZA_END_NONE)
    {
        BATTLE.endReason = PLAZA_END_KNOCKOUT; // not shown until CB2_PlazaBattleEnd sets the outcome
        CountRemaining();
    }
    else if (FIELD.on && BATTLE.endReason == PLAZA_END_NONE)
    {
        FieldAlive();
    }
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        struct PlazaPrompt *p = &BATTLE.prompts[seat];
        if (p->waiting)
        {
            p->waiting = FALSE;
            Enumerate(p);
            p->requestId = ++BATTLE.lastRequestId;
        }
    }
}

static void CB2_PlazaBattleEnd(void)
{
    u32 local = EX.localSide;

    if (BATTLE.endReason == PLAZA_END_FORFEIT)
    {
        // The other side wins whatever happened on the field.
        BATTLE.outcome = !FIELD_COOP && BATTLE.forfeit - 1 == 1 ? PLAZA_OUTCOME_SIDE0 : PLAZA_OUTCOME_SIDE1;
    }
    else
    {
        if (BATTLE.endReason == PLAZA_END_NONE)
        {
            BATTLE.endReason = PLAZA_END_KNOCKOUT;
            CountRemaining();
        }
        switch (gBattleOutcome & ~B_OUTCOME_LINK_BATTLE_RAN)
        {
        case B_OUTCOME_WON:
            BATTLE.outcome = local == 0 || FIELD_COOP ? PLAZA_OUTCOME_SIDE0 : PLAZA_OUTCOME_SIDE1;
            break;
        case B_OUTCOME_LOST:
            BATTLE.outcome = local == 0 || FIELD_COOP ? PLAZA_OUTCOME_SIDE1 : PLAZA_OUTCOME_SIDE0;
            break;
        default:
            BATTLE.outcome = PLAZA_OUTCOME_DRAW;
            break;
        }
    }
    BATTLE.turns = gBattleResults.battleTurnCounter + 1;
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        ClosePrompt(&BATTLE.prompts[seat]);
        BATTLE.prompts[seat].pending = 0;
    }
    BATTLE.phase = PLAZA_BATTLE_DONE;
    if (FIELD.on)
        FieldRestore();
    SetMainCallback2(sBattleAfter);
}

void PlazaExhibitionPrepareBattle(MainCallback after)
{
    const struct RentalTeam *team = &EX.sides[EX.localSide ^ 1].team;
    u32 i;

    memset(&sBattleTrainer, 0, sizeof(sBattleTrainer));
    if (FIELD.on)
    {
        FieldPrepare(&sBattleTrainer);
    }
    else
    {
        sBattleTrainer.trainerClass = TRAINER_CLASS_PKMN_TRAINER_1;
        sBattleTrainer.trainerPic = PlazaPic(EX.look); // START byte 6 (E07); 0 is Brendan
        sBattleTrainer.partySize = PLAZA_PICKS;
        // AI flags only for the native side: Plaza mode's opponent.
        sBattleTrainer.aiFlags = EX.mode == PLAZA_MODE_PLAZA ? AI_FLAG_BASIC_TRAINER : 0;
        for (i = 0; i < TRAINER_NAME_LENGTH && i < PLAZA_NAME && team->name[i] != EOS; i++)
            sBattleTrainer.trainerName[i] = team->name[i];
        sBattleTrainer.trainerName[i] = EOS;
    }

    memset(&gTrainerBattleParameter, 0, sizeof(gTrainerBattleParameter));
    TRAINER_BATTLE_PARAM.opponentA = PLAZA_TRAINER_ID;
    gBattleTypeFlags = BATTLE_TYPE_TRAINER | (FIELD_COOP ? BATTLE_TYPE_DOUBLE : 0);
    // START saved the battle style; FINISH and ABORT put it back.
    gSaveBlock2Ptr->optionsBattleStyle = OPTIONS_BATTLE_STYLE_SET;
    sBattleAfter = after;
    gMain.savedCallback = CB2_PlazaBattleEnd;
    // The last battle's outcome is still set, and BeginBattleIntro clears it only
    // after PlazaBattleFrame's first call, which would count it as this battle's end.
    gBattleOutcome = 0;
    BATTLE.phase = PLAZA_BATTLE_RUNNING;
}

static bool32 ArgInRange(u32 type, u32 arg)
{
    switch (type)
    {
    case PLAZA_CHOICE_MOVE:
    case PLAZA_CHOICE_MEGA:
    case PLAZA_CHOICE_Z:
        return arg < MAX_MON_MOVES;
    case PLAZA_CHOICE_SWITCH:
        return arg < PLAZA_PICKS;
    default:
        return arg == 0;
    }
}

u32 PlazaExhibitionLegal(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p), requestId = ReadU32(p + 4), seat = p[8];
    const struct PlazaPrompt *q;

    if (seat >= PLAZA_SIDES || !matchId || !requestId || p[9] || p[10] || p[11])
        return HOST_INVALID;
    if (EX.state != PLAZA_EXHIBITION_ACTIVE || BATTLE.phase != PLAZA_BATTLE_RUNNING)
        return HOST_BAD_STATE;
    q = &BATTLE.prompts[seat];
    if (matchId != EX.matchId || requestId != q->requestId)
        return HOST_STALE;
    WriteU32(reply, matchId);
    WriteU32(reply + 4, requestId);
    reply[8] = seat;
    reply[9] = q->kind;
    reply[10] = q->count;
    reply[11] = q->flags;
    reply[12] = q->turn;
    reply[13] = q->turn >> 8;
    reply[14] = q->active;
    reply[15] = 0;
    for (u32 i = 0; i < q->count; i++)
    {
        reply[16 + 4 * i] = q->legal[i][0];
        reply[17 + 4 * i] = q->legal[i][1];
        reply[18 + 4 * i] = 0; // target: 0 in singles
        reply[19 + 4 * i] = 0;
    }
    *replyLen = 16 + 4 * q->count;
    return HOST_OK;
}

u32 PlazaExhibitionAction(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 matchId = ReadU32(p), requestId = ReadU32(p + 4);
    u32 seat = p[8], type = p[9], arg = p[10], target = p[11];
    struct PlazaPrompt *q;
    bool32 listed = FALSE;

    if (seat >= PLAZA_SIDES || !matchId || !requestId || type == PLAZA_CHOICE_NONE || type >= PLAZA_CHOICE_COUNT
     || !ArgInRange(type, arg) || target || p[12] || p[13] || p[14] || p[15])
        return HOST_INVALID;
    if (EX.state != PLAZA_EXHIBITION_ACTIVE || BATTLE.phase != PLAZA_BATTLE_RUNNING || !SeatPrompts(seat))
        return HOST_BAD_STATE;
    q = &BATTLE.prompts[seat];
    if (matchId != EX.matchId || requestId != q->requestId)
        return HOST_STALE;
    for (u32 i = 0; i < q->count; i++)
        if (q->legal[i][0] == type && q->legal[i][1] == arg)
            listed = TRUE;
    if (type != PLAZA_CHOICE_FORFEIT && !listed)
        return HOST_INVALID; // the prompt stays open

    BATTLE.lastAccepted[seat] = requestId;
    q->requestId = 0;
    if (type == PLAZA_CHOICE_FORFEIT)
    {
        // Every open request closes now; PlazaBattleFrame ends the battle next frame.
        BATTLE.forfeit = seat + 1;
        for (u32 s = 0; s < PLAZA_SIDES; s++)
        {
            BATTLE.prompts[s].requestId = 0;
            BATTLE.prompts[s].waiting = FALSE;
        }
    }
    else
    {
        q->choice = type;
        q->arg = arg;
        q->answered = TRUE;
    }
    WriteU32(reply, matchId);
    WriteU32(reply + 4, requestId);
    reply[8] = seat;
    reply[9] = type;
    reply[10] = arg;
    reply[11] = target;
    *replyLen = 12;
    return HOST_OK;
}

#undef BATTLE
