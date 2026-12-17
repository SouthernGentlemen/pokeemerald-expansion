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
