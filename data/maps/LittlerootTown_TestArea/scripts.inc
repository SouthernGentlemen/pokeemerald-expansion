LittlerootTown_TestArea_MapScripts::
	.byte 0

LittlerootTown_TestArea_EventScript_Return::
	lockall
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
	.string "{DPAD_LEFTRIGHT} Browse    L/R Skip 10\n"
	.string "{A_BUTTON} Pick     {B_BUTTON} Cancel$"

LittlerootTown_TestArea_EventScript_PC::
	lockall
	playse SE_PC_ON
	setmetatile 8, 5, METATILE_Building_PC_On, TRUE
	special DrawWholeMapView
	playse SE_PC_LOGIN
	msgbox gText_StorageSystemOpened
	@ The storage menu re-enables this script when the player logs off.
	special ShowPokemonStorageSystemPC
	playse SE_PC_OFF
	setmetatile 8, 5, METATILE_Building_PC_Off, TRUE
	special DrawWholeMapView
	releaseall
	end

LittlerootTown_TestArea_EventScript_EVTrainer::
	lock
	faceplayer
	msgbox LittlerootTown_TestArea_Text_Train
	special ChoosePartyMon
	goto_if_ge VAR_0x8004, PARTY_SIZE, LittlerootTown_TestArea_EventScript_Done
	special IsSelectedMonEgg
	goto_if_eq VAR_RESULT, TRUE, LittlerootTown_TestArea_EventScript_Egg
	special ShowTestEVEditor
	goto_if_eq VAR_RESULT, FALSE, LittlerootTown_TestArea_EventScript_Done
	msgbox LittlerootTown_TestArea_Text_Trained
LittlerootTown_TestArea_EventScript_Done:
	release
	end

LittlerootTown_TestArea_EventScript_Egg:
	msgbox LittlerootTown_TestArea_Text_Egg
	goto LittlerootTown_TestArea_EventScript_Done

LittlerootTown_TestArea_Text_Train:
	.string "I can train or reset EVs for free!\n"
	.string "Which POKéMON should we train?$"

LittlerootTown_TestArea_Text_Trained:
	.string "Training complete! Come back\n"
	.string "anytime to change those EVs.$"

LittlerootTown_TestArea_Text_Egg:
	.string "That EGG needs to hatch first!$"
