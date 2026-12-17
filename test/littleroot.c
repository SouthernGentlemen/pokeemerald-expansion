#include "global.h"
#include "event_data.h"
#include "item.h"
#include "test/overworld_script.h"
#include "constants/maps.h"

#if !IS_FRLG
TEST("Littleroot fast start prepares Birch's rescue and grants travel gear")
{
    u8 gender;
    PARAMETRIZE { gender = MALE; }
    PARAMETRIZE { gender = FEMALE; }

    // Each character starts a separate new game.
    InitEventData();
    ClearBag();
    gSaveBlock1Ptr->registeredItem = ITEM_NONE;
    gSaveBlock2Ptr->playerGender = gender;
    RUN_OVERWORLD_SCRIPT(call InsideOfTruck_EventScript_PrepareLittleroot;);

    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapGroup, MAP_GROUP(MAP_LITTLEROOT_TOWN));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.mapNum, MAP_NUM(MAP_LITTLEROOT_TOWN));
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.x, gender == MALE ? 3 : 12);
    EXPECT_EQ(gSaveBlock1Ptr->dynamicWarp.y, 10);
    EXPECT_EQ(VarGet(VAR_LITTLEROOT_INTRO_STATE), gender == MALE ? 1 : 2);
    EXPECT_EQ(VarGet(VAR_LITTLEROOT_TOWN_STATE), 2);
    EXPECT_EQ(VarGet(VAR_LITTLEROOT_RIVAL_STATE), 3);
    EXPECT_EQ(VarGet(VAR_ROUTE101_STATE), 0);
    EXPECT_EQ(VarGet(VAR_BIRCH_LAB_STATE), 0);
    EXPECT(!FlagGet(FLAG_RESCUED_BIRCH));
    EXPECT(!FlagGet(FLAG_SYS_POKEMON_GET));
    EXPECT(!FlagGet(FLAG_HIDE_ROUTE_101_BIRCH_STARTERS_BAG));
    EXPECT(FlagGet(FLAG_SYS_CLOCK_SET));
    EXPECT(FlagGet(FLAG_SET_WALL_CLOCK));
    EXPECT(FlagGet(FLAG_SYS_B_DASH));
    EXPECT(FlagGet(FLAG_RECEIVED_RUNNING_SHOES));
    EXPECT(FlagGet(FLAG_RECEIVED_BIKE));
    EXPECT_EQ(CountTotalItemQuantityInBag(ITEM_MACH_BIKE), 1);
    EXPECT_EQ(gSaveBlock1Ptr->registeredItem, ITEM_MACH_BIKE);
}
#endif
