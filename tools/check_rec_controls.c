/* Test actual recorder message handling without capturing the desktop. */
#include "../src/rec.c"
extern void tray_check(bool ok, const char *message);

void check_record_controls(void)
{
    R.pause_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    R.stop_ev = CreateEventW(NULL, TRUE, FALSE, NULL);
    R.state = ST_READY;
    tray_check(bar_proc(NULL, REC_WM_STATE, 0, 0) == REC_IDLE, "Ready recorder must not offer live controls");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_END, 0);
    tray_check(R.state == ST_READY, "A stale tray stop must not cancel a new selection");
    R.state = ST_RECORDING;
    tray_check(bar_proc(NULL, REC_WM_STATE, 0, 0) == REC_IDLE, "Starting recorder must not offer live controls");
    R.started_set = true;
    R.started_at = now_ms();
    tray_check(bar_proc(NULL, REC_WM_STATE, 0, 0) == REC_ON, "Active recording state is missing");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_PAUSE, 0);
    tray_check(R.paused && WaitForSingleObject(R.pause_ev, 0) == WAIT_OBJECT_0,
               "Tray pause did not pause the encoding event");
    tray_check(bar_proc(NULL, REC_WM_STATE, 0, 0) == REC_ON_PAUSE, "Paused state was not reported");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_PAUSE, 0);
    tray_check(R.paused, "A repeated pause toggled recording back on");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_RESUME, 0);
    tray_check(!R.paused && WaitForSingleObject(R.pause_ev, 0) == WAIT_TIMEOUT,
               "Tray resume did not resume the encoding event");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_RESUME, 0);
    tray_check(!R.paused, "A repeated resume paused recording");
    bar_proc(NULL, REC_WM_CONTROL, REC_CTL_END, 0);
    tray_check(R.state == ST_SAVING && WaitForSingleObject(R.stop_ev, 0) == WAIT_OBJECT_0,
               "Tray stop did not use the existing save path");
    tray_check(bar_proc(NULL, REC_WM_STATE, 0, 0) == REC_IDLE, "Saving recorder still offers live controls");
    CloseHandle(R.stop_ev);
    CloseHandle(R.pause_ev);
}
