[![Leave a tip](docs/tip.svg)](https://hipolink.net/lbayani/tips)

[Русская версия](README.ru.md)

# MDiag

Live gauges and fault codes on the original screen of a **BMW CIC** head unit. No cable, no laptop, driven with the iDrive controller.

![Gauges](docs/screens/gauges.png)

- **Gauges:** speed, rpm, coolant and oil temperature, boost, torque, power, rail pressure, DPF and more. You choose what the side windows show.
- **Faults:** reads eight control units, shows the code with a description, clears after a confirmation and only at a standstill.
- **Two themes:** Classic and M Sport, with 0-100 km/h timing, lap timer and front axle torque.
- **Two protocols in one build:** `mtp03` (Asian CIC, ASN) and `MOIP` (standard CIC, ECE and US). Auto mode finds the one that works.
- **English and Russian**, switched on the screen.
- **Your own car on the screen:** [template and prompt](#put-your-own-car-on-the-screen) included.

| | |
|---|---|
| ![M Sport](docs/screens/msport.png) | ![Faults](docs/screens/faults.png) |
| ![Fault](docs/screens/fault.png) | ![Settings](docs/screens/settings.png) |

The screenshots come from the PC test bench with simulated values.

## Compatibility

| | |
|---|---|
| Head unit | CIC HIGH, wide 8.8" screen (1280x480), `REMOTE_HMI=aktiv` coded, see the [coding list](docs/CODING.md) |
| Framework | CFW 0.12.0, included in the USB archive |
| Engine values | N47 diesel (DDE7). Other engines may show dashes |
| Control units | E series (KWP2000). F series (UDS) is not supported |

**Tested in a car:** BMW X1 E84 20d with CIC ASN, version 0.4.0: `mtp03` connection, gauges, reading faults.
**Tested only on the bench so far:** everything new in 0.6.x, `MOIP` included. Reports from owners of a standard CIC are welcome: open an issue and attach `CFW_DATA/mdiag/car.log` from the stick.

## Installation

Check the CIC coding first: `REMOTE_HMI=aktiv` is required. Full list and steps: [docs/CODING.md](docs/CODING.md).

1. Download [`MDiag-0.6.1-USB.zip`](https://github.com/LBayani/MDiag/raw/main/dist/MDiag-0.6.1-USB.zip).
2. Extract it to the root of an empty **FAT32** USB stick. The root must contain `copie_scr.sh`, `CFW` and `plugins`.
3. For English from the first start, open `plugins/mdiag/setup.ini` and set `language=en`. The same file sets the car name (`car=BMW M3 F80`) and the protocol (`protocol=auto`, `mtp03` or `moip`).
4. Park the car, switch the ignition on, wait until the CIC has started and insert the stick.
5. Wait for the installation and the CIC restart. The report is `CFWINSTALL.TXT` on the stick.
6. Open **Vehicle Information > MDiag**.

To remove the plugin, open **Settings > CFW**.

Run only one diagnosis program at a time: close INPA, BMW Diagnostics and Live Monitor, and turn off Background polling in Sport Data.

## Controls

| iDrive | Action |
|---|---|
| Left / right | Gauges, Faults, Settings |
| Turn | Select |
| Press | Open or change; in M Sport it starts a lap |
| Back | One step back or exit |

## Put your own car on the screen

![Template](template/car_template.jpg)

1. Take [`template/car_template.jpg`](template/car_template.jpg) and the prompt from [`template/prompt.txt`](template/prompt.txt).
2. Replace the three parts in `[brackets]`: the car, the color, the lights.
3. Give the picture and the prompt to an image generator that accepts a reference image. If the result is not 1280x480, the converter fits it.
4. On the stick, open `plugins/mdiag/setup.ini` and write your model: `car=BMW M3 F80 Competition`.
5. Open [`MDiag_Backdrops.exe`](https://github.com/LBayani/MDiag/raw/main/dist/MDiag_Backdrops.exe) and drop the picture on a slot: day, night, diagnosis or M Sport.
6. Press **Write to USB** with the MDiag stick inserted: it also raises the version, so the CIC notices the new name. Then insert the stick into the car.

![Converter](docs/screens/converter.png)

<details><summary>Prompt</summary>

```text
Replace the wireframe car placeholder in the reference image with an ultra-photorealistic [MAKE, MODEL, YEAR, TRIM — for example: BMW M3 F80 Competition] painted in [COLOR AND FINISH — for example: glossy Yas Marina Blue metallic], with [LIGHTS — for example: glowing white LED daytime running lights and illuminated low-beam headlights].

STRICT COMPOSITION & TECHNICAL SPECIFICATIONS:
- Output resolution and aspect ratio: strictly 1280x480 pixels (8:3 ultra-widescreen format for an 8.8-inch automotive display).
- Placement & Scale: Position the new vehicle in the exact spot, scale, and front-left three-quarter angle of the wireframe silhouette on the right side of the frame, leaving the left 60% of the canvas completely pure pitch-black (#000000) negative space for UI widgets.
- Grounding & Reflections: Remove all wireframe lines completely. Anchor the car realistically onto the dark glossy textured asphalt studio floor with deep contact shadows directly beneath all four tires, soft headlight light pools on the asphalt, and smooth realistic reflections of the body and wheels on the floor surface.
- Studio Lighting: Preserve the exact low-key automotive studio lighting with a subtle, soft radial ambient glow behind the vehicle against the pitch-black background.
- Clean Asset: Output strictly the standalone vehicle and studio floor reflections—zero text, zero watermarks, zero UI elements, zero borders.
```

</details>

A plugin update brings the original pictures back, so write yours again after it, the name included. The fault markers on the car are placed for the template angle.

## Safety

- The plugin sends only reading, clearing and one front axle drive command. The list is in `Plugin/car_link.c`, everything else is refused.
- Clearing erases codes for good. Write them down first.
- **Front axle drive off** is experimental: nobody has confirmed it on an E84. It lasts until the ignition is switched off and changes how the car drives. Try it only on closed ground. It is not available over MOIP.
- You use this at your own risk. Do not operate it while driving.

## Building

See [docs/DEVELOPMENT.md](docs/DEVELOPMENT.md).

## Thanks

MDiag stands on the work of these people. Thank you!

| Project | Author | Used for |
|---|---|---|
| [CIC Plugin Framework (CFW)](https://github.com/josemalm32/cic-plugin-framework) | [josemalm32](https://github.com/josemalm32) | Runtime, SDK and installer |
| [BMW Diagnostics](https://github.com/josemalm32/cic-bmw-diagnostics) | [josemalm32](https://github.com/josemalm32) | Fault description catalog, order of protocol search |
| [CIC Live Monitor](https://github.com/josemalm32/cic-live-monitor) | [josemalm32](https://github.com/josemalm32) | Engine measurement numbers |
| [CIC xDrive](https://github.com/josemalm32/cic-xdrive) | [josemalm32](https://github.com/josemalm32) | xDrive clutch command |
| [BMW CIC Sport Data](https://github.com/wangshihao0726-lang/bmw-cic-sport-data) | [wangshihao0726-lang](https://github.com/wangshihao0726-lang) and contributors | `mtp03` connection scheme for ASN |
| [LVGL](https://lvgl.io) | LVGL Kft | Graphics |
| [Inter](https://rsms.me/inter/) | The Inter Project Authors | Font |

Author: [LBayani](https://github.com/LBayani). AI tools helped with the development.

## Support

MDiag is free. If you like it, you can [leave a tip](https://hipolink.net/lbayani/tips). It is voluntary and unlocks nothing.

## License

**Non-commercial use only.** Selling the plugin, USB sticks with it or paid installation is not allowed. The project includes work under MITNC-NC-1.0 and PolyForm Noncommercial 1.0.0: see [LICENSE](LICENSE), [NOTICE.md](NOTICE.md) and [licenses](licenses).

This project is not affiliated with BMW AG. BMW, iDrive and xDrive are trademarks of their owner.
