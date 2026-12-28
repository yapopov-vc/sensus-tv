/* SPDX-License-Identifier: GPL-3.0-or-later */
#pragma once

enum { CAR_NOT_ASKED, CAR_NOT_32, CAR_ASKING, CAR_LISTENING, CAR_REFUSED };
extern volatile int car_level, car_restricted, car_reports, car_heard, car_state;
void car_start(void);
