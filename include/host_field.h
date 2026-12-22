#ifndef GUARD_HOST_FIELD_H
#define GUARD_HOST_FIELD_H

#include "host_interface.h"

// E08 read-only views (src/host_field.c). They use the existing command and
// reply regions and capability bits. A ROM without them replies HOST_BAD_ID.

// FIELD_VIEW 0x0026: len 0, needs HOST_CAP_SESSION. Always HOST_OK after that.
// Outside the field (title, battle, bag...) everything is 0 and both texts are EOS.
#define HOST_FIELD_FLAGS     0  // u8, below
#define HOST_FIELD_FACING    1  // u8 enum Direction: 1 down, 2 up, 3 left, 4 right
#define HOST_FIELD_FRAME     2  // u8 image index in the graphics' picture table
#define HOST_FIELD_FLIP      3  // u8 1 when drawn mirrored
#define HOST_FIELD_SX        4  // s16 left edge of the image on the 240x160 screen
#define HOST_FIELD_SY        6  // s16 top edge
#define HOST_FIELD_WIDTH     8  // u8 pixels
#define HOST_FIELD_HEIGHT    9  // u8 pixels
#define HOST_FIELD_GRAPHICS  10 // u16 graphics ID on screen: a bike or surfing differs from the look
#define HOST_FIELD_NAME      12 // u8[8] trainer name, game charset, EOS-padded
#define HOST_FIELD_NAME_LEN  8
#define HOST_FIELD_LABEL     20 // u8[24] map section name, game charset, EOS-padded
#define HOST_FIELD_LABEL_LEN 24
#define HOST_FIELD_VIEW_REPLY 48 // the last 4 bytes are 0

#define HOST_FIELD_LOADED      (1 << 0) // in the field
#define HOST_FIELD_FREE        (1 << 1) // no script or lock, standing still: a pending battle would start
#define HOST_FIELD_DUEL_READY  (1 << 2) // FIELD_START would pass its state check
#define HOST_FIELD_COURT_READY (1 << 3) // LINEUP would pass its state check
#define HOST_FIELD_AVATAR      (1 << 4) // bytes 1-11 describe a drawn avatar; they are 0 otherwise

// RENTALS 0x0011: len 4 (u8 first 0 or 3, u8[3] zero), needs HOST_CAP_ROSTER.
// Reply: first, count 3, dirty, 0, u32 FNV-1a of all 168 build bytes (equal in
// both chunks unless an edit fell between them), then 3 v1 rental records.
#define HOST_RENTALS_SIZE  4
#define HOST_RENTALS_COUNT 3
#define HOST_RENTALS_CHECK 4
#define HOST_RENTALS_ROWS  8
#define HOST_RENTALS_REPLY 92

#if HOST_INTERFACE || TESTING
u32 HostField_View(const u8 *payload, u8 *reply, u16 *replyLen);
u32 HostField_Rentals(const u8 *payload, u8 *reply, u16 *replyLen);
#endif

#endif // GUARD_HOST_FIELD_H
