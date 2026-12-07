    .syntax unified
    .thumb
    .macro TR addr, target
    .section .tr_\addr, "ax"
    .global tr_\addr
    .thumb_func
tr_\addr:
    b.w \target
    .endm
    TR 1fc1a, m_usbd_add_descriptor
    TR 1fae8, m_set_bcd_device
    TR 2011a, m_msg_register_cb
    TR 200c6, m_ep_buf_alloc
    TR 200ce, m_ep_enqueue
    TR ffbc,  m_net_buf_unref
    TR 1f9cc, m_add_mem
    TR 235d0, m_work_init_delayable
    TR 1abb8, m_work_schedule
    TR c650,  m_sys_reboot
    TR e1b4,  m_shell_init
    TR faa0,  m_read_tp

    .section .vectors, "a"
    .word 0x20300000
    .word reset_handler + 1
    .rept 14
    .word fault + 1
    .endr

    .text
    .thumb_func
    .global reset_handler
reset_handler:
    ldr r0, =0xE000ED88
    ldr r1, [r0]
    orr r1, r1, #(0xF << 20)
    str r1, [r0]
    dsb
    isb
    bl harness_main
1:  b 1b
    .thumb_func
fault:
    mov r0, #0x18
    ldr r1, =0x20026
    bkpt 0xab
2:  b 2b

    .section .blob, "ax"
    .incbin "../blob.bin"
