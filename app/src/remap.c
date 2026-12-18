/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * On-controller remapper: profiles stored in the controller turn its inputs
 * (buttons, back buttons, trigger clicks, stick / trackpad / grip touch,
 * sticks, trackpads) into keyboard, mouse and Steam pad outputs. The report
 * meter's remapper page edits the profiles.
 *
 * While it is on (Steam + Menu toggles it, or the editor), every input that
 * has a binding belongs to the remapper: it is removed from the Steam pad
 * report and the game only sees what it is mapped to.
 *
 * Profile blob (struct remap_profile) is transferred in 48-byte chunks with the
 * pseudo setting paths sc26re/rmp/<profile>/<offset hex>; COMMIT sc26re/rmp/<p>
 * saves it.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/logging/log.h>
#include <zephyr/settings/settings.h>
#include <zephyr/sys/byteorder.h>
#include <zephyr/sys/util.h>

#include "controller.h"
#include "gyro_mouse.h"
#include "haptics.h"
#include "remap.h"
#include "curve.h"
#if defined(CONFIG_IBEX_HWTEST) || defined(SC26RE_SIM)
#include "hwtest.h"
#endif
#include "xinput.h"
#include "imu.h"
#include "rgbw_led.h"
#include "charge_mode.h"
#include "sc26re_cfg.h"
#include "custom_stick_filter.h"

/* accelerometer (v51.8), defined with its storage further down */
static int active_index(void);
static void acc_process(int i, const struct controller_report *rs, float dt);
static bool acc_ref_ok;
static float acc_joy[2][2];
static uint8_t acc_dirs; /* tilt -> buttons this pass, the gyro_dirs bits */
static struct remap_accel accs[REMAP_PROFILES];
static uint32_t gest_until[REMAP_ACC_GESTURES]; /* k_uptime_get_32() until which a gesture taps */
static void acc_gestures_reset(void);

LOG_MODULE_REGISTER(remap, LOG_LEVEL_INF);

static uint16_t prof_hold_ms = 250;
static uint16_t prof_double_ms = 250;
static uint16_t prof_turbo_ms = 100;
#define TAP_MS 40
#define RADIO_RELEASE_MS 20 /* a release goes out this long after the press went on air */
#define RADIO_RELEASE_MAX_WAIT 250 /* ... but never waits longer than this */

/* over the radio: may a release go out now? (USB: always) */
static bool release_ok_now(void)
{
	static int64_t waiting_since = -1;
	int64_t now = k_uptime_get();

	if(transport_input_idle_ms() >= RADIO_RELEASE_MS)
	{
		waiting_since = -1;
		return true;
	}
	if(waiting_since < 0)
	{
		waiting_since = now;
	}
	if(now - waiting_since >= RADIO_RELEASE_MAX_WAIT)
	{
		waiting_since = -1;
		return true;
	}
	return false;
}
#define PATH_PREFIX "sc26re/rmp/"
#define CHUNK 48

BUILD_ASSERT(sizeof(struct remap_profile) == 3752, "remap profile layout (web/remap.html)");
BUILD_ASSERT(offsetof(struct remap_profile, ext) == REMAP_PROFILE_V6_SIZE, "v7 area after the v6 layout");
BUILD_ASSERT(offsetof(struct remap_profile, v8) == REMAP_PROFILE_V7_SIZE, "v8 area after the v7 layout");
BUILD_ASSERT(offsetof(struct remap_profile, v9) == REMAP_PROFILE_V8_SIZE, "v9 area after the v8 layout");
BUILD_ASSERT(offsetof(struct remap_profile, v10) == REMAP_PROFILE_V9_SIZE, "v10 area after the v9 layout");
BUILD_ASSERT(REMAP_HAPX_COUNT == 144, "v10 hapx: one per binding (web/remap.html)");
BUILD_ASSERT(REMAP_SRC_DPAD_DIAG == REMAP_BIND_COUNT + REMAP_XBIND_COUNT, "D-pad diagonals after the xbind sources");

static struct remap_profile profiles[REMAP_PROFILES];

/* sources of each mode shift group, in the order of remap_profile.sbind */
const uint8_t remap_shift_src[REMAP_SHIFT_SRC_COUNT] = {
	0, 1, 2, 3,                                   /* ABXY */
	13, 10, 12, 11,                               /* D-pad */
	30, 31, 32, 33, 60,                           /* left stick */
	34, 35, 36, 37, 61,                           /* right stick */
	38, 39, 40, 41, 46, 47, 48, 49, 54, 55, 62, 64, /* left pad */
	42, 43, 44, 45, 50, 51, 52, 53, 56, 57, 63, 65, /* right pad */
	58, 27,                                       /* left trigger */
	59, 23,                                       /* right trigger */
};
static const uint8_t shift_first[REMAP_SHIFT_GROUPS + 1] = { 0, 4, 8, 13, 18, 30, 42, 44, 46 };
/* v8 shifted clicks (remap_profile.v8.sclick): source and its shift group */
static const uint8_t sclick_src[REMAP_SCLICK_COUNT] = { 15, 5, 26, 22 };
static const uint8_t sclick_group[REMAP_SCLICK_COUNT] = { REMAP_SHIFT_LS, REMAP_SHIFT_RS, REMAP_SHIFT_LPAD,
                                                          REMAP_SHIFT_RPAD };
static int8_t src_group[REMAP_SRC_COUNT]; /* -1: not in a shift group */
static int8_t src_sidx[REMAP_SRC_COUNT];
static bool shifted[REMAP_SHIFT_GROUPS];
/* which sources have a binding, for the profile / layer / shift state it was worked out for;
 * prof_gen moves on every profile load or save, so an edit is never missed */
static uint32_t prof_gen;
static struct
{
	const struct remap_profile *p, *l;
	uint32_t gen;
	uint32_t m[3];
	uint8_t sh;
	bool ok;
} bcache;
_Static_assert(REMAP_SRC_COUNT <= 96 && REMAP_SHIFT_GROUPS <= 8, "bcache sizes");

/* settings a profile can carry for the gyro (same order on the editor page) */
const uint8_t remap_gyro_keys[REMAP_GYRO_KEYS] = {
	SC26RE_CFG_GM_OUTPUT, SC26RE_CFG_GM_ACT_BUTTON, SC26RE_CFG_GM_ACT_MODE, SC26RE_CFG_GM_AXIS_PITCH,
	SC26RE_CFG_GM_AXIS_YAW, SC26RE_CFG_GM_AXIS_ROLL, SC26RE_CFG_GM_SENS, SC26RE_CFG_GM_SCALE_P,
	SC26RE_CFG_GM_SCALE_Y, SC26RE_CFG_GM_SCALE_R, SC26RE_CFG_GM_CURVE, SC26RE_CFG_GM_ACCEL,
	SC26RE_CFG_GM_ACCEL_LO, SC26RE_CFG_GM_ACCEL_HI, SC26RE_CFG_GJ_DZ, SC26RE_CFG_GJ_ANTI,
	SC26RE_CFG_GJ_MAX, SC26RE_CFG_GJ_CURVE, SC26RE_CFG_GJ_TILT, SC26RE_CFG_GM_HAPTIC,
	SC26RE_CFG_GM_QT1_BTN, SC26RE_CFG_GM_QT1_DEG, SC26RE_CFG_GM_QT2_BTN, SC26RE_CFG_GM_QT2_DEG,
	SC26RE_CFG_GM_QT3_BTN, SC26RE_CFG_GM_QT3_DEG, SC26RE_CFG_GM_QT4_BTN, SC26RE_CFG_GM_QT4_DEG,
	SC26RE_CFG_GM_QT_MS, SC26RE_CFG_GM_RATCHET,
};

/* the slot of each gyro setting in a profile, + 1 (0: not a gyro setting): remap_gyro_value()
 * runs some 20 times per gyro sample */
static const uint8_t gyro_key_slot[SC26RE_CFG_COUNT] = {
	[SC26RE_CFG_GM_OUTPUT] = 1,
	[SC26RE_CFG_GM_ACT_BUTTON] = 2,
	[SC26RE_CFG_GM_ACT_MODE] = 3,
	[SC26RE_CFG_GM_AXIS_PITCH] = 4,
	[SC26RE_CFG_GM_AXIS_YAW] = 5,
	[SC26RE_CFG_GM_AXIS_ROLL] =
