# firmware-serial-big ([pdk-digital-clock](https://github.com/serisman/pdk-digital-clock/))

This is a variation of [firmware-serial](../firmware-serial/) for larger displays, which drives the digits using chained 74HC595 shift registers (one per digit).

It allows the time to be set by a serial command instead of requiring button presses.
This makes it easier to keep time updated and synced after it naturally drifts due to crystal accuracy and temperature fluctuations.

To set/update time, connect a Serial UART's TX pin (TTL level) to pin PA5 (PIN_RX):
- Send the following 5 bytes @9600 baud (1 start bit, 8 data bits, 1 stop bit, no parity):
  - `start byte`: 0x00
  - `hours byte`: using bcd notation, bit[7] is am_pm indicator, bits[5:4] is hours_10, bits[3:0] is hours_01
  - `minutes byte`: using bcd notation, bits[6:4] is minutes_10, bits[3:0] is minutes_01
  - `seconds byte`: using bcd notation, bits[6:4] is seconds_10, bits[3:0] is seconds_01
  - `checksum byte`: the sum of all preceding data bytes, modulo 256 (i.e. only the lowest 8 bits).
- Send the bytes back to back.  A gap of more than ~20 mS between bytes will cause the transmission to be ignored.
- There is no acknowledgement, and invalid transmissions are ignored (the clock keeps its current time), so it is best to re-send the time periodically.

### Wiring:
| Microcontroller Pin | Connects To |
| --- | --- |
| PA3 | 74HC595 (14) DS / SER - Serial data in, of the first 74HC595 only |
| PA0 | 74HC595 (11) SH_CP / SRCLK - Shift clock, of all the 74HC595s |
| PA4 | 74HC595 (12) ST_CP / RCLK - Latch, of all the 74HC595s |
| PA5 | Serial RX (from the TX pin of the sender) |
| PA6, PA7 | 32.768 kHz crystal |

- Chain the (4) 74HC595s together by connecting (9) Q7S / QH' of each one to (14) DS / SER of the next one.
- Each 74HC595 also needs (13) OE connected to GND and (10) MR / SRCLR connected to VCC.
- The first 74HC595 drives the first (leftmost) digit, and the last 74HC595 drives the last (rightmost) digit.
- Outputs Q0-Q6 (QA-QG) are segments a-g, and output Q7 (QH) is the decimal point.  A high output turns the segment on.
- Each output needs a current limiting resistor sized for the LEDs and voltage being used.  For example, the display this was developed with runs at 5V and has (2) LEDs in series per segment, with a 220 ohm resistor for each segment and 550 ohm (220 + 330) for the decimal point.
- The decimal point of digit 1 is the PM indicator, and the decimal points of digits 2 and 3 are the blinking colon.

### Toolchain:
- The open-source [Small Device C Compiler (SDCC)](http://sdcc.sourceforge.net/)
  - Requires version 4.4.0+
- The open-source [Easy PDK Programmer](https://github.com/free-pdk/easy-pdk-programmer-software)
  - Requires version 1.3 or newer
- The open-source [pdk-includes](https://github.com/free-pdk/pdk-includes) repository
  - Integrated via local copy into the pdk/ directory
- The open-source [easy-pdk-includes](https://github.com/free-pdk/easy-pdk-includes) repository
  - Integrated via local copy into the easy-pdk/ directory
- Also requires 'make' and other common build tools

### Build Commands:
```
make clean
make build
make size (also calls build)
make program (also calls size which calls build)
make run
```
> Note: These commands can be chained as well.  i.e. `make clean program run`

### Customization:
Edit the variables at the top of the Makefile to:
- **DEVICE**: Use a different Padauk MCU (defaults to PFS154)
- **F_CPU**: Use a different frequency for the system clock (defaults to 524.288 kHz, i.e. IHRC/32)
  > Note: Only valid choice is: 524288 to use the IHRC.  This value make it easier for timekeeping (although true accuracy only comes from using an external crystal).
          Changing this would also require changes to the UART receive code which has very precise timing requirements.
- **TARGET_VDD_MV**: Use a different voltage while calibrating the internal oscillator (IHRC or ILRC) (defaults to 5000mV)
- **TARGET_VDD**: Use a different voltage while the IC is operating (defaults to 5.0V)
- **DEBUG**: If set to 1, the 16-bit timer will use the less accurate internal oscillator instead of requiring an external crystal (defaults to 0)

> Note: All of these variables can be changed on the commandline as well.  i.e. `make DEVICE=PFS173 clean program run` 

### Compatibility
This project is currently intended to be run (without modifications) on the PFS154, PFS173, PMS152, and PMS154C Padauk microcontrollers,
but it should be able to be modified to run on other Padauk microcontrollers that are supported by SDCC and the Easy PDK Programmer.
Only Port A pins are needed (Port B is only used for debugging), so 8-pin versions such as the PFS154-S08 should work as well.
Less common devices may require additional device specific include files (pdk/device/*.h) to be supplied.

### Build Stats
- Code Size: ~430 words
- RAM usage: 27 bytes + stack
