/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Probe for the Puck XInput patch: Valve's USB layout untouched (CDC console stays), only
 * the release number (bcdDevice) shows how many times the Puck started since it got power,
 * read from the retained word the XInput patch's safety net uses (0x2001ffc8):
 * REV_0411 = first start, REV_0412 = second start without losing power, ...
 * Flashing goes through Valve's bootloader: if the word survives it, the count goes up. */
#include <stdint.h>
#include <zephyr/kernel.h>
#include <zephyr/usb/usbd.h>
#include "puck_syms.h"

#define XI_GUARD (*(volatile uint32_t *)0x2001ffc8u)
#define PROBE_MAGIC 0x50520000u /* "PR" */

static uint32_t boots;

int probe_boot_init(void)
{
	uint32_t g = XI_GUARD;

	boots = ((g & 0xffff0000u) == PROBE_MAGIC) ? (g & 0xffu) + 1U : 1U;
	if(boots > 15U)
	{
		boots = 15U;
	}
	XI_GUARD = PROBE_MAGIC | boots;
	return P_shell_uart_init();
}

int probe_add_desc_hook(struct usbd_context *ctx, struct usbd_desc_node *dn)
{
	int ret = P_usbd_add_descriptor(ctx, dn);

	(void)P_usbd_device_set_bcd_device(ctx, (uint16_t)(0x0410U + boots));
	return ret;
}

static const void *probe_state(void)
{
	return &boots;
}

__attribute__((section(".entry"), used)) const uintptr_t xi_entry[4] = {
	(uintptr_t)probe_boot_init, (uintptr_t)probe_add_desc_hook, (uintptr_t)probe_state, 0x58494E31u
};
