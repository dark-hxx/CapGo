#pragma once
#include "translate.h"
#include "ocr.h"
typedef struct {
    LONG refs;
    Img original;
    OcrOut layout;
} TrPicture;
TrPicture *tr_picture_create(const Img *image, const OcrOut *layout);
void tr_picture_release(TrPicture *picture);
void tr_picture_run(TrPicture *picture, const TrService *service, const WCHAR *source,
                    const WCHAR *target, HANDLE cancel, TrResult *result, Img *image);
/* The capture's translation, shown by the OCR helper: the translated picture laid over the
 * selection, and a card beside it with the text, the languages, the service and what can be
 * taken. Both belong to the capture window. */
#define TR_CARD_CLASS L"CapGo.trcard"
void tr_card_place(HWND owner, RECT at);   /* the selection's picture is being read: the card waits beside it */
void tr_card_status(const WCHAR *line, const WCHAR *more); /* there is nothing to translate: why */
void tr_card_start(const Img *image, const OcrOut *layout); /* the picture is read: translate it */
void tr_card_picture(HWND owner, RECT at, TrPicture *picture); /* a picture read before, from the text panel */
void tr_card_pause(bool pause); /* the selection is moved or resized: the translated picture steps aside */
void tr_card_hide(void);
bool tr_card_busy(void);        /* on the screen, or a translation still runs */
bool tr_card_message(MSG *msg); /* its keys: Esc, Ctrl+A */
