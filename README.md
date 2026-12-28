<img width="4032" height="3024" alt="IMG_3951" src="https://github.com/user-attachments/assets/11f831e2-f742-498b-9434-9d3dbd411581" /># FLYDEK

**A desk control panel for PC flight simulators, with a screen that draws the labels for its keys.**

<img width="2400" height="1350" alt="FLYDEK_cover_main" src="https://github.com/user-attachments/assets/891a45a5-313e-4bcf-8dba-52b9d660ea76" />


> Status: FLYDEK v1 is alive! The screen shows its key labels, the lights work, and it plugs in as a USB game controller.

## What it is

FLYDEK v1 is a control deck that sits on your desk next to the keyboard while you fly. A 4-inch screen sits behind a window cut into the circuit board, with 6 keys above it and 6 keys below it. The keys have no printed labels: the screen draws each key's label right next to it, so a label can be changed in the code without touching the hardware. Switching between profiles with a button is planned.

On the left are two dual knobs (an outer ring and an inner knob, both with a push), for things you turn a lot, like heading and altitude. MASTER WARN and MASTER CAUT buttons with red and orange lights sit in the top-left corner, like in a real cockpit, and PROFILE and MENU buttons are on the right. A plug on the side (J4) is ready for a Lever Pack add-on with a gear lever and a flaps lever.

What makes it different: the labels are drawn on the screen instead of printed on the keys, and FLYDEK shows up as a normal USB game controller, so it needs no driver.

## How to use it

1. **Plug it in:** connect the Pico 2's USB port to your computer. It shows up as a game controller called FLYDEK.
2. **Press a key:** each key sends its own controller button. The screen shows a name for each of the 12 keys around it.
3. **Turn the knobs:** each click of the outer ring or the inner knob sends a quick button press, with a different button for each direction. Pushing the knob is one more button.
4. **MASTER WARN / MASTER CAUT:** each one sends a button, and its light turns on while you hold it.
5. **Assign them in your sim:** open your sim's controller settings and choose what each button does.

The button numbers, counting from 1 (some tester pages count from 0):

| Control | Buttons |
|---|---|
| Top row, left to right | 6, 5, 4, 3, 2, 1 |
| Bottom row, left to right | 14, 13, 12, 11, 10, 9 |
| PROFILE, MENU | 7, 15 |
| Knob 1 clicks: outer ring, inner knob | 17/18, 19/20 |
| Knob 2 clicks: outer ring, inner knob | 21/22, 23/24 |
| Knob 1 push, knob 2 push | 25, 26 |
| MASTER WARN, MASTER CAUT | 27, 28 |
| Gear lever on J4 (Lever Pack, not built yet) | 29, 30, 31 |

To rename the keys on the screen, edit `TOP_LABEL` and `BOTTOM_LABEL` in `firmware/firmware.c`.
<img width="4032" height="3024" alt="IMG_3951" src="https://github.com/user-attachments/assets/0e469bf7-f789-4a4c-9d00-59441cf9b19e" />

**Not in v1 yet:** switching profiles with PROFILE, a settings screen on MENU, and keyboard shortcuts. For now, PROFILE and MENU are normal controller buttons.
## PCB KiCAD & Real life##
<img width="1144" height="733" alt="Screenshot 2026-12-28 at 9 40 14 PM" src="https://github.com/user-attachments/assets/525239a5-6cea-4198-8d23-5233a36b4412" />
<img width="445" height="266" alt="Screenshot 2026-12-28 at 9 41 43 PM" src="https://github.com/user-attachments/assets/fbfda1ae-0b43-4a7a-918e-4d3539052bb1" />

## How to build it

1. Order the PCB from the Gerbers in this repo (2-layer, 190 × 120 mm).
2. Buy the parts in `BOM.csv`.
3. Solder the low parts first: resistors, capacitors, the 28-pin socket for the MCP23017, then the two 20-pin sockets for the Pico 2, the screen header (J3) and the Lever Pack plug (J4) on the back.
4. Solder the 16 key switches, the 2 knobs and the 2 LEDs on the front.
5. Put the MCP23017 into its socket and the Pico 2 into its sockets.
6. Mount the screen behind the window on 4 mm spacers with M3 × 12 screws, and screw on the 5 × 35 mm brass legs.
7. Build the firmware: open the `firmware` folder in VS Code with the Raspberry Pi Pico extension and press Compile.
8. Flash it: hold BOOTSEL on the Pico 2, plug in USB, and drag `firmware/build/firmware.uf2` onto the drive that appears.

## Why I made it

I fly Microsoft Flight Simulator and various flight sims on my PC, and pressing keyboard shortcuts in the middle of a flight breaks the feeling of flying a real plane. Ready-made sim panels I looked at cost about $130–180, and their buttons have fixed labels. My motto is "Don't buy it, make it", so I decided to design my own. FLYDEK started as an idea for a flight stick and turned into this deck. It's also my first real PCB: I wanted to learn how to design a circuit board from scratch, route every track myself and solder it together.

## Hardware (v1)

| Part | v1 |
|---|---|
| Board | 190 × 120 mm, 2-layer, through-hole, designed and routed by hand in KiCad 10 |
| Brain | Raspberry Pi Pico 2 in two 20-pin sockets on the back |
| Screen | 4.0" 480 × 320 SPI TFT (ST7796S, no touch), behind a window in the board |
| Keys | 16 × Omron B3F-4055: 12 softkeys around the screen, PROFILE, MENU, MASTER WARN, MASTER CAUT |
| Key reading | MCP23017 I/O expander (I2C) for the softkeys, PROFILE and MENU; WARN/CAUT on the Pico |
| Knobs | 2 × Bourns PEC11D dual concentric encoders with push |
| Lights | 2 × 3 mm LEDs (red WARN, orange CAUT) |
| Add-on port | J4 (JST XH 8-pin): gear up/off/down + I2C for the Lever Pack |
| Mounting | 5 × 35 mm brass M3 legs; screen on 4 mm spacers with M3 × 12 screws |

## Files

- KiCad project and Gerbers: this repo
- Firmware (C, Pico SDK): `firmware/`
- 3D model: `cad/FLYDEK-v1.step`
- Render: `images/FLYDEK-v1.png`
- Parts list with links and prices: `BOM.csv` (about $104 for one board)

## Status

- [x] Schematic and PCB designed in KiCad 10 (routed by hand)
- [x] 5 PCBs made by JLCPCB, beep-tested (17 Nov)
- [x] Pico 2 headers soldered and checked for shorts (20–21 Nov)
- [x] STEP with every 3D model
- [x] Screen arrives (in customs, 22 Nov)
- [x] Firmware v1: USB game controller, WARN/CAUT lights and key labels on the screen (28 Dec)
- [x] Test every key and knob on the full board
- [ ] PROFILE switching, MENU screen and keyboard shortcuts
- [ ] 3D printed case
- [ ] Lever Pack (subproject)

## Where FLYDEK is going (V4, later)

- My own RP2350B board instead of the Pico 2!
- Backlit black PCB faceplate and RGB light
- Lever Pack: spring-locked gear lever, clicking flaps lever
- Two screen themes (A-style and B-style)
- Web configurator for profiles and key labels
- Live sim data through MobiFlight

## AI use
I used Claude (AI) in this project. This is who did what:

- **Me:** the idea, the schematic, the parts layout, routing the board by hand, ordering, soldering, setting up the screen (`lcd_init`), putting the firmware together, flashing and testing it on the real board.
- **Claude, firmware:** wrote the code for the knobs, the USB controller, the lights, the key debounce and the screen labels.
- **Claude, board:** checked my design and made a few small edits (24 ground vias, 2 short trace pieces, one net name and the position of the knob footprint).
- **Claude, other:** research, debugging, file management, adding the screws, nuts and spacers to my 3D model, explaining how to make the 3D render (the picture itself comes from my own CAD model) and parts of this README.

The letter shapes in `font16x32.h` were made from the DejaVu Sans Mono Bold font.

## Not affiliated

FLYDEK is an independent project. It is not made by or affiliated with Microsoft, Laminar Research, Boeing or Airbus. "Works with" mentions only describe compatibility.
