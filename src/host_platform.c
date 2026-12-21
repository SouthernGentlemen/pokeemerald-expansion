#include "global.h"
#include "host_interface.h"
#include "host_platform.h"

// E07 platform menus, agreed at Sync 06 (host_platform.h). The exchange state
// lives here; the title, main and start menus call in to open exchanges, and
// one renderer draws host text in the standard message box wherever it runs.

#if HOST_INTERFACE || TESTING
#include "bg.h"
#include "gpu_regs.h"
#include "main.h"
#include "main_menu.h"
#include "menu.h"
#include "new_game.h"
#include "palette.h"
#include "save.h"
#include "scanline_effect.h"
#include "sound.h"
#include "sprite.h"
#include "string_util.h"
#include "strings.h"
#include "task.h"
#include "text.h"
#include "text_window.h"
#include "title_screen.h"
#include "window.h"
#include "constants/characters.h"
#include "constants/rgb.h"
#include "constants/songs.h"

#define MENU_CAPS (HOST_CAP_COMMANDS | HOST_CAP_MENU)
#define MESSAGE_WIDTH (27 * 8) // the standard message box (menu.c) in pixels
#define NO_ROW 0xFF

struct HostIdentity
{
    u32 otId;
    u8 name[PLAYER_NAME_LENGTH + 1];
    u8 gender, saveStatus, taken, pad;
};

struct HostPlatform
{
    u32 generation, actions, nextId;
    u32 exchangeId;
    u8 action, step, state, answer;
    u8 kind, flags, result, timedOut; // the screen on display; DONE's result and flags
    u16 serial;                        // changes whenever the screen or its text does
    u8 menuRow, trainerIdPending;
    u32 otId;
    u32 lastVblank, idle, hostTime;
    struct HostIdentity identity;
    u8 text[HOST_PLATFORM_TEXT];
};

static EWRAM_DATA struct HostPlatform sPlat = {0};
#if TESTING
EWRAM_DATA u32 gHostPlatformResets = 0;
#endif

static u32 ReadU32(const u8 *p)
{
    return p[0] | (p[1] << 8) | (p[2] << 16) | (p[3] << 24);
}

static void WriteU32(u8 *p, u32 v)
{
    p[0] = v;
    p[1] = v >> 8;
    p[2] = v >> 16;
    p[3] = v >> 24;
}

static u32 HostCaps(void)
{
    return *(volatile u32 *)&gHostMailbox.host.caps & gHostDescriptor.caps;
}

static bool32 ExchangeOpen(void)
{
    return sPlat.state == HOST_XS_HOST_TURN || sPlat.state == HOST_XS_PLAYER_TURN
        || sPlat.state == HOST_XS_WAIT || sPlat.state == HOST_XS_CLOSING;
}

// A reset clears EWRAM: the offer, the pending trainer ID and any exchange are gone.
void HostPlatform_Init(void)
{
    memset(&sPlat, 0, sizeof(sPlat));
    sPlat.menuRow = NO_ROW;
}

bool32 HostPlatform_Enabled(void)
{
    return (HostCaps() & MENU_CAPS) == MENU_CAPS;
}

bool32 HostPlatform_Offered(u32 offerBits)
{
    return HostPlatform_Enabled() && sPlat.generation != 0 && (sPlat.actions & offerBits);
}

// NameValid's set (plaza_field.h): space, 0-z and :-ü, plus \n and \p.
static bool32 CharValid(u32 c)
{
    return c == CHAR_SPACE || (c >= CHAR_0 && c <= CHAR_z) || (c >= CHAR_COLON && c <= CHAR_u_DIAERESIS)
        || c == CHAR_NEWLINE || c == CHAR_PROMPT_CLEAR;
}

// The text ends at its first EOS, exactly at n. Each line fits the message box
// and each paragraph has at most 2 lines.
static bool32 TextValid(const u8 *text, u32 n)
{
    u8 line[HOST_PLATFORM_TEXT];
    u32 len = 0, lines = 1;

    for (u32 i = 0; i < n; i++)
    {
        u32 c = text[i];
        if (c == EOS || c == CHAR_NEWLINE || c == CHAR_PROMPT_CLEAR)
        {
            line[len] = EOS;
            if (GetStringWidth(FONT_NORMAL, line, 0) > MESSAGE_WIDTH)
                return FALSE;
            len = 0;
            if (c == EOS)
                return i == n - 1;
            if (c == CHAR_PROMPT_CLEAR)
                lines = 1;
            else if (++lines > 2)
                return FALSE;
            continue;
        }
        if (!CharValid(c))
            return FALSE;
        line[len++] = c;
    }
    return FALSE; // no EOS
}

static void ShowScreen(u32 kind, u32 flags, const u8 *text)
{
    sPlat.kind = kind;
    sPlat.flags = flags;
    StringCopy(sPlat.text, text);
    sPlat.serial++;
}

// The engine never keeps reply text once the exchange is over.
static void Close(u32 result, u32 flags)
{
    sPlat.result = result;
    sPlat.flags = flags;
    sPlat.kind = HOST_KIND_DONE;
    sPlat.state = (result == HOST_DONE_OK && (flags & HOST_REPLY_CLOSE)) ? HOST_XS_CLOSING : HOST_XS_CLOSED;
    if (sPlat.state == HOST_XS_CLOSING)
        gSoftResetDisabled = TRUE; // no input, the reset buttons included; AgbMain clears it
    memset(sPlat.text, EOS, sizeof(sPlat.text));
    sPlat.serial++;
}

static void Timeout(void)
{
    sPlat.answer = HOST_ANSWER_TIMEOUT;
    sPlat.state = HOST_XS_CLOSED;
    sPlat.timedOut = TRUE;
    sPlat.kind = 0;
    memset(sPlat.text, EOS, sizeof(sPlat.text));
    sPlat.serial++;
}

// From HOST_TURN, or from WAIT before any B: a screen, a WAIT or the end.
static void HostTurnReply(u32 kind, u32 result, u32 flags, const u8 *text)
{
    sPlat.step++;
    sPlat.idle = 0;
    if (kind == HOST_KIND_DONE)
    {
        Close(result, flags);
        return;
    }
    sPlat.answer = HOST_ANSWER_NONE;
    sPlat.state = kind == HOST_KIND_WAIT ? HOST_XS_WAIT : HOST_XS_PLAYER_TURN;
    ShowScreen(kind, flags, text);
}

static u32 PlatformReply(const u8 *p, u16 len, u8 *reply, u16 *replyLen)
{
    u32 generation = ReadU32(p), id = ReadU32(p + 4);
    u32 step = p[8], kind = p[9], result = p[10], flags = p[11];
    const u8 *text = p + HOST_PLATFORM_HEADER;
    bool32 abort = kind == HOST_KIND_DONE && result != HOST_DONE_OK && flags == 0;

    // Payload.
    if (kind < HOST_KIND_MESSAGE || kind > HOST_KIND_DONE)
        return HOST_INVALID;
    if (kind == HOST_KIND_DONE ? result > HOST_DONE_FAILED : result != 0)
        return HOST_INVALID;
    if (flags & ~(HOST_REPLY_DEFAULT_NO | HOST_REPLY_CLOSE | HOST_REPLY_RESET))
        return HOST_INVALID;
    if ((flags & HOST_REPLY_DEFAULT_NO) && kind != HOST_KIND_CONFIRM)
        return HOST_INVALID;
    if ((flags & (HOST_REPLY_CLOSE | HOST_REPLY_RESET)) && !(kind == HOST_KIND_DONE && result == HOST_DONE_OK))
        return HOST_INVALID;
    if (!TextValid(text, len - HOST_PLATFORM_HEADER))
        return HOST_INVALID;
    // The flags an action allows, once the reply names this exchange.
    if (sPlat.exchangeId != 0 && generation == sPlat.generation && id == sPlat.exchangeId)
    {
        bool32 logOut = sPlat.action == HOST_EXCHANGE_LOG_OUT;
        if (logOut ? (flags & HOST_REPLY_CLOSE) != 0 : (flags & HOST_REPLY_RESET) != 0)
            return HOST_INVALID;
        if (logOut && kind == HOST_KIND_DONE && result == HOST_DONE_OK && !(flags & HOST_REPLY_RESET))
            return HOST_INVALID;
    }
    // Match.
    if (sPlat.exchangeId == 0 || generation != sPlat.generation || id != sPlat.exchangeId
     || sPlat.state == HOST_XS_NONE || sPlat.state == HOST_XS_CLOSED || step != sPlat.step)
        return HOST_STALE;
    // State.
    switch (sPlat.state)
    {
    case HOST_XS_HOST_TURN:
        HostTurnReply(kind, result, flags, text);
        break;
    case HOST_XS_PLAYER_TURN:
        if (kind == HOST_KIND_INPUT && sPlat.kind == HOST_KIND_INPUT)
            ShowScreen(kind, flags, text); // a refresh replaces the display text only
        else if (abort)
            HostTurnReply(kind, result, flags, text);
        else
            return HOST_BAD_STATE;
        break;
    case HOST_XS_WAIT:
        if (kind == HOST_KIND_WAIT)
        {
            sPlat.idle = 0; // a refresh
            ShowScreen(kind, flags, text);
        }
        else if (sPlat.answer == HOST_ANSWER_NONE || abort)
        {
            HostTurnReply(kind, result, flags, text);
        }
        else
        {
            return HOST_BAD_STATE; // after B only a refresh or a canceled/failed DONE
        }
        break;
    default: // CLOSING
        return HOST_BAD_STATE;
    }
    WriteU32(reply, sPlat.generation);
    WriteU32(reply + 4, sPlat.exchangeId);
    reply[8] = sPlat.step;
    reply[9] = sPlat.state;
    reply[10] = reply[11] = 0;
    *replyLen = HOST_PLATFORM_REPLY;
    return HOST_OK;
}

static u32 Offer(const u8 *p, u8 *reply, u16 *replyLen)
{
    u32 generation = ReadU32(p), actions = ReadU32(p + 4);

    if (generation == 0 || (actions & ~HOST_OFFER_ALL))
        return HOST_INVALID;
    if (ExchangeOpen())
        return HOST_BAD_STATE;
    if (generation != sPlat.generation)
    {
        // A new generation starts its exchange ids at 1 and shows no older exchange.
        sPlat.generation = generation;
        sPlat.nextId = 1;
        sPlat.exchangeId = 0;
        sPlat.action = sPlat.step = sPlat.state = sPlat.answer = 0;
        sPlat.kind = sPlat.flags = sPlat.result = sPlat.timedOut = 0;
    }
    sPlat.actions = actions;
    WriteU32(reply, generation);
    WriteU32(reply + 4, actions);
    *replyLen = HOST_OFFER_SIZE;
    return HOST_OK;
}

static u32 TrainerId(const u8 *p, u8 *reply, u16 *replyLen)
{
    if (p[4] != 1 || p[5] || p[6] || p[7])
        return HOST_INVALID;
    sPlat.otId = ReadU32(p);
    sPlat.trainerIdPending = TRUE;
    memcpy(reply, p, HOST_TRAINER_ID_SIZE);
    *replyLen = HOST_TRAINER_ID_SIZE;
    return HOST_OK;
}

// What the boot save holds; a save that did not load reports no trainer.
void HostPlatform_SnapshotIdentity(void)
{
    struct HostIdentity *id = &sPlat.identity;
    u32 i;

    memset(id, 0, sizeof(*id));
    memset(id->name, EOS, sizeof(id->name));
    id->saveStatus = gSaveFileStatus;
    id->taken = TRUE;
    if (gSaveFileStatus != SAVE_STATUS_OK && gSaveFileStatus != SAVE_STATUS_ERROR)
        return;
    id->otId = GetTrainerId(gSaveBlock2Ptr->playerTrainerId);
    for (i = 0; i < PLAYER_NAME_LENGTH && gSaveBlock2Ptr->playerName[i] != EOS; i++)
        id->name[i] = gSaveBlock2Ptr->playerName[i];
    id->gender = gSaveBlock2Ptr->playerGender;
}

static u32 Identity(u8 *reply, u16 *replyLen)
{
    const struct HostIdentity *id = &sPlat.identity;

    if (!id->taken)
        HostPlatform_SnapshotIdentity();
    WriteU32(reply, id->otId);
    memcpy(reply + 4, id->name, sizeof(id->name));
    reply[12] = id->gender;
    reply[13] = id->saveStatus;
    reply[14] = sPlat.trainerIdPending;
    reply[15] = 0;
    *replyLen = HOST_IDENTITY_REPLY;
    return HOST_OK;
}

// host_interface.c has checked COMMANDS and copied len payload bytes.
// Order: length 2, capability 3, payload 4, match 5, state 3.
u32 HostPlatform_Command(u16 id, u16 len, const u8 *p, u8 *reply, u16 *replyLen, u32 caps)
{
    switch (id)
    {
    case HOST_CMD_OFFER:
        if (len != HOST_OFFER_SIZE)
            return HOST_BAD_LENGTH;
        if (!(caps & HOST_CAP_MENU))
            return HOST_BAD_STATE;
        return Offer(p, reply, replyLen);
    case HOST_CMD_PLATFORM_REPLY:
        if (len < HOST_PLATFORM_MIN || len > HOST_PLATFORM_MAX)
            return HOST_BAD_LENGTH;
        if (!(caps & HOST_CAP_MENU))
            return HOST_BAD_STATE;
        return PlatformReply(p, len, reply, replyLen);
    case HOST_CMD_TRAINER_ID:
        if (len != HOST_TRAINER_ID_SIZE)
            return HOST_BAD_LENGTH;
        if (!(caps & HOST_CAP_MENU))
            return HOST_BAD_STATE;
        return TrainerId(p, reply, replyLen);
    case HOST_CMD_IDENTITY:
        if (len != 0)
            return HOST_BAD_LENGTH;
        if (!(caps & HOST_CAP_MENU))
            return HOST_BAD_STATE;
        return Identity(reply, replyLen);
    }
    return HOST_BAD_ID;
}

// Once per main loop pass. Only HOST_TURN and WAIT are timed, in VBlanks.
void HostPlatform_Tick(u32 caps)
{
    u32 now = gHostCounters.vblanks;
    u32 delta = now - sPlat.lastVblank;

    (void)caps;
    sPlat.lastVblank = now;
    if (sPlat.state != HOST_XS_HOST_TURN && sPlat.state != HOST_XS_WAIT)
        return;
    sPlat.idle += delta;
    sPlat.hostTime += delta;
    if (sPlat.idle >= HOST_IDLE_VBLANKS || sPlat.hostTime >= HOST_CAP_VBLANKS)
        Timeout();
}

void HostPlatform_Snapshot(struct HostExchangeSnapshot *out)
{
    out->generation = sPlat.generation;
    out->exchangeId = sPlat.exchangeId;
    out->action = sPlat.action;
    out->step = sPlat.step;
    out->state = sPlat.state;
    out->answer = sPlat.answer;
}

// The next NEW GAME uses the host's ID once, in place of the random one.
bool32 HostPlatform_ConsumeTrainerId(u32 *otId)
{
    bool32 use = sPlat.trainerIdPending && HostPlatform_Enabled();

    if (use)
        *otId = sPlat.otId;
    sPlat.trainerIdPending = FALSE;
    sPlat.otId = 0;
    return use;
}

bool32 HostPlatform_Open(u32 action)
{
    if (!HostPlatform_Enabled() || sPlat.generation == 0 || ExchangeOpen())
        return FALSE;
    sPlat.exchangeId = sPlat.nextId++;
    if (sPlat.nextId == 0)
        sPlat.nextId = 1;
    sPlat.action = action;
    sPlat.step = 0;
    sPlat.state = HOST_XS_HOST_TURN;
    sPlat.answer = HOST_ANSWER_NONE;
    sPlat.kind = sPlat.flags = sPlat.result = sPlat.timedOut = 0;
    sPlat.idle = sPlat.hostTime = 0;
    sPlat.lastVblank = gHostCounters.vblanks;
    memset(sPlat.text, EOS, sizeof(sPlat.text));
    sPlat.serial++;
    return TRUE;
}

// A player answer adds 1 to step. PLAYER_TURN returns to HOST_TURN; B in WAIT stays in WAIT.
void HostPlatform_Answer(u32 answer)
{
    if (sPlat.state == HOST_XS_PLAYER_TURN)
    {
        sPlat.step++;
        sPlat.answer = answer;
        sPlat.state = HOST_XS_HOST_TURN;
        sPlat.idle = 0;
    }
    else if (sPlat.state == HOST_XS_WAIT && answer == HOST_ANSWER_NO && sPlat.answer == HOST_ANSWER_NONE)
    {
        sPlat.step++;
        sPlat.answer = answer;
    }
}

bool8 HostPlatform_WorldGuide(void)
{
    return HostPlatform_Offered(HOST_OFFER_WORLD_GUIDE);
}

u32 HostPlatform_TitleMode(void)
{
    if (!HostPlatform_Enabled())
        return HOST_TITLE_NATIVE;
    if (sPlat.generation == 0 || ExchangeOpen())
        return HOST_TITLE_IGNORE; // R7: no admission yet, so Press Start does nothing
    if (sPlat.actions & HOST_OFFER_TITLE_GATE)
        return HOST_TITLE_GATE;
    return HOST_TITLE_NATIVE;
}

u32 HostPlatform_MainMenuRow(void)
{
    u32 row = sPlat.menuRow;
    sPlat.menuRow = NO_ROW;
    return row;
}

void HostPlatform_Reset(void)
{
#if TESTING
    gHostPlatformResets++;
    SetMainCallback2(NULL);
#else
    DoSoftReset();
#endif
}

// ---- The renderer: window 0 is the standard message box. ----

enum DialogStage
{
    DLG_IDLE,       // nothing new to draw or read
    DLG_PRINTING,   // MESSAGE or CONFIRM text still printing
    DLG_READY,      // printed; input from the next frame
    DLG_YES_NO,     // CONFIRM's menu is open
    DLG_TIMEOUT,    // the native timeout message
    DLG_TIMEOUT_READY,
};

struct HostDialog
{
    u16 serial;
    u8 stage, frame;
};

static EWRAM_DATA struct HostDialog sDialog = {0};

static void DrawFrame(void)
{
    if (!sDialog.frame)
    {
        LoadMessageBoxAndFrameGfx(0, TRUE);
        sDialog.frame = TRUE;
    }
}

static void CloseYesNo(void)
{
    if (sDialog.stage == DLG_YES_NO)
        EraseYesNoWindow();
}

static void PrintMessage(const u8 *text)
{
    DrawFrame();
    FillWindowPixelBuffer(0, PIXEL_FILL(1));
    StringCopy(gStringVar4, text);
    gTextFlags.autoScroll = FALSE; // a battle can leave it on; the player turns the pages (R8)
    AddTextPrinterForMessage(TRUE);
    sDialog.stage = DLG_PRINTING;
}

// WAIT and INPUT draw at once and wait for no paragraph press, so only the
// final paragraph shows.
static void DrawAtOnce(const u8 *text)
{
    const u8 *start = text;
    for (const u8 *c = text; *c != EOS; c++)
        if (*c == CHAR_PROMPT_CLEAR)
            start = c + 1;
    DrawFrame();
    FillWindowPixelBuffer(0, PIXEL_FILL(1));
    AddTextPrinterParameterized2(0, FONT_NORMAL, start, TEXT_SKIP_DRAW, NULL, TEXT_COLOR_DARK_GRAY, TEXT_COLOR_WHITE, TEXT_COLOR_LIGHT_GRAY);
    CopyWindowToVram(0, COPYWIN_FULL);
    sDialog.stage = DLG_IDLE;
}

void HostDialog_Begin(void)
{
    memset(&sDialog, 0, sizeof(sDialog));
    sDialog.serial = sPlat.serial - 1; // draw whatever is on screen now
}

// For screens that already show a message box on window 0 (the field save flow).
static void HostDialog_BeginOverMessage(void)
{
    HostDialog_Begin();
    sDialog.frame = TRUE;
}

static u32 Finish(void)
{
    CloseYesNo();
    sDialog.stage = DLG_IDLE;
    if (sPlat.action == HOST_EXCHANGE_LOG_OUT)
        return HOST_DIALOG_RESET; // the save is written: any end resets
    if (sPlat.state == HOST_XS_CLOSING)
        return HOST_DIALOG_CLOSING;
    return sPlat.result == HOST_DONE_OK ? HOST_DIALOG_OK : HOST_DIALOG_FAILED;
}

u32 HostDialog_Run(void)
{
    bool32 printing;

    RunTextPrinters();
    printing = IsTextPrinterActiveOnWindow(0);

    if (sDialog.stage == DLG_TIMEOUT || sDialog.stage == DLG_TIMEOUT_READY)
    {
        if (sDialog.stage == DLG_TIMEOUT)
        {
            if (!printing)
                sDialog.stage = DLG_TIMEOUT_READY;
            return HOST_DIALOG_RUNNING;
        }
        if (!JOY_NEW(A_BUTTON | B_BUTTON))
            return HOST_DIALOG_RUNNING;
        return sPlat.action == HOST_EXCHANGE_LOG_OUT ? HOST_DIALOG_RESET : HOST_DIALOG_FAILED;
    }
    if (sPlat.timedOut)
    {
        CloseYesNo();
        PrintMessage(gText_HostConnectionTimedOut);
        sDialog.stage = DLG_TIMEOUT;
        return HOST_DIALOG_RUNNING;
    }
    if (sPlat.state == HOST_XS_CLOSED || sPlat.state == HOST_XS_CLOSING)
        return Finish();

    if (sDialog.serial != sPlat.serial)
    {
        sDialog.serial = sPlat.serial;
        if (sPlat.state == HOST_XS_PLAYER_TURN || sPlat.state == HOST_XS_WAIT)
        {
            CloseYesNo();
            if (sPlat.kind == HOST_KIND_MESSAGE || sPlat.kind == HOST_KIND_CONFIRM)
                PrintMessage(sPlat.text);
            else
                DrawAtOnce(sPlat.text);
            return HOST_DIALOG_RUNNING;
        }
    }

    if (sPlat.state == HOST_XS_WAIT)
    {
        if (JOY_NEW(B_BUTTON) && sPlat.answer == HOST_ANSWER_NONE)
            HostPlatform_Answer(HOST_ANSWER_NO);
        return HOST_DIALOG_RUNNING;
    }
    if (sPlat.state != HOST_XS_PLAYER_TURN)
        return HOST_DIALOG_RUNNING;

    switch (sDialog.stage)
    {
    case DLG_PRINTING:
        if (!printing)
            sDialog.stage = DLG_READY; // the press that finished printing is not an answer
        break;
    case DLG_READY:
        if (sPlat.kind == HOST_KIND_CONFIRM)
        {
            DisplayYesNoMenuWithDefault((sPlat.flags & HOST_REPLY_DEFAULT_NO) ? 1 : 0);
            sDialog.stage = DLG_YES_NO;
        }
        else if (JOY_NEW(A_BUTTON))
        {
            sDialog.stage = DLG_IDLE;
            HostPlatform_Answer(HOST_ANSWER_YES);
        }
        else if (JOY_NEW(B_BUTTON))
        {
            sDialog.stage = DLG_IDLE;
            HostPlatform_Answer(HOST_ANSWER_NO);
        }
        break;
    case DLG_YES_NO:
        switch (Menu_ProcessInputNoWrapClearOnChoose())
        {
        case 0:
            sDialog.stage = DLG_IDLE;
            HostPlatform_Answer(HOST_ANSWER_YES);
            break;
        case 1:
        case MENU_B_PRESSED:
            sDialog.stage = DLG_IDLE;
            HostPlatform_Answer(HOST_ANSWER_NO);
            break;
        }
        break;
    default: // INPUT reads only A and B
        if (sPlat.kind != HOST_KIND_INPUT)
            break;
        if (JOY_NEW(A_BUTTON))
            HostPlatform_Answer(HOST_ANSWER_YES);
        else if (JOY_NEW(B_BUTTON))
            HostPlatform_Answer(HOST_ANSWER_NO);
        break;
    }
    return HOST_DIALOG_RUNNING;
}

// ---- The dialog screen for TITLE, PASSKEY and LINK_CODE. ----

enum ScreenStage
{
    SCREEN_RUN,
    SCREEN_FADE_OUT,
    SCREEN_FROZEN, // CLOSING: no input, no flash writes, until the host closes the cartridge
};

struct HostScreen
{
    u8 stage;
    MainCallback next;
};

static EWRAM_DATA struct HostScreen sScreen = {0};

static const struct BgTemplate sDialogBgTemplates[] =
{
    {
        .bg = 0,
        .charBaseIndex = 0,
        .mapBaseIndex = 31,
        .screenSize = 0,
        .paletteMode = 0,
        .priority = 0,
        .baseTile = 0,
    },
};

static void VBlankCB_HostDialog(void)
{
    LoadOam();
    ProcessSpriteCopyRequests();
    TransferPlttBuffer();
}

static void CB2_HostDialogScreen(void)
{
    RunTasks();
    AnimateSprites();
    BuildOamBuffer();
    UpdatePaletteFade();

    switch (sScreen.stage)
    {
    case SCREEN_RUN:
        if (gPaletteFade.active)
            break;
        switch (HostDialog_Run())
        {
        case HOST_DIALOG_RUNNING:
            break;
        case HOST_DIALOG_CLOSING:
            sScreen.stage = SCREEN_FROZEN;
            break;
        case HOST_DIALOG_OK:
            sScreen.next = CB2_InitMainMenu;
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            sScreen.stage = SCREEN_FADE_OUT;
            break;
        default: // failed, canceled or timed out
            sScreen.next = sPlat.action == HOST_EXCHANGE_TITLE ? CB2_InitTitleScreen : CB2_InitMainMenu;
            BeginNormalPaletteFade(PALETTES_ALL, 0, 0, 16, RGB_BLACK);
            sScreen.stage = SCREEN_FADE_OUT;
            break;
        }
        break;
    case SCREEN_FADE_OUT:
        if (gPaletteFade.active)
            break;
        FreeAllWindowBuffers();
        SetMainCallback2(sScreen.next);
        break;
    case SCREEN_FROZEN:
        break;
    }
}

static void InitDialogScreen(u16 fadeColor)
{
    SetVBlankCallback(NULL);
    SetGpuReg(REG_OFFSET_DISPCNT, 0);
    SetGpuReg(REG_OFFSET_BG0HOFS, 0);
    SetGpuReg(REG_OFFSET_BG0VOFS, 0);
    SetGpuReg(REG_OFFSET_WIN0H, 0);
    SetGpuReg(REG_OFFSET_WIN0V, 0);
    SetGpuReg(REG_OFFSET_WININ, 0);
    SetGpuReg(REG_OFFSET_WINOUT, 0);
    SetGpuReg(REG_OFFSET_BLDCNT, 0);
    SetGpuReg(REG_OFFSET_BLDALPHA, 0);
    SetGpuReg(REG_OFFSET_BLDY, 0);
    DmaFill16(3, 0, (void *)VRAM, VRAM_SIZE);
    DmaFill32(3, 0, (void *)OAM, OAM_SIZE);
    DmaFill16(3, 0, (void *)PLTT, PLTT_SIZE);
    ResetPaletteFade();
    ScanlineEffect_Stop();
    ResetTasks();
    ResetSpriteData();
    FreeAllSpritePalettes();
    ResetBgsAndClearDma3BusyFlags(0);
    InitBgsFromTemplates(0, sDialogBgTemplates, ARRAY_COUNT(sDialogBgTemplates));
    InitStandardTextBoxWindows();
    InitTextBoxGfxAndPrinters();
    gPlttBufferUnfaded[0] = gPlttBufferFaded[0] = RGB_BLACK;
    BeginNormalPaletteFade(PALETTES_ALL, 0, 16, 0, fadeColor);
    EnableInterrupts(INTR_FLAG_VBLANK);
    SetVBlankCallback(VBlankCB_HostDialog);
    SetGpuReg(REG_OFFSET_DISPCNT, DISPCNT_MODE_0 | DISPCNT_OBJ_ON | DISPCNT_OBJ_1D_MAP);
    ShowBg(0);
    memset(&sScreen, 0, sizeof(sScreen));
    HostDialog_Begin();
    SetMainCallback2(CB2_HostDialogScreen);
}

// The title screen opened the TITLE exchange on Press Start and began a fade to white.
void CB2_HostTitleGate(void)
{
    if (!UpdatePaletteFade())
        InitDialogScreen(RGB_WHITEALPHA);
}

static void CB2_HostMenuExchange(void)
{
    InitDialogScreen(RGB_BLACK);
}

// The main menu has faded out, cleared its windows and freed their buffers.
void HostPlatform_StartMenuExchange(u32 action, u32 row)
{
    sPlat.menuRow = row;
    if (HostPlatform_Open(action))
        SetMainCallback2(CB2_HostMenuExchange);
    else
        SetMainCallback2(CB2_InitMainMenu);
}

// ---- LOG OUT in the start menu: the save is written and its message is on window 0. ----

void HostPlatform_BeginLogOut(void)
{
    HostDialog_BeginOverMessage();
    if (!HostPlatform_Open(HOST_EXCHANGE_LOG_OUT))
        HostPlatform_Reset(); // R5: the save is written, so log out without a host
}

#endif // HOST_INTERFACE || TESTING
