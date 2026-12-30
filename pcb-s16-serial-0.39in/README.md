# pcb-s16-serial-0.39in ([pdk-digital-clock](https://github.com/serisman/pdk-digital-clock/))

A small board that turns a 0.39" 4-digit 7-segment common cathode display into a digital clock.
It mounts directly onto the back of the display, and the time is set over serial instead of with a push button.

- Display: SLR0394DRC5BD (0.39", common cathode)
- Firmware: [firmware-serial](../firmware-serial/), built with `LAYOUT = 0`
- PCB size: ~22.7 x 13.2 mm

### Schematic
(for 16-pin PFS154, PFS173, PMS152, or PMS154C)
> ![Schematic](output/Schematic.png)

The 74HC595 is used to enable each of the (4) 7-segment digits, using (2) outputs per digit for extra current sink capabilities.
The segments themselves are driven directly by the Port B outputs of the Padauk microcontroller.

### Connections (J1)
| Pin | Label | Description |
| --- | --- | --- |
| 1 | GND | Ground |
| 2 | RX | Serial data in (connects to the TX pin of the sender) |
| 3 | VCC | Power |

See [firmware-serial](../firmware-serial/) for the serial protocol.

### PCB

This PCB design was created with KiCad.  There are gerber files available in the [output/gerber/](output/gerber/) directory (or as a single [gerber.zip](output/gerber.zip)).

The 74HC595 is on the side that faces the display, so solder that side before mounting the board onto the display.

### Bill of Materials
| Ref | Qty | Value / Part | Description | Footprint |
| --- | --- | --- | --- | --- |
| U1 | 1 | PFS154-S16 | 8-bit Padauk microcontroller | SOP-16 |
| U2 | 1 | 74HC595 | Serial shift register | SOP-16 |
| U3 | 1 | SLR0394DRC5BD | 0.39" 4-digit 7-segment display | - |
| RN1,RN2 | 2 | 4x 680 ohm | Segment resistor network | 0603_x4 |
| Y1 | 1 | 32.768 kHz | Radial cylinder crystal | 2x6mm |
| J1 | 1 | - | 3-pin header or connector | 2.54mm pitch |
| C1,C5 | 2 | 100nF | Capacitor | 0603 |
| C2 | 1 | 10uF | Capacitor | 0805 |
| C3,C4 | 2 | 20pF | Capacitor | 0603 |

> Note: The schematic lists 680 ohm segment resistors, but the boards pictured below were built with 330 ohm (marked `331`) for brighter segments when running at 3.3V.

### Images
![74HC595 side](output/PXL_20251117_034720301.jpg)

![Installed on the display](output/PXL_20251117_040929807.jpg)

### PCB Renders
![3D - Top](output/3D%20-%20Top.png)

![3D - Bottom](output/3D%20-%20Bottom.png)

![OSHPARK - Top](output/OSHPARK%20-%20Top.png)

![OSHPARK - Bottom](output/OSHPARK%20-%20Bottom.png)
