#include "global.h"
#include "host_interface.h"
#include "main.h"
#include "pokemon_storage_system.h"
#include "test_area.h"
#include "constants/characters.h"
#include "constants/event_objects.h"
#include "constants/maps.h"
#include "test/test.h"

static void ResetHost(u32 hostCaps)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = hostCaps;
}

static void Send(u32 seq, u16 id, u16 len, const void *payload, u32 payloadSize)
{
    memset(gHostMailbox.command.payload, 0xAA, sizeof(gHostMailbox.command.payload));
    if (payload != NULL)
        memcpy(gHostMailbox.command.payload, payload, payloadSize);
    gHostMailbox.command.id = id;
    gHostMailbox.command.len = len;
    gHostMailbox.command.seq = seq;
    HostInterface_Update();
}

static void ExpectReply(u32 seq, u16 id, u16 status, u16 len)
{
    EXPECT_EQ(gHostMailbox.reply.seq, seq);
    EXPECT_EQ(gHostMailbox.reply.id, id);
    EXPECT_EQ(gHostMailbox.reply.status, status);
    EXPECT_EQ(gHostMailbox.reply.len, len);
    EXPECT_EQ(gHostMailbox.reply.reserved, 0);
}

static bool32 IsZero(const void *data, u32 size)
{
    const u8 *bytes = data;
    for (u32 i = 0; i < size; i++)
        if (bytes[i])
            return FALSE;
    return TRUE;
}

// Atlas with Primarina leading and Lopunny Adamant: E01's team_custom_saved.bin.
static void CustomTeam(struct RentalTeam *team)
{
    static const u8 name[] = {CHAR_C, CHAR_u, CHAR_s, CHAR_t, CHAR_o, CHAR_m, EOS};
    struct Rental lead;
    memset(team, 0, sizeof(*team));
    PlazaPreset(team, 0);
    lead = team->mons[0];
    team->mons[0] = team->mons[1];
    team->mons[1] = lead;
    team->mons[1].nature = NATURE_ADAMANT;
    memset(team->name, 0, sizeof(team->name));
    memcpy(team->name, name, sizeof(name));
}

TEST("Host interface layout matches the agreed v1 regions and descriptor")
{
    static const char names[][12] = {"header", "host", "command", "reply", "session", "appearance", "pacing", "control"};
    static const u16 offsets[] = {0, 24, 32, 288, 448, 576, 640, 704};
    static const u16 sizes[] = {24, 8, 256, 160, 128, 64, 64, 64};
    static const u8 writers[] = {0, 1, 1, 0, 0, 0, 0, 1};
    static const u8 magic[16] = "EXPHOSTIF-v1";
    static const u8 layout[32] = {HOST_LAYOUT_SHA256};
    u32 end = 0;

    EXPECT_EQ(memcmp(gHostDescriptor.magic, magic, sizeof(magic)), 0);
    EXPECT_EQ(gHostDescriptor.size, 72);
    EXPECT_EQ(gHostDescriptor.major, 1);
    EXPECT_EQ(gHostDescriptor.minor, 0);
    EXPECT_EQ(gHostDescriptor.regionCount, 8);
    EXPECT_EQ(gHostDescriptor.caps, 223);
    EXPECT_EQ((u32)gHostDescriptor.mailbox, (u32)&gHostMailbox);
    EXPECT_EQ((u32)&gHostMailbox % 32, 0);
    EXPECT_EQ(gHostDescriptor.mailboxSize, 768);
    EXPECT_EQ(sizeof(gHostMailbox), 768);
    EXPECT_EQ((u32)gHostDescriptor.regions, (u32)gHostRegions);
    EXPECT_EQ(memcmp(gHostDescriptor.layoutSha256, layout, sizeof(layout)), 0);
    EXPECT_EQ(gHostDescriptor.layoutSha256[0], 0x5a);
    EXPECT_EQ(gHostDescriptor.layoutSha256[31], 0xec);
    for (u32 i = 0; i < ARRAY_COUNT(offsets); i++)
    {
        EXPECT_EQ(memcmp(gHostRegions[i].name, names[i], sizeof(names[i])), 0);
        EXPECT_EQ(gHostRegions[i].offset, offsets[i]);
        EXPECT_EQ(gHostRegions[i].size, sizes[i]);
        EXPECT_EQ(gHostRegions[i].writer, writers[i]);
        EXPECT(IsZero(gHostRegions[i].pad, sizeof(gHostRegions[i].pad)));
        EXPECT_EQ(gHostRegions[i].offset, end);
        EXPECT_EQ(gHostRegions[i].offset % 4, 0);
        end = gHostRegions[i].offset + gHostRegions[i].size;
    }
    EXPECT_EQ(end, 768);
}

TEST("Host interface header and an absent host leave every other byte unchanged")
{
    static const u8 header[24] = {
        0x45, 0x58, 0x48, 0x31, 0x01, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00,
        0xdf, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    static EWRAM_DATA struct HostMailbox before = {0};
    ResetHost(0);
    EXPECT_EQ(memcmp(&gHostMailbox.header, header, sizeof(header)), 0);
    EXPECT(IsZero((u8 *)&gHostMailbox + sizeof(header), sizeof(gHostMailbox) - sizeof(header)));
    memcpy(&before, &gHostMailbox, sizeof(before));
    for (u32 i = 0; i < 10; i++)
        HostInterface_Update();
    EXPECT_EQ(memcmp(&before, &gHostMailbox, sizeof(before)), 0);

    // Init leaves host-written regions alone.
    gHostMailbox.host.caps = 75;
    gHostMailbox.host.heartbeat = 7;
    gHostMailbox.control.reserved[0] = 9;
    HostInterface_Init();
    EXPECT_EQ(gHostMailbox.host.caps, 75);
    EXPECT_EQ(gHostMailbox.host.heartbeat, 7);
    EXPECT_EQ(gHostMailbox.control.reserved[0], 9);
}

TEST("Host interface answers ping once per sequence number")
{
    static const u8 request[8] = {0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};
    static const u8 reply[16] = {0x01, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00};
    static EWRAM_DATA struct HostReply before = {0};
    ResetHost(75);
    memcpy(&gHostMailbox.command, request, sizeof(request));
    HostInterface_Update();
    EXPECT_EQ(memcmp(&gHostMailbox.reply, reply, sizeof(reply)), 0);
    EXPECT(IsZero(gHostMailbox.reply.payload + 4, sizeof(gHostMailbox.reply.payload) - 4));

    // The same seq is never processed twice, whatever the host changes around it.
    memcpy(&before, &gHostMailbox.reply, sizeof(before));
    gHostMailbox.command.id = 0x7FFF;
    gHostMailbox.command.len = 300;
    HostInterface_Update();
    HostInterface_Update();
    EXPECT_EQ(memcmp(&before, &gHostMailbox.reply, sizeof(before)), 0);

    // Seq 0 means no command.
    Send(0, HOST_CMD_PING, 0, NULL, 0);
    EXPECT_EQ(memcmp(&before, &gHostMailbox.reply, sizeof(before)), 0);
    Send(2, HOST_CMD_PING, 0, NULL, 0);
    ExpectReply(2, HOST_CMD_PING, HOST_OK, 4);
}

TEST("Host interface rejects unknown ids, bad lengths and missing capabilities before reading payload")
{
    struct RentalTeam team;
    struct RentalTeam staged;
    CustomTeam(&team);

    ResetHost(75);
    Send(2, HOST_CMD_STAGE_TEAM, 249, &team, sizeof(team));
    ExpectReply(2, HOST_CMD_STAGE_TEAM, HOST_BAD_LENGTH, 0);
    Send(3, 0x7FFF, 0, NULL, 0);
    ExpectReply(3, 0x7FFF, HOST_BAD_ID, 0);
    Send(3, HOST_CMD_PING, 0, NULL, 0);
    ExpectReply(3, 0x7FFF, HOST_BAD_ID, 0);
    Send(4, HOST_CMD_STAGE_TEAM, sizeof(team) - 1, &team, sizeof(team));
    ExpectReply(4, HOST_CMD_STAGE_TEAM, HOST_BAD_LENGTH, 0);
    Send(5, HOST_CMD_PING, 1, NULL, 0);
    ExpectReply(5, HOST_CMD_PING, HOST_BAD_LENGTH, 0);
    EXPECT(IsZero(gHostMailbox.reply.payload, sizeof(gHostMailbox.reply.payload)));
    EXPECT(!HostInterface_GetStagedTeam(&staged));

    // Commands need the host to opt in, and staging also needs the roster bit.
    ResetHost(HOST_CAP_SESSION);
    Send(1, HOST_CMD_PING, 0, NULL, 0);
    ExpectReply(1, HOST_CMD_PING, HOST_BAD_STATE, 0);
    ResetHost(HOST_CAP_COMMANDS);
    Send(1, HOST_CMD_STAGE_TEAM, sizeof(team), &team, sizeof(team));
    ExpectReply(1, HOST_CMD_STAGE_TEAM, HOST_BAD_STATE, 0);
    EXPECT(!HostInterface_GetStagedTeam(&staged));
    // The engine ignores capability bits it does not offer.
    ResetHost(0xFFFFFFFF);
    Send(1, HOST_CMD_PING, 0, NULL, 0);
    ExpectReply(1, HOST_CMD_PING, HOST_OK, 4);
}

TEST("Host interface stages only complete valid rental teams")
{
    struct RentalTeam team, bad, staged;
    CustomTeam(&team);
    for (u32 i = 0; i < PARTY_SIZE; i++)
        EXPECT(PlazaValid(&team.mons[i]));

    ResetHost(75);
    Send(4, HOST_CMD_STAGE_TEAM, sizeof(team), &team, sizeof(team));
    ExpectReply(4, HOST_CMD_STAGE_TEAM, HOST_OK, 0);
    EXPECT(HostInterface_GetStagedTeam(&staged));
    EXPECT_EQ(memcmp(&staged, &team, sizeof(team)), 0);
    EXPECT_EQ(gHostMailbox.session.staged, TRUE);

    bad = team;
    bad.mons[0].reserved = 1;
    Send(5, HOST_CMD_STAGE_TEAM, sizeof(bad), &bad, sizeof(bad));
    ExpectReply(5, HOST_CMD_STAGE_TEAM, HOST_INVALID, 0);
    bad = team;
    bad.mons[3].moves[1] = bad.mons[3].moves[0];
    Send(6, HOST_CMD_STAGE_TEAM, sizeof(bad), &bad, sizeof(bad));
    ExpectReply(6, HOST_CMD_STAGE_TEAM, HOST_INVALID, 0);
    bad = team;
    bad.mons[5].ev[0] = 252;
    bad.mons[5].ev[1] = 252;
    Send(7, HOST_CMD_STAGE_TEAM, sizeof(bad), &bad, sizeof(bad));
    ExpectReply(7, HOST_CMD_STAGE_TEAM, HOST_INVALID, 0);
    bad = team;
    memset(bad.name, CHAR_C, sizeof(bad.name));
    Send(8, HOST_CMD_STAGE_TEAM, sizeof(bad), &bad, sizeof(bad));
    ExpectReply(8, HOST_CMD_STAGE_TEAM, HOST_INVALID, 0);

    // A rejected team never replaces the staged one.
    EXPECT(HostInterface_GetStagedTeam(&staged));
    EXPECT_EQ(memcmp(&staged, &team, sizeof(team)), 0);
}

TEST("Host interface snapshots are opt in, stable and separate from pacing")
{
    struct WarpData location = gSaveBlock1Ptr->location;
    struct Coords16 pos = gSaveBlock1Ptr->pos;
    struct PlazaSave plaza = gSaveBlock3Ptr->plaza;
    u8 checkIn = gPokemonStoragePtr->checkIn.count;
    u8 partyCount = gPartiesCount[B_TRAINER_PLAYER];
    u8 inBattle = gMain.inBattle;
    u8 expected[16] = {0x02, 0x00, 0x00, 0x00, 0, 0, 15, 0, 19, 0, 1, 0, 3, 6, 0, 0};

    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = 15;
    gSaveBlock1Ptr->pos.y = 19;
    gSaveBlock3Ptr->plaza.active = TRUE;
    gSaveBlock3Ptr->plaza.dirty = FALSE;
    gPokemonStoragePtr->checkIn.count = 3;
    gPartiesCount[B_TRAINER_PLAYER] = PARTY_SIZE;
    gMain.inBattle = FALSE;
    expected[4] = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    expected[5] = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);

    ResetHost(HOST_CAP_SESSION);
    HostInterface_Update();
    EXPECT_EQ(memcmp(&gHostMailbox.session, expected, sizeof(expected)), 0);
    EXPECT(IsZero(gHostMailbox.session.reserved, sizeof(gHostMailbox.session.reserved)));
    EXPECT(IsZero(&gHostMailbox.appearance, sizeof(gHostMailbox.appearance)));
    HostInterface_Update();
    EXPECT_EQ(gHostMailbox.session.seq, 4);

    ResetHost(HOST_CAP_APPEARANCE);
    HostInterface_Update();
    EXPECT_EQ(gHostMailbox.appearance.seq, 2);
    EXPECT_EQ(gHostMailbox.appearance.trainerLook, gSaveBlock3Ptr->trainerLook);
    EXPECT_EQ(gHostMailbox.appearance.graphicsId, GetTrainerLookGraphics());
    EXPECT_EQ(gHostMailbox.appearance.lookIndex, PlazaLook());
    EXPECT_EQ(gHostMailbox.appearance.frontPic, GetTrainerLookPic(TRUE));
    EXPECT_EQ(gHostMailbox.appearance.appearanceGender, GetPlayerAppearance());
    EXPECT_EQ(gHostMailbox.appearance.storyGender, gSaveBlock2Ptr->playerGender);
    EXPECT(IsZero(gHostMailbox.appearance.reserved, sizeof(gHostMailbox.appearance.reserved)));
    EXPECT(IsZero(&gHostMailbox.session, sizeof(gHostMailbox.session)));

    // The original male look, as a fresh save shows it.
    {
        u16 trainerLook = gSaveBlock3Ptr->trainerLook;
        u8 alternate = gSaveBlock3Ptr->alternateTrainerLook;
        u8 gender = gSaveBlock2Ptr->playerGender;
        const u8 look[14] = {0x02, 0, 0, 0, 0, 0, OBJ_EVENT_GFX_BRENDAN_NORMAL & 0xFF, OBJ_EVENT_GFX_BRENDAN_NORMAL >> 8,
                             0, 0, TRAINER_PIC_BRENDAN & 0xFF, TRAINER_PIC_BRENDAN >> 8, MALE, MALE};
        gSaveBlock3Ptr->trainerLook = 0;
        gSaveBlock3Ptr->alternateTrainerLook = FALSE;
        gSaveBlock2Ptr->playerGender = MALE;
        ResetHost(HOST_CAP_APPEARANCE);
        HostInterface_Update();
        EXPECT_EQ(memcmp(&gHostMailbox.appearance, look, sizeof(look)), 0);
        gSaveBlock3Ptr->trainerLook = trainerLook;
        gSaveBlock3Ptr->alternateTrainerLook = alternate;
        gSaveBlock2Ptr->playerGender = gender;
    }

    // HostInterface_Update writes no pacing (the main loop does, after each VBlank) and no host region.
    ResetHost(0xFFFFFFFF);
    for (u32 i = 0; i < 4; i++)
        HostInterface_Update();
    EXPECT_EQ(gHostMailbox.session.seq, 8);
    EXPECT_EQ(gHostMailbox.appearance.seq, 8);
    EXPECT(IsZero(&gHostMailbox.pacing, sizeof(gHostMailbox.pacing)));
    EXPECT(IsZero(&gHostMailbox.control, sizeof(gHostMailbox.control)));
    EXPECT(IsZero(&gHostMailbox.command, sizeof(gHostMailbox.command)));
    EXPECT_EQ(gHostMailbox.host.caps, 0xFFFFFFFF);
    EXPECT_EQ(gHostMailbox.reply.seq, 0);

    gSaveBlock1Ptr->location = location;
    gSaveBlock1Ptr->pos = pos;
    gSaveBlock3Ptr->plaza = plaza;
    gPokemonStoragePtr->checkIn.count = checkIn;
    gPartiesCount[B_TRAINER_PLAYER] = partyCount;
    gMain.inBattle = inBattle;
}
