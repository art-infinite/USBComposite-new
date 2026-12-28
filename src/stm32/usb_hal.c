/******************************************************************************
 * USBComposite for STM32duino (HAL-based port)
 *
 * HAL glue: USB clock tree, NVIC, disconnect GPIO, reset.
 * See usb_hal.h for the API description.
 *
 * The MIT License (same as the original USBComposite library).
 *****************************************************************************/

#include "usb_hal.h"

#ifdef USBCOMPOSITE_GENERIC_DISC
/* Generic F103 boards: USB D+ is PA12 with a fixed 1.5k pull-up to 3.3V.
 * Driving PA12 low forces SE0 (host sees disconnect/reset); releasing it
 * lets the pull-up bring D+ high again (host sees connect). */
#define DISC_GPIO_PORT GPIOA
#define DISC_GPIO_PIN  GPIO_PIN_12

static void disc_pin_low(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef g = {0};
    g.Pin = DISC_GPIO_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(DISC_GPIO_PORT, &g);
    HAL_GPIO_WritePin(DISC_GPIO_PORT, DISC_GPIO_PIN, GPIO_PIN_RESET);
}

static void disc_pin_release(void) {
    GPIO_InitTypeDef g = {0};
    g.Pin = DISC_GPIO_PIN;
    g.Mode = GPIO_MODE_INPUT;
    g.Pull = GPIO_NOPULL;
    HAL_GPIO_Init(DISC_GPIO_PORT, &g);
}
#else
/* Board with a dedicated disconnect pin/transistor. */
static void disc_gpio_clk_enable(void) {
    if (USBCOMPOSITE_DISC_PORT == GPIOA) { __HAL_RCC_GPIOA_CLK_ENABLE(); }
#ifdef GPIOB
    else if (USBCOMPOSITE_DISC_PORT == GPIOB) { __HAL_RCC_GPIOB_CLK_ENABLE(); }
#endif
#ifdef GPIOC
    else if (USBCOMPOSITE_DISC_PORT == GPIOC) { __HAL_RCC_GPIOC_CLK_ENABLE(); }
#endif
#ifdef GPIOD
    else if (USBCOMPOSITE_DISC_PORT == GPIOD) { __HAL_RCC_GPIOD_CLK_ENABLE(); }
#endif
#ifdef GPIOE
    else if (USBCOMPOSITE_DISC_PORT == GPIOE) { __HAL_RCC_GPIOE_CLK_ENABLE(); }
#endif
}

static void disc_pin_init(void) {
    disc_gpio_clk_enable();
    GPIO_InitTypeDef g = {0};
    g.Pin = USBCOMPOSITE_DISC_PIN;
    g.Mode = GPIO_MODE_OUTPUT_PP;
    g.Pull = GPIO_NOPULL;
    g.Speed = GPIO_SPEED_FREQ_HIGH;
    HAL_GPIO_Init(USBCOMPOSITE_DISC_PORT, &g);
}
#endif /* USBCOMPOSITE_GENERIC_DISC */

bool usb_hal_init(void) {
    /* The F1 USB device IP needs exactly 48 MHz, derived from the PLL output
     * through the USBPRE divider (/1 or /1.5). All standard stm32duino F1
     * clock configurations run SYSCLK from the PLL (72 MHz HSE or 48 MHz). */
    RCC_ClkInitTypeDef clk = {0};
    uint32_t latency = 0;
    HAL_RCC_GetClockConfig(&clk, &latency);

    if (clk.SYSCLKSource != RCC_SYSCLKSOURCE_PLLCLK)
        return false;
    uint32_t pllclk = HAL_RCC_GetSysClockFreq();

    __HAL_RCC_USB_CLK_ENABLE();

    if (pllclk == 72000000U) {
        __HAL_RCC_USB_CONFIG(RCC_USBCLKSOURCE_PLL_DIV1_5);
    }
    else if (pllclk == 48000000U) {
        __HAL_RCC_USB_CONFIG(RCC_USBCLKSOURCE_PLL);
    }
    else {
        /* e.g. 64 MHz from HSI: no divider can produce 48 MHz. */
        return false;
    }

    HAL_NVIC_SetPriority(USBCOMPOSITE_USB_IRQn, USBCOMPOSITE_USB_IRQ_PRIO, 0);
    HAL_NVIC_EnableIRQ(USBCOMPOSITE_USB_IRQn);
    return true;
}

void usb_hal_deinit(void) {
    HAL_NVIC_DisableIRQ(USBCOMPOSITE_USB_IRQn);
}

void usb_hal_enable_irq(void) {
    HAL_NVIC_EnableIRQ(USBCOMPOSITE_USB_IRQn);
}

void usb_hal_disable_irq(void) {
    HAL_NVIC_DisableIRQ(USBCOMPOSITE_USB_IRQn);
}

void usb_hal_connect(uint32 disconnect_delay_us) {
#ifdef USBCOMPOSITE_GENERIC_DISC
    /* Force a disconnect, then re-connect so the host re-enumerates us even
     * if the board was already powered with the pull-up attached. */
    disc_pin_low();
    delay_us(disconnect_delay_us);
    disc_pin_release();
#else
    disc_pin_init();
    HAL_GPIO_WritePin(USBCOMPOSITE_DISC_PORT, USBCOMPOSITE_DISC_PIN,
                      USBCOMPOSITE_DISC_CONNECT ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

void usb_hal_disconnect(void) {
#ifdef USBCOMPOSITE_GENERIC_DISC
    disc_pin_low(); /* held low: host sees disconnect */
#else
    disc_pin_init();
    HAL_GPIO_WritePin(USBCOMPOSITE_DISC_PORT, USBCOMPOSITE_DISC_PIN,
                      USBCOMPOSITE_DISC_DISCONNECT ? GPIO_PIN_SET : GPIO_PIN_RESET);
#endif
}

void usb_hal_system_reset(void) {
    NVIC_SystemReset();
}