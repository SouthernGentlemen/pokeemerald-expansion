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
	msgbox LittlerootTown_TestArea_Text_TestPC
LittlerootTown_TestArea_EventScript_List:
	closemessage
	special ShowTestPC
	goto_if_ge VAR_RESULT, PARTY_SIZE, LittlerootTown_TestArea_EventScript_Off
	copyvar VAR_0x8008, VAR_RESULT
	specialvar VAR_RESULT, BufferTestPCSlot
	goto_if_eq VAR_RESULT, FALSE, LittlerootTown_TestArea_EventScript_Deposit
	getpartysize
	goto_if_ge VAR_RESULT, PARTY_SIZE, LittlerootTown_TestArea_EventScript_Swap
	msgbox LittlerootTown_TestArea_Text_Withdraw, MSGBOX_YESNO
	goto_if_eq VAR_RESULT, NO, LittlerootTown_TestArea_EventScript_List
	setvar VAR_0x8004, PARTY_SIZE
	goto LittlerootTown_TestArea_EventScript_Transfer

LittlerootTown_TestArea_EventScript_Deposit:
	msgbox LittlerootTown_TestArea_Text_Deposit
	goto LittlerootTown_TestArea_EventScript_Choose

LittlerootTown_TestArea_EventScript_Swap:
	msgbox LittlerootTown_TestArea_Text_Swap
LittlerootTown_TestArea_EventScript_Choose:
	special ChoosePartyMon
	goto_if_ge VAR_0x8004, PARTY_SIZE, LittlerootTown_TestArea_EventScript_List
LittlerootTown_TestArea_EventScript_Transfer:
	specialvar VAR_RESULT, TransferTestPCMon
	goto_if_eq VAR_RESULT, FALSE, LittlerootTown_TestArea_EventScript_Blocked
	playse SE_PC_LOGIN
	goto LittlerootTown_TestArea_EventScript_List

LittlerootTown_TestArea_EventScript_Blocked:
	msgbox LittlerootTown_TestArea_Text_Blocked
	goto LittlerootTown_TestArea_EventScript_List

LittlerootTown_TestArea_EventScript_Off:
	playse SE_PC_OFF
	setmetatile 8, 5, METATILE_Building_PC_Off, TRUE
	special DrawWholeMapView
	releaseall
	end

LittlerootTown_TestArea_Text_TestPC:
	.string "TEST PC has six slots of its own.\n"
	.string "Choose a slot. {B_BUTTON} Log off.$"

LittlerootTown_TestArea_Text_Withdraw:
	.string "Withdraw {STR_VAR_1}?$"

LittlerootTown_TestArea_Text_Deposit:
	.string "Which POKéMON will you store here?$"

LittlerootTown_TestArea_Text_Swap:
	.string "Your party is full. Which POKéMON\n"
	.string "will you swap for {STR_VAR_1}?$"

LittlerootTown_TestArea_Text_Blocked:
	.string "Keep one fit POKéMON with you.\p"
	.string "Eggs and POKéMON holding MAIL\n"
	.string "can't go in the TEST PC.$"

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
