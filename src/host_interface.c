#include "global.h"
#include "host_interface.h"

#if HOST_INTERFACE || TESTING
#include "host_catalog.h"
#include "host_field.h"
#include "host_platform.h"
#include "main.h"
#include "plaza_exhibition.h"
#include "plaza_transport.h"
#include "link.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "task.h"
#include "test_area.h"
#include "constants/characters.h"

#define ASSERT_REGION(member, name, offset, size, writer)                                   \
    STATIC_ASSERT(offsetof(struct HostMailbox, member) == (offset), HostRegionOffset_##member); \
    STATIC_ASSERT(sizeof(((struct HostMailbox *)0)->member) == (size), HostRegionSize_##member); \
    STATIC_ASSERT((offset) % 4 == 0 && (size) % 4 == 0, HostRegionAlign_##member);
#define SUM_REGION(member, name, offset, size, writer) + (size)
HOST_REGIONS(ASSERT_REGION)
STATIC_ASSERT(0 HOST_REGIONS(SUM_REGION) == HOST_MAILBOX_SIZE, HostRegionsCoverMailbox);
STATIC_ASSERT(sizeof(struct HostMailbox) == HOST_MAILBOX_SIZE, HostMailboxSize);

#define ASSERT_FIELD(type, field, offset) STATIC_ASSERT(offsetof(struct type, field) == (offset), Host##type##_##field)
ASSERT_FIELD(HostHeader, magic, 0);
ASSERT_FIELD(HostHeader, major, 4);
ASSERT_FIELD(HostHeader, minor, 6);
ASSERT_FIELD(HostHeader, size, 8);
ASSERT_FIELD(HostHeader, caps, 12);
ASSERT_FIELD(HostHeader, bootId, 16);
ASSERT_FIELD(HostHeader, reserved, 20);
ASSERT_FIELD(HostHostRegion, caps, 0);
ASSERT_FIELD(HostHostRegion, heartbeat, 4);
ASSERT_FIELD(HostCommand, id, 4);
ASSERT_FIELD(HostCommand, len, 6);
ASSERT_FIELD(HostCommand, payload, 8);
ASSERT_FIELD(HostReply, id, 4);
ASSERT_FIELD(HostReply, status, 6);
ASSERT_FIELD(HostReply, len, 8);
ASSERT_FIELD(HostReply, reserved, 10);
ASSERT_FIELD(HostReply, payload, 12);
ASSERT_FIELD(HostSession, mapGroup, 4);
ASSERT_FIELD(HostSession, x, 6);
ASSERT_FIELD(HostSession, y, 8);
ASSERT_FIELD(HostSession, plazaActive, 10);
ASSERT_FIELD(HostSession, staged, 15);
ASSERT_FIELD(HostSession, exhibition, 16);
ASSERT_FIELD(HostSession, mode, 17);
ASSERT_FIELD(HostSession, localSide, 18);
ASSERT_FIELD(HostSession, stagedMask, 19);
ASSERT_FIELD(HostSession, matchId, 20);
ASSERT_FIELD(HostSession, opponentCount, 24);
ASSERT_FIELD(HostSession, pad, 25);
ASSERT_FIELD(HostSession, prompts, 28);
STATIC_ASSERT(sizeof(struct HostPrompt) == 8, HostPromptSize);
ASSERT_FIELD(HostSession, lastAccepted, 44);
ASSERT_FIELD(HostSession, outcome, 52);
ASSERT_FIELD(HostSession, remaining, 53);
ASSERT_FIELD(HostSession, endReason, 55);
ASSERT_FIELD(HostSession, turns, 56);
ASSERT_FIELD(HostSession, lastRequestId, 60);
ASSERT_FIELD(HostSession, field, 64);
ASSERT_FIELD(HostSession, seatsAlive, 65);
ASSERT_FIELD(HostSession, pad3, 66);
ASSERT_FIELD(HostSession, exchange, 68);
ASSERT_FIELD(HostSession, reserved, 80);
STATIC_ASSERT(sizeof(struct HostExchange) == 12, HostExchangeSize);
STATIC_ASSERT(sizeof(struct HostSession) == 128, HostSessionSize);
ASSERT_FIELD(HostAppearance, trainerLook, 4);
ASSERT_FIELD(HostAppearance, graphicsId, 6);
ASSERT_FIELD(HostAppearance, lookIndex, 8);
ASSERT_FIELD(HostAppearance, frontPic, 10);
ASSERT_FIELD(HostAppearance, appearanceGender, 12);
ASSERT_FIELD(HostAppearance, storyGender, 13);
ASSERT_FIELD(HostAppearance, reserved, 14);
ASSERT_FIELD(HostControl, speed, 4);
ASSERT_FIELD(HostControl, reserved, 5);
STATIC_ASSERT(sizeof(struct HostControl) == 64, HostControlSize);
ASSERT_FIELD(HostPacing, ack, 4);
ASSERT_FIELD(HostPacing, requested, 8);
ASSERT_FIELD(HostPacing, applied, 9);
ASSERT_FIELD(HostPacing, reason, 10);
ASSERT_FIELD(HostPacing, pad, 11);
ASSERT_FIELD(HostPacing, passes, 12);
ASSERT_FIELD(HostPacing, vblanks, 16);
ASSERT_FIELD(HostPacing, updates, 20);
ASSERT_FIELD(HostPacing, reserved, 24);
STATIC_ASSERT(sizeof(struct HostPacing) == 64, HostPacingSize);
ASSERT_FIELD(HostRegionInfo, offset, 12);
ASSERT_FIELD(HostRegionInfo, size, 14);
ASSERT_FIELD(HostRegionInfo, writer, 16);
STATIC_ASSERT(sizeof(struct HostRegionInfo) == 20, HostRegionInfoSize);
ASSERT_FIELD(HostDescriptor, size, 16);
ASSERT_FIELD(HostDescriptor, major, 18);
ASSERT_FIELD(HostDescriptor, minor, 20);
ASSERT_FIELD(HostDescriptor, regionCount, 22);
ASSERT_FIELD(HostDescriptor, caps, 24);
ASSERT_FIELD(HostDescriptor, mailbox, 28);
ASSERT_FIELD(HostDescriptor, mailboxSize, 32);
ASSERT_FIELD(HostDescriptor, regions, 36);
ASSERT_FIELD(HostDescriptor, layoutSha256, 40);
STATIC_ASSERT(sizeof(struct HostDescriptor) == 72, HostDescriptorSize);
STATIC_ASSERT(PLAZA_WIRE_TEAM_SIZE <= HOST_COMMAND_PAYLOAD, HostTeamFitsCommand);
STATIC_ASSERT(PLAZA_LINEUP_SIZE == 188 && PLAZA_LINEUP_SIZE <= HOST_COMMAND_PAYLOAD, HostLineupFitsCommand);
STATIC_ASSERT(16 + 4 * PLAZA_LEGAL_MAX <= HOST_REPLY_PAYLOAD, HostLegalFitsReply);
STATIC_ASSERT(HOST_PLATFORM_MAX <= HOST_COMMAND_PAYLOAD, HostPlatformReplyFitsCommand);
STATIC_ASSERT(HOST_IDENTITY_REPLY <= HOST_REPLY_PAYLOAD, HostIdentityFitsReply);

EWRAM_DATA ALIGNED(32) struct HostMailbox gHostMailbox = {0};

struct HostState
{
    u32 lastSeq;
    bool8 staged;
    struct RentalTeam team;
};

static EWRAM_DATA struct HostState sHost = {0};

enum PaceRequest
{
    PACE_NONE,
    PACE_VALID,
    PACE_INVALID,
    PACE_PADDING,
};

// The cached request. Without bit 2 on both sides it is discarded, like the region;
// only a reset forgets lastSeq.
struct HostPace
{
    u32 lastSeq;
    u8 request, raw, enabled, pad;
};

static EWRAM_DATA struct HostPace sPace = {0};
EWRAM_DATA struct HostCounters gHostCounters = {0};
EWRAM_DATA u8 gHostPassUpdates = 0;

#define REGION_INFO(member, name, offset, size, writer) {name, offset, size, writer},
const struct HostRegionInfo gHostRegions[] = { HOST_REGIONS(REGION_INFO) };

const struct HostDescriptor gHostDescriptor =
{
    .magic = HOST_DESCRIPTOR_MAGIC,
    .size = sizeof(struct HostDescriptor),
    .major = HOST_MAJOR,
    .minor = HOST_MINOR,
    .regionCount = ARRAY_COUNT(gHostRegions),
    .caps = HOST_CAPS,
    .mailbox = &gHostMailbox,
    .mailboxSize = sizeof(struct HostMailbox),
    .regions = gHostRegions,
    .layoutSha256 = {HOST_LAYOUT_SHA256},
};

// A volatile load through the descriptor keeps --gc-sections from dropping it.
#define MAILBOX (*(volatile struct HostMailbox *const volatile *)&gHostDescriptor.mailbox)

static void ClearWords(volatile void *dst, u32 size)
{
    volatile u32 *words = dst;
    for (u32 i = 0; i < size / 4; i++)
        words[i] = 0;
}

// Leave the host's regions alone: a host may have written them before the engine started.
void HostInterface_Init(void)
{
    volatile struct HostMailbox *mb = MAILBOX;
    memset(&sHost, 0, sizeof(sHost));
    memset(&sPace, 0, sizeof(sPace)); // A reset clears the request and the counters.
    memset(&gHostCounters, 0, sizeof(gHostCounters));
    gHostPassUpdates = 0;
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition)); // A reset ends any match.
    HostPlatform_Init(); // and forgets the offer, the pending trainer ID and any exchange
    ClearWords(&mb->header, sizeof(mb->header));
    ClearWords(&mb->reply, sizeof(mb->reply));
    ClearWords(&mb->session, sizeof(mb->session));
    ClearWords(&mb->appearance, sizeof(mb->appearance));
    ClearWords(&mb->pacing, sizeof(mb->pacing));
    mb->header.major = gHostDescriptor.major;
    mb->header.minor = gHostDescriptor.minor;
    mb->header.size = gHostDescriptor.mailboxSize;
    mb->header.caps = gHostDescriptor.caps;
    mb->header.bootId = HOST_BOOT_ID;
    mb->header.magic = HOST_MAILBOX_MAGIC;
    // Keep the catalog descriptor (host_catalog.h) in the ROM for the generator.
    (void)*(const vu32 *)&gHostCatalog.fields;
}

// The payload is a v1 transport record (plaza_transport.h): unpacked field by
// field, then judged by PlazaValid like a saved team.
static enum HostStatus StageTeam(volatile struct HostMailbox *mb)
{
    struct PlazaWireTeam wire;
    struct RentalTeam team;
    for (u32 i = 0; i < sizeof(wire.bytes); i++)
        wire.bytes[i] = mb->command.payload[i];
    if (!PlazaUnpackTeam(&team, &wire))
        return HOST_INVALID;
    for (u32 i = 0; i < PARTY_SIZE; i++)
        if (!PlazaValid(&team.mons[i]))
            return HOST_INVALID;
    sHost.team = team;
    sHost.staged = TRUE;
    return HOST_OK;
}

typedef u32 (*ExhibitionHandler)(const u8 *payload, u8 *reply, u16 *replyLen);

// Exhibition commands work on a copy of the payload and stage their reply, so a
// rejected command writes no reply byte and changes no party.
static enum HostStatus Exhibition(volatile struct HostMailbox *mb, u32 caps, u32 need, u16 len, u16 size,
                                  ExhibitionHandler handler, u16 *replyLen)
{
    u8 payload[PLAZA_LINEUP_SIZE];
    u8 reply[HOST_REPLY_PAYLOAD] = {0};
    u16 n = 0;
    enum HostStatus status;

    if (len != size)
        return HOST_BAD_LENGTH;
    if ((caps & need) != need)
        return HOST_BAD_STATE;
    for (u32 i = 0; i < size; i++)
        payload[i] = mb->command.payload[i];
    PlazaExhibitionSetCaps(caps);
    status = handler(payload, reply, &n);
    if (status == HOST_OK)
    {
        for (u32 i = 0; i < n; i++)
            mb->reply.payload[i] = reply[i];
        *replyLen = n;
    }
    return status;
}

// Platform commands (E07) take a variable length, so the handler sees the length first.
static enum HostStatus Platform(volatile struct HostMailbox *mb, u32 caps, u16 id, u16 len, u16 *replyLen)
{
    u8 payload[HOST_PLATFORM_MAX];
    u8 reply[HOST_REPLY_PAYLOAD] = {0};
    u16 n = 0;
    enum HostStatus status;

    for (u32 i = 0; i < len && i < sizeof(payload); i++)
        payload[i] = mb->command.payload[i];
    status = HostPlatform_Command(id, len, payload, reply, &n, caps);
    if (status == HOST_OK)
    {
        for (u32 i = 0; i < n; i++)
            mb->reply.payload[i] = reply[i];
        *replyLen = n;
    }
    return status;
}

// The id and length are checked before any payload byte is read.
static void HandleCommand(volatile struct HostMailbox *mb, u32 seq, u32 caps)
{
    u16 id = mb->command.id;
    u16 len = mb->command.len;
    u16 replyLen = 0;
    enum HostStatus status;

    ClearWords(mb->reply.payload, sizeof(mb->reply.payload));
    if (!(caps & HOST_CAP_COMMANDS))
    {
        status = HOST_BAD_STATE;
    }
    else
    {
        switch (id)
        {
        case HOST_CMD_PING:
            if (len != 0)
            {
                status = HOST_BAD_LENGTH;
                break;
            }
            mb->reply.payload[0] = HOST_MAJOR & 0xFF;
            mb->reply.payload[1] = HOST_MAJOR >> 8;
            mb->reply.payload[2] = HOST_MINOR & 0xFF;
            mb->reply.payload[3] = HOST_MINOR >> 8;
            replyLen = 4;
            status = HOST_OK;
            break;
        case HOST_CMD_STAGE_TEAM:
            if (len != PLAZA_WIRE_TEAM_SIZE)
                status = HOST_BAD_LENGTH;
            else if (!(caps & HOST_CAP_ROSTER))
                status = HOST_BAD_STATE;
            else
                status = StageTeam(mb);
            break;
        case HOST_CMD_RENTALS:
            status = Exhibition(mb, caps, HOST_CAP_ROSTER, len, HOST_RENTALS_SIZE, HostField_Rentals, &replyLen);
            break;
        case HOST_CMD_LINEUP:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION, len, PLAZA_LINEUP_SIZE, PlazaExhibitionLineup, &replyLen);
            break;
        case HOST_CMD_START:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION, len, PLAZA_MATCH_SIZE, PlazaExhibitionStart, &replyLen);
            break;
        case HOST_CMD_FINISH:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION, len, PLAZA_MATCH_SIZE, PlazaExhibitionFinish, &replyLen);
            break;
        case HOST_CMD_ABORT:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION, len, PLAZA_MATCH_SIZE, PlazaExhibitionAbort, &replyLen);
            break;
        case HOST_CMD_LEGAL:
            status = Exhibition(mb, caps, HOST_CAP_BATTLE, len, PLAZA_LEGAL_SIZE, PlazaExhibitionLegal, &replyLen);
            break;
        case HOST_CMD_ACTION:
            status = Exhibition(mb, caps, HOST_CAP_BATTLE, len, PLAZA_ACTION_SIZE, PlazaExhibitionAction, &replyLen);
            break;
        case HOST_CMD_FIELD_LEAD:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION | HOST_CAP_BATTLE, len, 0, PlazaFieldLead, &replyLen);
            break;
        case HOST_CMD_FIELD_START:
            status = Exhibition(mb, caps, HOST_CAP_EXHIBITION | HOST_CAP_BATTLE, len, PLAZA_FIELD_START_SIZE, PlazaFieldStart, &replyLen);
            break;
        case HOST_CMD_FIELD_VIEW:
            status = Exhibition(mb, caps, HOST_CAP_SESSION, len, 0, HostField_View, &replyLen);
            break;
        case HOST_CMD_OFFER:
        case HOST_CMD_PLATFORM_REPLY:
        case HOST_CMD_TRAINER_ID:
        case HOST_CMD_IDENTITY:
            status = Platform(mb, caps, id, len, &replyLen);
            break;
        default:
            status = HOST_BAD_ID;
            break;
        }
    }
    mb->reply.id = id;
    mb->reply.status = status;
    mb->reply.len = replyLen;
    mb->reply.reserved = 0;
    mb->reply.seq = seq;
}

static void WriteSession(volatile struct HostSession *s, u32 caps)
{
    u32 seq = s->seq | 1;
    s->seq = seq;
    if (gSaveBlock1Ptr != NULL)
    {
        s->mapGroup = gSaveBlock1Ptr->location.mapGroup;
        s->mapNum = gSaveBlock1Ptr->location.mapNum;
        s->x = gSaveBlock1Ptr->pos.x;
        s->y = gSaveBlock1Ptr->pos.y;
    }
    else
    {
        s->mapGroup = s->mapNum = 0;
        s->x = s->y = 0;
    }
    s->plazaActive = gSaveBlock3Ptr->plaza.active;
    s->plazaDirty = gSaveBlock3Ptr->plaza.dirty;
    s->checkInCount = gPokemonStoragePtr != NULL ? gPokemonStoragePtr->checkIn.count : 0;
    s->partyCount = gPartiesCount[B_TRAINER_PLAYER];
    s->inBattle = gMain.inBattle;
    s->staged = sHost.staged;
    s->exhibition = gPlazaExhibition.state;
    s->mode = gPlazaExhibition.mode;
    s->localSide = gPlazaExhibition.localSide;
    s->stagedMask = gPlazaExhibition.staged;
    s->matchId = gPlazaExhibition.matchId;
    if (gPlazaExhibition.state != PLAZA_EXHIBITION_ACTIVE)
        s->opponentCount = 0;
    else if (gPlazaExhibition.field.on)
        s->opponentCount = gPlazaExhibition.mode == PLAZA_MODE_COOP ? 2 : 1;
    else
        s->opponentCount = gPartiesCount[B_TRAINER_OPPONENT_A];
    s->field = gPlazaExhibition.field.on;
    s->seatsAlive = gPlazaExhibition.field.on ? gPlazaExhibition.field.seatsAlive : 0;
    // The battle record is all zero unless a bit-4 match has started its battle.
    const struct PlazaBattle *b = &gPlazaExhibition.battle;
    for (u32 seat = 0; seat < PLAZA_SIDES; seat++)
    {
        const struct PlazaPrompt *p = &b->prompts[seat];
        bool32 open = p->requestId != 0;
        s->prompts[seat].requestId = p->requestId;
        s->prompts[seat].kind = open ? p->kind : 0;
        s->prompts[seat].count = open ? p->count : 0;
        s->prompts[seat].flags = open ? p->flags : 0;
        s->prompts[seat].active = open ? p->active : 0;
        s->lastAccepted[seat] = b->lastAccepted[seat];
        s->remaining[seat] = b->outcome ? b->remaining[seat] : 0;
    }
    // Bytes 52-63 appear once the battle has ended.
    s->outcome = b->outcome;
    s->endReason = b->outcome ? b->endReason : 0;
    s->turns = b->outcome ? b->turns : 0;
    s->pad2 = 0;
    s->lastRequestId = b->outcome ? b->lastRequestId : 0;
    // Bytes 68-79: the current exchange, with HOST_CAP_MENU only; no text.
    s->pad3[0] = s->pad3[1] = 0;
    if (caps & HOST_CAP_MENU)
    {
        struct HostExchangeSnapshot x;
        HostPlatform_Snapshot(&x);
        s->exchange.generation = x.generation;
        s->exchange.exchangeId = x.exchangeId;
        s->exchange.action = x.action;
        s->exchange.step = x.step;
        s->exchange.state = x.state;
        s->exchange.answer = x.answer;
    }
    else
    {
        s->exchange.generation = s->exchange.exchangeId = 0;
        s->exchange.action = s->exchange.step = s->exchange.state = s->exchange.answer = 0;
    }
    s->seq = seq + 1;
}

static void WriteAppearance(volatile struct HostAppearance *a)
{
    u32 seq = a->seq | 1;
    a->seq = seq;
    a->trainerLook = gSaveBlock3Ptr->trainerLook;
    a->graphicsId = GetTrainerLookGraphics();
    a->lookIndex = PlazaLook();
    a->frontPic = GetTrainerLookPic(TRUE);
    a->appearanceGender = GetPlayerAppearance();
    a->storyGender = gSaveBlock2Ptr->playerGender;
    a->seq = seq + 1;
}

// Called once per main loop pass. Without a host every host field stays zero,
// so this writes nothing and the cartridge behaves as the standalone build.
void HostInterface_Update(void)
{
    volatile struct HostMailbox *mb = MAILBOX;
    u32 caps = mb->host.caps & gHostDescriptor.caps;
    u32 seq = mb->command.seq;

    if (seq != 0 && seq != sHost.lastSeq)
    {
        sHost.lastSeq = seq;
        HandleCommand(mb, seq, caps);
    }
    HostPlatform_Tick(caps);
    if (caps & HOST_CAP_SESSION)
        WriteSession(&mb->session, caps);
    if (caps & HOST_CAP_APPEARANCE)
        WriteAppearance(&mb->appearance);
}

// Limits in priority order. Each holds the game at 1x only when it reduces speed.
u32 HostInterface_PaceLimit(void)
{
    if (FuncIsActiveTask(Task_LinkFullSave))
        return HOST_PACE_SAVE;
    if (gWirelessCommType != 0 || gReceivedRemoteLinkPlayers || IsLinkOpen())
        return HOST_PACE_LINK;
    // A duel or co-op match is shared with another player from START until its outcome.
    if (gPlazaExhibition.state == PLAZA_EXHIBITION_ACTIVE
     && (gPlazaExhibition.mode == PLAZA_MODE_DUEL || gPlazaExhibition.mode == PLAZA_MODE_COOP)
     && gPlazaExhibition.battle.outcome == 0)
        return HOST_PACE_SHARED_BATTLE;
    return HOST_PACE_OK;
}

static bool32 ValidSpeed(u32 speed)
{
    return speed == 1 || speed == 2 || speed == 4 || speed == 8;
}

// Only a new nonzero seq is read; zero and repeats keep the cached request.
static void ReadControl(volatile struct HostMailbox *mb)
{
    u32 seq = mb->control.seq;
    u32 padding = 0;

    if (seq == 0 || seq == sPace.lastSeq)
        return;
    sPace.lastSeq = seq;
    sPace.raw = mb->control.speed;
    for (u32 i = 0; i < sizeof(mb->control.reserved); i++)
        padding |= mb->control.reserved[i];
    if (padding != 0)
        sPace.request = PACE_PADDING;
    else if (!ValidSpeed(sPace.raw))
        sPace.request = PACE_INVALID;
    else
        sPace.request = PACE_VALID;
}

// Called by the main loop after each WaitForVBlank: the end of a pass.
u32 HostInterface_EndPass(void)
{
    volatile struct HostMailbox *mb = MAILBOX;
    volatile struct HostPacing *p = &mb->pacing;
    u32 reason, applied = 1, seq;

    gHostCounters.passes++;
    gHostPassUpdates = 0;
    if (!(mb->host.caps & gHostDescriptor.caps & HOST_CAP_PACING))
    {
        // Clear the region and discard the request, but remember the last seq read:
        // a host that re-enables the bit publishes its selection with a fresh seq.
        if (sPace.enabled)
            ClearWords(p, sizeof(*p));
        sPace.request = PACE_NONE;
        sPace.raw = 0;
        sPace.enabled = FALSE;
        return 1;
    }
    sPace.enabled = TRUE;
    ReadControl(mb);
    if (sPace.request == PACE_NONE)
        reason = HOST_PACE_NO_REQUEST;
    else if (sPace.request == PACE_INVALID)
        reason = HOST_PACE_INVALID;
    else if (sPace.request == PACE_PADDING)
        reason = HOST_PACE_PADDING;
    else if (sPace.raw > 1 && (reason = HostInterface_PaceLimit()) != HOST_PACE_OK)
        applied = 1;
    else
    {
        reason = HOST_PACE_OK;
        applied = sPace.raw;
    }

    seq = p->seq | 1;
    p->seq = seq;
    p->ack = sPace.lastSeq;
    p->requested = sPace.raw;
    p->applied = applied;
    p->reason = reason;
    p->pad = 0;
    p->passes = gHostCounters.passes;
    p->vblanks = gHostCounters.vblanks;
    p->updates = gHostCounters.updates;
    p->seq = seq + 1;
    return applied;
}

#if TESTING
bool32 HostInterface_GetStagedTeam(struct RentalTeam *team)
{
    if (!sHost.staged)
        return FALSE;
    *team = sHost.team;
    return TRUE;
}
#endif

#endif // HOST_INTERFACE || TESTING
