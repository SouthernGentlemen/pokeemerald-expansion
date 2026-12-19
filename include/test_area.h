#ifndef GUARD_TEST_AREA_H
#define GUARD_TEST_AREA_H

// One selectable trainer look. A look is identified by its field model
// (graphics); the save stores graphics + 1 in SaveBlock3.trainerLook.
struct TrainerLook
{
    u16 graphics;
    enum TrainerPicID pic;
    enum Gender gender;
    const u8 *name;
};

u16 GetTrainerLookGraphics(void);
enum TrainerPicID GetTrainerLookPic(bool32 front);
void ShowTrainerLookMenu(void);
void ShowTestEVEditor(void);
void SeedTestPCBox(void);
bool32 ApplyTestEVs(struct Pokemon *mon, const s16 *evs);

#endif
