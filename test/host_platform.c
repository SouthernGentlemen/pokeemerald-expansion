#include "global.h"
#include "bg.h"
#include "event_data.h"
#include "gpu_regs.h"
#include "host_interface.h"
#include "host_platform.h"
#include "load_save.h"
#include "main.h"
#include "main_menu.h"
#include "m4a.h"
#include "malloc.h"
#include "menu.h"
#include "new_game.h"
#include "palette.h"
#include "plaza.h"
#include "plaza_exhibition.h"
#include "pokemon_storage_system.h"
#include "save.h"
#include "script.h"
#include "sound.h"
#include "sprite.h"
#include "start_menu.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "text.h"
#include "title_screen.h"
#include "window.h"
#include "test/test.h"
#include "test_runner.h"
#include "constants/characters.h"
#include "constants/flags.h"
#include "constants/maps.h"

// E07 platform menus, against the signed Sync 06 agreement (f05bd62e...). The
// first tests send bytes; the scenarios at the end drive the native screens with
// held keys and a scripted host, and print `e07` transcript lines.

#define GEN 3

static EWRAM_DATA u32 sSeq = 0;
static EWRAM_DATA u8 sReply[HOST_REPLY_PAYLOAD] = {0};
static EWRAM_DATA char sHexOut[2 * HOST_COMMAND_PAYLOAD + 1] = {0};

static const char *Hex(const volatile void *data, u32 n)
{
    static const char digits[] = "0123456789abcdef";
    const volatile u8 *b = data;
    for (u32 i = 0; i < n; i++)
    {
        sHexOut[2 * i] = digits[b[i] >> 4];
        sHexOut[2 * i + 1] = digits[b[i] & 15];
    }
    sHexOut[2 * n] = '\0';
    return sHexOut;
}

static void ResetHost(u32 caps)
{
    memset(&gHostMailbox, 0, sizeof(gHostMailbox));
    HostInterface_Init();
    gSoftResetDisabled = FALSE;
    gHostMailbox.host.caps = caps;
    sSeq = 0;
}

static u32 Send(u32 id, const void *payload, u32 len)
{
    memset(gHostMailbox.command.payload, 0xAA, sizeof(gHostMailbox.command.payload));
    if (payload != NULL)
        memcpy(gHostMailbox.command.payload, payload, min(len, sizeof(gHostMailbox.command.payload)));
    gHostMailbox.command.id = id;
    gHostMailbox.command.len = len;
    gHostMailbox.command.seq = ++sSeq;
    HostInterface_Update();
    EXPECT_EQ(gHostMailbox.reply.seq, sSeq);
    EXPECT_EQ(gHostMailbox.reply.id, id);
    memcpy(sReply, (const void *)gHostMailbox.reply.payload, sizeof(sReply));
    if (gHostMailbox.reply.status != HOST_OK)
        EXPECT_EQ(gHostMailbox.reply.len, 0);
    return gHostMailbox.reply.status;
}

static void Put32(u8 *p, u32 v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static u32 SendOffer(u32 generation, u32 actions)
{
    u8 p[HOST_OFFER_SIZE];
    Put32(p, generation);
    Put32(p + 4, actions);
    return Send(HOST_CMD_OFFER, p, sizeof(p));
}

static const u8 sEmpty[] = _("");
static const u8 sHello[] = _("Hello.");

static u32 SendReplyTo(u32 generation, u32 id, u32 step, u32 kind, u32 result, u32 flags, const u8 *text)
{
    u8 p[HOST_PLATFORM_MAX];
    u32 len = StringLength(text) + 1;

    Put32(p, generation);
    Put32(p + 4, id);
    p[8] = step;
    p[9] = kind;
    p[10] = result;
    p[11] = flags;
    memcpy(p + HOST_PLATFORM_HEADER, text, len);
    return Send(HOST_CMD_PLATFORM_REPLY, p, HOST_PLATFORM_HEADER + len);
}

#define X gHostMailbox.session.exchange

// To the open exchange at its current step.
static u32 Reply(u32 kind, u32 result, u32 flags, const u8 *text)
{
    return SendReplyTo(X.generation, X.exchangeId, X.step, kind, result, flags, text);
}

static u32 Done(u32 result, u32 flags)
{
    return Reply(HOST_KIND_DONE, result, flags, sEmpty);
}

static void ExpectX(u32 action, u32 step, u32 state, u32 answer)
{
    HostInterface_Update();
    EXPECT_EQ(X.action, action);
    EXPECT_EQ(X.step, step);
    EXPECT_EQ(X.state, state);
    EXPECT_EQ(X.answer, answer);
    EXPECT_EQ(gHostMailbox.session.pad3[0] | gHostMailbox.session.pad3[1], 0);
    for (u32 i = 0; i < sizeof(gHostMailbox.session.reserved); i++)
        EXPECT_EQ(gHostMailbox.session.reserved[i], 0);
}

// After a reset: an offer of everything, then exchange `id` open for `action`.
static void OpenAs(u32 action, u32 id)
{
    ResetHost(HOST_CAPS);
    EXPECT_EQ(SendOffer(GEN, HOST_OFFER_ALL), HOST_OK);
    while (TRUE)
    {
        EXPECT(HostPlatform_Open(action));
        HostInterface_Update();
        if (X.exchangeId == id)
            break;
        EXPECT_EQ(Done(HOST_DONE_FAILED, 0), HOST_OK);
    }
    ExpectX(action, 0, HOST_XS_HOST_TURN, HOST_ANSWER_NONE);
}

static void Example(const char *name, const u8 *payload, u32 len, u32 status, u32 step, u32 state)
{
    u32 id = X.exchangeId;

    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, payload, len), status);
    Test_MgbaPrintf("e07 %s status=%d payload=%s", name, status, Hex(payload, len));
    Test_MgbaPrintf("e07 %s reply=%s", name, Hex(sReply, gHostMailbox.reply.len));
    Test_MgbaPrintf("e07 %s session68=%s", name, Hex(&X, 12));
    if (status != HOST_OK)
        return;
    EXPECT_EQ(gHostMailbox.reply.len, HOST_PLATFORM_REPLY);
    EXPECT_EQ(sReply[0], GEN);
    EXPECT_EQ(sReply[4], id);
    EXPECT_EQ(sReply[8], step);
    EXPECT_EQ(sReply[9], state);
    EXPECT_EQ(sReply[1] | sReply[2] | sReply[3] | sReply[5] | sReply[6] | sReply[7] | sReply[10] | sReply[11], 0);
    EXPECT_EQ(X.step, step);
    EXPECT_EQ(X.state, state);
}

static const u8 sX1[] = {3, 0, 0, 0, 1, 0, 0, 0, 0, 5, 0, 0, 0xFF};
static const u8 sX2[] = {
    0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0xD1, 0xD5, 0xDD, 0xE8, 0xDD, 0xE2, 0xDB, 0x00,
    0xDA, 0xE3, 0xE6, 0x00, 0xED, 0xE3, 0xE9, 0xE6, 0x00, 0xE4, 0xD5, 0xE7, 0xE7, 0xDF, 0xD9, 0xED, 0xAD, 0xAD, 0xAD, 0xFF,
};
static const u8 sX4[] = {
    0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0x00, 0x00, 0x01, 0x02, 0x00, 0x01, 0xCE, 0xDC, 0xDD, 0xE7, 0x00, 0xE8, 0xE6, 0xD5,
    0xDD, 0xE2, 0xD9, 0xE6, 0x00, 0xDC, 0xD5, 0xE7, 0x00, 0xE2, 0xE3, 0x00, 0xDF, 0xD9, 0xED, 0x00, 0xD5, 0xE2, 0xD8, 0x00,
    0xEB, 0xDD, 0xE0, 0xE0, 0xFB, 0xD6, 0xD9, 0x00, 0xE0, 0xE3, 0xE7, 0xE8, 0xAD, 0x00, 0xCD, 0xEB, 0xDD, 0xE8, 0xD7, 0xDC,
    0x00, 0xD5, 0xE2, 0xED, 0xEB, 0xD5, 0xED, 0xAC, 0xFF,
};
static const u8 sX5[] = {3, 0, 0, 0, 2, 0, 0, 0, 3, 5, 0, 2, 0xFF};
static const u8 sX5Reply[] = {3, 0, 0, 0, 2, 0, 0, 0, 4, 5, 0, 0};
static const u8 sX6[] = {
    0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0xCE, 0xED, 0xE4, 0xD9, 0x00, 0xE8, 0xDC, 0xD9,
    0x00, 0xD7, 0xE3, 0xD8, 0xD9, 0x00, 0xDA, 0xE6, 0xE3, 0xE1, 0x00, 0xED, 0xE3, 0xE9, 0xE6, 0x00, 0xE3, 0xE8, 0xDC, 0xD9,
    0xE6, 0xFE, 0xD8, 0xD9, 0xEA, 0xDD, 0xD7, 0xD9, 0xF0, 0x00, 0xAF, 0xAF, 0xAF, 0xAF, 0xAE, 0xAF, 0xAF, 0xAF, 0xAF, 0xFF,
};
static const u8 sX7[] = {
    0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x01, 0x03, 0x00, 0x00, 0xCE, 0xED, 0xE4, 0xD9, 0x00, 0xE8, 0xDC, 0xD9,
    0x00, 0xD7, 0xE3, 0xD8, 0xD9, 0x00, 0xDA, 0xE6, 0xE3, 0xE1, 0x00, 0xED, 0xE3, 0xE9, 0xE6, 0x00, 0xE3, 0xE8, 0xDC, 0xD9,
    0xE6, 0xFE, 0xD8, 0xD9, 0xEA, 0xDD, 0xD7, 0xD9, 0xF0, 0x00, 0xAF, 0xAF, 0xAF, 0xAF, 0xAE, 0xAF, 0xFF,
};
static const u8 sX8[] = {
    0x03, 0x00, 0x00, 0x00, 0x04, 0x00, 0x00, 0x00, 0x01, 0x01, 0x00, 0x00, 0xD3, 0xE3, 0xE9, 0xE6, 0x00, 0xD7, 0xE3, 0xD8,
    0xD9, 0xF0, 0x00, 0xA5, 0xC0, 0xA8, 0xC5, 0xAE, 0xAA, 0xA3, 0xCB, 0xD2, 0xFE, 0xC3, 0xE8, 0x00, 0xEB, 0xE3, 0xE6, 0xDF,
    0xE7, 0x00, 0xDA, 0xE3, 0xE6, 0x00, 0xA6, 0x00, 0xE1, 0xDD, 0xE2, 0xE9, 0xE8, 0xD9, 0xE7, 0xAD, 0xFF,
};
static const u8 sX9[] = {3, 0, 0, 0, 5, 0, 0, 0, 0, 5, 0, 4, 0xFF};

TEST("Host platform reproduces the signed examples X1 to X9")
{
    static const u8 offer[] = {3, 0, 0, 0, 0x1F, 0, 0, 0};
    static const u8 trainer[] = {0xC2, 0x51, 0x3F, 0x8A, 1, 0, 0, 0};
    static const u8 waitB[] = {3, 0, 0, 0, 2, 0, 0, 0, 2, 2, 3, 2};
    u8 x3[sizeof(sX2)], x5[sizeof(sX5)];
    u16 ime = REG_IME;

    REG_IME = 0;
    ResetHost(HOST_CAPS);
    EXPECT_EQ(Send(HOST_CMD_OFFER, offer, sizeof(offer)), HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.len, sizeof(offer));
    EXPECT_EQ(memcmp(sReply, offer, sizeof(offer)), 0);
    EXPECT_EQ(Send(HOST_CMD_TRAINER_ID, trainer, sizeof(trainer)), HOST_OK);
    EXPECT_EQ(gHostMailbox.reply.len, sizeof(trainer));
    EXPECT_EQ(memcmp(sReply, trainer, sizeof(trainer)), 0);

    OpenAs(HOST_EXCHANGE_TITLE, 1);
    Example("X1", sX1, sizeof(sX1), HOST_OK, 1, HOST_XS_CLOSED);

    OpenAs(HOST_EXCHANGE_PASSKEY, 2);
    Example("X2", sX2, sizeof(sX2), HOST_OK, 1, HOST_XS_WAIT);
    memcpy(x3, sX2, sizeof(x3));
    x3[8] = 1;
    Example("X3", x3, sizeof(x3), HOST_OK, 1, HOST_XS_WAIT);
    Example("X4", sX4, sizeof(sX4), HOST_OK, 2, HOST_XS_PLAYER_TURN);
    HostPlatform_Answer(HOST_ANSWER_YES);
    ExpectX(HOST_EXCHANGE_PASSKEY, 3, HOST_XS_HOST_TURN, HOST_ANSWER_YES);
    Example("X5", sX5, sizeof(sX5), HOST_OK, 4, HOST_XS_CLOSING);
    EXPECT_EQ(memcmp(sReply, sX5Reply, sizeof(sX5Reply)), 0);
    EXPECT(gSoftResetDisabled);

    // X2, then B: the signed snapshot. A late success gets 3, a cancel is accepted.
    OpenAs(HOST_EXCHANGE_PASSKEY, 2);
    Example("X2 again", sX2, sizeof(sX2), HOST_OK, 1, HOST_XS_WAIT);
    HostPlatform_Answer(HOST_ANSWER_NO);
    HostInterface_Update();
    EXPECT_EQ(memcmp((const void *)&X, waitB, sizeof(waitB)), 0);
    memcpy(x5, sX5, sizeof(x5));
    x5[8] = 2;
    Example("WAIT+B late ok", x5, sizeof(x5), HOST_BAD_STATE, 0, 0);
    EXPECT_EQ(memcmp((const void *)&X, waitB, sizeof(waitB)), 0);
    x5[10] = HOST_DONE_CANCELED;
    x5[11] = 0;
    Example("WAIT+B canceled", x5, sizeof(x5), HOST_OK, 3, HOST_XS_CLOSED);
    ExpectX(HOST_EXCHANGE_PASSKEY, 3, HOST_XS_CLOSED, HOST_ANSWER_NO);

    OpenAs(HOST_EXCHANGE_LINK_CODE, 3);
    Example("X6", sX6, sizeof(sX6), HOST_OK, 1, HOST_XS_PLAYER_TURN);
    Example("X7", sX7, sizeof(sX7), HOST_OK, 1, HOST_XS_PLAYER_TURN);

    OpenAs(HOST_EXCHANGE_LINK_CODE, 4);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    Example("X8", sX8, sizeof(sX8), HOST_OK, 2, HOST_XS_PLAYER_TURN);

    OpenAs(HOST_EXCHANGE_LOG_OUT, 5);
    Example("X9", sX9, sizeof(sX9), HOST_OK, 1, HOST_XS_CLOSED);
    ResetHost(0);
    REG_IME = ime;
}

TEST("Host platform checks length, capability, payload, match and state in that order")
{
    static const u16 ids[] = {HOST_CMD_OFFER, HOST_CMD_PLATFORM_REPLY, HOST_CMD_TRAINER_ID, HOST_CMD_IDENTITY};
    static const u16 good[] = {HOST_OFFER_SIZE, HOST_PLATFORM_MIN, HOST_TRAINER_ID_SIZE, 0};
    u8 zero[HOST_COMMAND_PAYLOAD] = {0};
    u16 ime = REG_IME;

    REG_IME = 0;
    for (u32 i = 0; i < ARRAY_COUNT(ids); i++)
    {
        ResetHost(HOST_CAPS & ~HOST_CAP_MENU);
        EXPECT_EQ(Send(ids[i], zero, good[i] + (ids[i] == HOST_CMD_PLATFORM_REPLY ? 200 : 1)), HOST_BAD_LENGTH);
        if (good[i])
            EXPECT_EQ(Send(ids[i], zero, good[i] - 1), HOST_BAD_LENGTH);
        EXPECT_EQ(Send(ids[i], zero, good[i]), HOST_BAD_STATE); // no MENU bit, before the payload
        HostInterface_Update();
        EXPECT_EQ(X.generation | X.exchangeId | X.state, 0);
        ResetHost(HOST_CAP_MENU);
        EXPECT_EQ(Send(ids[i], zero, good[i]), HOST_BAD_STATE); // no COMMANDS bit
    }
    // Payload before match: a bad kind for no exchange is 4, a good one 5.
    ResetHost(HOST_CAPS);
    EXPECT_EQ(SendReplyTo(GEN, 1, 0, 0, 0, 0, sHello), HOST_INVALID);
    EXPECT_EQ(SendReplyTo(GEN, 1, 0, HOST_KIND_WAIT, 0, 0, sHello), HOST_STALE);
    EXPECT_EQ(SendReplyTo(0, 0, 0, HOST_KIND_WAIT, 0, 0, sHello), HOST_STALE);
    // Match before state: in CLOSING an old step is 5, the current one 3.
    OpenAs(HOST_EXCHANGE_TITLE, 1);
    EXPECT_EQ(Done(HOST_DONE_OK, HOST_REPLY_CLOSE), HOST_OK);
    EXPECT_EQ(SendReplyTo(GEN, 1, 0, HOST_KIND_WAIT, 0, 0, sHello), HOST_STALE);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_BAD_STATE);
    ResetHost(0);
    REG_IME = ime;
}

static bool32 AgreedChar(u32 c)
{
    // Round 07 correction: the last printable range is F0-F6.
    return c == 0x00 || (c >= 0xA1 && c <= 0xEE) || (c >= 0xF0 && c <= 0xF6);
}

TEST("Host platform accepts only the agreed text, F6 but not F7, two lines and the message width")
{
    u8 p[HOST_PLATFORM_MAX + 1];
    u8 text[80];
    u16 ime = REG_IME;
    u32 n;

    REG_IME = 0;
    OpenAs(HOST_EXCHANGE_PASSKEY, 2);
    memset(p, 0, sizeof(p));
    Put32(p, GEN);
    Put32(p + 4, 2);
    p[9] = HOST_KIND_WAIT;
    for (u32 c = 0; c < 256; c++)
    {
        p[8] = X.step;
        p[12] = CHAR_A;
        p[13] = c;
        p[14] = CHAR_B;
        p[15] = EOS;
        EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, 16), AgreedChar(c) || c == CHAR_NEWLINE || c == CHAR_PROMPT_CLEAR ? HOST_OK : HOST_INVALID);
    }
    // EOS exactly at the end.
    p[8] = X.step;
    p[12] = CHAR_A;
    p[13] = CHAR_B;
    p[14] = EOS;
    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, 15), HOST_OK);
    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, 14), HOST_INVALID);
    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, 16), HOST_INVALID);
    // At most two lines a paragraph.
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, COMPOUND_STRING("a\nb\pc\nd")), HOST_OK);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, COMPOUND_STRING("a\nb\nc")), HOST_INVALID);
    // The width is GetStringWidth's, up to the 216-pixel window.
    for (n = 0; ; n++)
    {
        text[n] = CHAR_i;
        text[n + 1] = EOS;
        if (GetStringWidth(FONT_NORMAL, text, 0) > 216)
            break;
        EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, text), HOST_OK);
    }
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, text), HOST_INVALID);
    // The longest payload: 212 bytes of short lines.
    for (u32 i = 12; i < HOST_PLATFORM_MAX - 1; i++)
        p[i] = i % 20 == 0 ? CHAR_PROMPT_CLEAR : CHAR_a;
    p[HOST_PLATFORM_MAX - 1] = EOS;
    p[HOST_PLATFORM_MAX] = EOS;
    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, HOST_PLATFORM_MAX), HOST_OK);
    EXPECT_EQ(Send(HOST_CMD_PLATFORM_REPLY, p, HOST_PLATFORM_MAX + 1), HOST_BAD_LENGTH);
    ResetHost(0);
    REG_IME = ime;
}

// Every kind, result and flags byte against each action.
TEST("Host platform allows a result and flags only where the kind and action do")
{
    u16 ime = REG_IME;

    REG_IME = 0;
    ResetHost(HOST_CAPS);
    for (u32 action = HOST_EXCHANGE_TITLE; action <= HOST_EXCHANGE_LOG_OUT; action++)
    {
        for (u32 kind = 0; kind < 8; kind++)
        {
            for (u32 result = 0; result < 4; result++)
            {
                for (u32 flags = 0; flags < 16; flags++)
                {
                    bool32 done = kind == HOST_KIND_DONE, ok = done && result == HOST_DONE_OK;
                    bool32 valid = kind >= HOST_KIND_MESSAGE && kind <= HOST_KIND_DONE
                                && (done ? result <= HOST_DONE_FAILED : result == 0);
                    if (flags & HOST_REPLY_DEFAULT_NO)
                        valid = valid && kind == HOST_KIND_CONFIRM;
                    if (flags & HOST_REPLY_CLOSE)
                        valid = valid && ok && action != HOST_EXCHANGE_LOG_OUT;
                    if (flags & HOST_REPLY_RESET)
                        valid = valid && ok && action == HOST_EXCHANGE_LOG_OUT;
                    if (flags & 8)
                        valid = FALSE;
                    if (ok && action == HOST_EXCHANGE_LOG_OUT && !(flags & HOST_REPLY_RESET))
                        valid = FALSE;
                    HostPlatform_Init();
                    gSoftResetDisabled = FALSE;
                    EXPECT_EQ(SendOffer(GEN, HOST_OFFER_ALL), HOST_OK);
                    EXPECT(HostPlatform_Open(action));
                    HostInterface_Update();
                    EXPECT_EQ(Reply(kind, result, flags, sHello), valid ? HOST_OK : HOST_INVALID);
                    if (!valid)
                        ExpectX(action, 0, HOST_XS_HOST_TURN, HOST_ANSWER_NONE); // nothing happened
                }
            }
        }
    }
    ResetHost(0);
    REG_IME = ime;
}

enum Row { ROW_HOST_TURN, ROW_MESSAGE, ROW_CONFIRM, ROW_INPUT, ROW_WAIT, ROW_WAIT_B, ROW_CLOSED, ROW_CLOSING, NUM_ROWS };

static void EnterRow(u32 row)
{
    static const u8 kinds[] = {0, HOST_KIND_MESSAGE, HOST_KIND_CONFIRM, HOST_KIND_INPUT, HOST_KIND_WAIT, HOST_KIND_WAIT};

    OpenAs(HOST_EXCHANGE_LINK_CODE, 1);
    if (row == ROW_CLOSED)
        EXPECT_EQ(Done(HOST_DONE_OK, 0), HOST_OK);
    else if (row == ROW_CLOSING)
        EXPECT_EQ(Done(HOST_DONE_OK, HOST_REPLY_CLOSE), HOST_OK);
    else if (row != ROW_HOST_TURN)
        EXPECT_EQ(Reply(kinds[row], 0, 0, sHello), HOST_OK);
    if (row == ROW_WAIT_B)
        HostPlatform_Answer(HOST_ANSWER_NO);
    HostInterface_Update();
}

TEST("Host platform accepts exactly the agreed replies in every state")
{
    // Columns: MESSAGE, CONFIRM, INPUT, WAIT, DONE ok, DONE canceled, DONE failed.
    // S opens a screen (step +1), R refreshes (step unchanged), D closes (step +1).
    static const char table[NUM_ROWS][8] = {
        [ROW_HOST_TURN] = "SSSSDDD",
        [ROW_MESSAGE]   = "3333" "3DD",
        [ROW_CONFIRM]   = "3333" "3DD",
        [ROW_INPUT]     = "33R3" "3DD",
        [ROW_WAIT]      = "SSSR" "DDD",
        [ROW_WAIT_B]    = "333R" "3DD",
        [ROW_CLOSED]    = "5555" "555",
        [ROW_CLOSING]   = "3333" "333",
    };
    static const u8 kinds[] = {HOST_KIND_MESSAGE, HOST_KIND_CONFIRM, HOST_KIND_INPUT, HOST_KIND_WAIT, HOST_KIND_DONE, HOST_KIND_DONE, HOST_KIND_DONE};
    u16 ime = REG_IME;

    REG_IME = 0;
    for (u32 row = 0; row < NUM_ROWS; row++)
    {
        for (u32 i = 0; i < ARRAY_COUNT(kinds); i++)
        {
            u32 result = i > 4 ? i - 4 : 0, step, state, answer, status;
            char want = table[row][i];

            EnterRow(row);
            step = X.step;
            state = X.state;
            answer = X.answer;
            // An old, a future or another exchange's reply never matches.
            EXPECT_EQ(SendReplyTo(GEN, 1, step + 1, kinds[i], result, 0, sHello), HOST_STALE);
            EXPECT_EQ(SendReplyTo(GEN, 1, step - 1, kinds[i], result, 0, sHello), HOST_STALE);
            EXPECT_EQ(SendReplyTo(GEN, 2, step, kinds[i], result, 0, sHello), HOST_STALE);
            EXPECT_EQ(SendReplyTo(GEN + 1, 1, step, kinds[i], result, 0, sHello), HOST_STALE);
            status = Reply(kinds[i], result, 0, sHello);
            switch (want)
            {
            case '3':
            case '5':
                EXPECT_EQ(status, want - '0');
                ExpectX(HOST_EXCHANGE_LINK_CODE, step, state, answer);
                break;
            case 'R':
                EXPECT_EQ(status, HOST_OK);
                ExpectX(HOST_EXCHANGE_LINK_CODE, step, state, answer);
                break;
            case 'S':
                EXPECT_EQ(status, HOST_OK);
                ExpectX(HOST_EXCHANGE_LINK_CODE, step + 1, kinds[i] == HOST_KIND_WAIT ? HOST_XS_WAIT : HOST_XS_PLAYER_TURN, HOST_ANSWER_NONE);
                break;
            case 'D':
                EXPECT_EQ(status, HOST_OK);
                ExpectX(HOST_EXCHANGE_LINK_CODE, step + 1, HOST_XS_CLOSED, answer);
                break;
            }
        }
        // An OFFER while the exchange is open is 3, whatever its generation.
        EnterRow(row);
        EXPECT_EQ(SendOffer(GEN, HOST_OFFER_ALL), row == ROW_CLOSED ? HOST_OK : HOST_BAD_STATE);
        EXPECT_EQ(SendOffer(GEN + 1, HOST_OFFER_ALL), row == ROW_CLOSED ? HOST_OK : HOST_BAD_STATE);
        Test_MgbaPrintf("e07 state row %d: %s", row, table[row]);
    }
    ResetHost(0);
    REG_IME = ime;
}

TEST("Host platform answers advance the step once and only where the player can answer")
{
    u16 ime = REG_IME;

    REG_IME = 0;
    for (u32 row = 0; row < NUM_ROWS; row++)
    {
        for (u32 answer = HOST_ANSWER_YES; answer <= HOST_ANSWER_NO; answer++)
        {
            u32 step, state, was;

            EnterRow(row);
            step = X.step;
            state = X.state;
            was = X.answer;
            HostPlatform_Answer(answer);
            if (state == HOST_XS_PLAYER_TURN)
                ExpectX(HOST_EXCHANGE_LINK_CODE, step + 1, HOST_XS_HOST_TURN, answer);
            else if (row == ROW_WAIT && answer == HOST_ANSWER_NO)
                ExpectX(HOST_EXCHANGE_LINK_CODE, step + 1, HOST_XS_WAIT, HOST_ANSWER_NO);
            else
                ExpectX(HOST_EXCHANGE_LINK_CODE, step, state, was);
        }
    }
    // A refresh sent before the answer carries the old step.
    EnterRow(ROW_INPUT);
    HostPlatform_Answer(HOST_ANSWER_YES);
    EXPECT_EQ(SendReplyTo(GEN, 1, 1, HOST_KIND_INPUT, 0, 0, sHello), HOST_STALE);
    ExpectX(HOST_EXCHANGE_LINK_CODE, 2, HOST_XS_HOST_TURN, HOST_ANSWER_YES);
    ResetHost(0);
    REG_IME = ime;
}

TEST("Host platform offers need a generation and known actions, restart ids and end with a reset")
{
    u16 ime = REG_IME;

    REG_IME = 0;
    ResetHost(HOST_CAPS);
    EXPECT(HostPlatform_Enabled());
    EXPECT(!HostPlatform_Offered(HOST_OFFER_ALL));
    EXPECT_EQ(HostPlatform_TitleMode(), HOST_TITLE_IGNORE);
    EXPECT(!HostPlatform_Open(HOST_EXCHANGE_TITLE));
    EXPECT_EQ(SendOffer(0, HOST_OFFER_ALL), HOST_INVALID);
    for (u32 bit = 5; bit < 32; bit++)
        EXPECT_EQ(SendOffer(GEN, 1u << bit), HOST_INVALID);
    EXPECT(!HostPlatform_Offered(HOST_OFFER_ALL));
    for (u32 actions = 0; actions <= HOST_OFFER_ALL; actions++)
    {
        EXPECT_EQ(SendOffer(GEN, actions), HOST_OK);
        for (u32 bit = 0; bit < 5; bit++)
            EXPECT_EQ(HostPlatform_Offered(1 << bit), (actions >> bit) & 1);
        EXPECT_EQ(HostPlatform_WorldGuide(), (actions >> 4) & 1);
        EXPECT_EQ(HostPlatform_TitleMode(), actions & HOST_OFFER_TITLE_GATE ? HOST_TITLE_GATE : HOST_TITLE_NATIVE);
    }
    HostInterface_Update();
    EXPECT_EQ(X.generation, GEN);
    EXPECT_EQ(X.exchangeId, 0);

    // The same generation goes on counting; a new one starts at 1 and forgets.
    for (u32 id = 1; id <= 2; id++)
    {
        EXPECT(HostPlatform_Open(HOST_EXCHANGE_TITLE));
        HostInterface_Update();
        EXPECT_EQ(X.exchangeId, id);
        EXPECT_EQ(Done(HOST_DONE_FAILED, 0), HOST_OK);
        EXPECT_EQ(SendOffer(GEN, HOST_OFFER_ALL), HOST_OK);
    }
    EXPECT_EQ(SendOffer(0xFFFFFFFF, HOST_OFFER_ALL), HOST_OK);
    HostInterface_Update();
    EXPECT_EQ(X.generation, 0xFFFFFFFF);
    EXPECT_EQ(X.exchangeId | X.action | X.step | X.state | X.answer, 0);
    EXPECT(HostPlatform_Open(HOST_EXCHANGE_PASSKEY));
    HostInterface_Update();
    EXPECT_EQ(X.exchangeId, 1);

    // Without the bit everything is native, even with an offer on record.
    EXPECT_EQ(Done(HOST_DONE_OK, 0), HOST_OK);
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_MENU;
    HostInterface_Update();
    EXPECT_EQ(X.generation | X.exchangeId | X.action | X.step | X.state | X.answer, 0);
    EXPECT(!HostPlatform_Offered(HOST_OFFER_ALL));
    EXPECT_EQ(HostPlatform_TitleMode(), HOST_TITLE_NATIVE);

    // A reset forgets the generation: the first exchange's replies cannot match.
    ResetHost(HOST_CAPS);
    HostInterface_Update();
    EXPECT_EQ(X.generation | X.exchangeId, 0);
    EXPECT_EQ(SendReplyTo(0xFFFFFFFF, 1, 1, HOST_KIND_WAIT, 0, 0, sHello), HOST_STALE);
    ResetHost(0);
    REG_IME = ime;
}

// VBlanks pass with interrupts off only as the test adds them.
static void VBlanks(u32 n)
{
    gHostCounters.vblanks += n;
    HostInterface_Update();
}

TEST("Host platform times out after 600 idle or 7200 total host VBlanks, never in PLAYER_TURN")
{
    u16 ime = REG_IME;
    u32 total;

    REG_IME = 0;
    OpenAs(HOST_EXCHANGE_PASSKEY, 1);
    VBlanks(599);
    ExpectX(HOST_EXCHANGE_PASSKEY, 0, HOST_XS_HOST_TURN, HOST_ANSWER_NONE);
    VBlanks(1);
    ExpectX(HOST_EXCHANGE_PASSKEY, 0, HOST_XS_CLOSED, HOST_ANSWER_TIMEOUT);
    EXPECT_EQ(Done(HOST_DONE_OK, 0), HOST_STALE);

    // Every accepted reply restarts the idle limit; a refused one does not.
    OpenAs(HOST_EXCHANGE_PASSKEY, 1);
    VBlanks(599);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    VBlanks(599);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    VBlanks(599);
    ExpectX(HOST_EXCHANGE_PASSKEY, 1, HOST_XS_WAIT, HOST_ANSWER_NONE);
    EXPECT_EQ(SendReplyTo(GEN, 1, 0, HOST_KIND_WAIT, 0, 0, sHello), HOST_STALE);
    VBlanks(1);
    ExpectX(HOST_EXCHANGE_PASSKEY, 1, HOST_XS_CLOSED, HOST_ANSWER_TIMEOUT);

    // B leaves WAIT timed, and the timeout replaces the answer.
    OpenAs(HOST_EXCHANGE_PASSKEY, 1);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    HostPlatform_Answer(HOST_ANSWER_NO);
    VBlanks(600);
    ExpectX(HOST_EXCHANGE_PASSKEY, 2, HOST_XS_CLOSED, HOST_ANSWER_TIMEOUT);

    // The player takes any time; host time adds up across turns to the cap.
    OpenAs(HOST_EXCHANGE_LINK_CODE, 1);
    VBlanks(300);
    EXPECT_EQ(Reply(HOST_KIND_INPUT, 0, 0, sHello), HOST_OK);
    VBlanks(100000);
    ExpectX(HOST_EXCHANGE_LINK_CODE, 1, HOST_XS_PLAYER_TURN, HOST_ANSWER_NONE);
    HostPlatform_Answer(HOST_ANSWER_YES);
    VBlanks(300);
    EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    for (total = 600; total + 180 < 7200; total += 180)
    {
        VBlanks(180);
        EXPECT_EQ(Reply(HOST_KIND_WAIT, 0, 0, sHello), HOST_OK);
    }
    VBlanks(7199 - total);
    EXPECT_EQ(X.state, HOST_XS_WAIT);
    VBlanks(1);
    ExpectX(HOST_EXCHANGE_LINK_CODE, 3, HOST_XS_CLOSED, HOST_ANSWER_TIMEOUT);

    // CLOSING waits for the host for ever.
    OpenAs(HOST_EXCHANGE_TITLE, 1);
    EXPECT_EQ(Done(HOST_DONE_OK, HOST_REPLY_CLOSE), HOST_OK);
    VBlanks(100000);
    ExpectX(HOST_EXCHANGE_TITLE, 1, HOST_XS_CLOSING, HOST_ANSWER_NONE);
    ResetHost(0);
    REG_IME = ime;
}

TEST("Host platform IDENTITY describes the boot save and NEW GAME uses the host's trainer ID once")
{
    static const u8 trainer[] = {0xC2, 0x51, 0x3F, 0x8A, 1, 0, 0, 0};
    static const u8 empty[] = {0, 0, 0, 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0, 0, 0, 0};
    static const u8 saved[] = {0x78, 0x56, 0x34, 0x12, 0xBB, 0xDB, 0xD9, 0xE2, 0xE8, 0xBB, 0xFF, 0xFF, 1, 1, 1, 0};
    u16 status = gSaveFileStatus;
    u8 bad[8];

    gSaveFileStatus = SAVE_STATUS_EMPTY;
    SetTrainerId(0x12345678, gSaveBlock2Ptr->playerTrainerId);
    ResetHost(HOST_CAPS);
    HostPlatform_SnapshotIdentity();
    EXPECT_EQ(Send(HOST_CMD_IDENTITY, NULL, 0), HOST_OK);
    Test_MgbaPrintf("e07 IDENTITY empty reply=%s", Hex(sReply, gHostMailbox.reply.len));
    EXPECT_EQ(gHostMailbox.reply.len, sizeof(empty));
    EXPECT_EQ(memcmp(sReply, empty, sizeof(empty)), 0);

    for (u32 i = 4; i < 8; i++)
    {
        memcpy(bad, trainer, sizeof(bad));
        bad[i] ^= 2;
        EXPECT_EQ(Send(HOST_CMD_TRAINER_ID, bad, sizeof(bad)), HOST_INVALID);
    }
    EXPECT_EQ(Send(HOST_CMD_IDENTITY, NULL, 0), HOST_OK);
    EXPECT_EQ(sReply[14], 0);

    // A loaded save; the snapshot stays the boot save's after the block changes.
    gSaveFileStatus = SAVE_STATUS_OK;
    StringCopy(gSaveBlock2Ptr->playerName, COMPOUND_STRING("AgentA"));
    gSaveBlock2Ptr->playerGender = FEMALE;
    HostPlatform_SnapshotIdentity();
    SetTrainerId(0, gSaveBlock2Ptr->playerTrainerId);
    EXPECT_EQ(Send(HOST_CMD_TRAINER_ID, trainer, sizeof(trainer)), HOST_OK);
    EXPECT_EQ(Send(HOST_CMD_IDENTITY, NULL, 0), HOST_OK);
    Test_MgbaPrintf("e07 IDENTITY saved reply=%s", Hex(sReply, gHostMailbox.reply.len));
    EXPECT_EQ(memcmp(sReply, saved, sizeof(saved)), 0);

    // NEW GAME takes it: IDNo. 20930, SID in the high half. The next one is random.
    NewGameInitData();
    EXPECT_EQ(GetTrainerId(gSaveBlock2Ptr->playerTrainerId), 0x8A3F51C2);
    EXPECT_EQ(GetTrainerId(gSaveBlock2Ptr->playerTrainerId) & 0xFFFF, 20930);
    EXPECT_EQ(Send(HOST_CMD_IDENTITY, NULL, 0), HOST_OK);
    EXPECT_EQ(sReply[14], 0);
    NewGameInitData();
    EXPECT_NE(GetTrainerId(gSaveBlock2Ptr->playerTrainerId), 0x8A3F51C2);

    // A reset drops a pending ID; so does a host without the bit.
    EXPECT_EQ(Send(HOST_CMD_TRAINER_ID, trainer, sizeof(trainer)), HOST_OK);
    ResetHost(HOST_CAPS);
    NewGameInitData();
    EXPECT_NE(GetTrainerId(gSaveBlock2Ptr->playerTrainerId), 0x8A3F51C2);
    EXPECT_EQ(Send(HOST_CMD_TRAINER_ID, trainer, sizeof(trainer)), HOST_OK);
    gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_MENU;
    NewGameInitData();
    EXPECT_NE(GetTrainerId(gSaveBlock2Ptr->playerTrainerId), 0x8A3F51C2);

    ResetPokemonStorageSystem();
    gDifferentSaveFile = FALSE;
    gSaveFileStatus = status;
    ResetHost(0);
}

// ---- Native screens, driven by held keys and a scripted host once per pass. ----

void CB2_TestRunner(void);

enum StepOp
{
    DO,       // run fn once
    KEY,      // press v for one pass
    UNTIL,    // wait for cond
    MASH,     // press v every 8 passes until cond
    IDLE,     // v passes
    OFFER,    // v = actions
    REPLY,    // kind, result, flags, text; status is asserted
    AT,       // the exchange is at v = action, a = step, b = state, c = answer
};

struct Step
{
    u8 op, a, b, c, status;
    u32 v;
    bool32 (*cond)(void);
    void (*fn)(void);
    const u8 *text;
};

struct Scenario
{
    const char *name;
    const struct Step *steps;
    u32 count;
    void (*start)(void);
    u32 speed;
};

static EWRAM_DATA struct
{
    const struct Scenario *s;
    u32 step, passes, total, progress, lastProgress;
    MainCallback callback;
    u16 saveStatus;
} sUi = {0};

static const char *const sKindNames[] = {"", "MESSAGE", "CONFIRM", "INPUT", "WAIT", "DONE"};

static void Keys(u32 keys)
{
    gTestRunnerKeys = TEST_RUNNER_KEYS_ON | keys;
}

static bool32 Opened(void)     { return X.state == HOST_XS_HOST_TURN; }
static bool32 Waiting(void)    { return X.state == HOST_XS_WAIT; }
static bool32 Answered(void)   { return X.answer == HOST_ANSWER_YES || X.answer == HOST_ANSWER_NO; }
static bool32 TimedOut(void)   { return X.answer == HOST_ANSWER_TIMEOUT; }
static bool32 WasReset(void)   { return gHostPlatformResets != 0; }

static const u8 *sRows[12];
static bool32 MainMenu(void)
{
    u32 cursor;
    bool32 web;
    return MainMenu_TestRows(sRows, &cursor, &web) != 0;
}

static bool32 StartMenu(void)
{
    u32 cursor;
    return StartMenu_TestRows(sRows, &cursor) != 0;
}

static bool32 NoStartMenu(void)
{
    return !StartMenu();
}

static bool32 OnLogOut(void)
{
    u32 cursor, n = StartMenu_TestRows(sRows, &cursor);
    return n != 0 && StringCompare(sRows[cursor], COMPOUND_STRING("LOG OUT")) == 0;
}

static bool32 FieldFree(void)
{
    return NoStartMenu() && !ArePlayerFieldControlsLocked();
}

static bool32 OnTitle(void)
{
    return gMain.callback2 == sUi.callback;
}

static void CheckMainMenu(const u8 *const *want, u32 count, u32 wantCursor)
{
    u32 cursor = 0xFF;
    bool32 web = FALSE;
    u32 n = MainMenu_TestRows(sRows, &cursor, &web);

    EXPECT_EQ(web, want != NULL);
    EXPECT_EQ(n, count);
    EXPECT_EQ(cursor, wantCursor);
    for (u32 i = 0; i < n && web; i++)
    {
        Test_MgbaPrintf("e07 T %s | row %d %S%s", sUi.s->name, i, sRows[i], i == cursor ? " <" : "");
        EXPECT_EQ(StringCompare(sRows[i], want[i]), 0);
    }
    if (!web)
        Test_MgbaPrintf("e07 T %s | native main menu, %d rows", sUi.s->name, n);
}

static const u8 sContinue[] = _("CONTINUE");
static const u8 sNewGame[] = _("NEW GAME");
static const u8 sOption[] = _("OPTION");
static const u8 sPasskey[] = _("PASSKEY");
static const u8 sLinkCode[] = _("LINK CODE");
static const u8 sLogOutText[] = _("LOG OUT");
static const u8 sSaveText[] = _("SAVE");
static const u8 sExit[] = _("EXIT");
static const u8 *const sWebSave[] = {sContinue, sNewGame, sOption, sPasskey, sLinkCode};
static const u8 *const sWebNoSave[] = {sNewGame, sOption, sPasskey, sLinkCode};
static const u8 *const sWebSaveNoLink[] = {sContinue, sNewGame, sOption, sPasskey};

static void WebSave(void)         { CheckMainMenu(sWebSave, 5, 0); }
static void WebSaveOnPasskey(void){ CheckMainMenu(sWebSave, 5, 3); }
static void WebSaveOnLink(void)   { CheckMainMenu(sWebSave, 5, 4); }
static void WebNoSave(void)       { CheckMainMenu(sWebNoSave, 4, 0); }
static void WebNoSaveOnPasskey(void) { CheckMainMenu(sWebNoSave, 4, 2); }
static void WebNoSaveOnLink(void) { CheckMainMenu(sWebNoSave, 4, 3); }
static void WebSaveNoLink(void)   { CheckMainMenu(sWebSaveNoLink, 4, 0); }
static void NativeSave(void)      { CheckMainMenu(NULL, 3, 0); }
static void NativeNoSave(void)    { CheckMainMenu(NULL, 2, 0); }

static void HasSave(void)   { gSaveFileStatus = SAVE_STATUS_OK; }
static void HasNoSave(void) { gSaveFileStatus = SAVE_STATUS_EMPTY; }
static void NoMenuCap(void) { gHostMailbox.host.caps = HOST_CAPS & ~HOST_CAP_MENU; }
static void NoFlash(void)   { gFlashMemoryPresent = FALSE; }
static void FlashBack(void) { gFlashMemoryPresent = TRUE; }

static void Mark(void)
{
    sUi.callback = gMain.callback2;
}

// Still on the same screen with no exchange: the presses did nothing (R7).
static void StillThere(void)
{
    EXPECT_EQ((u32)gMain.callback2, (u32)sUi.callback);
    EXPECT_EQ(X.generation | X.exchangeId | X.state, 0);
}

static void NoExchange(void)
{
    EXPECT_EQ(X.exchangeId | X.state, 0);
    EXPECT_EQ(gHostPlatformResets, 0);
}

static void NotReset(void)
{
    EXPECT_EQ(gHostPlatformResets, 0);
}

static void OneReset(void)
{
    EXPECT_EQ(gHostPlatformResets, 1);
    EXPECT_EQ((u32)gMain.callback2, 0);
    Test_MgbaPrintf("e07 T %s | soft reset", sUi.s->name);
}

static void Frozen(void)
{
    EXPECT_EQ(X.state, HOST_XS_CLOSING);
    EXPECT(gSoftResetDisabled);
    EXPECT_EQ((u32)gMain.callback2, (u32)sUi.callback);
}

static void CheckStartMenu(const u8 *const *want, u32 count)
{
    u32 cursor, n = StartMenu_TestRows(sRows, &cursor);

    EXPECT_EQ(n, count);
    for (u32 i = 0; i < n; i++)
    {
        Test_MgbaPrintf("e07 T %s | start menu row %d %S", sUi.s->name, i, sRows[i]);
        EXPECT_EQ(StringCompare(sRows[i], want[i]), 0);
    }
}

static void NormalLogOut(void)
{
    const u8 *const want[] = {gText_MenuPokedex, gText_MenuPokemon, gText_MenuBag, gText_MenuPokenav, gText_MenuPlayer, sLogOutText, sOption, sExit};
    CheckStartMenu(want, ARRAY_COUNT(want));
}

static void NormalSave(void)
{
    const u8 *const want[] = {gText_MenuPokedex, gText_MenuPokemon, gText_MenuBag, gText_MenuPokenav, gText_MenuPlayer, sSaveText, sOption, sExit};
    CheckStartMenu(want, ARRAY_COUNT(want));
}

static void CourtLogOut(void)
{
    const u8 *const want[] = {gText_MenuPlayer, sLogOutText, sOption, sExit};
    CheckStartMenu(want, ARRAY_COUNT(want));
}

static void CourtSave(void)
{
    const u8 *const want[] = {gText_MenuPlayer, sSaveText, sOption, sExit};
    CheckStartMenu(want, ARRAY_COUNT(want));
}

static void CourtMatch(void)
{
    const u8 *const want[] = {gText_MenuPlayer, sOption, sExit};
    CheckStartMenu(want, ARRAY_COUNT(want));
}

static void CB2_UiEnd(void)
{
    gTestRunnerFrameHook = NULL;
    gTestRunnerKeys = 0;
    SetVBlankCallback(NULL);
    SetHBlankCallback(NULL);
    // The screens end in a callback the test never reaches, so their windows,
    // tasks and sprites are dropped here as a soft reset or the next screen would.
    ResetTasks();
    ResetSpriteData();
    ResetPaletteFade();
    InitHeap(gHeap, HEAP_SIZE);
    memset(&gPlazaExhibition, 0, sizeof(gPlazaExhibition));
    memset(&gSaveBlock3Ptr->plaza, 0, sizeof(gSaveBlock3Ptr->plaza));
    ResetPokemonStorageSystem();
    ZeroPlayerPartyMons();
    UnlockPlayerFieldControls();
    gTextFlags.autoScroll = FALSE;
    gMenuCallback = NULL;
    gSaveFileStatus = sUi.saveStatus;
    gFlashMemoryPresent = TRUE;
    gDifferentSaveFile = FALSE;
    gHostPlatformResets = 0;
    ResetHost(0);
    SetMainCallback2(CB2_TestRunner);
}

static bool32 RunStep(const struct Step *t)
{
    switch (t->op)
    {
    case DO:
        t->fn();
        return TRUE;
    case KEY:
        Keys(sUi.passes == 0 ? t->v : 0);
        return sUi.passes == 2; // pressed, released and seen
    case UNTIL:
        return t->cond();
    case MASH:
        if (t->cond())
        {
            Keys(0);
            return TRUE;
        }
        Keys(sUi.passes % 8 == 0 ? t->v : 0);
        return FALSE;
    case IDLE:
        return sUi.passes == t->v;
    case OFFER:
        EXPECT_EQ(SendOffer(GEN, t->v), HOST_OK);
        Test_MgbaPrintf("e07 T %s | OFFER actions=%d", sUi.s->name, t->v);
        return TRUE;
    case REPLY:
    {
        u32 status = Reply(t->a, t->b, t->c, t->text);
        Test_MgbaPrintf("e07 T %s | %s result=%d flags=%d status=%d session68=%s", sUi.s->name, sKindNames[t->a], t->b, t->c, status, Hex(&X, 12));
        if (t->text[0] != EOS)
            Test_MgbaPrintf("e07 T %s |   text \"%S\"", sUi.s->name, t->text);
        EXPECT_EQ(status, t->status);
        return TRUE;
    }
    case AT:
        Test_MgbaPrintf("e07 T %s | session68=%s", sUi.s->name, Hex(&X, 12));
        EXPECT_EQ(X.action, t->v);
        EXPECT_EQ(X.step, t->a);
        EXPECT_EQ(X.state, t->b);
        EXPECT_EQ(X.answer, t->c);
        return TRUE;
    }
    return TRUE;
}

static void UiHook(void)
{
    sUi.progress++;
    sUi.total++;
    gMPlayInfo_BGM.status = 1; // the title leaves for the intro when its music ends
    HostInterface_Update();
    if (RunStep(&sUi.s->steps[sUi.step]))
    {
        sUi.step++;
        sUi.passes = 0;
        if (sUi.step == sUi.s->count)
            SetMainCallback2(CB2_UiEnd);
        return;
    }
    if (++sUi.passes > 1500)
    {
        Test_MgbaPrintf("e07 %s stuck at step %d cb2=%p session68=%s", sUi.s->name, sUi.step, gMain.callback2, Hex(&X, 12));
        Test_ExitWithResult(TEST_RESULT_FAIL, SourceLine(0), ":Le07 a scenario step never finished");
    }
}

static void VBlankCB_Field(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void CB2_Field(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();
}

// Enough of the field for the start menu: the standard windows and its task.
static void StartField(void)
{
    static const struct BgTemplate bg = {.bg = 0, .charBaseIndex = 2, .mapBaseIndex = 31};

    ResetPaletteFade();
    ResetTasks();
    ResetSpriteData();
    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, &bg, 1);
    InitStandardTextBoxWindows();
    InitTextBoxGfxAndPrinters();
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_0 | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);
    ShowBg(0);
    SetVBlankCallback(VBlankCB_Field);
    SetMainCallback2(CB2_Field);
}

static void StartNormalField(void)
{
    FlagSet(FLAG_SYS_POKEDEX_GET);
    FlagSet(FLAG_SYS_POKEMON_GET);
    FlagSet(FLAG_SYS_POKENAV_GET);
    StringCopy(gSaveBlock2Ptr->playerName, COMPOUND_STRING("AgentA"));
    gSaveFileStatus = SAVE_STATUS_OK;
    StartField();
}

static void StartCourtField(void)
{
    struct RentalTeam team;

    StartNormalField();
    CreateMon(&gParties[B_TRAINER_PLAYER][0], SPECIES_TREECKO, 5, 0, OTID_STRUCT_PLAYER_ID);
    CalculatePlayerPartyCount();
    gSaveBlock1Ptr->location.mapGroup = MAP_GROUP(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->location.mapNum = MAP_NUM(MAP_LITTLEROOT_TOWN_TEST_AREA);
    gSaveBlock1Ptr->pos.x = PLAZA_LOBBY_ENTRY_X;
    gSaveBlock1Ptr->pos.y = PLAZA_LOBBY_ENTRY_Y;
    PlazaPreset(&team, 0);
    EXPECT(PlazaCheckIn(&team));
}

static void InMatch(void)  { gPlazaExhibition.state = PLAZA_EXHIBITION_ACTIVE; }

static void StartTitle(void)
{
    SetMainCallback2(CB2_InitTitleScreen);
}

static void StartMainMenu(void)
{
    SetMainCallback2(CB2_InitMainMenu);
}

static void Ui_SetUp(void *data)
{
    (void)data;
}

static void Ui_Run(void *data)
{
    memset(&sUi, 0, sizeof(sUi));
    sUi.s = data;
    sUi.saveStatus = gSaveFileStatus;
    gHostPlatformResets = 0;
    MainMenu_TestReset();
    ResetHost(HOST_CAPS);
    if (sUi.s->speed)
    {
        gHostMailbox.control.speed = sUi.s->speed;
        gHostMailbox.control.seq = 1;
    }
    gSaveBlock2Ptr->optionsTextSpeed = OPTIONS_TEXT_SPEED_FAST;
    gTextFlags.autoScroll = TRUE; // as a battle can leave it; host text still waits for a press
    Keys(0);
    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    ResetPaletteFade();
    EnableInterrupts(INTR_FLAG_VBLANK);
    sUi.s->start();
    gTestRunnerFrameHook = UiHook;
}

static void Ui_TearDown(void *data)
{
    (void)data;
    gTestRunnerFrameHook = NULL;
    gTestRunnerKeys = 0;
    SetVBlankCallback(NULL);
    gFlashMemoryPresent = TRUE;
    ResetHost(0);
}

static bool32 Ui_CheckProgress(void *data)
{
    bool32 progress = sUi.progress != sUi.lastProgress;
    (void)data;
    sUi.lastProgress = sUi.progress;
    return progress;
}

static const struct TestRunner sUiRunner =
{
    .setUp = Ui_SetUp,
    .run = Ui_Run,
    .tearDown = Ui_TearDown,
    .checkProgress = Ui_CheckProgress,
};

#define UI_TEST(_name, _short, _start, _speed, ...) \
    static const struct Step CAT(sSteps, __LINE__)[] = {__VA_ARGS__}; \
    static const struct Scenario CAT(sScenario, __LINE__) = \
        {.name = _short, .steps = CAT(sSteps, __LINE__), .count = ARRAY_COUNT(CAT(sSteps, __LINE__)), .start = _start, .speed = _speed}; \
    __attribute__((section(".tests"), used)) static const struct Test CAT(sTest, __LINE__) = \
    { \
        .name = _name, \
        .filename = __FILE__, \
        .runner = &sUiRunner, \
        .sourceLine = __LINE__, \
        .data = (void *)&CAT(sScenario, __LINE__), \
    }

#define S_DO(f)        {.op = DO, .fn = f}
#define S_KEY(k)       {.op = KEY, .v = k}
#define S_UNTIL(f)     {.op = UNTIL, .cond = f}
#define S_MASH(k, f)   {.op = MASH, .v = k, .cond = f}
#define S_IDLE(n)      {.op = IDLE, .v = n}
#define S_OFFER(bits)  {.op = OFFER, .v = bits}
#define S_AT(action, step, state, ans) {.op = AT, .v = action, .a = step, .b = state, .c = ans}
#define S_REPLY(kind, flags, str) {.op = REPLY, .a = kind, .c = flags, .text = str}
#define S_DONE(result, flags, want) {.op = REPLY, .a = HOST_KIND_DONE, .b = result, .c = flags, .text = sEmpty, .status = want}

static const u8 sConnecting[] = _("Connecting to the Shared world...");
static const u8 sStill[] = _("Still connecting...");
static const u8 sFull[] = _("The Shared world is full.\pTry again soon.");
static const u8 sWaitKey[] = _("Waiting for your passkey...");
static const u8 sNoKey[] = _("This trainer has no key and will\pbe lost. Switch anyway?");
static const u8 sType0[] = _("Type the code from your other\ndevice: ····-····");
static const u8 sType8[] = _("Type the code from your other\ndevice: 4F7K-92QX");

// To the title's Press Start: presses skip the first two phases, and without an
// offer Press Start does nothing, so the callback settles there.
#define TO_TITLE \
    S_IDLE(60), S_KEY(START_BUTTON), S_IDLE(60), S_KEY(START_BUTTON), S_IDLE(200), S_DO(Mark)

UI_TEST("Host title gate: Press Start does nothing before an offer, then opens TITLE and DONE ok shows CONTINUE first", "title-ok", StartTitle, 1,
    S_DO(HasSave), TO_TITLE,
    S_KEY(START_BUTTON), S_IDLE(30), S_KEY(A_BUTTON), S_IDLE(60), S_DO(StillThere),
    S_OFFER(HOST_OFFER_ALL), S_KEY(START_BUTTON), S_UNTIL(Opened),
    S_AT(HOST_EXCHANGE_TITLE, 0, HOST_XS_HOST_TURN, 0),
    S_REPLY(HOST_KIND_WAIT, 0, sConnecting), S_IDLE(60), S_REPLY(HOST_KIND_WAIT, 0, sStill), S_IDLE(20),
    S_AT(HOST_EXCHANGE_TITLE, 1, HOST_XS_WAIT, 0),
    S_DONE(HOST_DONE_OK, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebSave), S_IDLE(4),
    S_AT(HOST_EXCHANGE_TITLE, 2, HOST_XS_CLOSED, 0));

UI_TEST("Host title gate: B in WAIT asks once, a late ok is refused and cancel returns to the title to try again", "title-cancel", StartTitle, 1,
    S_DO(HasNoSave), TO_TITLE, S_OFFER(HOST_OFFER_ALL), S_KEY(START_BUTTON), S_UNTIL(Opened),
    S_REPLY(HOST_KIND_WAIT, 0, sConnecting), S_IDLE(60), S_KEY(A_BUTTON), S_AT(HOST_EXCHANGE_TITLE, 1, HOST_XS_WAIT, 0),
    S_KEY(B_BUTTON), S_UNTIL(Answered), S_KEY(B_BUTTON), S_AT(HOST_EXCHANGE_TITLE, 2, HOST_XS_WAIT, HOST_ANSWER_NO),
    S_DONE(HOST_DONE_OK, 0, HOST_BAD_STATE), S_DONE(HOST_DONE_CANCELED, 0, HOST_OK),
    S_UNTIL(OnTitle), TO_TITLE, S_KEY(START_BUTTON), S_UNTIL(Opened), S_AT(HOST_EXCHANGE_TITLE, 0, HOST_XS_HOST_TURN, 0),
    S_REPLY(HOST_KIND_MESSAGE, 0, sFull), S_IDLE(120), S_AT(HOST_EXCHANGE_TITLE, 1, HOST_XS_PLAYER_TURN, 0),
    S_MASH(A_BUTTON, Answered), S_AT(HOST_EXCHANGE_TITLE, 2, HOST_XS_HOST_TURN, HOST_ANSWER_YES),
    S_DONE(HOST_DONE_FAILED, 0, HOST_OK), S_UNTIL(OnTitle));

UI_TEST("Host title gate: an idle host times out to the message, then the title", "title-timeout", StartTitle, 1,
    S_DO(HasSave), TO_TITLE, S_OFFER(HOST_OFFER_ALL), S_KEY(START_BUTTON), S_UNTIL(Opened),
    S_UNTIL(TimedOut), S_AT(HOST_EXCHANGE_TITLE, 0, HOST_XS_CLOSED, HOST_ANSWER_TIMEOUT), S_IDLE(120),
    S_MASH(A_BUTTON, OnTitle));

UI_TEST("Host title gate: DONE ok+CLOSE freezes the cartridge against every key", "title-close", StartTitle, 1,
    S_DO(HasSave), TO_TITLE, S_OFFER(HOST_OFFER_ALL), S_KEY(START_BUTTON), S_UNTIL(Opened),
    S_REPLY(HOST_KIND_WAIT, 0, sConnecting), S_IDLE(60), S_DO(Mark), S_DONE(HOST_DONE_OK, HOST_REPLY_CLOSE, HOST_OK),
    S_KEY(A_BUTTON), S_KEY(B_BUTTON), S_KEY(A_BUTTON | B_BUTTON | START_BUTTON | SELECT_BUTTON), S_IDLE(700), S_DO(Frozen));

UI_TEST("Host title gate: without the menu bit Press Start is native", "title-native", StartTitle, 1,
    S_DO(HasSave), S_DO(NoMenuCap), S_IDLE(60), S_MASH(START_BUTTON, MainMenu), S_DO(NativeSave), S_DO(NoExchange));

UI_TEST("Host main menu: PASSKEY and LINK CODE take the Mystery rows with a save", "menu-save", StartMainMenu, 1,
    S_DO(HasSave), S_OFFER(HOST_OFFER_ALL), S_UNTIL(MainMenu), S_DO(WebSave), S_IDLE(4),
    S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_IDLE(4), S_KEY(A_BUTTON), S_UNTIL(Opened),
    S_AT(HOST_EXCHANGE_PASSKEY, 0, HOST_XS_HOST_TURN, 0),
    S_REPLY(HOST_KIND_WAIT, 0, sWaitKey), S_IDLE(40), S_REPLY(HOST_KIND_CONFIRM, HOST_REPLY_DEFAULT_NO, sNoKey),
    S_IDLE(120), S_KEY(A_BUTTON), S_IDLE(120), S_KEY(A_BUTTON), S_UNTIL(Answered),
    S_AT(HOST_EXCHANGE_PASSKEY, 3, HOST_XS_HOST_TURN, HOST_ANSWER_NO),
    S_DONE(HOST_DONE_CANCELED, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebSaveOnPasskey),
    S_KEY(DPAD_DOWN), S_IDLE(4), S_KEY(A_BUTTON), S_UNTIL(Opened), S_AT(HOST_EXCHANGE_LINK_CODE, 0, HOST_XS_HOST_TURN, 0),
    S_REPLY(HOST_KIND_INPUT, 0, sType0), S_IDLE(60), S_REPLY(HOST_KIND_INPUT, 0, sType8), S_IDLE(10),
    S_KEY(START_BUTTON), S_KEY(SELECT_BUTTON), S_KEY(DPAD_UP), S_AT(HOST_EXCHANGE_LINK_CODE, 1, HOST_XS_PLAYER_TURN, 0),
    S_KEY(A_BUTTON), S_UNTIL(Answered), S_AT(HOST_EXCHANGE_LINK_CODE, 2, HOST_XS_HOST_TURN, HOST_ANSWER_YES),
    S_DONE(HOST_DONE_OK, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebSaveOnLink), S_IDLE(4));

UI_TEST("Host main menu: YES is reachable from DEFAULT_NO and ends in DONE ok+CLOSE", "menu-switch", StartMainMenu, 1,
    S_DO(HasSave), S_OFFER(HOST_OFFER_ALL), S_UNTIL(MainMenu), S_IDLE(4),
    S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(A_BUTTON), S_UNTIL(Opened),
    S_REPLY(HOST_KIND_CONFIRM, HOST_REPLY_DEFAULT_NO, sNoKey), S_IDLE(160), S_KEY(A_BUTTON), S_IDLE(120),
    S_KEY(DPAD_UP), S_KEY(A_BUTTON), S_UNTIL(Answered), S_AT(HOST_EXCHANGE_PASSKEY, 2, HOST_XS_HOST_TURN, HOST_ANSWER_YES),
    S_DO(Mark), S_DONE(HOST_DONE_OK, HOST_REPLY_CLOSE, HOST_OK), S_KEY(A_BUTTON), S_IDLE(60), S_DO(Frozen));

UI_TEST("Host main menu: without a save NEW GAME, OPTION, PASSKEY, LINK CODE", "menu-no-save", StartMainMenu, 1,
    S_DO(HasNoSave), S_OFFER(HOST_OFFER_ALL), S_UNTIL(MainMenu), S_DO(WebNoSave), S_IDLE(4),
    S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_IDLE(4), S_DO(WebNoSaveOnPasskey),
    S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_IDLE(4), S_DO(WebNoSaveOnLink),
    S_KEY(A_BUTTON), S_UNTIL(Opened), S_AT(HOST_EXCHANGE_LINK_CODE, 0, HOST_XS_HOST_TURN, 0),
    S_REPLY(HOST_KIND_INPUT, 0, sType0), S_IDLE(60), S_KEY(B_BUTTON), S_UNTIL(Answered),
    S_AT(HOST_EXCHANGE_LINK_CODE, 2, HOST_XS_HOST_TURN, HOST_ANSWER_NO),
    S_DONE(HOST_DONE_CANCELED, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebNoSaveOnLink));

UI_TEST("Host main menu: a passkey timeout returns to the same row with nothing changed", "menu-timeout", StartMainMenu, 1,
    S_DO(HasNoSave), S_OFFER(HOST_OFFER_ALL), S_UNTIL(MainMenu), S_IDLE(4), S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(A_BUTTON),
    S_UNTIL(Opened), S_REPLY(HOST_KIND_WAIT, 0, sWaitKey), S_UNTIL(Waiting), S_UNTIL(TimedOut), S_IDLE(120),
    S_MASH(A_BUTTON, MainMenu), S_DO(WebNoSaveOnPasskey));

UI_TEST("Host main menu: only the offered rows appear", "menu-partial", StartMainMenu, 1,
    S_DO(HasSave), S_OFFER(HOST_OFFER_TITLE_GATE | HOST_OFFER_PASSKEY), S_UNTIL(MainMenu), S_DO(WebSaveNoLink), S_DO(NoExchange));

UI_TEST("Host main menu: without the offer the menu is native", "menu-native", StartMainMenu, 1,
    S_DO(HasNoSave), S_OFFER(HOST_OFFER_TITLE_GATE), S_UNTIL(MainMenu), S_DO(NativeNoSave), S_DO(NoExchange));

// The menu keeps its cursor from the test before, so walk to the row by name.
#define OPEN_LOG_OUT \
    S_MASH(DPAD_DOWN, OnLogOut), S_IDLE(2), S_KEY(A_BUTTON), S_UNTIL(NoStartMenu)

UI_TEST("Host LOG OUT: saves, opens exchange 4 and DONE ok+RESET soft-resets", "logout-ok", StartNormalField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_DO(NormalLogOut), S_IDLE(4), OPEN_LOG_OUT,
    S_MASH(A_BUTTON, Opened), S_AT(HOST_EXCHANGE_LOG_OUT, 0, HOST_XS_HOST_TURN, 0), S_IDLE(10),
    S_REPLY(HOST_KIND_WAIT, 0, sStill), S_IDLE(20),
    S_DONE(HOST_DONE_OK, HOST_REPLY_RESET, HOST_OK), S_UNTIL(WasReset), S_DO(OneReset));

UI_TEST("Host LOG OUT: NO returns to the start menu with no exchange", "logout-no", StartNormalField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_IDLE(4), OPEN_LOG_OUT,
    S_MASH(B_BUTTON, StartMenu), S_DO(NormalLogOut), S_DO(NoExchange));

UI_TEST("Host LOG OUT: a save error shows the native message with no exchange and no reset", "logout-error", StartNormalField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(NoFlash), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_IDLE(4), OPEN_LOG_OUT,
    S_MASH(A_BUTTON, FieldFree), S_DO(NoExchange), S_DO(FlashBack));

UI_TEST("Host LOG OUT: a failed DONE and a timeout both reset, because the save is written", "logout-failed", StartNormalField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_IDLE(4), OPEN_LOG_OUT,
    S_MASH(A_BUTTON, Opened), S_DONE(HOST_DONE_FAILED, 0, HOST_OK), S_UNTIL(WasReset), S_DO(OneReset));

UI_TEST("Host LOG OUT: an idle host times out, shows the message and resets", "logout-timeout", StartNormalField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_IDLE(4), OPEN_LOG_OUT,
    S_MASH(A_BUTTON, Opened), S_UNTIL(TimedOut), S_IDLE(120), S_DO(NotReset), S_KEY(A_BUTTON), S_UNTIL(WasReset), S_DO(OneReset));

UI_TEST("Host LOG OUT: without the offer the normal and court menus keep SAVE", "logout-native", StartNormalField, 1,
    S_OFFER(HOST_OFFER_TITLE_GATE), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_DO(NormalSave));

UI_TEST("Host LOG OUT: the court menu has it, and a match hides it", "logout-court", StartCourtField, 1,
    S_OFFER(HOST_OFFER_ALL), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_DO(CourtLogOut), S_IDLE(4),
    S_KEY(B_BUTTON), S_UNTIL(FieldFree), S_DO(InMatch), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_DO(CourtMatch));

UI_TEST("Host LOG OUT: the court menu keeps SAVE without the offer", "logout-court-native", StartCourtField, 1,
    S_OFFER(HOST_OFFER_TITLE_GATE), S_DO(ShowStartMenu), S_UNTIL(StartMenu), S_DO(CourtSave));

// The same flow at 8x: one press is one answer, and the limits stay in VBlanks.
UI_TEST("Host platform at 8x: title, passkey row and idle limit behave as at 1x", "speed-8x", StartTitle, 8,
    S_DO(HasSave), TO_TITLE, S_OFFER(HOST_OFFER_ALL), S_KEY(START_BUTTON), S_UNTIL(Opened),
    S_REPLY(HOST_KIND_WAIT, 0, sConnecting), S_IDLE(400), S_AT(HOST_EXCHANGE_TITLE, 1, HOST_XS_WAIT, 0),
    S_DONE(HOST_DONE_OK, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebSave), S_IDLE(4),
    S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(DPAD_DOWN), S_KEY(A_BUTTON), S_UNTIL(Opened),
    S_REPLY(HOST_KIND_INPUT, 0, sType0), S_IDLE(20), S_KEY(B_BUTTON), S_UNTIL(Answered),
    S_AT(HOST_EXCHANGE_PASSKEY, 2, HOST_XS_HOST_TURN, HOST_ANSWER_NO),
    S_DONE(HOST_DONE_CANCELED, 0, HOST_OK), S_UNTIL(MainMenu), S_DO(WebSaveOnPasskey));
