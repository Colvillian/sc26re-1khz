/* Runs the exact blob.bin that goes into the Puck (at 0x32380) on an emulated Cortex-M4
 * (qemu mps2-an386), with Valve's functions replaced by mocks at their real addresses. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

#include <zephyr/kernel.h>
#include <zephyr/usb/usbd.h>
#include <zephyr/drivers/usb/udc.h>

/* ---- semihosting ---- */
static int sh(int op, void *arg)
{
	register int r0 __asm__("r0") = op;
	register void *r1 __asm__("r1") = arg;
	__asm__ volatile("bkpt 0xab" : "+r"(r0) : "r"(r1) : "memory");
	return r0;
}
static void puts_(const char *s) { sh(0x04, (void *)s); }
static void putn(long v)
{
	char b[16];
	int i = 15;
	int neg = v < 0;
	unsigned long u = neg ? -v : v;
	b[i] = 0;
	do { b[--i] = '0' + u % 10; u /= 10; } while(u);
	if(neg) b[--i] = '-';
	puts_(&b[i]);
}
static void puthex(unsigned long v)
{
	char b[11] = "0x";
	for(int i = 0; i < 8; i++) b[2 + i] = "0123456789abcdef"[(v >> (28 - 4 * i)) & 15];
	b[10] = 0;
	puts_(b);
}
static int fails, checks;
#define CHECK(c) do { checks++; if(!(c)) { fails++; puts_("FAIL line "); putn(__LINE__); puts_(": " #c "\n"); } } while(0)
static void finish(void)
{
	puts_("checks "); putn(checks); puts_(", failures "); putn(fails); puts_("\n");
	sh(0x18, (void *)0x20026);
}

/* ---- the Puck's memory the blob touches ---- */
#define GUARD (*(volatile uint32_t *)0x2001ffc8u)
#define CDATA ((struct usbd_class_data *)0x2000937cu)
static const struct usbd_class_api valve_cdc_api; /* stand-in for Valve's CDC API */
static const char cdc_name[] = "cdc_acm_0";

/* ---- mocks ---- */
static struct usbd_context *ctx_fake = (struct usbd_context *)0x20009ebcu;
static struct usbd_desc_node valve_ext;
static int add_desc_ret, add_desc_n, bcd_n, msg_reg_n, sched_n, reboot_n, shell_n, enq_n, unref_n, init_dw_n;
static struct usbd_desc_node *last_desc;
static uint16_t last_bcd;
static usbd_msg_cb_t msg_cb;
static int64_t last_ticks;
static void (*work_handler)(struct k_work *);
static uint8_t last_enq_ep;
static uint32_t tls[8];

int m_usbd_add_descriptor(struct usbd_context *c, struct usbd_desc_node *d)
{
	add_desc_n++;
	last_desc = d;
	if(d == &valve_ext) return add_desc_ret;
	return c == ctx_fake ? 0 : -1;
}
int m_set_bcd_device(struct usbd_context *c, uint16_t b) { bcd_n++; last_bcd = b; return c == ctx_fake ? 0 : -1; }
int m_msg_register_cb(struct usbd_context *c, usbd_msg_cb_t cb) { msg_reg_n++; msg_cb = cb; (void)c; return 0; }

static struct
{
	struct net_buf nb;
	struct udc_buf_info bi;
} bufs[4];
static uint8_t bufmem[4][128];
static int nb_i;
struct net_buf *m_ep_buf_alloc(const struct usbd_class_data *cd, uint8_t ep, size_t size)
{
	(void)cd;
	struct net_buf *b = &bufs[nb_i].nb;
	memset(&bufs[nb_i], 0, sizeof(bufs[0]));
	b->__buf = bufmem[nb_i];
	b->data = bufmem[nb_i];
	b->size = size;
	((struct udc_buf_info *)net_buf_user_data(b))->ep = ep;
	nb_i = (nb_i + 1) & 3;
	return b;
}
static uint8_t last_enq_data[32];
static int last_enq_len;
static struct net_buf *last_enq_buf;
int m_ep_enqueue(const struct usbd_class_data *cd, struct net_buf *b)
{
	enq_n++;
	last_enq_ep = ((struct udc_buf_info *)net_buf_user_data(b))->ep;
	last_enq_len = b->len;
	last_enq_buf = b;
	memcpy(last_enq_data, b->data, b->len < 32 ? b->len : 32);
	return cd == CDATA ? 0 : -1;
}
static int slot_out_n;
static void *slot_out_slot;
static uint8_t slot_out_msg[8];
static uint32_t slot_out_len;
int m_slot_output(void *slot, const uint8_t *buf, uint32_t len)
{
	slot_out_n++;
	slot_out_slot = slot;
	slot_out_len = len;
	memcpy(slot_out_msg, buf, len < 8 ? len : 8);
	return 0;
}
static volatile uint32_t fake_rtc;
static void advance_ms(uint32_t ms) { fake_rtc = (fake_rtc + ms * 32768u / 1000u) & 0xffffffu; }
extern int call_tramp(uint32_t id, void *slot, uint8_t *tlv, uint8_t *base);
extern uint32_t tr_apsr;
void m_net_buf_unref(struct net_buf *b) { (void)b; unref_n++; }
void *m_add_mem(struct net_buf_simple *s, const void *src, size_t n)
{
	uint8_t *p = s->data + s->len;
	memcpy(p, src, n);
	s->len += n;
	return p;
}
void m_work_init_delayable(struct k_work_delayable *dw, void (*h)(struct k_work *)) { (void)dw; init_dw_n++; work_handler = h; }
int m_work_schedule(struct k_work_delayable *dw, k_timeout_t t) { (void)dw; sched_n++; last_ticks = t.ticks; return 1; }
void m_sys_reboot(int type) { (void)type; reboot_n++; }
int m_shell_init(void) { shell_n++; return 0x55; }
uintptr_t m_read_tp(void) { return (uintptr_t)tls; }

/* ---- helpers ---- */
static const uintptr_t *entry = (const uintptr_t *)0x32380u;
static int boot(void)
{
	int r = ((int (*)(void))entry[0])();
	void *st = ((void *(*)(void))entry[2])();

	CHECK(*(uint32_t *)st == 0x40011504u || r == 0x55); /* the blob reads RTC1 */
	*(volatile uint32_t **)st = &fake_rtc;
	return r;
}
static int hook(void) { return ((int (*)(struct usbd_context *, struct usbd_desc_node *))entry[1])(ctx_fake, &valve_ext); }

static void reset_world(void)
{
	/* what a reset does to Valve's .data, and our mock counters */
	CDATA->name = cdc_name;
	CDATA->uds_ctx = ctx_fake;
	*(const struct usbd_class_api **)&CDATA->api = &valve_cdc_api;
	*(const struct usbd_cctx_vendor_req **)&CDATA->v_reqs = NULL;
	CDATA->priv = (void *)0x24230;
	add_desc_ret = 0;
	add_desc_n = bcd_n = msg_reg_n = sched_n = reboot_n = shell_n = enq_n = unref_n = init_dw_n = slot_out_n = 0;
	msg_cb = NULL;
	work_handler = NULL;
	memset((void *)0x2001fc00, 0xa5, 0x300); /* the blob must not rely on RAM contents */
}

static void send_msg(enum usbd_msg_type t)
{
	struct usbd_msg m = { .type = t };
	msg_cb(ctx_fake, &m);
}

static struct net_buf ctl;
static uint8_t ctlmem[256];
static struct net_buf *ctl_buf(size_t size)
{
	memset(&ctl, 0, sizeof(ctl));
	memset(ctlmem, 0xee, sizeof(ctlmem));
	ctl.__buf = ctl.data = ctlmem;
	ctl.size = size;
	return &ctl;
}
static struct usb_setup_packet setup(uint8_t bm, uint8_t req, uint16_t val, uint16_t idx, uint16_t len)
{
	struct usb_setup_packet s;
	memset(&s, 0, sizeof(s));
	s.bmRequestType = bm;
	s.bRequest = req;
	s.wValue = val;
	s.wIndex = idx;
	s.wLength = len;
	return s;
}

void harness_main(void)
{
	puts_("Puck XInput blob test\n");
	CHECK(entry[3] == 0x58494E32u);
	valve_ext.bDescriptorType = USB_DESC_BOS;
	valve_ext.bLength = 7;

	/* ===== 1. power-on (random retained word): XInput ===== */
	reset_world();
	GUARD = 0x12345678u;
	CHECK(boot() == 0);
	CHECK(GUARD == 0x58490001u);
	CHECK(shell_n == 0);
	CHECK(CDATA->api != &valve_cdc_api && CDATA->api != NULL);
	CHECK(CDATA->v_reqs != NULL && CDATA->v_reqs->len == 1 && CDATA->v_reqs->reqs[0] == 0x01);
	CHECK(CDATA->name == cdc_name && CDATA->priv == (void *)0x24230);
	CHECK(init_dw_n == 1 && work_handler != NULL);
	const struct usbd_class_api *api = CDATA->api;
	CHECK(api->init && api->get_desc && api->enable && api->disable && api->request && api->control_to_host &&
	      api->control_to_dev);
	CHECK(api->feature_halt == NULL && api->update == NULL && api->sof == NULL && api->suspended == NULL &&
	      api->resumed == NULL && api->shutdown == NULL);

	CHECK(hook() == 0);
	CHECK(add_desc_n == 2);
	struct usbd_desc_node *bos = last_desc;
	CHECK(bos != &valve_ext && bos->bDescriptorType == USB_DESC_BOS && bos->bLength == 28);
	CHECK(bos->bos.utype == USBD_DUT_BOS_VREQ && bos->bos.vreq_nd != NULL);
	CHECK(bos->bos.vreq_nd->code == 0x20 && bos->bos.vreq_nd->to_host != NULL && bos->bos.vreq_nd->to_dev == NULL);
	CHECK(!sys_dnode_is_linked(&bos->node) && !sys_dnode_is_linked(&bos->bos.vreq_nd->node));
	{
		const uint8_t *p = bos->ptr;
		static const uint8_t exp[28] = { 28, 0x10, 0x05, 0x00, 0xDF, 0x60, 0xDD, 0xD8, 0x89, 0x45, 0xC7, 0x4C, 0x9C, 0xD2,
		                                 0x65, 0x9D, 0x9E, 0x64, 0x8A, 0x9F, 0x00, 0x00, 0x03, 0x06, 74, 0x00, 0x20, 0x00 };
		CHECK(memcmp(p, exp, 28) == 0);
	}
	CHECK(bcd_n == 1 && last_bcd == 0x04F0);
	CHECK(msg_reg_n == 1 && msg_cb != NULL);
	CHECK(sched_n == 1 && last_ticks == 15 * 32768);

	CHECK(api->init(CDATA) == 0);
	const struct usb_desc_header *const *d = api->get_desc(CDATA, USBD_SPEED_FS);
	static const uint8_t lens[] = { 9, 17, 7, 7, 9, 0 }, types[] = { 4, 0x21, 5, 5, 4, 0 };
	for(int i = 0; i < 6; i++)
	{
		CHECK(d[i]->bLength == lens[i] && d[i]->bDescriptorType == types[i]);
	}
	struct usb_if_descriptor *if0 = (void *)d[0], *if1 = (void *)d[4];
	struct usb_ep_descriptor *in = (void *)d[2], *out = (void *)d[3];
	const uint8_t *xusb = (const uint8_t *)d[1];
	CHECK(if0->bNumEndpoints == 2 && if0->bInterfaceClass == 0xFF && if0->bInterfaceSubClass == 0x5D &&
	      if0->bInterfaceProtocol == 0x01 && if0->bAlternateSetting == 0);
	CHECK(if1->bNumEndpoints == 0 && if1->bInterfaceClass == 0xFF && if1->bInterfaceSubClass == 0 &&
	      if1->bInterfaceProtocol == 0 && if1->bAlternateSetting == 0);
	CHECK(in->bEndpointAddress == 0x81 && in->bmAttributes == 3 && in->wMaxPacketSize == 32 && in->bInterval == 1);
	CHECK(out->bEndpointAddress == 0x01 && out->bmAttributes == 3 && out->wMaxPacketSize == 32 && out->bInterval == 8);
	CHECK(xusb[6] == 0x81 && xusb[13] == 0x01);
	/* the stack renumbers in place */
	if0->bInterfaceNumber = 0;
	if1->bInterfaceNumber = 1;
	in->bEndpointAddress = 0x83;
	out->bEndpointAddress = 0x02;
	d = api->get_desc(CDATA, USBD_SPEED_FS);
	CHECK(xusb[6] == 0x83 && xusb[13] == 0x02);

	/* MS OS 2.0 descriptor set */
	{
		struct usb_setup_packet s = setup(0xC0, 0x20, 0, 7, 0xff);
		struct net_buf *b = ctl_buf(128);
		CHECK(bos->bos.vreq_nd->to_host(ctx_fake, &s, b) == 0);
		CHECK(b->len == 74);
		static const uint8_t exp[74] = {
			10, 0, 0, 0, 0, 0, 3, 6, 74, 0,                 /* set header, Windows 8.1 */
			8, 0, 1, 0, 0, 0, 64, 0,                        /* configuration subset */
			8, 0, 2, 0, 0, 0, 28, 0,                        /* function: interface 0 */
			20, 0, 3, 0, 'X', 'U', 'S', 'B', '1', '0', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
			8, 0, 2, 0, 1, 0, 28, 0,                        /* function: interface 1 */
			20, 0, 3, 0, 'W', 'I', 'N', 'U', 'S', 'B', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
		};
		CHECK(memcmp(b->data, exp, 74) == 0);
		s = setup(0xC0, 0x20, 0, 7, 10);
		b = ctl_buf(128);
		CHECK(bos->bos.vreq_nd->to_host(ctx_fake, &s, b) == 0 && b->len == 10);
		s = setup(0xC0, 0x20, 0, 7, 0xff);
		b = ctl_buf(40);
		CHECK(bos->bos.vreq_nd->to_host(ctx_fake, &s, b) == 0 && b->len == 40);
		s = setup(0xC0, 0x20, 0, 6, 0xff);
		b = ctl_buf(128);
		CHECK(bos->bos.vreq_nd->to_host(ctx_fake, &s, b) == -ENOTSUP && b->len == 0);
	}
	/* vendor / class requests */
	{
		struct usb_setup_packet s = setup(0xC0, 0x01, 0, 0, 4);
		struct net_buf *b = ctl_buf(64);
		static const uint8_t id[4] = { 0x26, 0x20, 0xDE, 0x28 };
		tls[3] = 0;
		CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 4 && memcmp(b->data, id, 4) == 0 && tls[3] == 0);
		s = setup(0xC1, 0x01, 0x0100, 0, 20);
		b = ctl_buf(64);
		CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 20 && b->data[1] == 0x14 && b->data[3] == 0xF7);
		s = setup(0xC1, 0x01, 0x0000, 0, 8);
		b = ctl_buf(64);
		CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 8 && b->data[1] == 0x08 && b->data[3] == 0xFF);
		s = setup(0xA1, 0x01, 0x0100, 0, 20);
		b = ctl_buf(64);
		CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 20 && b->data[1] == 0x14 && b->data[2] == 0);
		s = setup(0xC1, 0x05, 0, 0, 8);
		b = ctl_buf(64);
		CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 0 && (int)tls[3] == -ENOTSUP);
		s = setup(0x41, 0x00, 0, 0, 0);
		CHECK(api->control_to_dev(CDATA, &s, NULL) == 0);
	}
	/* SET_CONFIGURATION */
	enq_n = sched_n = 0;
	api->enable(CDATA);
	CHECK(GUARD == 0x58490000u);
	CHECK(sched_n == 1); /* the owner tick starts */
	CHECK(enq_n == 2 && last_enq_ep == 0x83 && last_enq_len == 20 && last_enq_data[1] == 20 &&
	      last_enq_data[2] == 0); /* OUT buffer, then the pad at rest */
	CHECK(api->request(CDATA, last_enq_buf, 0) == 0);
	/* transfers */
	{
		struct net_buf *b = m_ep_buf_alloc(CDATA, 0x02, 32);
		b->len = 8;
		enq_n = unref_n = 0;
		CHECK(api->request(CDATA, b, 0) == 0 && unref_n == 1 && enq_n == 1 && last_enq_ep == 0x02);
		b = m_ep_buf_alloc(CDATA, 0x02, 32);
		enq_n = unref_n = 0;
		CHECK(api->request(CDATA, b, -ECONNABORTED) == 0 && unref_n == 1 && enq_n == 0);
		b = m_ep_buf_alloc(CDATA, 0x83, 32);
		enq_n = unref_n = 0;
		CHECK(api->request(CDATA, b, 0) == 0 && unref_n == 1 && enq_n == 0);
	}
	/* the guard work after a good enumeration is the owner tick: no restart */
	sched_n = reboot_n = 0;
	send_msg(USBD_MSG_RESET);
	work_handler(NULL);
	CHECK(reboot_n == 0 && sched_n == 1);
	api->disable(CDATA);
	{
		struct net_buf *b = m_ep_buf_alloc(CDATA, 0x02, 32);
		enq_n = 0;
		CHECK(api->request(CDATA, b, 0) == 0 && enq_n == 0);
	}

	/* ===== 2. enumeration fails twice -> Valve's layout until power loss ===== */
	reset_world();
	CHECK(boot() == 0 && GUARD == 0x58490001u);
	CHECK(hook() == 0);
	send_msg(USBD_MSG_RESET);
	work_handler(NULL);
	CHECK(reboot_n == 1);
	reset_world(); /* warm reboot: the guard word survives */
	CHECK(boot() == 0 && GUARD == 0x58490002u && CDATA->api != &valve_cdc_api);
	CHECK(hook() == 0);
	send_msg(USBD_MSG_SUSPEND);
	send_msg(USBD_MSG_RESET);
	send_msg(USBD_MSG_SUSPEND);
	work_handler(NULL);
	CHECK(reboot_n == 1 && sched_n == 1); /* reset seen: suspend does not keep it waiting */
	reset_world();
	CHECK(boot() == 0x55 && shell_n == 1); /* fallback: Valve's shell init runs, its result passes */
	CHECK(GUARD == 0x58498000u);
	CHECK(CDATA->api == &valve_cdc_api && CDATA->v_reqs == NULL);
	CHECK(hook() == 0 && add_desc_n == 1 && bcd_n == 0 && msg_reg_n == 0 && sched_n == 0);
	reset_world();
	CHECK(boot() == 0x55 && GUARD == 0x58498000u && CDATA->api == &valve_cdc_api); /* still, after a warm reboot */
	reset_world();
	GUARD = 0x00000000u; /* power lost */
	CHECK(boot() == 0 && GUARD == 0x58490001u && CDATA->api != &valve_cdc_api);

	/* ===== 3. host asleep at power-on: wait, no reboot ===== */
	reset_world();
	GUARD = 0xdeadbeefu;
	CHECK(boot() == 0);
	CHECK(hook() == 0);
	send_msg(USBD_MSG_SUSPEND);
	sched_n = 0;
	work_handler(NULL);
	CHECK(reboot_n == 0 && sched_n == 1 && last_ticks == 15 * 32768);
	work_handler(NULL);
	CHECK(reboot_n == 0 && sched_n == 2);
	send_msg(USBD_MSG_RESUME);
	send_msg(USBD_MSG_RESET);
	CDATA->api->enable(CDATA); /* the host woke up and configured the Puck */
	work_handler(NULL);
	CHECK(reboot_n == 0 && GUARD == 0x58490000u);

	/* ===== 4. USB never came up (no message at all): restart ===== */
	reset_world();
	CHECK(boot() == 0 && hook() == 0);
	work_handler(NULL);
	CHECK(reboot_n == 1);

	/* ===== 5. Valve's own descriptor failed: nothing more is added ===== */
	reset_world();
	GUARD = 0;
	CHECK(boot() == 0);
	add_desc_ret = -12;
	CHECK(hook() == -12 && add_desc_n == 1 && bcd_n == 0 && msg_reg_n == 0 && sched_n == 0);

	/* ===== 6. retained word with the magic and a stale count over the limit ===== */
	reset_world();
	GUARD = 0x58490007u;
	CHECK(boot() == 0x55 && GUARD == 0x58498000u);

	/* ===== 7. step 2: reports 0x70 from the radio, rumble and status back ===== */
	reset_world();
	GUARD = 0;
	fake_rtc = 0xfff000u; /* close to the 24-bit wrap */
	CHECK(boot() == 0 && hook() == 0);
	api = CDATA->api;
	CHECK(api->init(CDATA) == 0);
	d = api->get_desc(CDATA, USBD_SPEED_FS);
	((struct usb_ep_descriptor *)d[2])->bEndpointAddress = 0x81;
	((struct usb_ep_descriptor *)d[3])->bEndpointAddress = 0x01;
	{
		static uint8_t slotA[16], slotB[16];
		uint8_t tlv[2 + 21], base[1];
		uint8_t rep[21] = { 0x70, 0x00, 0x14, 0x10, 0x00, 0xff, 0x00, 0x34, 0x12 };
		void (*xi_tlv_fn)(void *, const uint8_t *, uint32_t);
		const uint8_t *in_buf;

		(void)base;
		/* before SET_CONFIGURATION nothing goes to USB, nothing to the controller */
		enq_n = slot_out_n = 0;
		tlv[0] = 21; tlv[1] = 6; memcpy(&tlv[2], rep, 21);
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2); /* handled: on to the next TLV */
		CHECK(enq_n == 0);
		CHECK(slot_out_n == 1 && slot_out_slot == slotA && slot_out_len == 6 && slot_out_msg[0] == 0xF7 &&
		      slot_out_msg[1] == 0x58 && slot_out_msg[2] == 1 && slot_out_msg[3] == 0); /* owner told: not read (not configured) */
		/* other IDs go on as before, with the flags of "cmp r0, #0x41" */
		tlv[2] = 0x41;
		CHECK(call_tramp(0x41, slotA, tlv, tlv) == 1 && (tr_apsr & (1u << 30)));
		tlv[2] = 0x42;
		CHECK(call_tramp(0x42, slotA, tlv, tlv) == 1 && !(tr_apsr & (1u << 30)));
		tlv[2] = 0x70;

		enq_n = 0;
		api->enable(CDATA);
		CHECK(enq_n == 2 && last_enq_ep == 0x81 && last_enq_len == 20 && memcmp(last_enq_data, &rep[1], 20) == 0);
		in_buf = (const uint8_t *)last_enq_buf;
		(void)in_buf;
		struct net_buf *inb = last_enq_buf;
		/* the same report again while the first waits: nothing new */
		enq_n = slot_out_n = 0;
		advance_ms(10);
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && enq_n == 0);
		/* a changed one waits for the endpoint */
		tlv[3 + 3] = 0x20; /* A -> B button */
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && enq_n == 0);
		CHECK(api->request(CDATA, inb, 0) == 0); /* the host took the first */
		CHECK(enq_n == 1 && last_enq_ep == 0x81 && last_enq_data[3] == 0x20);
		inb = last_enq_buf;
		enq_n = 0;
		CHECK(api->request(CDATA, inb, 0) == 0 && enq_n == 0); /* nothing newer */
		/* the same report later: not sent again */
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && enq_n == 0);
		/* another controller while the first one sends: ignored */
		tlv[3 + 3] = 0x40;
		enq_n = slot_out_n = 0;
		CHECK(call_tramp(0x70, slotB, tlv, tlv) == 2 && enq_n == 0 && slot_out_n == 0);
		/* rumble from the game (OUT endpoint) -> status to the owner at once */
		{
			struct net_buf *ob = m_ep_buf_alloc(CDATA, 0x01, 32);
			static const uint8_t rum[8] = { 0x00, 0x08, 0x00, 0xC0, 0x40, 0, 0, 0 };
			memcpy(ob->data, rum, 8);
			ob->len = 8;
			slot_out_n = enq_n = 0;
			CHECK(api->request(CDATA, ob, 0) == 0);
			CHECK(slot_out_n == 1 && slot_out_slot == slotA && slot_out_msg[3] == 1 && slot_out_msg[4] == 0xC0 &&
			      slot_out_msg[5] == 0x40);
			CHECK(enq_n == 1 && last_enq_ep == 0x01); /* next OUT buffer */
			/* the same rumble again: no extra status within 200 ms */
			ob = m_ep_buf_alloc(CDATA, 0x01, 32);
			memcpy(ob->data, rum, 8);
			ob->len = 8;
			slot_out_n = 0;
			CHECK(api->request(CDATA, ob, 0) == 0 && slot_out_n == 0);
			/* SET_REPORT rumble (control) */
			struct usb_setup_packet s = setup(0x21, 0x09, 0x0200, 0, 8);
			struct net_buf *cb = ctl_buf(64);
			static const uint8_t stop[8] = { 0x00, 0x08, 0x00, 0x00, 0x00, 0, 0, 0 };
			memcpy(cb->data, stop, 8);
			cb->len = 8;
			CHECK(api->control_to_dev(CDATA, &s, cb) == 0);
			CHECK(slot_out_n == 1 && slot_out_msg[4] == 0 && slot_out_msg[5] == 0);
		}
		/* periodic status while the owner sends: every 200 ms */
		slot_out_n = 0;
		advance_ms(150);
		tlv[3 + 3] = 0x20;
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && slot_out_n == 0);
		advance_ms(60);
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && slot_out_n == 1 && slot_out_msg[3] == 1);
		/* GET_REPORT: the pad now */
		{
			struct usb_setup_packet s = setup(0xA1, 0x01, 0x0100, 0, 20);
			struct net_buf *b = ctl_buf(64);
			CHECK(api->control_to_host(CDATA, &s, b) == 0 && b->len == 20 && b->data[3] == 0x20 && b->data[7] == 0x12);
		}
		/* the host stops reading: after 250 ms the status says so */
		tlv[3 + 3] = 0x80;
		enq_n = 0;
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && enq_n == 1); /* queued, never taken */
		advance_ms(300);
		slot_out_n = 0;
		work_handler(NULL); /* the tick */
		CHECK(slot_out_n == 1 && slot_out_msg[3] == 0);
		CHECK(api->request(CDATA, last_enq_buf, 0) == 0); /* it was taken after all */
		slot_out_n = 0;
		work_handler(NULL);
		CHECK(slot_out_n == 1 && slot_out_msg[3] == 1); /* live again: flags changed */
		/* the owner stops sending: after 1 s the pad goes to rest and another controller can have it */
		advance_ms(1000);
		enq_n = sched_n = 0;
		work_handler(NULL);
		CHECK(sched_n == 1 && last_ticks == 200 * 32768 / 1000 + (200 * 32768 % 1000 ? 1 : 0));
		CHECK(enq_n == 1 && last_enq_data[0] == 0 && last_enq_data[1] == 20 && last_enq_data[3] == 0 &&
		      last_enq_data[8] == 0);
		CHECK(api->request(CDATA, last_enq_buf, 0) == 0);
		slot_out_n = enq_n = 0;
		tlv[3 + 3] = 0x40;
		CHECK(call_tramp(0x70, slotB, tlv, tlv) == 2 && enq_n == 1 && last_enq_data[3] == 0x40);
		CHECK(slot_out_n == 1 && slot_out_slot == slotB && slot_out_msg[3] == 1);
		/* malformed: short or another ID through the C entry */
		xi_tlv_fn = NULL;
		(void)xi_tlv_fn;
		tlv[0] = 10;
		enq_n = slot_out_n = 0;
		advance_ms(5);
		tlv[3 + 3] = 0x10;
		CHECK(call_tramp(0x70, slotB, tlv, tlv) == 2 && enq_n == 0 && slot_out_n == 0);
		tlv[0] = 21;
		/* host disables the configuration: no USB transfers */
		api->disable(CDATA);
		enq_n = 0;
		CHECK(call_tramp(0x70, slotB, tlv, tlv) == 2 && enq_n == 0);
	}

	/* ===== 8. fallback (Valve's layout): reports 0x70 are dropped as before ===== */
	reset_world();
	GUARD = 0x58498000u;
	CHECK(boot() == 0x55);
	{
		static uint8_t slotA[16];
		uint8_t tlv[2 + 21] = { 21, 6, 0x70 };
		enq_n = slot_out_n = 0;
		CHECK(call_tramp(0x70, slotA, tlv, tlv) == 2 && enq_n == 0 && slot_out_n == 0);
	}

	/* the blob's RAM stays inside its 768 bytes */
	CHECK((uintptr_t)bos >= 0x2001fc00u && (uintptr_t)bos < 0x2001ff00u);
	CHECK((uintptr_t)d[0] >= 0x2001fc00u && (uintptr_t)d[0] < 0x2001ff00u);
	finish();
}
