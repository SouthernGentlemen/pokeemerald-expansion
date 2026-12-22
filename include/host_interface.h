#ifndef GUARD_HOST_INTERFACE_H
#define GUARD_HOST_INTERFACE_H

// Optional host interface, v1. Built only with `make HOST=1`; the default
// cartridge contains none of it. All fields are little-endian. Each region has
// exactly one writer, and the regions keep their size even when the matching
// capability is absent. tools/host/host_manifest.py derives the manifest from
// the descriptor and region table compiled into the ROM.

#ifndef HOST_INTERFACE
#define HOST_INTERFACE FALSE
#endif

#define HOST_MAJOR 1
#define HOST_MINOR 0
#define HOST_DESCRIPTOR_MAGIC "EXPHOSTIF-v1"
#define HOST_MAILBOX_MAGIC 0x31485845 // "EXH1"
#define HOST_MAILBOX_SIZE 768
#define HOST_BOOT_ID 1 // Every reset clears EWRAM: a host sees its own caps read back as 0.

#define HOST_CAP_SESSION    (1 << 0)
#define HOST_CAP_APPEARANCE (1 << 1)
#define HOST_CAP_PACING     (1 << 2) // E06: speed control and pacing counters (below)
#define HOST_CAP_COMMANDS   (1 << 3)
#define HOST_CAP_BATTLE     (1 << 4) // E05: LEGAL, ACTION, prompts and outcomes (plaza_exhibition.h)
#define HOST_CAP_MENU       (1 << 5) // E07: OFFER, PLATFORM_REPLY, TRAINER_ID, IDENTITY (host_platform.h)
#define HOST_CAP_ROSTER     (1 << 6)
#define HOST_CAP_EXHIBITION (1 << 7) // E04: LINEUP, START, FINISH and ABORT (plaza_exhibition.h)
#define HOST_CAPS (HOST_CAP_SESSION | HOST_CAP_APPEARANCE | HOST_CAP_PACING | HOST_CAP_COMMANDS | HOST_CAP_BATTLE \
                 | HOST_CAP_MENU | HOST_CAP_ROSTER | HOST_CAP_EXHIBITION)

#define HOST_WRITER_ENGINE 0
#define HOST_WRITER_HOST   1

// X(member, name, offset, size, writer) in the agreed order.
#define HOST_REGIONS(X)                                      \
    X(header,     "header",     0,   24,  HOST_WRITER_ENGINE) \
    X(host,       "host",       24,  8,   HOST_WRITER_HOST)   \
    X(command,    "command",    32,  256, HOST_WRITER_HOST)   \
    X(reply,      "reply",      288, 160, HOST_WRITER_ENGINE) \
    X(session,    "session",    448, 128, HOST_WRITER_ENGINE) \
    X(appearance, "appearance", 576, 64,  HOST_WRITER_ENGINE) \
    X(pacing,     "pacing",     640, 64,  HOST_WRITER_ENGINE) \
    X(control,    "control",    704, 64,  HOST_WRITER_HOST)

// SHA-256 of the compact JSON region list, agreed at Sync 01.
#define HOST_LAYOUT_SHA256                                                          \
    0x5a, 0x2c, 0x0d, 0xd6, 0xee, 0xcc, 0xa9, 0x39, 0x9d, 0x53, 0x54, 0x3e, 0xf3, \
    0x15, 0xd9, 0x22, 0xfd, 0xa5, 0xdb, 0x0f, 0xbc, 0xfd, 0x56, 0xec, 0x60, 0xdb, \
    0xb3, 0xef, 0x0c, 0x13, 0xe8, 0xec

enum HostCommandId
{
    HOST_CMD_PING = 0x0001,       // len 0; reply u16 major, u16 minor
    HOST_CMD_STAGE_TEAM = 0x0010, // len PLAZA_WIRE_TEAM_SIZE (plaza_transport.h); needs HOST_CAP_ROSTER
    HOST_CMD_RENTALS = 0x0011,    // len 4; reply first, 3, dirty, 0, u32 check, 3 live rental records (host_field.h); needs HOST_CAP_ROSTER
    // Exhibition commands need HOST_CAP_EXHIBITION; payloads in plaza_exhibition.h.
    HOST_CMD_LINEUP = 0x0020,     // len PLAZA_LINEUP_SIZE; reply side, staged, rentals[3], ban, pad[2]
    HOST_CMD_START = 0x0021,      // len 8; reply u32 matchId, mode, localSide, partyCount, opponentCount, leads[2], pad[2]
    HOST_CMD_FINISH = 0x0022,     // len 8; reply u32 matchId, outcome, partyCount, checkInCount, pad
    HOST_CMD_ABORT = 0x0023,      // len 8; reply u32 matchId or 0, restored, partyCount, checkInCount, reason
    // Battle commands need HOST_CAP_BATTLE.
    HOST_CMD_LEGAL = 0x0030,      // len 12; reply matchId, requestId, seat, kind, count, flags, turn u16, active, pad, entries
    HOST_CMD_ACTION = 0x0031,     // len 16; reply matchId, requestId, seat, type, arg, target
    // Field matches need HOST_CAP_EXHIBITION and HOST_CAP_BATTLE; payloads in plaza_exhibition.h.
    HOST_CMD_FIELD_LEAD = 0x0024,  // len 0; reply lead record[28], party slot, partyCount, pad[2]
    HOST_CMD_FIELD_START = 0x0025, // len 44; reply matchId, mode, localSide, slot, cpuPair, species[2], cpuSpecies[2]
    HOST_CMD_FIELD_VIEW = 0x0026,  // len 0; reply readiness, avatar, trainer name and map label (host_field.h); needs HOST_CAP_SESSION
    // Platform commands need HOST_CAP_MENU; payloads in host_platform.h.
    HOST_CMD_OFFER = 0x0040,          // len 8: u32 generation, u32 actions; reply the same
    HOST_CMD_PLATFORM_REPLY = 0x0041, // len 13-212; reply u32 generation, u32 exchangeId, step, state, pad[2]
    HOST_CMD_TRAINER_ID = 0x0042,     // len 8: u32 otId, u8 1, pad[3]; reply echoes it
    HOST_CMD_IDENTITY = 0x0043,       // len 0; reply otId, name[8], gender, saveStatus, trainerIdPending, 0
};

enum HostStatus
{
    HOST_OK,
    HOST_BAD_ID,
    HOST_BAD_LENGTH,
    HOST_BAD_STATE,
    HOST_INVALID,
    HOST_STALE, // a lineup unlike the checked-in build, or another match's id
};

#define HOST_COMMAND_PAYLOAD 248
#define HOST_REPLY_PAYLOAD 148

struct HostHeader
{
    u32 magic;
    u16 major, minor;
    u32 size, caps, bootId, reserved;
};

struct HostHostRegion
{
    u32 caps, heartbeat;
};

// The host writes id, len and payload, then seq. A repeated seq is ignored.
struct HostCommand
{
    u32 seq;
    u16 id, len;
    u8 payload[HOST_COMMAND_PAYLOAD];
};

// The engine writes everything else, then seq.
struct HostReply
{
    u32 seq;
    u16 id, status, len, reserved;
    u8 payload[HOST_REPLY_PAYLOAD];
};

// Snapshots: seq is odd while the engine writes and even once stable.
struct HostSession
{
    u32 seq;
    u8 mapGroup, mapNum;
    s16 x, y;
    u8 plazaActive, plazaDirty, checkInCount, partyCount, inBattle, staged;
    u8 exhibition, mode, localSide, stagedMask; // enum PlazaExhibitionState; all zero outside a match
    u32 matchId;
    u8 opponentCount;
    u8 pad[3];
    // E05, with HOST_CAP_BATTLE only; zero until the battle starts and cleared with the match.
    struct HostPrompt
    {
        u32 requestId;
        u8 kind, count, flags, active;
    } prompts[2];          // by seat (absolute side)
    u32 lastAccepted[2];   // by seat
    u8 outcome, remaining[2], endReason;
    u16 turns, pad2;
    u32 lastRequestId;
    u8 field, seatsAlive;  // field matches only: 1, and a bit per seat whose lead stands
    u8 pad3[2];
    // E07, with HOST_CAP_MENU only: the current exchange (host_platform.h); no text.
    struct HostExchange
    {
        u32 generation, exchangeId;
        u8 action, step, state, answer;
    } exchange;
    u8 reserved[48];
};

struct HostAppearance
{
    u32 seq;
    u16 trainerLook, graphicsId, lookIndex, frontPic;
    u8 appearanceGender, storyGender;
    u8 reserved[50];
};

// E06 pacing, agreed at Sync 05. The host writes speed (and zeros), then seq.
// The engine reads it once per main loop pass, after that pass's VBlank.
struct HostControl
{
    u32 seq;            // a new nonzero value is a new request, even an invalid one
    u8 speed;           // 1, 2, 4 or 8 game updates per pass
    u8 reserved[59];    // must be zero
};

enum HostPacingReason
{
    HOST_PACE_OK,             // the requested speed applies
    HOST_PACE_NO_REQUEST,
    HOST_PACE_INVALID,        // a speed other than 1, 2, 4 or 8
    HOST_PACE_PADDING,        // a nonzero control byte at 5-63
    HOST_PACE_SHARED_BATTLE,  // a duel or co-op match from START through its outcome
    HOST_PACE_SAVE,           // a multi-pass flash save
    HOST_PACE_LINK,           // a link or wireless session
};

#define HOST_PACE_MAX 8

// Snapshot: seq is odd while the engine writes and even once stable. Counters
// count from boot with or without the capability and wrap modulo 2^32.
struct HostPacing
{
    u32 seq;
    u32 ack;            // the last control seq read
    u8 requested;       // the raw speed byte read with it, 0 before any
    u8 applied;         // game updates the next pass may run
    u8 reason;          // enum HostPacingReason
    u8 pad;
    u32 passes;         // main loop passes, one per WaitForVBlank
    u32 vblanks;        // hardware VBlank interrupts
    u32 updates;        // completed game updates
    u8 reserved[40];
};

struct HostCounters
{
    u32 passes, vblanks, updates;
};

struct HostMailbox
{
    struct HostHeader header;
    struct HostHostRegion host;
    struct HostCommand command;
    struct HostReply reply;
    struct HostSession session;
    struct HostAppearance appearance;
    struct HostPacing pacing;
    struct HostControl control;
};

struct HostRegionInfo
{
    char name[12];
    u16 offset, size;
    u8 writer, pad[3];
};

struct HostDescriptor
{
    char magic[16];
    u16 size, major, minor, regionCount;
    u32 caps;
    volatile struct HostMailbox *mailbox;
    u32 mailboxSize;
    const struct HostRegionInfo *regions;
    u8 layoutSha256[32];
};

#if HOST_INTERFACE || TESTING
extern struct HostMailbox gHostMailbox;
extern const struct HostDescriptor gHostDescriptor;
extern const struct HostRegionInfo gHostRegions[];
void HostInterface_Init(void);
void HostInterface_Update(void);
#if TESTING
bool32 HostInterface_GetStagedTeam(struct RentalTeam *team);
#endif

// Pacing (main.c runs the passes). gHostCounters lives in EWRAM, so a reset clears it.
extern struct HostCounters gHostCounters;
extern u8 gHostPassUpdates; // game updates completed so far in the current pass
u32 HostInterface_EndPass(void);  // after WaitForVBlank: count the pass, read control, publish; returns the next pass's speed
u32 HostInterface_PaceLimit(void); // the limit reason (5, 6 or 4) that holds now, or 0
#endif

#endif // GUARD_HOST_INTERFACE_H
