LittlerootTown_TestArea_MapScripts::
	.byte 0

LittlerootTown_TestArea_EventScript_Return::
	lockall
	special PlazaGate
	goto_if_ne VAR_RESULT, 0, LittlerootTown_TestArea_EventScript_Gate
	msgbox LittlerootTown_TestArea_Text_Return, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, LittlerootTown_TestArea_EventScript_Cancel
	warpteleport MAP_LITTLEROOT_TOWN, 17, 3
	waitstate
LittlerootTown_TestArea_EventScript_Cancel::
	releaseall
	end

LittlerootTown_TestArea_Text_Return:
	.string "Teleport back to LITTLEROOT TOWN?$"

LittlerootTown_TestArea_EventScript_Stylist::
	lock
	faceplayer
	message LittlerootTown_TestArea_Text_Look
	waitmessage
	special ShowTrainerLookMenu
	release
	end

LittlerootTown_TestArea_Text_Look:
	.string "{DPAD_LEFTRIGHT} Browse    L/R Skip 2\n"
	.string "{A_BUTTON} Pick     {B_BUTTON} Cancel$"

LittlerootTown_TestArea_EventScript_PC::
	lockall
	playse SE_PC_ON
	setmetatile 11, 19, METATILE_Building_PC_On, TRUE
	special DrawWholeMapView
	playse SE_PC_LOGIN
	msgbox gText_StorageSystemOpened
	@ The storage menu re-enables this script when the player logs off.
	special ShowPokemonStorageSystemPC
	playse SE_PC_OFF
	setmetatile 11, 19, METATILE_Building_PC_Off, TRUE
	special DrawWholeMapView
	releaseall
	end

LittlerootTown_TestArea_EventScript_Teams::
	lock
	faceplayer
	setvar VAR_0x8004, 1
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Equipment::
	lock
	faceplayer
	setvar VAR_0x8004, 2
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Stones::
	lock
	faceplayer
	setvar VAR_0x8004, 3
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Crystals::
	lock
	faceplayer
	setvar VAR_0x8004, 4
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Berries::
	lock
	faceplayer
	setvar VAR_0x8004, 5
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Supplies::
	lock
	faceplayer
	setvar VAR_0x8004, 6
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_TMs::
	lock
	faceplayer
	setvar VAR_0x8004, 7
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Natures::
	lock
	faceplayer
	setvar VAR_0x8004, 8
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Training::
	lock
	faceplayer
	setvar VAR_0x8004, 9
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Moves::
	lock
	faceplayer
	setvar VAR_0x8004, 10
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Abilities::
	lock
	faceplayer
	setvar VAR_0x8004, 11
	special ShowPlazaMenu
	release
	end

LittlerootTown_TestArea_EventScript_Gate::
	lockall
	special PlazaGate
#if HOST_INTERFACE || TESTING
	goto_if_eq VAR_RESULT, 3, Plaza_Busy
#endif
	goto_if_ne VAR_RESULT, 0, Plaza_Exit
	getplayerxy VAR_0x8006, VAR_0x8007
	goto_if_lt VAR_0x8007, PLAZA_LOBBY_Y, Plaza_Lobby
	msgbox Plaza_CheckInText, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, LittlerootTown_TestArea_EventScript_Cancel
#if HOST_INTERFACE || TESTING
	special PlazaGate
	goto_if_eq VAR_RESULT, 3, Plaza_Busy
#endif
	setvar VAR_0x8004, 0
	special ShowPlazaMenu
	goto_if_eq VAR_RESULT, 0, LittlerootTown_TestArea_EventScript_Cancel
	warp MAP_LITTLEROOT_TOWN_TEST_AREA, PLAZA_COURT_ENTRY_X, PLAZA_COURT_ENTRY_Y
	waitstate
	end

Plaza_Exit:
	goto_if_ne VAR_RESULT, 2, Plaza_Return
	msgbox Plaza_SaveText, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, Plaza_Return
#if HOST_INTERFACE || TESTING
	special PlazaGate
	goto_if_eq VAR_RESULT, 3, Plaza_Busy
#endif
	setvar VAR_0x8004, 12
	special ShowPlazaMenu
	goto_if_eq VAR_RESULT, 0, LittlerootTown_TestArea_EventScript_Cancel
Plaza_Return:
	msgbox Plaza_ReturnText, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, LittlerootTown_TestArea_EventScript_Cancel
#if HOST_INTERFACE || TESTING
	special PlazaGate
	goto_if_eq VAR_RESULT, 3, Plaza_Busy
#endif
	setvar VAR_0x8004, 13
	special ShowPlazaMenu
	goto_if_eq VAR_RESULT, 0, Plaza_Error
Plaza_Lobby:
	warp MAP_LITTLEROOT_TOWN_TEST_AREA, PLAZA_LOBBY_ENTRY_X, PLAZA_LOBBY_ENTRY_Y
	waitstate
	end
Plaza_Error:
	msgbox Plaza_ErrorText, MSGBOX_DEFAULT
	goto LittlerootTown_TestArea_EventScript_Cancel
#if HOST_INTERFACE || TESTING
@ A staged lineup or a match holds the party until FINISH or ABORT (PlazaGate 3).
Plaza_Busy:
	msgbox Plaza_BusyText, MSGBOX_DEFAULT
	goto LittlerootTown_TestArea_EventScript_Cancel
#endif
Plaza_CheckInText:
	.string "Store your party in the Check-in Box\n"
	.string "and choose six Lv. 100 rentals?$"
Plaza_ReturnText:
	.string "Return rentals and withdraw your\n"
	.string "original party? Unsaved edits expire.$"
Plaza_SaveText:
	.string "Save your edited team first?$"
Plaza_ErrorText:
	.string "Check-in Box error. Your backup\n"
	.string "has been kept. Exit is locked.$"
#if HOST_INTERFACE || TESTING
Plaza_BusyText:
	.string "A match is in progress.$"
#endif

@ The Shared-world line appears only when the host offers WORLD_GUIDE (E07).
Plaza_Guide::
	lockall
	msgbox Plaza_GuideText, MSGBOX_DEFAULT
#if HOST_INTERFACE || TESTING
	specialvar VAR_RESULT, HostPlatform_WorldGuide
	goto_if_eq VAR_RESULT, FALSE, Plaza_GuideLocal
	msgbox Plaza_GuideWorldText, MSGBOX_DEFAULT
	releaseall
	end

Plaza_GuideLocal:
#endif
	msgbox Plaza_GuideLocalText, MSGBOX_DEFAULT
	releaseall
	end

Plaza_GuideText:
	.string "BATTLE PLAZA   /   Lv. 100 Singles\n"
	.string "Check in at the center gate.\p"
	.string "Your party stays in the Check-in Box.\n"
	.string "Use the same gate to get it back.\p"
	.string "North: Held items, Megas and Z.\n"
	.string "West: Berries, TMs and Stylist.\p"
	.string "East: Supplies, Natures, EVs and IVs.\n"
	.string "South: Moves, Teams and Abilities.$"

#if HOST_INTERFACE || TESTING
Plaza_GuideWorldText:
	.string "Challenge a trainer in Shared world.\n"
	.string "Ban one, then pick three. Lead first!$"
#endif

Plaza_GuideLocalText:
	.string "Ban one, then pick three. Lead first!$"
