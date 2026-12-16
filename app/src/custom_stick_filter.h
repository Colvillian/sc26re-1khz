#ifndef CUSTOM_STICK_FILTER_H
#define CUSTOM_STICK_FILTER_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

/* Build #12: Matched whip/return curve (50% mid) + scaled holding bubble (0..6% radius) */
static inline void custom_apply_stick_filters(const struct remap_analog *an,
                                              float ox_in,
                                              float oy_in,
                                              int16_t *out_x,
                                              int16_t *out_y)
{
	static const struct remap_analog *slot_an[2];
	static float filt_x[2], filt_y[2];
	static float hyst_x[2], hyst_y[2];
	int slot = 0;

	if (slot_an[0] == an) {
		slot = 0;
	} else if (slot_an[1] == an) {
		slot = 1;
	} else if (slot_an[0] == NULL) {
		slot_an[0] = an;
		slot = 0;
	} else if (slot_an[1] == NULL) {
		slot_an[1] = an;
		slot = 1;
	} else {
		slot = 1;
	}

	float ox = ox_in;
	float oy = oy_in;

	/* 1. Symmetrical / Matched Return & Whip Curve (driven by Anti-dead zone slider 0..10000):
	 * 50% (5000) = middle ground (~0.02174f release).
	 * Below 50% opens up snappier release; above 50% scales to heavier damping.
	 * Attack and zero-crossing follow matched rates so whips don't lurch or overshoot.
	 */
	float t_damp = CLAMP((float)an->anti_dz / 10000.0f, 0.0f, 1.0f);

	if (an->anti_dz > 0U) {
		float alpha_release;

		if (t_damp <= 0.5f) {
			float u = t_damp / 0.5f;
			alpha_release = 0.16f + (0.02174f - 0.16f) * u;
		} else {
			float v = (t_damp - 0.5f) / 0.5f;
			alpha_release = 0.02174f + (0.006f - 0.02174f) * v;
		}

		float alpha_attack = CLAMP(0.65f - 0.35f * t_damp, 0.25f, 0.75f);
		float alpha_cross = CLAMP(alpha_release * 2.5f, 0.02f, 0.35f);

		if (ox * filt_x[slot] < 0.0f) {
			filt_x[slot] += alpha_cross * (ox - filt_x[slot]);
		} else if (fabsf(ox) < fabsf(filt_x[slot])) {
			filt_x[slot] += alpha_release * (ox - filt_x[slot]);
			if (ox == 0.0f && fabsf(filt_x[slot]) < 0.002f) {
				filt_x[slot] = 0.0f;
			}
		} else {
			filt_x[slot] += alpha_attack * (ox - filt_x[slot]);
		}

		if (oy * filt_y[slot] < 0.0f) {
			filt_y[slot] += alpha_cross * (oy - filt_y[slot]);
		} else if (fabsf(oy) < fabsf(filt_y[slot])) {
			filt_y[slot] += alpha_release * (oy - filt_y[slot]);
			if (oy == 0.0f && fabsf(filt_y[slot]) < 0.002f) {
				filt_y[slot] = 0.0f;
			}
		} else {
			filt_y[slot] += alpha_attack * (oy - filt_y[slot]);
		}
	} else {
		filt_x[slot] = ox;
		filt_y[slot] = oy;
	}

	/* 2. Scaled Holding Bubble (driven by Outer dead zone slider 0..10000):
	 * Scales linearly from 0% (0.00f) -> 50% (0.03f / 3% stick radius) -> 100% (0.06f / 6% stick radius).
	 * Follow-through rate matches t_damp so bubble exit stays smooth at any damping level.
	 */
	if (an->dz_out > 0U && (ox != 0.0f || oy != 0.0f)) {
		float t_bub = CLAMP((float)an->dz_out / 10000.0f, 0.0f, 1.0f);
		float hyst = t_bub * 0.06f;
		float hyst_step = CLAMP(0.35f - 0.20f * t_damp, 0.12f, 0.40f);

		if (hyst > 0.0f) {
			float dx = filt_x[slot] - hyst_x[slot];
			float dy = filt_y[slot] - hyst_y[slot];

			if (fabsf(dx) > hyst) {
				float target_x = filt_x[slot] - copysignf(hyst, dx);
				hyst_x[slot] += hyst_step * (target_x - hyst_x[slot]);
			}

			if (fabsf(dy) > hyst) {
				float target_y = filt_y[slot] - copysignf(hyst, dy);
				hyst_y[slot] += hyst_step * (target_y - hyst_y[slot]);
			}

			ox = hyst_x[slot];
			oy = hyst_y[slot];
		} else {
			hyst_x[slot] = filt_x[slot];
			hyst_y[slot] = filt_y[slot];
			ox = filt_x[slot];
			oy = filt_y[slot];
		}
	} else {
		hyst_x[slot] = filt_x[slot];
		hyst_y[slot] = filt_y[slot];
		ox = filt_x[slot];
		oy = filt_y[slot];
	}

	*out_x = (int16_t)CLAMP(lroundf(ox * 32767.0f), -32767, 32767);
	*out_y = (int16_t)CLAMP(lroundf(oy * 32767.0f), -32767, 32767);
}

#endif
