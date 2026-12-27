#ifndef CUSTOM_STICK_FILTER_H
#define CUSTOM_STICK_FILTER_H

#include <math.h>
#include <stddef.h>
#include <stdint.h>

#include "remap.h" /* struct remap_stick_filter, REMAP_STICK_FILTER_SLOTS */

/* Build #12 + separate filter struct support:
 * - When cfg != NULL and cfg->enabled == 0: pass through untouched.
 * - When cfg != NULL and cfg->enabled != 0: read attack, release, reversal, bubble (0..10000).
 * - When cfg == NULL: fall back to 2500 (25%) baseline for prototyping.
 * The damping alphas below are per-report values tuned at the stock ~125 Hz report rate;
 * dt rescales them (alpha = 1 - (1 - alpha)^(dt / SF_DT_REF)) so the feel is the same at
 * any rate. At 1 kHz the raw alphas converged in a few milliseconds and were invisible.
 */
#define SF_DT_REF 0.008f

static inline void custom_apply_stick_filters(int slot, float dt,
                                              const struct remap_stick_filter *cfg,
                                              float ox_in,
                                              float oy_in,
                                              int16_t *out_x,
                                              int16_t *out_y)
{
	static float filt_x[REMAP_STICK_FILTER_SLOTS], filt_y[REMAP_STICK_FILTER_SLOTS];
	static float hyst_x[REMAP_STICK_FILTER_SLOTS], hyst_y[REMAP_STICK_FILTER_SLOTS];

	if(slot < 0 || slot >= REMAP_STICK_FILTER_SLOTS)
	{
		return;
	}

	if(cfg != NULL && cfg->enabled == 0U)
	{
		filt_x[slot] = ox_in;
		filt_y[slot] = oy_in;
		hyst_x[slot] = ox_in;
		hyst_y[slot] = oy_in;
		*out_x = (int16_t)CLAMP(lroundf(ox_in * 32767.0f), -32767, 32767);
		*out_y = (int16_t)CLAMP(lroundf(oy_in * 32767.0f), -32767, 32767);
		return;
	}

	uint16_t attack_val   = (cfg != NULL) ? cfg->attack   : 2500U;
	uint16_t release_val  = (cfg != NULL) ? cfg->release  : 2500U;
	uint16_t reversal_val = (cfg != NULL) ? cfg->reversal : 2500U;
	uint16_t bubble_val   = (cfg != NULL) ? cfg->bubble   : 2500U;

	float ox = ox_in;
	float oy = oy_in;

	float t_rel = CLAMP((float)release_val / 10000.0f, 0.0f, 1.0f);
	float t_atk = CLAMP((float)attack_val / 10000.0f, 0.0f, 1.0f);
	float t_rev = CLAMP((float)reversal_val / 10000.0f, 0.0f, 1.0f);

	if(release_val > 0U || attack_val > 0U || reversal_val > 0U)
	{
		float alpha_release;
		if(release_val == 0U)
		{
			alpha_release = 1.0f;
		}
		else if(t_rel <= 0.5f)
		{
			float u = t_rel / 0.5f;
			alpha_release = 0.16f + (0.02174f - 0.16f) * u;
		}
		else
		{
			float v = (t_rel - 0.5f) / 0.5f;
			alpha_release = 0.02174f + (0.006f - 0.02174f) * v;
		}

		float alpha_attack = (attack_val == 0U)
			? 1.0f
			: CLAMP(0.65f - 0.35f * t_atk, 0.25f, 0.75f);

		float alpha_cross = (reversal_val == 0U)
			? 1.0f
			: CLAMP(0.35f - 0.33f * t_rev, 0.02f, 0.35f);

		if(dt > 0.0f)
		{
			float k = dt / SF_DT_REF;

			alpha_release = 1.0f - powf(1.0f - alpha_release, k);
			alpha_attack = 1.0f - powf(1.0f - alpha_attack, k);
			alpha_cross = 1.0f - powf(1.0f - alpha_cross, k);
		}
		else
		{
			alpha_release = alpha_attack = alpha_cross = 1.0f;
		}

		if(ox * filt_x[slot] < 0.0f)
		{
			filt_x[slot] += alpha_cross * (ox - filt_x[slot]);
		}
		else if(fabsf(ox) < fabsf(filt_x[slot]))
		{
			filt_x[slot] += alpha_release * (ox - filt_x[slot]);
			if(ox == 0.0f && fabsf(filt_x[slot]) < 0.002f)
			{
				filt_x[slot] = 0.0f;
			}
		}
		else
		{
			filt_x[slot] += alpha_attack * (ox - filt_x[slot]);
		}

		if(oy * filt_y[slot] < 0.0f)
		{
			filt_y[slot] += alpha_cross * (oy - filt_y[slot]);
		}
		else if(fabsf(oy) < fabsf(filt_y[slot]))
		{
			filt_y[slot] += alpha_release * (oy - filt_y[slot]);
			if(oy == 0.0f && fabsf(filt_y[slot]) < 0.002f)
			{
				filt_y[slot] = 0.0f;
			}
		}
		else
		{
			filt_y[slot] += alpha_attack * (oy - filt_y[slot]);
		}
	}
	else
	{
		filt_x[slot] = ox;
		filt_y[slot] = oy;
	}

	if(bubble_val > 0U && (ox != 0.0f || oy != 0.0f))
	{
		float t_bub = CLAMP((float)bubble_val / 10000.0f, 0.0f, 1.0f);
		float hyst = t_bub * 0.06f;
		float hyst_step = CLAMP(0.35f - 0.20f * t_rel, 0.12f, 0.40f);

		if(dt > 0.0f)
		{
			hyst_step = 1.0f - powf(1.0f - hyst_step, dt / SF_DT_REF);
		}
		else
		{
			hyst_step = 1.0f;
		}

		if(hyst > 0.0f)
		{
			float dx = filt_x[slot] - hyst_x[slot];
			float dy = filt_y[slot] - hyst_y[slot];

			if(fabsf(dx) > hyst)
			{
				float target_x = filt_x[slot] - copysignf(hyst, dx);
				hyst_x[slot] += hyst_step * (target_x - hyst_x[slot]);
			}

			if(fabsf(dy) > hyst)
			{
				float target_y = filt_y[slot] - copysignf(hyst, dy);
				hyst_y[slot] += hyst_step * (target_y - hyst_y[slot]);
			}

			ox = hyst_x[slot];
			oy = hyst_y[slot];
		}
		else
		{
			hyst_x[slot] = filt_x[slot];
			hyst_y[slot] = filt_y[slot];
			ox = filt_x[slot];
			oy = filt_y[slot];
		}
	}
	else
	{
		hyst_x[slot] = filt_x[slot];
		hyst_y[slot] = filt_y[slot];
		ox = filt_x[slot];
		oy = filt_y[slot];
	}

	*out_x = (int16_t)CLAMP(lroundf(ox * 32767.0f), -32767, 32767);
	*out_y = (int16_t)CLAMP(lroundf(oy * 32767.0f), -32767, 32767);
}

#endif