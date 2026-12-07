/* SPDX-License-Identifier: AGPL-3.0-or-later */
/* Functions and data of Valve's Puck firmware PROTEUS_FW_6AC6869B (Zephyr 4.4.0, NCS 3.4.0).
 * Found by masked byte signatures against the same functions of sc26re's Zephyr 4.4.1 build
 * (tools: sigmatch.py) and by reading the code around them; patch_puck.py checks the bytes
 * of every one of them before it patches. */
#pragma once

#include <stdint.h>

struct usbd_context;
struct usbd_desc_node;
struct usbd_class_data;
struct net_buf;
struct net_buf_simple;
struct k_work_delayable;
struct k_work;

#define PUCK_FN(addr, type) ((type)((uintptr_t)(addr) | 1U))

#define P_usbd_add_descriptor PUCK_FN(0x1fc1a, int (*)(struct usbd_context *, struct usbd_desc_node *))
#define P_usbd_device_set_bcd_device PUCK_FN(0x1fae8, int (*)(struct usbd_context *, uint16_t))
#define P_usbd_msg_register_cb \
	PUCK_FN(0x2011a, int (*)(struct usbd_context *, void (*)(struct usbd_context *const, const struct usbd_msg *const)))
#define P_usbd_ep_buf_alloc PUCK_FN(0x200c6, struct net_buf * (*)(const struct usbd_class_data *, uint8_t, size_t))
#define P_usbd_ep_enqueue PUCK_FN(0x200ce, int (*)(const struct usbd_class_data *, struct net_buf *))
#define P_net_buf_unref PUCK_FN(0xffbc, void (*)(struct net_buf *))
#define P_net_buf_simple_add_mem PUCK_FN(0x1f9cc, void *(*)(struct net_buf_simple *, const void *, size_t))
#define P_k_work_init_delayable PUCK_FN(0x235d0, void (*)(struct k_work_delayable *, void (*)(struct k_work *)))
#define P_k_work_schedule PUCK_FN(0x1abb8, int (*)(struct k_work_delayable *, k_timeout_t))
#define P_sys_reboot PUCK_FN(0xc650, void (*)(int))
#define P_shell_uart_init PUCK_FN(0xe1b4, int (*)(void))
#define P_read_tp PUCK_FN(0xfaa0, uintptr_t (*)(void))

#define PUCK_ERRNO_TLS_OFFSET 0xc
/* struct usbd_class_data of "cdc_acm_0" (RAM, .data) */
#define PUCK_CDC_CLASS_DATA ((struct usbd_class_data *)0x2000937cu)
/* Valve's "host output report for this slot" (0xb3a0): queues it to the controller as
 * radio app data type 5 (what the controller plays as haptics); 0 or -EAGAIN (not connected) */
#define P_slot_output PUCK_FN(0xb3a0, int (*)(void *, const uint8_t *, uint32_t))
