#include "global.h"
#include "dma3.h"
#include "gpu_regs.h"
#include "host_interface.h"
#include "link.h"
#include "main.h"
#include "option_menu.h"
#include "palette.h"
#include "plaza_exhibition.h"
#include "save.h"
#include "sprite.h"
#include "task.h"
#include "test/test.h"
#include "test_runner.h"
#include "constants/rgb.h"

// E06 pacing (Sync 05 agreement 5fc5f36d). Synthetic passes run with interrupts
// off, so the counters move only as a main loop pass moves them: the updates the
// last pass end applied, one VBlank, then the pass end itself.

#define PACING_OFFSET 640
#define CONTROL_OFFSET 704

static EWRAM_DATA u32 sSpeed = 0;
static EWRAM_DATA struct HostMailbox sBefore = {0};
static EWRAM_DATA char sHex[2][2 * 24 + 1] = {0};

static bool32 IsZero(const volatile void *data, u32 size)
{
    const volatile u8 *b = data;
    for (u32 i = 0; i < size; i++)
        if (b[i] != 0)
            return FALSE;
    return TRUE;
}

static void Hex(char *out, const volatile void *data, u32 n)
{
    static const char digits[] = "0123456789abcdef";
    const volatile u8 *b = data;
    for (u32 i = 0; i < n; i++)
    {
        out[2 * i] = digits[b[i] >> 4];
        out[2 * i + 1] = digits[b[i] & 15];
    }
    out[2 * n] = '\0';
}

// A reset clears EWRAM, the host's regions included.
static void ResetHost(u32 caps)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gHostMailbox.host.caps = caps;
    sSpeed = 1;
}

static void Control(u32 seq, u32 speed)
{
    memset(&gHostMailbox.control, 0, sizeof(gHostMailbox.control));
    gHostMailbox.control.speed = speed;
    gHostMailbox.control.seq = seq;
}

// One synthetic pass. It writes nothing outside the pacing region.
static void Pass(void)
{
    memcpy(&sBefore, &gHostMailbox, sizeof(sBefore));
    gHostCounters.updates += sSpeed;
    gHostCounters.vblanks++;
    sSpeed = HostInterface_EndPass();
    EXPECT_EQ(memcmp(&sBefore, &gHostMailbox, PACING_OFFSET), 0);
    EXPECT_EQ(memcmp((u8 *)&sBefore + CONTROL_OFFSET, (u8 *)&gHostMailbox + CONTROL_OFFSET, 64), 0);
    EXPECT_EQ(sSpeed, gHostMailbox.pacing.seq ? gHostMailbox.pacing.applied : 1);
    EXPECT_EQ(gHostMailbox.pacing.seq % 2, 0);
}

static void Trace(const char *name)
{
    Hex(sHex[0], &gHostMailbox.control, 8);
    Hex(sHex[1], &gHostMailbox.pacing, 24);
    Test_MgbaPrintf("e06 %s control=%s pacing=%s", name, sHex[0], sHex[1]);
    EXPECT(IsZero(gHostMailbox.pacing.reserved, sizeof(gHostMailbox.pacing.reserved)));
}

static void Example(const char *name, const u8 *control, const u8 *pacing)
{
    Trace(name);
    EXPECT_EQ(memcmp(&gHostMailbox.control, control, 8), 0);
    EXPECT_EQ(memcmp(&gHostMailbox.pacing, pacing, 24), 0);
}

static void ExpectPace(u32 ack, u32 requested, u32 applied, u32 reason)
{
    EXPECT_EQ(gHostMailbox.pacing.ack, ack);
    EXPECT_EQ(gHostMailbox.pacing.requested, requested);
    EXPECT_EQ(gHostMailbox.pacing.applied, applied);
    EXPECT_EQ(gHostMailbox.pacing.reason, reason);
    EXPECT_EQ(gHostMailbox.pacing.pad, 0);
}

static void SetMatch(u32 state, u32 mode, u32 outcome)
{
    gPlazaExhibition.state = state;
    gPlazaExhibition.mode = mode;
    gPlazaExhibition.battle.outcome = outcome;
}

static const u8 sP1c[8] = {0, 0, 0, 0, 0, 0, 0, 0};
static const u8 sP1p[24] = {0x02, 0, 0, 0, 0, 0, 0, 0, 0x00, 0x01, 0x01, 0x00, 0x2c, 0x01, 0, 0, 0x2c, 0x01, 0, 0, 0x2c, 0x01, 0, 0};
static const u8 sP2c[8] = {0x01, 0, 0, 0, 0x04, 0, 0, 0};
static const u8 sP2p[24] = {0x04, 0, 0, 0, 0x01, 0, 0, 0, 0x04, 0x04, 0x00, 0x00, 0x2d, 0x01, 0, 0, 0x2d, 0x01, 0, 0, 0x2d, 0x01, 0, 0};
static const u8 sP3p[24] = {0x18, 0, 0, 0, 0x01, 0, 0, 0, 0x04, 0x04, 0x00, 0x00, 0x37, 0x01, 0, 0, 0x37, 0x01, 0, 0, 0x55, 0x01, 0, 0};
static const u8 sP4c[8] = {0x02, 0, 0, 0, 0x03, 0, 0, 0};
static const u8 sP4p[24] = {0x1a, 0, 0, 0, 0x02, 0, 0, 0, 0x03, 0x01, 0x02, 0x00, 0x38, 0x01, 0, 0, 0x38, 0x01, 0, 0, 0x59, 0x01, 0, 0};
static const u8 sP5c[8] = {0x03, 0, 0, 0, 0x02, 0x01, 0, 0};
static const u8 sP5p[24] = {0x1c, 0, 0, 0, 0x03, 0, 0, 0, 0x02, 0x01, 0x03, 0x00, 0x39, 0x01, 0, 0, 0x39, 0x01, 0, 0, 0x5a, 0x01, 0, 0};

TEST("Host pacing reproduces the agreed examples P1 to P9")
{
    u16 ime = REG_IME;
    u32 seq, updates;

    REG_IME = 0;
    ResetHost(HOST_CAPS);
    EXPECT_EQ(gHostDescriptor.caps, 223);
    gHostCounters.passes = gHostCounters.vblanks = gHostCounters.updates = 299;
    Pass();
    Example("P1", sP1c, sP1p);
    Control(1, 4);
    Pass();
    Example("P2", sP2c, sP2p); // the pass acknowledging 4x ran at 1x
    for (u32 i = 0; i < 10; i++)
        Pass();
    Example("P3", sP2c, sP3p);
    Control(2, 3);
    Pass();
    Example("P4", sP4c, sP4p);
    Control(3, 2);
    gHostMailbox.control.reserved[0] = 1;
    Pass();
    Example("P5", sP5c, sP5p);

    // P6: 8x with seq 4; a duel holds 1x from START through the outcome.
    Control(4, 8);
    Pass();
    ExpectPace(4, 8, 8, HOST_PACE_OK);
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_DUEL, PLAZA_OUTCOME_NONE);
    updates = gHostCounters.updates;
    Pass();
    EXPECT_EQ(gHostCounters.updates - updates, 8);
    ExpectPace(4, 8, 1, HOST_PACE_SHARED_BATTLE);
    Trace("P6 duel");
    Pass();
    ExpectPace(4, 8, 1, HOST_PACE_SHARED_BATTLE);
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_COOP, PLAZA_OUTCOME_NONE);
    Pass();
    ExpectPace(4, 8, 1, HOST_PACE_SHARED_BATTLE);
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_PLAZA, PLAZA_OUTCOME_NONE);
    Pass();
    ExpectPace(4, 8, 8, HOST_PACE_OK); // mode 3 has no shared battle limit
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_DUEL, PLAZA_OUTCOME_SIDE0);
    Pass();
    ExpectPace(4, 8, 8, HOST_PACE_OK);
    Trace("P6 outcome");
    SetMatch(PLAZA_EXHIBITION_NONE, PLAZA_MODE_NONE, PLAZA_OUTCOME_NONE);

    // P7: a new speed byte under the same seq changes nothing.
    seq = gHostMailbox.pacing.seq;
    updates = gHostCounters.updates;
    gHostMailbox.control.speed = 2;
    Pass();
    ExpectPace(4, 8, 8, HOST_PACE_OK);
    EXPECT_EQ(gHostMailbox.pacing.seq, seq + 2);
    EXPECT_EQ(gHostCounters.updates - updates, 8);
    Trace("P7");

    // P8: the counters wrap modulo 2^32.
    gHostCounters.passes = 0xFFFFFFFF;
    gHostCounters.vblanks = 0xFFFFFFFF;
    gHostCounters.updates = 0xFFFFFFFC;
    Pass();
    EXPECT_EQ(gHostMailbox.pacing.passes, 0);
    EXPECT_EQ(gHostMailbox.pacing.vblanks, 0);
    EXPECT_EQ(gHostMailbox.pacing.updates, 4);
    EXPECT_EQ(gHostMailbox.pacing.passes - 0xFFFFFFFF, 1);
    Trace("P8");

    // P9: a reset clears both regions, the counters and the request.
    ResetHost(0);
    EXPECT(IsZero(&gHostMailbox.pacing, sizeof(gHostMailbox.pacing)));
    EXPECT_EQ(gHostCounters.passes | gHostCounters.vblanks | gHostCounters.updates, 0);
    Pass();
    EXPECT(IsZero(&gHostMailbox.pacing, sizeof(gHostMailbox.pacing)));
    gHostMailbox.host.caps = HOST_CAPS;
    Pass();
    ExpectPace(0, 0, 1, HOST_PACE_NO_REQUEST);
    EXPECT_EQ(gHostMailbox.pacing.seq, 2);
    EXPECT_EQ(gHostMailbox.pacing.passes, 2);
    Trace("P9 re-enabled");
    Control(1, 2);
    Pass();
    ExpectPace(1, 2, 2, HOST_PACE_OK);
    Trace("P9 fresh");

    ResetHost(0);
    REG_IME = ime;
}

TEST("Host pacing accepts only 1, 2, 4 and 8, applies limits by priority and discards a disabled request")
{
    u16 ime = REG_IME;
    u8 taskId;

    REG_IME = 0;
    ResetHost(HOST_CAPS);
    for (u32 v = 0; v < 256; v++)
    {
        bool32 valid = v == 1 || v == 2 || v == 4 || v == 8;
        Control(v + 1, v);
        Pass();
        ExpectPace(v + 1, v, valid ? v : 1, valid ? HOST_PACE_OK : HOST_PACE_INVALID);
    }
    for (u32 i = 5; i < 64; i++)
    {
        Control(300 + i, 4);
        ((u8 *)&gHostMailbox.control)[i] = 0x80;
        Pass();
        ExpectPace(300 + i, 4, 1, HOST_PACE_PADDING);
    }
    // Zero and repeated seqs keep the request.
    Control(400, 4);
    Pass();
    Control(0, 8);
    Pass();
    ExpectPace(400, 4, 4, HOST_PACE_OK);
    Control(400, 8);
    Pass();
    ExpectPace(400, 4, 4, HOST_PACE_OK);

    // Limits in priority order: save 5, link 6, shared battle 4.
    Control(401, 8);
    Pass();
    taskId = CreateTask(Task_LinkFullSave, 0);
    gReceivedRemoteLinkPlayers = TRUE;
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_DUEL, PLAZA_OUTCOME_NONE);
    Pass();
    ExpectPace(401, 8, 1, HOST_PACE_SAVE);
    DestroyTask(taskId);
    Pass();
    ExpectPace(401, 8, 1, HOST_PACE_LINK);
    gReceivedRemoteLinkPlayers = FALSE;
    gWirelessCommType = 1;
    Pass();
    ExpectPace(401, 8, 1, HOST_PACE_LINK);
    gWirelessCommType = 0;
    Pass();
    ExpectPace(401, 8, 1, HOST_PACE_SHARED_BATTLE);
    SetMatch(PLAZA_EXHIBITION_NONE, PLAZA_MODE_NONE, PLAZA_OUTCOME_NONE);
    Pass();
    ExpectPace(401, 8, 8, HOST_PACE_OK); // resumed without a new control write
    // They apply only when they reduce speed.
    Control(402, 1);
    taskId = CreateTask(Task_LinkFullSave, 0);
    gReceivedRemoteLinkPlayers = TRUE;
    SetMatch(PLAZA_EXHIBITION_ACTIVE, PLAZA_MODE_COOP, PLAZA_OUTCOME_NONE);
    Pass();
    ExpectPace(402, 1, 1, HOST_PACE_OK);
    DestroyTask(taskId);
    gReceivedRemoteLinkPlayers = FALSE;
    SetMatch(PLAZA_EXHIBITION_NONE, PLAZA_MODE_NONE, PLAZA_OUTCOME_NONE);

    // Without bit 2 on the host: 1x, the region cleared, the request discarded.
    Control(403, 8);
    Pass();
    ExpectPace(403, 8, 8, HOST_PACE_OK);
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_PACING;
    Pass();
    EXPECT_EQ(sSpeed, 1);
    EXPECT(IsZero(&gHostMailbox.pacing, sizeof(gHostMailbox.pacing)));
    Pass();
    EXPECT(IsZero(&gHostMailbox.pacing, sizeof(gHostMailbox.pacing)));
    // Re-enabled, the last seq read stays read: only a fresh seq is a request.
    gHostMailbox.host.caps = HOST_CAPS;
    Pass();
    ExpectPace(403, 0, 1, HOST_PACE_NO_REQUEST);
    EXPECT_EQ(gHostMailbox.pacing.seq, 2);
    Trace("re-enabled, stale seq");
    Control(404, 2);
    Pass();
    ExpectPace(404, 2, 2, HOST_PACE_OK);

    ResetHost(0);
    REG_IME = ime;
}

// Scenarios on the real main loop. The frame hook runs once per pass, before
// WaitForVBlank: it samples the counters and sets the keys for the next pass.

enum
{
    PACE_STEADY,    // a still screen; L pressed twice under L=A
    PACE_SWITCH,    // callback2 changes every third update
    PACE_NO_VBLANK, // no VBlank callback
    PACE_DMA,       // 4 KiB queued for the VBlank each update
    PACE_SPRITES,   // 20 sprites change frame image every update
    PACE_FADE,      // a normal then a hardware palette fade
    PACE_MENU,      // the Options menu: open, RIGHT once, B to exit
};

static const char *const sKindNames[] = {"steady", "switch", "novblank", "dma", "sprites", "fade", "menu"};

struct PaceScenario
{
    u8 kind, speed;
};

#define WINDOW_START 8
#define WINDOW_END 40
#define DMA_SIZE 0x1000
#define NUM_PACE_SPRITES 20

struct PaceRun
{
    const struct PaceScenario *s;
    u32 pass, progress, lastProgress, lastUpdates;
    u32 minPerPass, maxPerPass;
    u32 u0, v0, p0, u1, v1, p1;
    u32 lNew, aNew, lHeld, updates;
    u32 dmaFailed;
    u32 fadeStartV, fadeStartU, fadeV[2], fadeU[2];
    u8 fadeStage, buttonMode, textSpeed, done;
    u8 spriteIds[NUM_PACE_SPRITES];
};

static EWRAM_DATA struct PaceRun sRun = {0};
static EWRAM_DATA ALIGNED(4) u8 sDmaSource[DMA_SIZE] = {0};

static const u8 sFrame0[128] = {[0 ... 127] = 0x11};
static const u8 sFrame1[128] = {[0 ... 127] = 0x22};
static const struct SpriteFrameImage sFrames[] = {{sFrame0, sizeof(sFrame0)}, {sFrame1, sizeof(sFrame1)}};
static const union AnimCmd sAnimFlip[] = {ANIMCMD_FRAME(0, 1), ANIMCMD_FRAME(1, 1), ANIMCMD_JUMP(0)};
static const union AnimCmd *const sAnims[] = {sAnimFlip};
static const struct OamData sOam16 = {.shape = SPRITE_SHAPE(16x16), .size = SPRITE_SIZE(16x16)};
static const struct SpriteTemplate sFlipTemplate =
{
    .tileTag = TAG_NONE,
    .paletteTag = TAG_NONE,
    .oam = &sOam16,
    .anims = sAnims,
    .images = sFrames,
    .affineAnims = gDummySpriteAffineAnimTable,
    .callback = SpriteCallbackDummy,
};

static void VBlankCB_Pace(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void PaceUpdate(void)
{
    sRun.updates++;
    if (JOY_NEW(L_BUTTON))
        sRun.lNew++;
    if (JOY_NEW(A_BUTTON))
        sRun.aNew++;
    if (JOY_HELD(L_BUTTON))
        sRun.lHeld++;
    if (sRun.s->kind == PACE_DMA && RequestDma3Copy(sDmaSource, (void *)(BG_VRAM + 0x8000), DMA_SIZE, 1) == -1)
        sRun.dmaFailed++;
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

static void CB2_PaceB(void);

static void CB2_PaceA(void)
{
    PaceUpdate();
    if (sRun.s->kind == PACE_SWITCH && sRun.updates % 3 == 0)
        SetMainCallback2(gMain.callback2 == CB2_PaceA ? CB2_PaceB : CB2_PaceA);
}

static void CB2_PaceB(void)
{
    CB2_PaceA();
}

static void Measure(void)
{
    u32 du = sRun.u1 - sRun.u0, dv = sRun.v1 - sRun.v0, dp = sRun.p1 - sRun.p0;
    Test_MgbaPrintf("e06 MEASURE %s speed=%d passes=%d vblanks=%d updates=%d x100=%d perPass=%d..%d",
                    sKindNames[sRun.s->kind], sRun.s->speed, dp, dv, du, dv ? 100 * du / dv : 0,
                    sRun.minPerPass, sRun.maxPerPass);
}

static void CB2_PaceEnd(void)
{
    const struct PaceScenario *s = sRun.s;
    u32 n = s->speed;

    gTestRunnerFrameHook = NULL;
    gTestRunnerKeys = 0;
    Measure();
    switch (s->kind)
    {
    case PACE_STEADY:
        EXPECT_EQ(sRun.minPerPass, n);
        EXPECT_EQ(sRun.maxPerPass, n);
        EXPECT_EQ(sRun.u1 - sRun.u0, n * (WINDOW_END - WINDOW_START));
        EXPECT_EQ(sRun.v1 - sRun.v0, WINDOW_END - WINDOW_START);
        // L stays a game button: one press per press at any speed, held for every update.
        EXPECT_EQ(sRun.lNew, 2);
        EXPECT_EQ(sRun.aNew, 2);
        EXPECT_EQ(sRun.lHeld, 4 * n);
        ExpectPace(1, n, n, HOST_PACE_OK);
        Test_MgbaPrintf("e06 L speed=%d new=%d newA=%d heldUpdates=%d", n, sRun.lNew, sRun.aNew, sRun.lHeld);
        break;
    case PACE_SWITCH:
        EXPECT_LE(sRun.maxPerPass, 3);
        break;
    case PACE_NO_VBLANK:
        EXPECT_EQ(sRun.maxPerPass, 1);
        break;
    case PACE_DMA:
        EXPECT_EQ(sRun.dmaFailed, 0);
        EXPECT_EQ(sRun.maxPerPass, min(n, 5));
        EXPECT_EQ(memcmp((void *)(BG_VRAM + 0x8000), sDmaSource, DMA_SIZE), 0);
        break;
    case PACE_SPRITES:
        EXPECT_EQ(sRun.minPerPass, n);
        EXPECT_LE(GetSpriteCopyRequestCount(), NUM_PACE_SPRITES);
        for (u32 i = 0; i < NUM_PACE_SPRITES; i++)
        {
            struct Sprite *sprite = &gSprites[sRun.spriteIds[i]];
            u32 frame = sprite->anims[sprite->animNum][sprite->animCmdIndex].frame.imageValue;
            EXPECT_EQ(memcmp((u8 *)OBJ_VRAM0 + TILE_SIZE_4BPP * sprite->oam.tileNum, sFrames[frame].data, 128), 0);
        }
        ResetSpriteData();
        break;
    case PACE_FADE:
        Test_MgbaPrintf("e06 FADE speed=%d normal vblanks=%d updates=%d hardware vblanks=%d updates=%d bldy=%d",
                        n, sRun.fadeV[0], sRun.fadeU[0], sRun.fadeV[1], sRun.fadeU[1], GetGpuReg(REG_OFFSET_BLDY));
        EXPECT_EQ(sRun.fadeStage, 4);
        break;
    case PACE_MENU:
        Test_MgbaPrintf("e06 MENU speed=%d textSpeed=%d->%d exit vblanks=%d updates=%d",
                        n, sRun.textSpeed, gSaveBlock2Ptr->optionsTextSpeed, sRun.fadeV[0], sRun.fadeU[0]);
        EXPECT_EQ((u32)gSaveBlock2Ptr->optionsTextSpeed, sRun.textSpeed + 1); // one RIGHT, one step
        gSaveBlock2Ptr->optionsTextSpeed = sRun.textSpeed;
        break;
    }
    gSaveBlock2Ptr->optionsButtonMode = sRun.buttonMode;
    SetVBlankCallback(NULL);
    ResetHost(0);
    SetMainCallback2(CB2_TestRunner);
}

static void CB2_PaceMenuDone(void)
{
    sRun.u1 = gHostCounters.updates;
    sRun.v1 = gHostCounters.vblanks;
    sRun.p1 = gHostCounters.passes;
    sRun.fadeV[0] = sRun.v1 - sRun.fadeStartV;
    sRun.fadeU[0] = sRun.u1 - sRun.fadeStartU;
    CB2_PaceEnd();
}

static void Keys(u16 keys)
{
    gTestRunnerKeys = TEST_RUNNER_KEYS_ON | keys;
}

static void FadeStage(void)
{
    switch (sRun.fadeStage)
    {
    case 0:
        if (sRun.pass < 5)
            return;
        CpuFill16(RGB_WHITE, gPlttBufferUnfaded, PLTT_SIZE);
        CpuFill16(RGB_WHITE, gPlttBufferFaded, PLTT_SIZE);
        EXPECT(BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK));
        break;
    case 2:
        BeginHardwarePaletteFade(BLDCNT_TGT1_ALL | BLDCNT_EFFECT_DARKEN, 0, 0, 16, FALSE);
        break;
    case 1:
    case 3:
        if (gPaletteFade.active)
            return;
        sRun.fadeV[sRun.fadeStage / 2] = gHostCounters.vblanks - sRun.fadeStartV;
        sRun.fadeU[sRun.fadeStage / 2] = gHostCounters.updates - sRun.fadeStartU;
        if (sRun.fadeStage == 1)
            for (u32 i = 0; i < PLTT_SIZE / 2; i++)
                EXPECT_EQ(gPlttBufferFaded[i], RGB_BLACK);
        break;
    default:
        return;
    }
    sRun.fadeStartV = gHostCounters.vblanks;
    sRun.fadeStartU = gHostCounters.updates;
    sRun.fadeStage++;
}

static void PaceHook(void)
{
    u32 perPass = gHostCounters.updates - sRun.lastUpdates;

    sRun.lastUpdates = gHostCounters.updates;
    sRun.progress++;
    sRun.pass++;
    if (sRun.pass > WINDOW_START && sRun.pass <= WINDOW_END)
    {
        sRun.minPerPass = min(sRun.minPerPass, perPass);
        sRun.maxPerPass = max(sRun.maxPerPass, perPass);
    }
    if (sRun.pass == WINDOW_START)
    {
        sRun.u0 = gHostCounters.updates;
        sRun.v0 = gHostCounters.vblanks;
        sRun.p0 = gHostCounters.passes;
    }
    if (sRun.pass == WINDOW_END)
    {
        sRun.u1 = gHostCounters.updates;
        sRun.v1 = gHostCounters.vblanks;
        sRun.p1 = gHostCounters.passes;
    }

    switch (sRun.s->kind)
    {
    case PACE_STEADY:
        // L held for passes 13-15 and 18, as set the pass before.
        Keys(sRun.pass >= 12 && sRun.pass <= 14 ? L_BUTTON : sRun.pass == 17 ? L_BUTTON : 0);
        break;
    case PACE_FADE:
        FadeStage();
        if (sRun.fadeStage < 4)
            return;
        break;
    case PACE_MENU:
        Keys(sRun.pass == 60 ? DPAD_RIGHT : sRun.pass == 70 ? B_BUTTON : 0);
        if (sRun.pass == 70)
        {
            sRun.fadeStartV = gHostCounters.vblanks;
            sRun.fadeStartU = gHostCounters.updates;
        }
        if (sRun.pass > 600)
            Test_ExitWithResult(TEST_RESULT_FAIL, SourceLine(0), ":Le06 the Options menu did not exit");
        return;
    }
    if (sRun.pass > WINDOW_END)
        SetMainCallback2(CB2_PaceEnd);
}

static void Pace_SetUp(void *data)
{
    (void)data;
}

static void Pace_Run(void *data)
{
    const struct PaceScenario *s = data;

    memset(&sRun, 0, sizeof(sRun));
    sRun.s = s;
    sRun.minPerPass = UINT_MAX;
    sRun.buttonMode = gSaveBlock2Ptr->optionsButtonMode;
    ResetHost(HOST_CAPS); // counters from zero
    Control(1, s->speed);
    Keys(0);
    gTestRunnerFrameHook = PaceHook;
    SetVBlankCallback(s->kind == PACE_NO_VBLANK ? NULL : VBlankCB_Pace);
    switch (s->kind)
    {
    case PACE_STEADY:
        gSaveBlock2Ptr->optionsButtonMode = OPTIONS_BUTTON_MODE_L_EQUALS_A;
        break;
    case PACE_DMA:
        for (u32 i = 0; i < DMA_SIZE; i++)
            sDmaSource[i] = i * 7;
        break;
    case PACE_FADE:
        // An earlier test can leave a fade running, which BeginNormalPaletteFade would refuse.
        ResetPaletteFade();
        break;
    case PACE_SPRITES:
        ResetSpriteData();
        for (u32 i = 0; i < NUM_PACE_SPRITES; i++)
            sRun.spriteIds[i] = CreateSprite(&sFlipTemplate, 16 * (i % 10), 16 * (i / 10), 0);
        break;
    case PACE_MENU:
        sRun.textSpeed = gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_SLOW;
        gMain.savedCallback = CB2_PaceMenuDone;
        SetMainCallback2(CB2_InitOptionMenu);
        return;
    }
    SetMainCallback2(CB2_PaceA);
}

static void Pace_TearDown(void *data)
{
    (void)data;
    gTestRunnerFrameHook = NULL;
    gTestRunnerKeys = 0;
    SetVBlankCallback(NULL);
    ResetHost(0);
}

static bool32 Pace_CheckProgress(void *data)
{
    bool32 progress = sRun.progress != sRun.lastProgress;
    (void)data;
    sRun.lastProgress = sRun.progress;
    return progress;
}

static const struct TestRunner sPaceRunner =
{
    .setUp = Pace_SetUp,
    .run = Pace_Run,
    .tearDown = Pace_TearDown,
    .checkProgress = Pace_CheckProgress,
};

#define PACE_TEST(_name, _kind, _speed) \
    static const struct PaceScenario CAT(sPace, __LINE__) = {.kind = _kind, .speed = _speed}; \
    __attribute__((section(".tests"), used)) static const struct Test CAT(sTest, __LINE__) = \
    { \
        .name = _name, \
        .filename = __FILE__, \
        .runner = &sPaceRunner, \
        .sourceLine = __LINE__, \
        .data = (void *)&CAT(sPace, __LINE__), \
    }

PACE_TEST("Host pacing 1x: one update per VBlank, L presses once under L=A", PACE_STEADY, 1);
PACE_TEST("Host pacing 2x: two updates per VBlank, L presses once under L=A", PACE_STEADY, 2);
PACE_TEST("Host pacing 4x: four updates per VBlank, L presses once under L=A", PACE_STEADY, 4);
PACE_TEST("Host pacing 8x: eight updates per VBlank, L presses once under L=A", PACE_STEADY, 8);
PACE_TEST("Host pacing 8x: a callback change waits for the VBlank", PACE_SWITCH, 8);
PACE_TEST("Host pacing 8x: no VBlank callback keeps 1x", PACE_NO_VBLANK, 8);
PACE_TEST("Host pacing 2x: queued DMA within the VBlank budget", PACE_DMA, 2);
PACE_TEST("Host pacing 8x: queued DMA waits for the VBlank past 16 KiB", PACE_DMA, 8);
PACE_TEST("Host pacing 8x: sprite frame copies coalesce and land", PACE_SPRITES, 8);
PACE_TEST("Host pacing 1x: normal and hardware fades", PACE_FADE, 1);
PACE_TEST("Host pacing 2x: normal and hardware fades", PACE_FADE, 2);
PACE_TEST("Host pacing 4x: normal and hardware fades", PACE_FADE, 4);
PACE_TEST("Host pacing 8x: normal and hardware fades", PACE_FADE, 8);
PACE_TEST("Host pacing 1x: Options menu, one RIGHT, B to exit", PACE_MENU, 1);
PACE_TEST("Host pacing 2x: Options menu, one RIGHT, B to exit", PACE_MENU, 2);
PACE_TEST("Host pacing 4x: Options menu, one RIGHT, B to exit", PACE_MENU, 4);
PACE_TEST("Host pacing 8x: Options menu, one RIGHT, B to exit", PACE_MENU, 8);
