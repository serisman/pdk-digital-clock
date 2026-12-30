/*
  main.c: Main program code for the PDK digital clock (Serial) project.

  Copyright (C) 2020  serisman  <github@serisman.com>

  This program is free software: you can redistribute it and/or modify
  it under the terms of the GNU General Public License as published by
  the Free Software Foundation, either version 3 of the License, or
  (at your option) any later version.

  This program is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
  GNU General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <pdk/device.h>
#include <easy-pdk/calibrate.h>
#include "util.h"

#define PORT_SEGMENTS   PB
#define PIN_DEBUG       PB,0
#define PIN_SR_DATA     PA,3
#define PIN_SR_CLOCK    PA,0
#define PIN_SR_LATCH    PA,4

#define PIN_RX          PA,5

volatile uint8_t quarter_seconds;

// Initialize clock to 12:00:00 AM
uint8_t hours_10=1, hours_01=2, minutes_10, minutes_01, seconds_10, seconds_01, am_pm;
bool started = false;

bool rx_timeout;  // Set if a UART transmission stopped part way through
bool rx_ignore;   // Set while PIN_RX is stuck low (i.e. disconnected or unpowered transmitter)

// Initialize display to ----
bool blinking = false;
#if (LAYOUT == 0)
  uint8_t digit1=0b01000000, digit2=0b01000000, digit3=0b01000000, digit4=0b01000000;
  uint8_t current_digit_mask = 0b10001000;
#elif (LAYOUT == 1 || LAYOUT == 2)
  uint8_t digit1=0b00000001, digit2=0b00000001, digit3=0b00000001, digit4=0b00000001;
  uint8_t current_digit_mask = 0b11000000;
#endif

uint8_t _tmp, prev_quarter_seconds;

// void display_next_digit()
//
//  Rotates to and outputs a single digit 'register' for a 4-digit 7-segment display.
//  NOTE: This should be called multiple 100's of times a second to light up all the digits for 'persistence of vision'.
//    This method has been written in assembly to make it as small and fast as possible.
//  This uses a 74HC595 as a digit 'driver' which provides two benefits:
//   1. Enables 4 (or more) outputs (digits) from 3 IO pins.
//   2. Enables a higher current sink for each digit than IO pins would otherwise allow.
//  We double up the 74HC595 output pins (i.e. 2 per digit) for extra current sink capability.
//
//  Assumes (#define'd above):
//   Segments[a-g,dp] are mapped to PB[0-7]
//   74HC595 (14) DS - DATA is on PA3
//   74HC595 (11) SH_CP - CLOCK is on PA0
//   74HC595 (12) ST_CP - LATCH is on PA4
void display_next_digit(void) {
__asm
	;// Rotate to next digit
  set0.io  f, c
  t0sn  _current_digit_mask, #7
    set1.io  f, c
  slc   _current_digit_mask
#if (LAYOUT == 1 || LAYOUT == 2)
  ;// Rotate a 2nd time
  set0.io  f, c
  t0sn  _current_digit_mask, #7
    set1.io  f, c
  slc   _current_digit_mask
#endif

  ;// Note:
  ;//   LAYOUT 2's blink segments are controlled by Pins PA4:SR_LATCH/Anode and PA3:SR_DATA/Cathode that are also used by the shift register.
  ;//   We need to set PA4:SR_LATCH/Anode low here (as late as possible) to temporarily disable the blink segments so the changing PA3:SR_DATA/Anode line doesn't cause them to flicker.
	set0.io  _REG(PIN_SR_LATCH), #_BIT(PIN_SR_LATCH)

	;// Shift out /EN for all digits to 74HC595
	mov   a, _current_digit_mask
	mov   __tmp, a
	mov   a, #8
00001$:
	set1.io  _REG(PIN_SR_DATA), #_BIT(PIN_SR_DATA)
	t0sn  __tmp, #7
		set0.io  _REG(PIN_SR_DATA), #_BIT(PIN_SR_DATA)
	set1.io  _REG(PIN_SR_CLOCK), #_BIT(PIN_SR_CLOCK)
	set0.io  _REG(PIN_SR_CLOCK), #_BIT(PIN_SR_CLOCK)
	sl    __tmp
	dzsn  a
		goto  00001$
#if (LAYOUT == 2)
	set0.io  _REG(PIN_SR_DATA), #_BIT(PIN_SR_DATA)
	t1sn  _blinking, #0    ;// If currently blinking, skip next line that would otherwise set PA3:SR_DATA/Cathode high again (which would disable the blink segments)
#endif
	set1.io  _REG(PIN_SR_DATA), #_BIT(PIN_SR_DATA)

	;// Get the current digit's segments
#if (LAYOUT == 0)
	t0sn  _current_digit_mask, #0
		mov   a, _digit1
	t0sn  _current_digit_mask, #1
		mov   a, _digit2
	t0sn  _current_digit_mask, #2
		mov   a, _digit3
	t0sn  _current_digit_mask, #3
		mov   a, _digit4
#elif (LAYOUT == 1 || LAYOUT == 2)
	t0sn  _current_digit_mask, #6
		mov   a, _digit1
	t0sn  _current_digit_mask, #4
		mov   a, _digit2
	t0sn  _current_digit_mask, #2
		mov   a, _digit3
	t0sn  _current_digit_mask, #0
		mov   a, _digit4
#endif
	mov   __tmp, a

	;// Disable the previous digit's segments
	disgint
	mov   a, #0b00000000
	mov.io   _REG(PORT_SEGMENTS), a

	;// Latch 74HC595 - Enables the digit that was set low.  For LAYOUT 2, this also re-enables the blink segments (if PA3:SR_DATA/Cathode is still low)
	set1.io  _REG(PIN_SR_LATCH), #_BIT(PIN_SR_LATCH)

	;// Enable the current digit's segments
	mov   a, __tmp
	mov.io   _REG(PORT_SEGMENTS), a
	engint

__endasm;
}

// uint8_t bcd_to_7segment(uint8_t bcd)
//
//  Given a number 0 through 9, will return a 7 segment digit mask representation of said number
//  Assumes bits 0-6 maps to the top segment, then the other segments in a clockwise circle, and finally the middle segment,
//    with bit 7 being the 'dot'
uint8_t bcd_to_7segment(uint8_t bcd) __naked {
//	if (bcd > 9) return 0b00000000;
//	switch (bcd) {
//		case 0: return 0b00111111;
//		case 1: return 0b00000110;
//		case 2: return 0b01011011;
//		case 3: return 0b01001111;
//		case 4: return 0b01100110;
//		case 5: return 0b01101101;
//		case 6: return 0b01111101;
//		case 7: return 0b00000111;
//		case 8: return 0b01111111;
//		case 9: return 0b01100111;
//	}
	bcd; // Ignore unreferenced function argument warning
__asm
	;// Make sure bcd is <= 9 (otherwise unexpected results would occur!)
	mov	a, #9
	sub	a, _bcd_to_7segment_PARM_1
	t0sn.io	f, c
		ret	#0b00000000
	;// Lookup and return 7-segment representation
	mov   a, _bcd_to_7segment_PARM_1
	add   a, #1
	pcadd a
#if (LAYOUT == 0)
  //       .gfedcba     // orig (0.39")
	ret   #0b00111111     ;// 0
	ret   #0b00000110     ;// 1
	ret   #0b01011011     ;// 2
	ret   #0b01001111     ;// 3
	ret   #0b01100110     ;// 4
	ret   #0b01101101     ;// 5
	ret   #0b01111101     ;// 6
	ret   #0b00000111     ;// 7
	ret   #0b01111111     ;// 8
	ret   #0b01101111     ;// 9
#elif (LAYOUT == 1 || LAYOUT == 2)
	//       .bfaedcg     // 5643AS (0.56"), 8401AS (0.80")
	ret   #0b01111110     ;// 0
	ret   #0b01000010     ;// 1
	ret   #0b01011101     ;// 2
	ret   #0b01010111     ;// 3
	ret   #0b01100011     ;// 4
	ret   #0b00110111     ;// 5
	ret   #0b00111111     ;// 6
	ret   #0b01010010     ;// 7
	ret   #0b01111111     ;// 8
	ret   #0b01110111     ;// 9
#endif
__endasm;
}

// Increment the clock's time values with cascading roll-overs
// NOTE: This needs to be called EXACTLY once a second!
void update_clock(void) {
  if (++seconds_01 == 10) {
    seconds_01=0;
    if (++seconds_10 == 6) {
      seconds_10=0;
      if (++minutes_01 == 10) {
        minutes_01=0;
        if (++minutes_10 == 6) {
          minutes_10=0;
          hours_01++;
          if (hours_10 == 0 && hours_01 == 10) {
            hours_01=0;
            hours_10++;
          } else if (hours_10 == 1 && hours_01 == 3) {
            hours_01=1;
            hours_10=0;
          } else if (hours_10 == 1 && hours_01 == 2) {
            am_pm = 1-am_pm;
          }
        }
      }
    }
  }
}

// Wait for and Read a byte from the UART (@ 9600 baud)
// This is written in assembly as it requires very precise timing.
// This will block until a byte is available, or for up to ~20 mS.  It should only be called when a byte is expected to be transmitted.
// If it times out, rx_timeout is set and any further calls return immediately (until rx_timeout is cleared).
uint8_t receive_byte(void) __naked {
//   uint8_t data = 0, ctr=9;
//   if (rx_timeout) return 0;
//   while (isPinHigh(PIN_RX));  // Wait for beginning of start bit... (or timeout)
//   do {
//     data >>= 1;
//     // 1/2 delay...
//     if (isPinHigh(PIN_RX)) data |= 0b10000000;
//     // 1/2 delay...
//   } while (--ctr);
//   while (isPinLow(PIN_RX));   // Wait for beginning of stop bit... (or timeout)
//   return data;
__asm
  set0.io  _REG(PIN_DEBUG), #_BIT(PIN_DEBUG)
  t0sn  _rx_timeout, #0                        ;// Don't wait again if we already timed out
    ret   #0
  wdreset

  ;// Timeout is 7 * 256 loops * 6 cycles = ~20 mS
  ;// Note: p doesn't need to be cleared afterwards, because all of its bits get shifted out while receiving.
  mov   a, #7
  mov   p, a
  mov   a, #0
00001$:
	t0sn.io  _REG(PIN_RX), #_BIT(PIN_RX)         ;// Wait for PIN_RX to go low (i.e. beginning of start bit)
		goto  00006$

	mov   a, #9
	mov   __tmp, a
; // This loop should be as close to 1 bit period as possible.
; // At 9600 baud, each bit takes about 104.2 uS.
; // At 524288 Hz, each bit takes about 54.61 cycles.
00002$:
  sr    p ; // +1 cycle

  ; // Delay till roughly halfway through the bit... +15 cycles
  mov a, #5
00003$:
  dzsn a
    goto  00003$

  ; // +4 cycles
  set1.io  _REG(PIN_DEBUG), #_BIT(PIN_DEBUG)
	t0sn.io  _REG(PIN_RX), #_BIT(PIN_RX)         ;// Skip next if PIN_RX is low
	  set1  p, #7
	set0.io  _REG(PIN_DEBUG), #_BIT(PIN_DEBUG)

  ; // Delay till roughly at the end of the bit... +32 cycles
  nop
  nop
  mov a, #10
00004$:
  dzsn a
    goto  00004$

  ; // +3 cycles -> 55 cycles
	dzsn  __tmp
		goto  00002$

  ;// Timeout is 256 loops * 6 cycles = ~3 mS
  mov   a, #0
00005$:
	t1sn.io  _REG(PIN_RX), #_BIT(PIN_RX)         ;// Wait for PIN_RX to go high (i.e. beginning of stop bit)
		goto  00007$
  set1.io  _REG(PIN_DEBUG), #_BIT(PIN_DEBUG)

	mov   a, p
	ret

00006$:                                        ;// Still waiting for start bit...
  dzsn  a
    goto  00001$
  dzsn  p
    goto  00001$
  goto  00008$

00007$:                                        ;// Still waiting for stop bit...
  dzsn  a
    goto  00005$

00008$:                                        ;// Timed out
  set1  _rx_timeout, #0
  ret   #0
__endasm;
}

// Check that both digits of a bcd value are valid, and that the value is not larger than max (also in bcd).
bool is_valid_bcd(uint8_t bcd, uint8_t max) {
  return (bcd <= max) && ((bcd & 0b1111) <= 9);
}

// Receive hours, minutes, seconds, and checksum from UART, and update time variables if valid.
// This should only be called after successful confirmation of transmission of start byte (0x00).
void receive_time(void) {
  setPin(PIN_DEBUG);
  rx_timeout = false;
  uint8_t hours = receive_byte();
  uint8_t minutes = receive_byte();
  uint8_t seconds = receive_byte();
  uint8_t checksum = receive_byte();
  clearPin(PIN_DEBUG);

  if (rx_timeout) return;  // Incomplete transmission, so keep the current time
  if (checksum != (uint8_t)(hours + minutes + seconds)) return;  // Checksum is modulo 256 (PM times can sum to > 255)

  // Ignore impossible times (valid range is 1:00:00 to 12:59:59)
  uint8_t hours_bcd = hours & 0b01111111;  // Without am_pm indicator
  if (!hours_bcd || !is_valid_bcd(hours_bcd, 0x12)) return;
  if (!is_valid_bcd(minutes, 0x59)) return;
  if (!is_valid_bcd(seconds, 0x59)) return;

  am_pm = hours >> 7;
  hours_10 = (hours >> 4) & 0b11;
  hours_01 = hours & 0b1111;
  minutes_10 = (minutes >> 4) & 0b111;
  minutes_01 = minutes & 0b1111;
  seconds_10 = (seconds >> 4) & 0b111;
  seconds_01 = seconds & 0b1111;

  setPin(PIN_DEBUG);
  started = true;
  clearPin(PIN_DEBUG);
}

// Check for UART start condition (i.e. 9 consecutive low bits @ 9600 baud).
// Receive and update time if start condition was found.
// If PIN_RX is stuck low, it is ignored until it goes high again so that the clock can keep running.
void poll_rx(void) {
  if (isPinHigh(PIN_RX)) {
    rx_ignore = false;
  } else if (!rx_ignore) {
    __disgint();

    setPin(PIN_DEBUG);
    //clearPin(PIN_DEBUG);
    PB = 0; // Stop driving LEDs. (and clear debug pin)

    // Start byte (0x00) is 9-bits of low state) ~ 937.5 uS.
    // We seem to be able to recognize the beginning of a start byte within at least 200 uS, meaning we can test for > ~700 uS (~367 cycles).
    // We should ignore low states that last for more than a full start byte, so we can test for > ~950 uS (~498 cycles).
    // Each loop iteration is about 10 cycles, so with some tolerance we test for > 32 & < 52 times through the loop...
    uint8_t ctr = 255;
    while (isPinLow(PIN_RX) && ctr) { // Wait for end of potential start byte (0x00 = 9-bits of low state)...
      ctr--;
    }
    if (!ctr) rx_ignore = true; // Low for too long (~5 mS)
    ctr = 255-ctr;
    if (ctr > 32 && ctr < 52) { // Check if length of low state indicates start byte...
      receive_time();
    }

    __engint();
  }
}

// Write the current time (hours:minutes) to the 4x 7-segment digit 'registers'
void update_display(void) {
  // Hours
  digit1 = 0b00000000; // Don't display leading 0 for hours
  if (hours_10)
    digit1 = bcd_to_7segment(hours_10);
  digit2 = bcd_to_7segment(hours_01);

  // Minutes
  digit3 = bcd_to_7segment(minutes_10);
  digit4 = bcd_to_7segment(minutes_01);

  // AM/PM indicator
  if (am_pm)
    setBit(digit1,7);

	// Blink the half-second indicator
	blinking = false;
	if (quarter_seconds & 0b00000010) {
	  blinking = true;
#if (LAYOUT == 0 || LAYOUT == 1)
		setBit(digit2,7);
		setBit(digit4,7);
#endif
	}
}

// Process things that we want done every 1/4 seconds
void every_quarter_second(void) {
  if (started) {
	  if ((quarter_seconds & 0b00000011) == 0b00000011) {
      update_clock();
    }
    update_display();
  }
}

// Main program
void main(void) {
  // Make sure PA7/PA6 is Disabled for External Crystal (recommended for all ICs)
  // Make sure PA5 is Enabled as input for UART_RX (needed by PMS152/PFS173)
  PADIER = 0b00100000;

	// Set appropriate pins as outputs (all pins are input by default)
	PAC = 0b00011001;           // Set PA[0,3,4] to output (74HC595 for digits)
	PBC = 0xFF;                 // Set Port B[0-7] to output (segments)
	setPinPullup(PIN_RX);

	// Enable T16 timer to generate an interrupt every 1/4 seconds
#if (DEBUG == 1)
  T16M = 0b00111010;          // Use System (IHRC) clock source (524.288 kHz), /64, Interrupt on (rising) Bit 10
#else
	EOSCR = 0b10100000;         // Enable External Oscillator (32kHz crystal)
	T16M = 0b10110000;          // Use EOSC clock source (32.768 kHz), /16, Interrupt on (rising) Bit 8
#endif
	T16C = 0;
	INTEN = INTEN_T16;

	// Enable interrupts
	INTRQ = 0;
	__engint();

  // Main processing loop
	while(1) {
    if (quarter_seconds != prev_quarter_seconds) {
      every_quarter_second();
      prev_quarter_seconds = quarter_seconds;
    }
    poll_rx();
    display_next_digit();
    __wdreset();
	}
}

// Interrupt handler (kept as simple/minimalistic as possible)
//  - When T16 'ticks' - Increment our quarter_seconds 'register'
void interrupt(void) __interrupt(0) __naked {
//	if (INTRQ & INTRQ_T16) {
//		quarter_seconds++;
//		INTRQ &= ~INTRQ_T16;
//	}
__asm
	t1sn.io	_REG(INTRQ), #INTRQ_T16_BIT
		goto  00001$
	push  af
	inc   _quarter_seconds
	set0.io	_REG(INTRQ), #INTRQ_T16_BIT
	pop   af
00001$:
	reti
__endasm;
}

unsigned char __sdcc_external_startup(void) {

#if defined(PFS154)
  //PDK_SET_FUSE(FUSE_SECURITY_OFF|FUSE_IO_DRV_NORMAL|FUSE_BOOTUP_FAST);
#elif defined(PFS173)
  PDK_SET_FUSE(FUSE_SECURITY_OFF|FUSE_PB4_PB5_NORMAL|FUSE_BOOTUP_FAST);
#elif defined(PMS152)
  PDK_SET_FUSE(FUSE_SECURITY_OFF|FUSE_BOOTUP_FAST);
#elif defined(PMS154C)
  PDK_SET_FUSE(FUSE_SECURITY_OFF|FUSE_LVR_2V|FUSE_IO_DRV_NORMAL|FUSE_BOOTUP_FAST);
#else
  #error "Device not currently supported!"
#endif

  // Make sure we have a reasonable LVR value.
  // Red LEDs work at around 2V, so let's use that as our minimum.
#if defined(MISCLVR_2V)
  MISCLVR = (uint8_t) MISCLVR_2V;
#endif

  // Calibrate IHRC or ILRC for values that work better for timekeeping.
  // Nowhere near accurate enough for actual timekeeping, but good enough for debugging (i.e. testing without a crystal).
  // For real timekeeping, we use an external 32.768 kHz crystal as input to T16.
#if (F_CPU == 524288)
  PDK_SET_SYSCLOCK(SYSCLOCK_IHRC_500KHZ);
  EASY_PDK_CALIBRATE_IHRC(524288, TARGET_VDD_MV);
#else
  #error "F_CPU not currently supported!"
#endif

	// Enable WatchDog
	CLKMD |= CLKMD_ENABLE_WATCHDOG;

  return 0;
}
