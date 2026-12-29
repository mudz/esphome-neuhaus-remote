# Build the transmitter

[← Back to the overview](../README.md)

![The finished transmitter in its 3D-printed case](images/transmitter.jpg)

## Parts

- ESP32-C6-DevKitC-1 (N8)
- CC2500 radio board **S075** with amplifier (PA+LNA) and SMA socket. If it comes without pins, you have to solder them on
- 2.4 GHz antenna with SMA plug
- 8 jumper wires, USB-C cable and power supply
- Optional: [3D-printed case](#case)

## Wiring

![Wiring diagram](images/wiring.svg)

<details>
<summary>Wiring as a table</summary>

| S075 | ESP32-C6 |
|---|---|
| VCC | 3V3 |
| GND | GND |
| SCLK | GPIO20 |
| SI | GPIO21 |
| SO | GPIO22 |
| CSN | GPIO23 |
| PAEN | GPIO18 |
| LNEN | GPIO19 |

</details>

The diagram does not show the real position of the pins. This is the pin header of the tested S075, seen with the chips
facing up and the antenna socket on the right:

```text
 VCC  ● ● VCC
 SCLK ● ● SI
 SO   ● ● CSN
 PAEN ● ● GDO2     ──▶ antenna
 LNEN ● ● GDO0
 GND  ● ● GND
```

One VCC and one GND are enough, GDO0 and GDO2 stay free. If the labels on your board are different, follow the labels.

> [!WARNING]
> The radio board needs **3.3 V**. Never connect it to 5 V. Screw the antenna on before you power it.

## Case

![Animation: both boards go into the case, then the jumper wires, the lid, the antenna and the USB cable](images/assembly.gif)

The [case](../hardware/case/case.stl) holds both boards with their jumper wires, and was printed in PLA. To assemble it:

1. Put both boards in with the chips facing **down**, so the pins point up to the lid.
2. The USB port labeled **USB** goes to the opening, the antenna socket through the round hole.
3. Connect the 8 jumper wires as shown in the [wiring diagram](#wiring). With the chips facing down, the pin header is
   mirrored: VCC is on the side of the ESP32.
4. Press the lid on until it snaps in, then screw on the antenna and connect the USB cable.

It lies flat or hangs on two screws. The source is [`case.scad`](../hardware/case/case.scad) (OpenSCAD).

## Next step

[Set up the lamp](setup.md)
