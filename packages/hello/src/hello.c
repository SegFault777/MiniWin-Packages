/* SPDX-License-Identifier: GPL-3.0-only */
/* @mwp title: Hello */
/* @mwp abi: 4 */
/* @mwp ring3 */
#include "miniwin.h"

void mwp_entry(void) {
    for (;;) {
        mw_fill_screen(mw_ui_color(MW_TH_FACE));
        mw_text(12, 12, "Hello from mwpm!", mw_ui_color(MW_TH_TEXT));
        mw_text(12, 34, "hello 1.0.0 -- press ESC", mw_ui_color(MW_TH_TEXT));
        sys.present();
        if (sys.key_poll() == MW_KEY_ESC) break;
    }
}
