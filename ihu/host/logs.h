/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "util.h"

enum { LOGS_IDLE, LOGS_SENDING, LOGS_SENT, LOGS_ERROR };
/* the page address of the receiver, or "" until the public HTTPS address is known */
const char *logs_page(void);
void logs_send(void);
void logs_cancel(void);
int logs_state(const char **code, const char **page, const char **err, u32 *now_n, u32 *before_n);
