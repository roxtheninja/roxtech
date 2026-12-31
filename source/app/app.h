/* SPDX-License-Identifier: MPL-2.0 */
/* ROXTECH (from ROXDRUM 1.9.9, from MemCard): the app's half of the contract with fm1-base */
#pragma once
#include <stdint.h>
#include "plat.h"

#define APP_NAME "ROXTECH"
#define APP_SPLASH_RGB RGB(110, 255, 0)
#define APP_BLOCK 256u
#define APP_BIG_FONT FONT_M               /* the platform's own screens: the smaller of its two big faces */
#define APP_VERSION "1.5.0"
#define APP_SPLASH                        /* a plain screen until the app's own intro, which has sound */
void app_splash(void);

enum { OBJ_SETTINGS, OBJ_PANEL, OBJ_DRUMS, OBJ_GLOBAL, OBJ_NOBJ };       /* project 1, the panel, project 1's drums, what belongs to no project */
#define APP_STORE_MAP {0xFC000u, 0xDC000u, 0xDE000u, 0xE5000u}
#define APP_TICK_FAST                     /* the clock sent leaves on time */
void app_tick_fast(void);

void app_init(void);
void app_render(int32_t *lr, uint32_t n, uint32_t master_q12);
void app_panic(void);
void app_ui_init(void);
void app_frame(void);
void app_input_only(void);
void app_say(const char *a, const char *b);

#define APP_FILES                        /* the 6 user break slots */
int app_file_busy(void);
int app_file(uint32_t i, plat_file_info_t *f);
int app_file_read(uint32_t i, uint32_t off, void *dst, uint32_t n);
int app_file_begin(uint32_t i, uint32_t size);
int app_file_write(uint32_t i, uint32_t off, const void *src, uint32_t n);
int app_file_commit(uint32_t i, uint32_t size, uint32_t crc);
int app_file_delete(uint32_t i);
#ifdef PLAT_HOST
#define APP_HOST_CMD
#define APP_HOST_EXPECT
int app_host_cmd(const char *cmd, const char *a, const char *b, const char *c, const char *d);
int app_expect(const char *what, int *got);
#endif
