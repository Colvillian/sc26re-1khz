#ifndef CUSTOM_STICK_FILTER_H
#define CUSTOM_STICK_FILTER_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

/* Build #3: Independent or combined Direct Lean Return (anti_dz) + 0-10% Soft Hysteresis (dz_out) */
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

	/* 1. Direct Lean (Anti-dead zone): 0 = Off; >0 = 400.0f return glide + 0.18f zero-crossing catch-up */
	if (an->anti_dz > 0U) {
		float damp = CLAMP((float)an->anti_dz * 0.0001f, 0.0f, 0.50f);
		float alpha_release = 1.0f / (1.0f + damp * 400.0f);

		if (ox * filt_x[slot] < 0.0f) {
			filt_x[slot] += 0.18f * (ox - filt_x[slot]);
		} else if (fabsf(ox) < fabsf(filt_x[slot])) {
			filt_x[slot] += alpha_release * (ox - filt_x[slot]);
			if (ox == 0.0f && fabsf(filt_x[slot]) < 0.002f) {
				filt_x[slot] = 0.0f;
			}
		} else {
			filt_x[slot] = ox;
		}

		if (oy * filt_y[slot] < 0.0f) {
			filt_y[slot] += 0.18f * (oy - filt_y[slot]);
		} else if (fabsf(oy) < fabsf(filt_y[slot])) {
			filt_y[slot] += alpha_release * (oy - filt_y[slot]);
			if (oy == 0.0f && fabsf(filt_y[slot]) < 0.002f) {
				filt_y[slot] = 0.0f;
			}
		} else {
			filt_y[slot] = oy;
		}
	} else {
		filt_x[slot] = ox;
		filt_y[slot] = oy;
	}

	/* 2. Soft Moving Deadzone (Outer dead zone): 0 = Off; 1-50% = 0.2-10.0% progressive bubble */
	if (an->dz_out > 0U && (ox != 0.0f || oy != 0.0f)) {
		float hyst = CLAMP((float)an->dz_out * 0.00002f, 0.0f, 0.10f);
		if (hyst > 0.0f) {
			float dx = filt_x[slot] - hyst_x[slot];
			float dy = filt_y[slot] - hyst_y[slot];

			float rx = MIN(fabsf(dx) / hyst, 1.0f);
			if (rx >= 1.0f) {
				hyst_x[slot] = filt_x[slot] - copysignf(hyst, dx);
			} else {
				float blend_x = 0.02f + 0.98f * (rx * rx);
				hyst_x[slot] += dx * blend_x;
			}

			float ry = MIN(fabsf(dy) / hyst, 1.0f);
			if (ry >= 1.0f) {
				hyst_y[slot] = filt_y[slot] - copysignf(hyst, dy);
			} else {
				float blend_y = 0.02f + 0.98f * (ry * ry);
				hyst_y[slot] += dy * blend_y;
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
