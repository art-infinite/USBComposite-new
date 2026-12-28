# USBComposite for STM32F1 — HAL / stm32duino port

This is a port of [arpruss's USBComposite_stm32f1 library](https://github.com/arpruss/USBComposite_stm32f1)
(originally for Roger Clark's Maple-based `Arduino_STM32` core) to the **official ST
stm32duino core** (`STMicroelectronics:stm32`, HAL-based).

It keeps the original library's API and protocol stack, and replaces the libmaple
hardware layer with STM32 HAL glue. **Only STM32F1 is supported** — specifically the
STM32F103-style USB device peripheral (including GD32F103 clones). F105/F107
(OTG_FS) and other series are not supported.

## Protocols supported

- standard USB HID, with many built-in profiles (keyboard, mouse, absolute mouse,
  joystick, gamepad, consumer, digitizer, ...), and customizable report descriptors
- MIDI over USB
- XBox360 wired and wireless controllers
- Mass storage
- USB Audio (unidirectional, both directions supported)
- CDC serial (single and multi-port), composable with any of the above

## Requirements / board setup

- Official STM32 Arduino core (`STMicroelectronics:stm32`), tested with **3.1.0**.
- An STM32F103-based board (Blue Pill, Black Pill, Maple Mini, generic F103C8/RB/RC/RE, ...).
- **Board menu: `USB: None`.** This library implements its own USB device stack and
  claims the USB peripheral and the `USB_LP_CAN1_RX0` interrupt. The core's built-in
  USB stack (`USB: CDC...` / `USB: HID`) cannot be used at the same time; a compile-time
  error tells you if you forget.
- The system clock must allow a 48 MHz USB clock: standard 72 MHz (HSE) or 48 MHz
  PLL configurations work. A 64 MHz HSI-only configuration cannot supply 48 MHz to
  USB; `USBComposite.begin()` returns `false` in that case.
- CAN cannot be used together with this library on STM32F1 (the USB low-priority
  interrupt is shared with CAN1 RX0).

## Usage

Identical to the original library:

```cpp
#include <USBComposite.h>

USBHID HID;
HIDKeyboard Keyboard(HID);

void setup() {
  HID.begin(HID_KEYBOARD);
  // or composite:
  // USBComposite.clear();
  // HID.registerComponent();
  // CompositeSerial.registerComponent();
  // USBComposite.begin();
}

void loop() {
  if (USBComposite.isReady()) {
    Keyboard.println("hello");
  }
}
```

Central singleton: `USBComposite` (`USBCompositeDevice`). Plugins: `USBHID`, `USBMIDI`,
`USBMultiXBox360<n>` / `USBXBox360` / `USBXBox360W<n>`, `USBMassStorage`,
`USBCompositeSerial`, `USBMultiSerial<n>`, `USBAUDIO`. See the original library's
README and the `examples/` folder (all examples compile for generic F103 boards).

## What changed vs. the original (Maple) library

The protocol layer (`usb_generic.c`, `usb_hid.c`, `usb_midi_device.c`, `usb_audio.c`,
`usb_mass*.c`, `usb_scsi*.c`, `usb_composite_serial.c`, `usb_multi_serial.c`,
`usb_x360*.c`, C++ wrapper classes) is essentially unchanged. All hardware access
goes through a new self-contained layer in `src/stm32/`:

| Original (libmaple / Maple core)            | This port (HAL / stm32duino)                    |
|---------------------------------------------|-------------------------------------------------|
| `rcc_clk_enable(RCC_USB)`                   | `usb_hal_init()`: `__HAL_RCC_USB_CLK_ENABLE()` + USBPRE for 48 MHz from PLL |
| `nvic_irq_enable/disable(NVIC_USB_LP_CAN_RX0)` | `HAL_NVIC_EnableIRQ/DisableIRQ(USB_LP_CAN1_RX0_IRQn)` |
| Maple `usb.c` IRQ dispatch                  | same dispatch, defined as strong `USB_LP_CAN1_RX0_IRQHandler` (overrides the weak CMSIS startup default) |
| `board.h` `BOARD_USB_DISC_DEV/BIT`, `GENERIC_BOOTLOADER` PA12 trick | `usb_hal_connect/disconnect()`: PA12 pulse by default (see below) |
| `delay_us()` (libmaple asm loop)            | core `delayMicroseconds()` (DWT cycle counter)  |
| `nvic_sys_reset()`, `iwdg`, `bkp` bootloader magic | `NVIC_SystemReset()`; optional 1200-baud touch reset (see below) |
| `libmaple_types.h`, `util.h`                | `stm32/usb_types.h` (stdint + CMSIS/HAL)        |
| ST `usb_lib` + `usb_reg_map` from the core  | bundled in `src/stm32/usb_lib/`, `src/stm32/usb_reg_map.*` (register-level endpoint/PMA access is kept — this is how the library manages double-buffered isochronous endpoints, same approach as ST's own USB device library) |

Other differences:

- **Disconnect handling**: generic F103 boards have a fixed 1.5 kΩ pull-up on D+ (PA12).
  `usb_hal_connect()` drives PA12 low for `disconnect_delay` µs (default 500, adjustable
  via `USBComposite.setDisconnectDelay()`), then releases it so the host re-enumerates.
  `usb_hal_disconnect()` holds PA12 low. Boards with a real disconnect transistor can
  define `USBCOMPOSITE_DISC_PORT` / `USBCOMPOSITE_DISC_PIN` (+ optional
  `USBCOMPOSITE_DISC_CONNECT` / `USBCOMPOSITE_DISC_DISCONNECT` levels) instead.
- **No Maple bootloader magic**: the "1EAF" serial sequence, backup-register 0x424C
  handshake and the exception-return stack trick are gone. Optionally define
  `SERIAL_USB` (e.g. via `build_opt.h`) to enable the standard Arduino **1200-baud touch**
  (open port at 1200 baud + DTR negative edge → `NVIC_SystemReset()`), which works with
  bootloaders that support that convention.
- `USBComposite.begin()` now returns `false` when the clock tree cannot provide 48 MHz
  to USB (previously it would silently fail to enumerate).
- Default device strings are `"STM32 Composite"` / `"STM32duino"` instead of
  `"Maple"` / `"LeafLabs"` (default VID/PID 0x1EAF/0x0024 unchanged; set your own with
  `USBComposite.setVendorId()/setProductId()/...`).
- `USBCompositeSerial` / `USBSerialPort` implement `availableForWrite()` (required by
  the modern Arduino API), and their bulk `write()` now takes `size_t` so it actually
  overrides `arduino::Print::write(const uint8_t*, size_t)`. **Important port fix:**
  the original `write(const uint8*, uint32)` signature does NOT override the Arduino
  API on arm-none-eabi (`uint32_t` = `unsigned long`, `size_t` = `unsigned int`), so
  `print("...")` fell back to `Print`'s per-byte loop, which stops at the first byte
  because the old `write(uint8)` always returned 0 — symptom: only the first character
  of every print ever reached the host. `write(uint8)` / `write(const char*)` now also
  return the real byte count.
- **Arduino-style serial semantics** (differs from the Maple original):
  - `flush()` now waits for outgoing data to be fully transmitted (Arduino API
    semantics). The original Maple-core `flush()` discarded *incoming* data; that
    behavior is still available as `discardRx()`.
  - `write()` blocks until everything is queued/sent while the host is receiving,
    and returns the number of bytes written. It can no longer hang forever: it
    bails out (returning a partial count) when USB is disconnected, the host closes
    the port (DTR low), or the optional write timeout expires. The old naked
    `while(transmitting >= 0);` spin (a known freeze source, cf. Marlin issue
    #16509) is replaced by connection-aware waits.
  - `write()`/`flush()` only require USB to be *configured*; DTR gates
    `operator bool()` / `isConnected()` as on other Arduino USB boards. With DTR
    low, writes queue without blocking.
  - Optional: define `USBCOMPOSITE_SERIAL_WRITE_TIMEOUT=<ms>` to bound blocking
    even when the host is connected but not reading.
- `examples/micadc` was rewritten to use HAL ADC + DMA directly instead of the
  Maple-only `STM32ADC` library. `examples/sdreader` still needs the third-party
  greiman **SdFat** library, as before.
- The CAN coexistence hooks from Roger Clark's core were removed.

## Optional build flags

Define these in your sketch's `build_opt.h` (or via `-D` compiler flags):

| Flag | Effect |
|------|--------|
| `SERIAL_USB` | enable 1200-baud-touch reset on `USBCompositeSerial` / first port of `USBMultiSerial` |
| `USBCOMPOSITE_DISC_PORT=GPIOx`, `USBCOMPOSITE_DISC_PIN=GPIO_PIN_y` | use a dedicated disconnect pin instead of the PA12 pulse |
| `USBCOMPOSITE_DISC_CONNECT=0/1`, `USBCOMPOSITE_DISC_DISCONNECT=0/1` | active levels for the dedicated disconnect pin (defaults 0 / 1) |
| `USBCOMPOSITE_USB_IRQ_PRIO=n` | NVIC priority of the USB interrupt (default 0) |
| `USBCOMPOSITE_SERIAL_WRITE_TIMEOUT=ms` | bound blocking in serial `write()`/`flush()` (default: block while the host is receiving) |

## Verified

- All 31 self-contained examples compile and link with `arduino-cli` for
  `STMicroelectronics:stm32:GenF1:pnum=GENERIC_F103C8TX` and `GENERIC_F103RBTX`
  (core 3.1.0, `usb=none`), with no library warnings at `--warnings all`.
- The USB interrupt vector in the produced ELF was verified to point at this
  library's handler.
- On-hardware enumeration was not part of this porting pass; the register-level
  protocol code is unchanged from the well-tested original.

## License

Same as the original library (MIT, with ST/BSD-licensed portions in `src/stm32/usb_lib/`
and LeafLabs MIT-licensed portions in the low-level driver). See `LICENSE`.