/* Chat screenshot privacy masks, in selection-relative pixel coordinates. */
#pragma once
#include "ocr.h"

#define PRIVACY_MAX_RECTS 1024
typedef struct {
    uint32_t selection;
    RECT rect[PRIVACY_MAX_RECTS];
} PrivacyMasks;

/* Returns the number of masks, or -1 if the complete set could not be built. */
int privacy_detect(const Img *im, const OcrOut *ocr, bool whole_line, PrivacyMasks *masks);
static inline int privacy_block(RECT r)
{
    return CLAMPI((r.bottom - r.top) / 2, 10, 40);
}
