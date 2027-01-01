/* SPDX-License-Identifier: GPL-3.0-or-later
 * From Senstream (mackattack3k), core/http.h; GPL-3.0. Changed: http_send, a body with its own length. */
/* http.h - a small HTTP/1.1 client, plain or with TLS 1.2 (BearSSL). One connection each, kept open between requests. */
#pragma once
#include "os.h"
typedef struct { int tls, port, check; char host[128], base[96]; } server;      /* check: only a server whose certificate is valid */
int server_parse(server *s, const char *text);         /* "https://host:port/base"; without a scheme it is https. 0: not an address */

typedef struct http http;
http *http_new(const volatile int *stop);              /* *stop not 0: give up */
/* sends it and reads the answer's head. The status, or -1: http_error. body 0: none */
int http_ask(http *h, const server *s, const char *method, const char *path, const char *headers, const char *body);
/* like http_ask, but the body is body_n bytes and may hold any byte, including 0 */
int http_send(http *h, const server *s, const char *method, const char *path, const char *headers, const char *type, const u8 *body, u32 body_n);
int http_read(http *h, u8 *p, u32 n, u32 ms);          /* bytes, 0 at the end, -1 broken off, -2 nothing within that time */
void http_done(http *h);                               /* the connection stays open if everything has been read */
void http_close(http *h);
const char *http_error(http *h);                       /* for the user */
const char *http_location(http *h);                    /* the Location header of the last answer, or "" */
/* GET, and follow a redirect. s and path are updated to the address that answered. The status, or -1. */
int http_follow(http *h, server *s, char *path, int cap, const char *headers);
/* the same with the whole answer in memory, ended with a 0; os_free it. 0: http_error, or the status is not 200 to 299 */
u8 *http_all(http *h, const server *s, const char *method, const char *path, const char *headers, const char *body, u32 most, u32 *n, int *status);
