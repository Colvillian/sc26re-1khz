/* SPDX-License-Identifier: AGPL-3.0-or-later */
/*
 * sc26re XInput for the Steam Controller Puck (Valve PROTEUS firmware 6AC6869B).
 *
 * Loaded after Valve's firmware image and linked against its own Zephyr 4.4.0
 * functions (addresses in puck_syms.h). Valve's USB device stack is left as it
 * is; the patch only replaces the class behind the CDC ACM debug console
 * ("cdc_acm_0", interfaces 0 and 1) by:
 *   interface 0: an Xbox 360 wired controller (vendor FF/5D/01, interrupt IN + OUT)
 *   interface 1: an empty vendor interface that keeps the numbering
 * so the controller slots stay on interfaces 2..5 and the Puck's own interface
 * on 6 (Steam and SDL find them by number). A Microsoft OS 2.0 descriptor set
 * gives interface 0 the compatible ID XUSB10 (Windows' own Xbox 360 driver)
 * and interface 1 WINUSB (no "unknown device").
 *
 * Safety net (no programmer needed): a retained word counts boots that did not
 * reach SET_CONFIGURATION. After two such boots the Puck starts exactly like
 * Valve's firmware (CDC console, no XInput) until it loses power.
 *
 * Hooks in Valve's image (see patch_puck.py):
 *   - init table: the shell-on-CDC SYS_INIT entry -> xi_boot_init()
 *   - the usbd_add_descriptor() call for the USB 2.0 extension -> xi_add_desc_hook()
 *   - the libc heap ends 768 bytes lower; this code's RAM lives there
 */
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/sys/reboot.h>
#include <zephyr/usb/bos.h>
#include <zephyr/usb/msos_desc.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/drivers/usb/udc.h>

#include "puck_syms.h"

#define XI_VENDOR_CODE 0x20U
#define XI_EP_MPS 32U
#define XI_BCD_DEVICE 0x04F0U /* Valve's 0x0404 -> Windows reads the new descriptors once */

/* boot guard: retained word next to the controller firmware's own (0x2001ffc8 there too),
 * outside Zephyr RAM, not cleared by Valve's firmware (it clears 0x2001ff00..0x2001ff24) */
#define XI_GUARD (*(volatile uint32_t *)0x2001ffc8u)
#define XI_GUARD_MAGIC 0x58490000u /* "XI" */
#define XI_GUARD_MASK 0xffff0000u
#define XI_GUARD_FALLBACK 0x8000u
#define XI_GUARD_ATTEMPTS 0x00ffu
#define XI_MAX_ATTEMPTS 2U
#define XI_CONFIG_TIMEOUT_MS 15000

enum xi_mode { XI_MODE_OFF = 0, XI_MODE_ON = 1, XI_MODE_FALLBACK = 2 };

/* ---- descriptors (copied to RAM: the stack renumbers interfaces and endpoints in place) ---- */

struct xi_desc
{
	struct usb_if_descriptor if0;
	uint8_t xusb[17];
	struct usb_ep_descriptor in_ep;
	struct usb_ep_descriptor out_ep;
	struct usb_if_descriptor if1;
	struct usb_desc_header nil_desc;
} __packed;

static const struct xi_desc xi_desc_tpl = {
	.if0 = { .bLength = sizeof(struct usb_if_descriptor), .bDescriptorType = USB_DESC_INTERFACE,
	         .bInterfaceNumber = 0, .bAlternateSetting = 0, .bNumEndpoints = 2,
	         .bInterfaceClass = 0xFF, .bInterfaceSubClass = 0x5D, .bInterfaceProtocol = 0x01, .iInterface = 0 },
	.xusb = { 0x11, 0x21, 0x00, 0x01, 0x01, 0x25, 0x81, 0x14, 0x00, 0x00, 0x00, 0x00, 0x13, 0x01, 0x08, 0x00, 0x00 },
	.in_ep = { .bLength = sizeof(struct usb_ep_descriptor), .bDescriptorType = USB_DESC_ENDPOINT,
	           .bEndpointAddress = 0x81, .bmAttributes = USB_EP_TYPE_INTERRUPT,
	           .wMaxPacketSize = XI_EP_MPS, .bInterval = 1 },
	.out_ep = { .bLength = sizeof(struct usb_ep_descriptor), .bDescriptorType = USB_DESC_ENDPOINT,
	            .bEndpointAddress = 0x01, .bmAttributes = USB_EP_TYPE_INTERRUPT,
	            .wMaxPacketSize = XI_EP_MPS, .bInterval = 8 },
	.if1 = { .bLength = sizeof(struct usb_if_descriptor), .bDescriptorType = USB_DESC_INTERFACE,
	         .bInterfaceNumber = 1, .bAlternateSetting = 0, .bNumEndpoints = 0,
	         .bInterfaceClass = 0xFF, .bInterfaceSubClass = 0x00, .bInterfaceProtocol = 0x00, .iInterface = 0 },
	.nil_desc = { 0, 0 },
};

struct xi_msos
{
	struct msosv2_descriptor_set_header header;
	struct msosv2_configuration_subset_header config;
	struct msosv2_function_subset_header f0;
	struct msosv2_compatible_id id0;
	struct msosv2_function_subset_header f1;
	struct msosv2_compatible_id id1;
} __packed;

static const struct xi_msos xi_msos_tpl = {
	.header = { .wLength = sizeof(struct msosv2_descriptor_set_header),
	            .wDescriptorType = MS_OS_20_SET_HEADER_DESCRIPTOR,
	            .dwWindowsVersion = 0x06030000UL, .wTotalLength = sizeof(struct xi_msos) },
	.config = { .wLength = sizeof(struct msosv2_configuration_subset_header),
	            .wDescriptorType = MS_OS_20_SUBSET_HEADER_CONFIGURATION, .bConfigurationValue = 0,
	            .bReserved = 0, .wTotalLength = sizeof(struct xi_msos) - sizeof(struct msosv2_descriptor_set_header) },
	.f0 = { .wLength = sizeof(struct msosv2_function_subset_header), .wDescriptorType = MS_OS_20_SUBSET_HEADER_FUNCTION,
	        .bFirstInterface = 0, .bReserved = 0,
	        .wSubsetLength = sizeof(struct msosv2_function_subset_header) + sizeof(struct msosv2_compatible_id) },
	.id0 = { .wLength = sizeof(struct msosv2_compatible_id), .wDescriptorType = MS_OS_20_FEATURE_COMPATIBLE_ID,
	         .CompatibleID = { 'X', 'U', 'S', 'B', '1', '0', 0, 0 }, .SubCompatibleID = { 0 } },
	.f1 = { .wLength = sizeof(struct msosv2_function_subset_header), .wDescriptorType = MS_OS_20_SUBSET_HEADER_FUNCTION,
	        .bFirstInterface = 1, .bReserved = 0,
	        .wSubsetLength = sizeof(struct msosv2_function_subset_header) + sizeof(struct msosv2_compatible_id) },
	.id1 = { .wLength = sizeof(struct msosv2_compatible_id), .wDescriptorType = MS_OS_20_FEATURE_COMPATIBLE_ID,
	         .CompatibleID = { 'W', 'I', 'N', 'U', 'S', 'B', 0, 0 }, .SubCompatibleID = { 0 } },
};

struct xi_bos
{
	struct usb_bos_platform_descriptor platform;
	struct usb_bos_capability_msos cap;
} __packed;

static const struct xi_bos xi_bos = {
	.platform = { .bLength = sizeof(struct usb_bos_platform_descriptor) + sizeof(struct usb_bos_capability_msos),
	              .bDescriptorType = USB_DESC_DEVICE_CAPABILITY, .bDevCapabilityType = USB_BOS_CAPABILITY_PLATFORM,
	              .bReserved = 0,
	              .PlatformCapabilityUUID = { 0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, 0x9C, 0xD2, 0x65,
	                                          0x9D, 0x9E, 0x64, 0x8A, 0x9F } },
	.cap = { .dwWindowsVersion = 0x06030000UL, .wMSOSDescriptorSetTotalLength = sizeof(struct xi_msos),
	         .bMS_VendorCode = XI_VENDOR_CODE, .bAltEnumCode = 0x00 },
};

/* ---- RAM (.bss at XI_RAM, zeroed by xi_boot_init: nothing else initialises it) ---- */

static struct
{
	uint32_t mode;
	struct xi_desc desc;
	struct xi_msos msos;
	struct usbd_vreq_node vreq;
	struct usbd_desc_node bos_nd;
	struct k_work_delayable guard_work;
	struct usbd_class_data *cdata;
	volatile uint32_t enabled;
	volatile uint32_t configured;
	volatile uint32_t reset_seen;
	volatile uint32_t suspended;
	volatile uint32_t in_busy;
	uint16_t msos_reads;
	uint16_t ctrl_reqs;
	uint16_t out_reports;
	uint16_t in_reports;
} xi;

static const uint8_t xi_vreq_codes[] = { 0x01 };
static const struct usbd_cctx_vendor_req xi_vreqs = { .reqs = xi_vreq_codes, .len = 1 };

static void xi_set_errno(int v)
{
	*(volatile int *)(P_read_tp() + PUCK_ERRNO_TLS_OFFSET) = v;
}

static size_t buf_room(const struct net_buf *buf)
{
	return buf->size - buf->len - (size_t)(buf->data - buf->__buf);
}

static void buf_add(struct net_buf *buf, const void *src, size_t len, size_t wlen)
{
	size_t n = len;

	if(n > wlen)
	{
		n = wlen;
	}
	if(n > buf_room(buf))
	{
		n = buf_room(buf);
	}
	P_net_buf_simple_add_mem(&buf->b, src, n);
}

static void xi_guard_set(uint32_t v)
{
	XI_GUARD = XI_GUARD_MAGIC | v;
}

/* ---- MS OS 2.0 descriptor set (vendor request 0x20, wIndex 7) ---- */

static int xi_msos_to_host(const struct usbd_context *const ctx, const struct usb_setup_packet *const setup,
                           struct net_buf *const buf)
{
	(void)ctx;
	if(setup->bRequest == XI_VENDOR_CODE && setup->wIndex == MS_OS_20_DESCRIPTOR_INDEX)
	{
		xi.msos_reads++;
		xi.msos.f0.bFirstInterface = xi.desc.if0.bInterfaceNumber;
		xi.msos.f1.bFirstInterface = xi.desc.if1.bInterfaceNumber;
		buf_add(buf, &xi.msos, sizeof(xi.msos), setup->wLength);
		return 0;
	}
	return -ENOTSUP;
}

/* ---- class ---- */

static int xi_submit_out(struct usbd_class_data *const c_data)
{
	struct net_buf *buf = P_usbd_ep_buf_alloc(c_data, xi.desc.out_ep.bEndpointAddress, XI_EP_MPS);

	if(buf == NULL)
	{
		return -ENOMEM;
	}
	if(P_usbd_ep_enqueue(c_data, buf) != 0)
	{
		P_net_buf_unref(buf);
		return -EIO;
	}
	return 0;
}

static int xi_request(struct usbd_class_data *const c_data, struct net_buf *const buf, const int err)
{
	struct udc_buf_info *bi = (struct udc_buf_info *)net_buf_user_data(buf);
	uint8_t ep = bi->ep;

	if(ep == xi.desc.out_ep.bEndpointAddress && err == 0)
	{
		xi.out_reports++; /* rumble / LED from the game: passed to the controller in step 2 */
	}
	P_net_buf_unref(buf);
	if(ep == xi.desc.in_ep.bEndpointAddress)
	{
		xi.in_busy = 0;
		if(err == 0)
		{
			xi.in_reports++;
		}
	}
	else if(ep == xi.desc.out_ep.bEndpointAddress && xi.enabled && err != -ECONNABORTED)
	{
		(void)xi_submit_out(c_data);
	}
	return 0;
}

static void xi_fix_xusb(void)
{
	/* the class specific descriptor names the real endpoints (xusb22 opens the pipes it names) */
	xi.desc.xusb[6] = xi.desc.in_ep.bEndpointAddress;
	xi.desc.xusb[13] = xi.desc.out_ep.bEndpointAddress;
}

static const struct usb_desc_header *const xi_fs_desc[] = {
	(struct usb_desc_header *)&xi.desc.if0,   (struct usb_desc_header *)&xi.desc.xusb,
	(struct usb_desc_header *)&xi.desc.in_ep, (struct usb_desc_header *)&xi.desc.out_ep,
	(struct usb_desc_header *)&xi.desc.if1,   (struct usb_desc_header *)&xi.desc.nil_desc,
};

static void *xi_get_desc(struct usbd_class_data *const c_data, const enum usbd_speed speed)
{
	(void)c_data;
	(void)speed;
	xi_fix_xusb();
	return (void *)xi_fs_desc;
}

static void xi_enable(struct usbd_class_data *const c_data)
{
	xi_fix_xusb();
	xi.in_busy = 0;
	xi.enabled = 1;
	if(!xi.configured)
	{
		xi.configured = 1;
		xi_guard_set(0); /* enumeration worked: the next boot starts with XInput again */
	}
	(void)xi_submit_out(c_data);
}

static void xi_disable(struct usbd_class_data *const c_data)
{
	(void)c_data;
	xi.enabled = 0;
}

static int xi_init(struct usbd_class_data *c_data)
{
	xi.cdata = c_data;
	return 0;
}

static int xi_control_to_host(struct usbd_class_data *c_data, const struct usb_setup_packet *const setup,
                              struct net_buf *const buf)
{
	static const uint8_t caps_in[20] = { 0x00, 0x14, 0xFF, 0xF7, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
	                                     0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	static const uint8_t caps_out[8] = { 0x00, 0x08, 0x00, 0xFF, 0xFF, 0x00, 0x00, 0x00 };
	static const uint8_t dev_id[4] = { 0x26, 0x20, 0xDE, 0x28 };

	(void)c_data;
	xi.ctrl_reqs++;
	if(setup->RequestType.type == USB_REQTYPE_TYPE_VENDOR && setup->bRequest == 0x01U &&
	   setup->RequestType.recipient == USB_REQTYPE_RECIPIENT_DEVICE)
	{
		buf_add(buf, dev_id, sizeof(dev_id), setup->wLength); /* GET_DEVICE_ID */
		return 0;
	}
	if(setup->RequestType.type == USB_REQTYPE_TYPE_VENDOR && setup->bRequest == 0x01U)
	{
		if(setup->wValue == 0x0100U)
		{
			buf_add(buf, caps_in, sizeof(caps_in), setup->wLength); /* GET_CAPABILITIES inputs */
		}
		else
		{
			buf_add(buf, caps_out, sizeof(caps_out), setup->wLength); /* ... outputs */
		}
		return 0;
	}
	if(setup->RequestType.type == USB_REQTYPE_TYPE_CLASS && setup->bRequest == 0x01U)
	{
		static const uint8_t rep[20] = { 0x00, 0x14 }; /* GET_REPORT: neutral pad */

		buf_add(buf, rep, sizeof(rep), setup->wLength);
		return 0;
	}
	xi_set_errno(-ENOTSUP);
	return 0;
}

static int xi_control_to_dev(struct usbd_class_data *c_data, const struct usb_setup_packet *const setup,
                             const struct net_buf *const buf)
{
	(void)c_data;
	(void)setup;
	(void)buf;
	xi.ctrl_reqs++;
	return 0; /* SET_REPORT (rumble), SET_CONTROL, SET_BIND_INFO: accepted */
}

static const struct usbd_class_api xi_api = {
	.request = xi_request,
	.get_desc = xi_get_desc,
	.enable = xi_enable,
	.disable = xi_disable,
	.init = xi_init,
	.control_to_host = xi_control_to_host,
	.control_to_dev = xi_control_to_dev,
};

/* ---- boot guard ---- */

static void xi_guard_work(struct k_work *work)
{
	(void)work;
	if(xi.configured)
	{
		return;
	}
	if(xi.suspended && !xi.reset_seen)
	{
		/* bus idle since power-on (host asleep / charger): nothing to judge yet */
		P_k_work_schedule(&xi.guard_work, K_MSEC(XI_CONFIG_TIMEOUT_MS));
		return;
	}
	/* the host started enumerating (or USB never came up) but did not configure the Puck:
	 * count the attempt (done at boot) and restart; after XI_MAX_ATTEMPTS: Valve's layout */
	P_sys_reboot(SYS_REBOOT_WARM);
}

static void xi_msg_cb(struct usbd_context *const ctx, const struct usbd_msg *const msg)
{
	(void)ctx;
	switch(msg->type)
	{
	case USBD_MSG_SUSPEND:
		xi.suspended = 1;
		break;
	case USBD_MSG_RESUME:
		xi.suspended = 0;
		break;
	case USBD_MSG_RESET:
		xi.suspended = 0;
		xi.reset_seen = 1;
		break;
	default:
		break;
	}
}

/* ---- entry points (addresses in the table at the start of the blob) ---- */

int xi_boot_init(void)
{
	uint32_t g = XI_GUARD;
	uint32_t attempts = 0;
	bool fallback = false;

	memset(&xi, 0, sizeof(xi));
	if((g & XI_GUARD_MASK) == XI_GUARD_MAGIC)
	{
		attempts = g & XI_GUARD_ATTEMPTS;
		fallback = (g & XI_GUARD_FALLBACK) != 0U;
	}
	if(fallback || attempts >= XI_MAX_ATTEMPTS)
	{
		/* Valve's firmware as it is (until the Puck loses power) */
		xi_guard_set(XI_GUARD_FALLBACK);
		xi.mode = XI_MODE_FALLBACK;
		return P_shell_uart_init();
	}
	xi_guard_set(attempts + 1U);
	xi.mode = XI_MODE_ON;
	memcpy(&xi.desc, &xi_desc_tpl, sizeof(xi.desc));
	memcpy(&xi.msos, &xi_msos_tpl, sizeof(xi.msos));

	/* the CDC ACM class instance becomes the XInput class (its name and node stay) */
	struct usbd_class_data *cd = PUCK_CDC_CLASS_DATA;

	*(const struct usbd_class_api **)&cd->api = &xi_api;
	*(const struct usbd_cctx_vendor_req **)&cd->v_reqs = &xi_vreqs;

	/* vendor request 0x20: the MS OS 2.0 descriptor set */
	*(uint8_t *)&xi.vreq.code = XI_VENDOR_CODE;
	xi.vreq.to_host = xi_msos_to_host;
	xi.vreq.to_dev = NULL;
	xi.bos_nd.bos.utype = USBD_DUT_BOS_VREQ;
	*(struct usbd_vreq_node **)&xi.bos_nd.bos.vreq_nd = &xi.vreq;
	*(const void **)&xi.bos_nd.ptr = &xi_bos;
	xi.bos_nd.bLength = sizeof(xi_bos);
	xi.bos_nd.bDescriptorType = USB_DESC_BOS;

	P_k_work_init_delayable(&xi.guard_work, xi_guard_work);
	return 0; /* the shell on the CDC console is not started */
}

int xi_add_desc_hook(struct usbd_context *ctx, struct usbd_desc_node *dn)
{
	int ret = P_usbd_add_descriptor(ctx, dn); /* Valve's USB 2.0 extension descriptor */

	if(xi.mode == XI_MODE_ON && ret == 0)
	{
		(void)P_usbd_add_descriptor(ctx, &xi.bos_nd);
		(void)P_usbd_device_set_bcd_device(ctx, XI_BCD_DEVICE);
		(void)P_usbd_msg_register_cb(ctx, xi_msg_cb);
		P_k_work_schedule(&xi.guard_work, K_MSEC(XI_CONFIG_TIMEOUT_MS));
	}
	return ret;
}

/* diagnostics for later steps: mode, flags, counters */
const void *xi_state(void)
{
	return &xi;
}

__attribute__((section(".entry"), used)) const uintptr_t xi_entry[4] = {
	(uintptr_t)xi_boot_init, (uintptr_t)xi_add_desc_hook, (uintptr_t)xi_state, 0x58494E31u /* "XIN1" */
};
