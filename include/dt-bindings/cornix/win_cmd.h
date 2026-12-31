/* SPDX-License-Identifier: MIT */
#pragma once

/* Parameters for &win_cmd (Mac-style Cmd shortcuts on a Windows host) */
#define WC_TAB 0   /* Cmd+Tab -> Alt+Tab, Alt held until Cmd is released */
#define WC_BSPC 1  /* Cmd+Backspace -> delete to line start, Option+Backspace -> Ctrl+Backspace */
#define WC_SPACE 2 /* Cmd+Space -> Win key (Start search) */
#define WC_V 3     /* Cmd+Shift+V -> Win+V, Option+Cmd+Shift+V -> Ctrl+Shift+V */
