/******************************************************************************
 * USBComposite for STM32duino (HAL-based port)
 *
 * Compatibility types replacing libmaple/libmaple_types.h and libmaple/util.h.
 * The protocol layer of USBComposite uses the short libmaple type names
 * (uint8, uint16, uint32, ...) and the __IO / __packed / BIT() helpers.
 * Here they are provided on top of stdint + CMSIS instead of libmaple.
 *
 * The MIT License (same as the original USBComposite library).
 *****************************************************************************/
#ifndef _USBCOMPOSITE_STM32_USB_TYPES_H_
#define _USBCOMPOSITE_STM32_USB_TYPES_H_

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>

/* CMSIS device header + STM32F1 HAL (stm32duino core). stm32_def.h selects
 * the device header; stm32f1xx_hal.h pulls in the HAL with the core's
 * hal_conf. Including the HAL here also keeps the enum definitions in
 * usb_lib/usb_type.h consistent with HAL. */
#include "stm32_def.h"
#include "stm32f1xx_hal.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef uint8_t  uint8;
typedef uint16_t uint16;
typedef uint32_t uint32;
typedef uint64_t uint64;

typedef int8_t  int8;
typedef int16_t int16;
typedef int32_t int32;
typedef int64_t int64;

typedef void (*voidFuncPtr)(void);
typedef void (*voidArgumentFuncPtr)(void *);

#ifndef __packed
#define __packed __attribute__((__packed__))
#endif

#ifndef __weak
#define __weak __attribute__((weak))
#endif

#ifndef __unused
#define __unused __attribute__((unused))
#endif

#ifndef BIT
#define BIT(shift) (1UL << (shift))
#endif

#ifndef NULL
#define NULL 0
#endif

/* libmaple's ASSERT_FAULT(): halt on a failed internal consistency check.
 * Keep it a no-op by default, like libmaple's release build. */
#ifndef ASSERT_FAULT
#define ASSERT_FAULT(exp) ((void)(0))
#endif

#ifdef __cplusplus
}
#endif

#endif /* _USBCOMPOSITE_STM32_USB_TYPES_H_ */