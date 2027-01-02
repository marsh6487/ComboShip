#ifndef MM_LIVING_FILE_SELECT_H
#define MM_LIVING_FILE_SELECT_H

#include "src/overlays/gamestates/ovl_file_choose/z_file_select.h"

#ifdef __cplusplus
extern "C" {
#endif

s32 MM_LivingFileSelect_Enabled(void);
void MM_LivingFileSelect_Reset(void);
void MM_LivingFileSelect_DrawGrid(FileSelectState* fileSelect);

// Return only the validated save snapshot for the occupied slot; the owl save wins
// when the menu's native metadata indicates it is available. The output fields
// are optional. Never load a save into the live game context for a preview.
s32 MM_LivingFileSelect_GetPreview(const FileSelectState* fileSelect, s16 slot, s32* entrance, u16* time, u8* season,
                                   u8* playerForm);

// Read-only native resume destination (pause save or owl statue, then the normal cycle spawn).
s32 MM_LivingFileSelect_GetDestinationEntrance(const FileSelectState* fileSelect, s16 slot, s32* entrance);

#ifdef __cplusplus
}
#endif

#endif
