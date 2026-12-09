#pragma once
#include "ocr.h"

#define PARA_MAX_LINES 256
#define PARA_MODEL_NAME L"line2para_1_2-epoch12-signed-1.625.onnx"

#define PARA_MODEL_SIZE 3061303u
#define PARA_MODEL_SHA256 "956253efb9eefe81692b5ba88b2923f1a012427933768acd5657c509b7363ac5"
#define PARA_MODEL_BASE L"https://www.modelscope.cn/models/mgchao/SnowShotOCR/resolve/a74b1a19f017058b3481906cbdb345622f2f2911/line2para/"

/* Returns verified model bytes owned by the caller. */
BYTE *ocr_paragraph_weights(bool download, HANDLE cancel);

/* Called in the OCR helper after recognition. IDs are dense in first-member order. */
bool para_group(const Img *image, const OcrOut *layout, bool download, HANDLE cancel, int *ids);
