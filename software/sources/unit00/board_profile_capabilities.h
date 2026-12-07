#ifndef DPAD_BOARD_NO_EXTERNAL_IO_CAPABILITIES_H
#define DPAD_BOARD_NO_EXTERNAL_IO_CAPABILITIES_H
/* Future explicit firmware build contract, not included by current 143a8. */
#if !defined(DPAD_NO_EXTERNAL_IO_PROFILE) || DPAD_NO_EXTERNAL_IO_PROFILE != 1
#error "This header requires deliberate DPAD_NO_EXTERNAL_IO_PROFILE=1 selection"
#endif
#define DPAD_BOARD_HAS_EXTERNAL_USER_IRQ 0
#define DPAD_BOARD_HAS_AXI_A_DEVICE 0
#define DPAD_BOARD_HAS_PHYSICAL_I2C 0
/* Drivers must return unsupported BEFORE any MMIO access; no fake MMIO result. */
#endif
