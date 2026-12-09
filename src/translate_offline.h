#pragma once
#include "translate.h"
void tr_offline_run(const WCHAR *text, const WCHAR *source, const WCHAR *target, int timeout,
                    HANDLE cancel, TrResult *result);
void tr_offline_install(const WCHAR *source, const WCHAR *target, HANDLE cancel, TrResult *result);
/* One engine lifetime for all image paragraphs; total input is limited to TR_TEXT_LIMIT. */
void tr_offline_batch(const WCHAR **texts, int count, const WCHAR *source, const WCHAR *target, int timeout,
                      HANDLE cancel, TrResult *results);
void tr_offline_remove(void);
int tr_offline_helper(const WCHAR *handle);
