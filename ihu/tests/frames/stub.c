/* SPDX-License-Identifier: GPL-3.0-or-later */
#include "unit.h"
#include <stdlib.h>
#include <string.h>

void *(*copy_fast)(void *, const void *, size_t) = memcpy;

void lock_init(lock *l) { l->held = 0; }
void lock_in(lock *l) { while (__atomic_exchange_n(&l->held, 1, __ATOMIC_ACQUIRE)) {} }
void lock_out(lock *l) { __atomic_store_n(&l->held, 0, __ATOMIC_RELEASE); }
void SetEvent(HANDLE e) { (void)e; }

void *ihu_alloc(size_t n) { return calloc(1, n); }
void ihu_free(void *p) { free(p); }
void log_line(int level, const char *f, ...) { (void)level; (void)f; }
