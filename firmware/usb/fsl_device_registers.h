/* Minimal stand-in for NXP's device header, just what TinyUSB's ChipIdea/i.MX RT port and CMSIS
 * core_cm7.h need. The RT1040 in the Dual Stomp family uses USB1 (0x402E0000, IRQ 113) with
 * USBPHY1, as SORAN's update loader does. */
#pragma once
#include <stdint.h>

typedef enum IRQn {
    NonMaskableInt_IRQn = -14, HardFault_IRQn = -13, MemoryManagement_IRQn = -12, BusFault_IRQn = -11,
    UsageFault_IRQn = -10, SVCall_IRQn = -5, DebugMonitor_IRQn = -4, PendSV_IRQn = -2, SysTick_IRQn = -1,
    GPR_IRQ_IRQn = 41, SAI1_IRQn = 56, SAI3_RX_IRQn = 58, SAI3_TX_IRQn = 59, USB_OTG2_IRQn = 112, USB_OTG1_IRQn = 113,
} IRQn_Type;

#define __CM7_REV                 0x0101U
#define __MPU_PRESENT             1
#define __ICACHE_PRESENT          1
#define __DCACHE_PRESENT          1
#define __DTCM_PRESENT            1
#define __NVIC_PRIO_BITS          4
#define __Vendor_SysTickConfig    0
#define __FPU_PRESENT             1
#define __FPU_DP                  1
#include "core_cm7.h"

#define FSL_FEATURE_SOC_USBHS_COUNT 1
#define USB_BASE                  0x402E0000u
