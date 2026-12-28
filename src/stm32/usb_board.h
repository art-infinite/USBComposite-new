/******************************************************************************
 * USBComposite for STM32duino (HAL-based port)
 *
 * Board-level USB disconnect configuration. Replaces <board/board.h> from
 * the Maple core.
 *
 * Most STM32F103 boards usable with stm32duino (Blue Pill, Black Pill, ...)
 * have a fixed 1.5k pull-up on USB D+ (PA12) and no dedicated disconnect
 * transistor. On such boards a disconnect is signalled to the host by
 * driving PA12 low for a short while (this is the "GENERIC_BOOTLOADER"
 * trick from Roger Clark's core); releasing the pin lets the pull-up
 * re-connect the device.
 *
 * If your board HAS a dedicated USB disconnect pin/transistor (e.g. the
 * original Maple uses PC12), define the following macros before building
 * (e.g. in build_opt.h or via -D flags):
 *
 *   USBCOMPOSITE_DISC_PORT          GPIO port of the disconnect pin, e.g. GPIOC
 *   USBCOMPOSITE_DISC_PIN           HAL pin mask, e.g. GPIO_PIN_12
 *   USBCOMPOSITE_DISC_DISCONNECT    pin level that disconnects (default 1)
 *   USBCOMPOSITE_DISC_CONNECT       pin level that connects (default 0)
 *
 * The MIT License (same as the original USBComposite library).
 *****************************************************************************/
#ifndef _USBCOMPOSITE_STM32_USB_BOARD_H_
#define _USBCOMPOSITE_STM32_USB_BOARD_H_

#include "usb_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Default: generic boards with a fixed D+ pull-up; disconnect by pulsing
 * PA12 (USB D+) low. */
#if !defined(USBCOMPOSITE_DISC_PORT)
#define USBCOMPOSITE_GENERIC_DISC 1
#endif

#ifndef USBCOMPOSITE_DISC_DISCONNECT
#define USBCOMPOSITE_DISC_DISCONNECT 1
#endif

#ifndef USBCOMPOSITE_DISC_CONNECT
#define USBCOMPOSITE_DISC_CONNECT 0
#endif

/* USB interrupt priority used for the USB low-priority IRQ. The stm32duino
 * core runs SysTick at TICK_INT_PRIORITY (15 by default); 0 keeps USB
 * responsive like the original libmaple setup. Override if needed. */
#ifndef USBCOMPOSITE_USB_IRQ_PRIO
#define USBCOMPOSITE_USB_IRQ_PRIO 0
#endif

#ifdef __cplusplus
}
#endif

#endif /* _USBCOMPOSITE_STM32_USB_BOARD_H_ */