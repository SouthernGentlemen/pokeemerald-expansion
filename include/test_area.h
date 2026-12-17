#ifndef GUARD_TEST_AREA_H
#define GUARD_TEST_AREA_H

u16 GetTrainerLookGraphics(void);
enum TrainerPicID GetTrainerLookPic(bool32 front);
void ShowTrainerLookMenu(void);
void ShowTestEVEditor(void);
void InitTestPC(void);
bool32 TransferTestPCMon(void);
bool32 ApplyTestEVs(struct Pokemon *mon, const s16 *evs);

#endif
