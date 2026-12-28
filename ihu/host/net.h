/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once
#include "util.h"

int net_fetch(int id, const char *url);                /* 0: too many at once */
/* one finished request, if there is one; *text: os_free it */
int net_done(int *id, int *status, char *url, int cap, u8 **text, u32 *n, char *err, int err_cap);

enum { RELAY_IDLE, RELAY_WAITING, RELAY_RECEIVED, RELAY_ERROR };
void net_relay(const char *base, const char *page);    /* a new channel and key; the link is for the QR code */
void net_relay_cancel(void);
int net_relay_state(const char **link, const char **base, const char **err, const u8 **plain, u32 *n);
