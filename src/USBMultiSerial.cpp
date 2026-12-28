/* Copyright (c) 2011, Peter Barrett and 2019, Alexander Pruss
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

size_t USBSerialPort::write(uint8 ch) {
    return this->write(&ch, 1);
}

size_t USBSerialPort::write(const char *str) {
    return this->write((const uint8*)str, strlen(str));
}

size_t USBSerialPort::write(const uint8 *buf, size_t len)
{
    if (!buf || !usb_is_connected(USBLIB) || !usb_is_configured(USBLIB)) {
        return 0;
    }
    
    uint32 txed = 0;
    while (txed < len) {
        uint32 n = multi_serial_tx(port, (const uint8*)buf + txed, len - txed);
        if (n == 0)
            break; // disconnected, port closed (no DTR), or write timeout
        txed += n;
    }

    return txed;
}

int USBSerialPort::available(void) {
    return multi_serial_data_available(port);
}

int USBSerialPort::peek(void)
{
    uint8 b;
	if (multi_serial_peek(port, &b, 1)==1)
	{
		return b;
	}
	else
	{
		return -1;
	}
}

void USBSerialPort::flush(void)
{
    /* Arduino-style flush(): wait until all outgoing data has been sent.
     * Bails out when disconnected or the host closes the port (no DTR).
     * Legacy RX-draining behavior is available as discardRx(). */
#if defined(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT) && (USBCOMPOSITE_SERIAL_WRITE_TIMEOUT > 0)
    uint32 start = millis();
#endif
    while (!multi_serial_tx_idle(port)) {
        if (!usb_is_connected(USBLIB) || !usb_is_configured(USBLIB) || !multi_serial_get_dtr(port))
            break;
#if defined(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT) && (USBCOMPOSITE_SERIAL_WRITE_TIMEOUT > 0)
        if (millis() - start > (uint32)(USBCOMPOSITE_SERIAL_WRITE_TIMEOUT))
            break;
#endif
        delay(1);
    }
}

void USBSerialPort::discardRx(void)
{
    /* Legacy Maple-core flush() behavior: throw away received data. */
    uint8 b;
    while (multi_serial_data_available(port)) {
        this->read(&b, 1);
    }
}

uint32 USBSerialPort::read(uint8 * buf, uint32 len) {
    uint32 rxed = 0;
    while (rxed < len) {
        rxed += multi_serial_rx(port, buf + rxed, len - rxed);
    }

    return rxed;
}

/* Blocks forever until 1 byte is received */
int USBSerialPort::read(void) {
    uint8 b;
	/*
	    this->read(&b, 1);
    return b;
	*/
	
	if (multi_serial_rx(port, &b, 1)==0)
	{
		return -1;
	}
	else
	{
		return b;
	}
}

uint8 USBSerialPort::pending(void) {
    return multi_serial_get_pending(port);
}

int USBSerialPort::availableForWrite(void) {
    if (!this->isConnected())
        return 0;
    return multi_serial_tx_free(port);
}

uint8 USBSerialPort::isConnected(void) {
    return usb_is_connected(USBLIB) && usb_is_configured(USBLIB) && multi_serial_get_dtr(port);
}

uint8 USBSerialPort::getDTR(void) {
    return multi_serial_get_dtr(port);
}

uint8 USBSerialPort::getRTS(void) {
    return multi_serial_get_rts(port);
}

#if defined(SERIAL_USB)
/* "1200 baud touch" reset (see USBCompositeSerial.cpp). */
enum reset_state_t {
    DTR_UNSET,
    DTR_HIGH,
    DTR_NEGEDGE,
    DTR_LOW
};

static reset_state_t reset_state = DTR_UNSET;

void usb_multi_serial_ifaceSetupHook0(unsigned hook, void *requestvp) {
    (void)hook;
    const uint8 port = 0;
    uint8 request = *(uint8*)requestvp;

        // Ignore requests we're not interested in.
    if (request != USBHID_CDCACM_SET_CONTROL_LINE_STATE) {
        return;
    }

    // We need to see a negative edge on DTR before resetting.
    uint8 dtr = multi_serial_get_dtr(port);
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

	if ((multi_serial_get_baud(port) == 1200) && (reset_state == DTR_NEGEDGE)) {
		usb_hal_system_reset();
	}
}
#endif
