/* Copyright (c) 2011, Peter Barrett
**
** Permission to use, copy, modify, and/or distribute this software for
** any purpose with or without fee is hereby granted, provided that the
** above copyright notice and this permission notice appear in all copies.
**
** THE SOFTWARE IS PROVIDED "AS IS" AND THE AUTHOR DISCLAIMS ALL
** WARRANTIES WITH REGARD TO THIS SOFTWARE INCLUDING ALL IMPLIED
** WARRANTIES OF MERCHANTABILITY AND FITNESS. IN NO EVENT SHALL THE AUTHOR
** BE LIABLE FOR ANY SPECIAL, DIRECT, INDIRECT, OR CONSEQUENTIAL DAMAGES
** OR ANY DAMAGES WHATSOEVER RESULTING FROM LOSS OF USE, DATA OR PROFITS,
** WHETHER IN AN ACTION OF CONTRACT, NEGLIGENCE OR OTHER TORTIOUS ACTION,
** ARISING OUT OF OR IN CONNECTION WITH THE USE OR PERFORMANCE OF THIS
** SOFTWARE.
*/

#include "USBComposite.h" 

#include <string.h>
#include <stdint.h>
#include "stm32/usb_hal.h"
#include "stm32/usb.h"

#include "usb_composite_serial.h"

#define USB_TIMEOUT 50

#if defined(SERIAL_USB)
static void ifaceSetupHook(unsigned, void*);
#endif

bool USBCompositeSerial::init(USBCompositeSerial* me) {
#if defined(SERIAL_USB)
	composite_cdcacm_set_hooks(USBHID_CDCACM_HOOK_IFACE_SETUP, ifaceSetupHook);
#endif
    composite_cdcacm_setTXEPSize(me->txPacketSize);
    composite_cdcacm_setRXEPSize(me->rxPacketSize);
	return true;
}

void USBCompositeSerial::begin(long speed) {
	(void)speed;
	if (!enabled) {
		USBComposite.clear();
		registerComponent();
		USBComposite.begin();
		enabled = true;
	}
}

void USBCompositeSerial::end() {
	if (enabled) {
		USBComposite.end();
		enabled = false;
	}
}

size_t USBCompositeSerial::write(uint8 ch) {
    return this->write(&ch, 1);
}

size_t USBCompositeSerial::write(const char *str) {
    return this->write((const uint8*)str, strlen(str));
}

size_t USBCompositeSerial::write(const uint8 *buf, size_t len)
{
    if (!buf || !usb_is_connected(USBLIB) || !usb_is_configured(USBLIB)) {
        return 0;
    }
    
    uint32 txed = 0;
    while (txed < len) {
        uint32 n = composite_cdcacm_tx((const uint8*)buf + txed, len - txed);
        if (n == 0)
            break; // disconnected, port closed (no DTR), or write timeout
        txed += n;
    }

    return txed;
}

int USBCompositeSerial::available(void) {
    return composite_cdcacm_data_available();
}

int USBCompositeSerial::peek(void)
{
    uint8 b;
	if (composite_cdcacm_peek(&b, 1)==1)
	{
		return b;
	}
	else
	{
		return -1;
	}
}

bool USBCompositeSerial::registerComponent() {
	return USBComposite.add(&usbSerialPart, this, (USBPartInitializer)&USBCompositeSerial::init);
}

int USBCompositeSerial::availableForWrite(void) {
    if (!this->isConnected())
        return 0;
    return composite_cdcacm_tx_free();
}

void USBCompositeSerial::flush(void)
{
    /* Arduino-style flush(): wait until all outgoing data has been sent.
     * Bails out when disconnected or the host closes the port (no DTR),
     * so it can never hang. The old Maple-core flush() discarded incoming
     * data instead; that behavior is now available as discardRx(). */
#if defined(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT) && (USBCOMPOSITE_SERIAL_WRITE_TIMEOUT > 0)
    uint32 start = millis();
#endif
    while (!composite_cdcacm_tx_idle()) {
        if (!usb_is_connected(USBLIB) || !usb_is_configured(USBLIB) || !composite_cdcacm_get_dtr())
            break;
#if defined(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT) && (USBCOMPOSITE_SERIAL_WRITE_TIMEOUT > 0)
        if (millis() - start > (uint32)(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT))
            break;
#endif
        delay(1);
    }
}

void USBCompositeSerial::discardRx(void)
{
    /* Legacy Maple-core flush() behavior: throw away received data. */
    uint8 b;
    while (composite_cdcacm_data_available()) {
        this->read(&b, 1);
    }
}

uint32 USBCompositeSerial::read(uint8 * buf, uint32 len) {
    uint32 rxed = 0;
    while (rxed < len) {
        rxed += composite_cdcacm_rx(buf + rxed, len - rxed);
    }

    return rxed;
}

/* Blocks forever until 1 byte is received */
int USBCompositeSerial::read(void) {
    uint8 b;
	/*
	    this->read(&b, 1);
    return b;
	*/
	
	if (composite_cdcacm_rx(&b, 1)==0)
	{
		return -1;
	}
	else
	{
		return b;
	}
}

uint8 USBCompositeSerial::pending(void) {
    return composite_cdcacm_get_pending();
}

uint8 USBCompositeSerial::isConnected(void) {
    return usb_is_connected(USBLIB) && usb_is_configured(USBLIB) && composite_cdcacm_get_dtr();
}

uint8 USBCompositeSerial::getDTR(void) {
    return composite_cdcacm_get_dtr();
}

uint8 USBCompositeSerial::getRTS(void) {
    return composite_cdcacm_get_rts();
}

#if defined(SERIAL_USB)

/* "1200 baud touch": opening the port at 1200 baud with a DTR negative
 * edge resets the MCU (common Arduino bootloader convention). Plain CMSIS
 * system reset via the HAL glue; the Maple-specific bootloader magic
 * (backup registers / "1EAF" sequence) is not part of this port. */

enum reset_state_t {
    DTR_UNSET,
    DTR_HIGH,
    DTR_NEGEDGE,
    DTR_LOW
};

static reset_state_t reset_state = DTR_UNSET;

static void ifaceSetupHook(unsigned hook, void *requestvp) {
    (void)hook;
    uint8 request = *(uint8*)requestvp;

        // Ignore requests we're not interested in.
    if (request != USBHID_CDCACM_SET_CONTROL_LINE_STATE) {
        return;
    }

    // We need to see a negative edge on DTR before resetting.
    uint8 dtr = composite_cdcacm_get_dtr();
    switch (reset_state) {
    case DTR_UNSET:
        reset_state = dtr ? DTR_HIGH : DTR_LOW;
        break;
    case DTR_HIGH:
        reset_state = dtr ? DTR_HIGH : DTR_NEGEDGE;
        break;
    case DTR_NEGEDGE:
        reset_state = dtr ? DTR_HIGH : DTR_LOW;
        break;
    case DTR_LOW:
        reset_state = dtr ? DTR_HIGH : DTR_LOW;
        break;
    }

	if ((composite_cdcacm_get_baud() == 1200) && (reset_state == DTR_NEGEDGE)) {
		usb_hal_system_reset();
	}
}
#endif

