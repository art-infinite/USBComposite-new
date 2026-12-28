/******************************************************************************
 * USBComposite for STM32duino (HAL-based port)
 *
 * Hardware abstraction glue between the USBComposite protocol stack and the
 * official ST stm32duino core (STM32 HAL). Replaces the libmaple pieces the
 * original library relied on:
 *
 *   - rcc_clk_enable(RCC_USB)      -> usb_hal_init()   (HAL RCC + 48 MHz USB clock)
 *   - nvic_irq_enable/disable(...) -> usb_hal_enable/disable_irq() (HAL NVIC)
 *   - gpio_set_mode/gpio_write_bit -> usb_hal_connect/disconnect() (HAL GPIO)
 *   - delay_us()                   -> core delayMicroseconds() (DWT based)
 *   - nvic_sys_reset()             -> usb_hal_system_reset() (CMSIS)
 *
 * Only the STM32F1 USB device IP (STM32F103 and clones such as GD32F103) is
 * supported. Connectivity-line F105/F107 (OTG_FS) and other series are not.
 *
 * The MIT License (same as the original USBComposite library).
 *****************************************************************************/
#ifndef _USBCOMPOSITE_STM32_USB_HAL_H_
#define _USBCOMPOSITE_STM32_USB_HAL_H_

#include "usb_types.h"
#include "usb_board.h"

#if !defined(USB_BASE) || defined(USB_OTG_FS_BASE)
#error "USBComposite-new: this library only supports the STM32F103-style USB device peripheral (STM32F1xx, not F105/F107 OTG)."
#endif

#if defined(USBCON)
#error "USBComposite-new: select 'USB: None' in the board menu. The core's built-in USB stack (CDC/HID) and this library both claim the USB peripheral and its interrupt and cannot be used together."
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* The USB low-priority interrupt used by the F1 USB device IP. It is shared
 * with CAN1 RX0 on this chip; the CAN peripheral cannot be used at the same
 * time as USBComposite. */
#define USBCOMPOSITE_USB_IRQn USB_LP_CAN1_RX0_IRQn

/* Enable the USB peripheral clock, derive a 48 MHz USB clock from the PLL
 * (PLLCLK/1.5 when running at 72 MHz, PLLCLK/1 when running at 48 MHz) and
 * enable the USB interrupt in the NVIC.
 * Returns false if the current clock tree cannot provide 48 MHz to USB
 * (e.g. a 64 MHz HSI-based system clock). */
bool usb_hal_init(void);

/* Disable the USB interrupt and put the peripheral into power-down. */
void usb_hal_deinit(void);

void usb_hal_enable_irq(void);
void usb_hal_disable_irq(void);

/* Signal a disconnect to the host, wait disconnect_delay_us, then (re)connect.
 * On generic boards (fixed 1.5k pull-up on D+) this pulses PA12 low and then
 * releases it; with USBCOMPOSITE_DISC_PORT defined it drives the dedicated
 * disconnect pin instead. */
void usb_hal_connect(uint32 disconnect_delay_us);

/* Signal a disconnect to the host and keep the device disconnected. */
void usb_hal_disconnect(void);

/* Microsecond delay (uses the stm32duino core's DWT-based implementation). */
void delayMicroseconds(unsigned int us);
static inline void delay_us(uint32 us) {
    delayMicroseconds((unsigned int)us);
}

/* System reset (CMSIS). */
void usb_hal_system_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* _USBCOMPOSITE_STM32_USB_HAL_H_ */