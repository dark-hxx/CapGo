/* Recording: DXGI desktop duplication -> H.264/MP4 (with optional WASAPI AAC audio)
 * or WIC animated GIF, plus cursor & click-ripple compositing.
 * The overlay starts `--record` when the user asks for a recording; --record-test
 * is the same path without a window, for measuring and for tests. */
#pragma once
#include "common.h"

#define REC_CLASS L"CapGo.recorder"
#ifndef REC_CLI_CLASS
#define REC_CLI_CLASS L"CapGo.rec.cli"
#endif
#define REC_WM_PAUSE (WM_APP + 30)
#define REC_WM_STOP  (WM_APP + 31)
#define REC_WM_STATE (WM_APP + 32)
#define REC_WM_CONTROL (WM_APP + 33)
enum { REC_IDLE, REC_ON, REC_ON_PAUSE };
enum { REC_CTL_PAUSE, REC_CTL_RESUME, REC_CTL_END };

typedef struct {
    RECT region;
    WCHAR path[2 * MAX_PATH];
    int format;            /* REC_FMT_MP4 or REC_FMT_GIF */
    int fps;               /* 10, 15, 30, 60 */
    int audio;             /* REC_AUD_OFF, REC_AUD_SYS, REC_AUD_MIC, REC_AUD_BOTH */
    bool click_fx;         /* highlight mouse clicks with expanding ripple */
    volatile LONG *cursor; /* live-toggleable cursor flag (NULL -> on) */
    volatile LONG *mute;   /* live-toggleable audio mute flag (NULL -> unmuted) */
} RecParams;

void rec_log(const WCHAR *stage, HRESULT hr);
HRESULT rec_session_run(const RecParams *p, HANDLE stop, HANDLE pause, int max_ms,
                        HWND notify_wnd, UINT msg_started, bool *out_audio_active);

int rec_test_main(int argc, WCHAR **argv); /* CapGo.exe --record-test x y w h seconds out.{mp4,gif} */
int rec_main(int argc, WCHAR **argv);      /* CapGo.exe --record x y w h out.mp4 */
int rec_cli_main(int argc, WCHAR **argv);  /* CapGo.exe --record-cli ... */
