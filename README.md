# Little Library Lights

A warm glow inside a Little Free Library, from dusk until dawn. It gets brighter while someone browses,
then eases back down. A small solar panel powers it and a $17 Bluetooth board runs it. There's no WiFi at
the library and no outlet, and the light never depends on the network. A LoRa receiver at the house passes
its reports to Home Assistant.

On Bluetooth the light shows up as **Little Free Pokemon Center**.

| Parts | Energy | With no sun at all | Adjust it | Home Assistant |
|---|---|---|---|---|
| about $135 used, $155–230 to buy, before LoRa | about 2 Wh per night | about 2 weeks | from your phone | door alerts and stats over LoRa |

![How the pieces connect](docs/img/system.svg)

| Piece | What it does |
|---|---|
| **Light** (`firmware/`) | Arduino sketch for the Seeed XIAO nRF52840 (plain or Sense). It decides everything locally: dusk and dawn from the panel voltage, the glow, brightening when the door opens, battery tiers, the visit log and the LoRa reports. It draws about 1 mA on average. |
| **Bridge** (`esphome/library-bridge.yaml`) | ESPHome config for a Heltec WiFi LoRa 32 V4 at the house. It hears each report, checks its signature and publishes it to Home Assistant. It answers with Home Assistant's local time, which keeps the light's clock set. The library is its first LoRa node, and other LoRa devices can report to it later. |
| **Box and LED channel** (`enclosure/`) | A 3D-printed, gasketed box for the electronics and a printed channel for each strip. **[What to print and how to put it together](enclosure/README.md)** |
| **Phone** | Bluefruit Connect, UART tab. Settings, status, visit history and calibration, behind a PIN. |
| **Home Assistant** | Door, door left open, online, battery, panel, light level, visits and signal strength. |

**Contents:** [How it behaves](#how-it-behaves) · [How it knows](#how-it-knows) · [Parts](#parts) ·
[Wiring](#wiring) · [Where things go](#where-things-go) · [The box and channel](#the-box-and-the-led-channel) ·
[Keeping water out](#keeping-water-out) · [Build order](#build-order) · [Firmware](#firmware) ·
[Phone control](#phone-control) · [Home Assistant](#reporting-to-home-assistant) ·
[Troubleshooting](#if-somethings-off) · [Repo map](#repo-map)

## How it behaves

The glow fades in over a minute once it's properly dark. When someone opens the door it reaches reading
light almost at once. After the door closes it stays bright for 20 seconds so people can see their way,
then eases back to the glow. At dawn it fades off.

![Brightness across a December night](docs/img/night.svg)

*A December night in Seattle at the default settings. The door peaks are drawn wider than they are; each
lasts as long as the door is open, plus 20 seconds.*

![One visit, zoomed in](docs/img/visit.svg)

*One visit, zoomed in: someone browses for 30 seconds. You can change every level and time shown here from
your phone.*

| When | The light |
|---|---|
| Daylight | Off. Opening the door does nothing. |
| Dusk | Fades up to the glow over 60 seconds. |
| Door opens | Reading light in 0.4 seconds. |
| Door closes | Holds 20 seconds, then fades to the glow over 3 seconds. |
| Door open longer than the timeout (5 minutes by default) | Goes back to the glow until someone closes it. |
| Glow hours used up (if you set a limit) | Fades out. The door still lights it. |
| Dawn | Fades off over 60 seconds. |

## How it knows

**That it's dark:** the solar panel doubles as the light sensor, the way garden lights work. Its voltage
drops as the sky darkens. The voltage has to stay low for 3 minutes before the glow starts, and high for
5 minutes before it counts as morning, so headlights and flashlights can't fool it. The panel faces the
sky, so it never sees the library's own glow.

**That the door is open:** a magnetic alarm contact on the door frame, the same kind used on house doors.
The switch is sealed in glass and has no moving parts to corrode.

**How much battery is left:** it watches the battery voltage. After a long grey spell it first shortens the
glow, then switches to door-only, and only turns everything off to protect the battery.

| Battery | What it does | Back to normal above |
|---|---|---|
| above 3.60 V | Exactly as you set it | — |
| below 3.60 V | Glows for 3 hours after dusk, then door-only | 3.68 V |
| below 3.50 V | Door-only | 3.58 V |
| below 3.40 V | All lights off until the sun recharges it | 3.55 V |

## Parts

You can get everything from two shops. Adafruit supplies the charger, the battery and the small parts it
sells for less than Amazon, all in one order; Amazon supplies the rest. Prices are as listed on
23 October 2026. Many small parts only come in packs, so you pay more at checkout than what ends up in the
library: about $135 of parts goes into it, and the rest is spares.

**From Adafruit, in one order**

| Job | What to buy | Price |
|---|---|---|
| Solar charger | [bq24074 solar charger #4755](https://www.adafruit.com/product/4755), plus the [3.5/1.1 mm to 5.5/2.1 mm DC adapter #4287](https://www.adafruit.com/product/4287) so a Voltaic panel plugs in (the waveshare panel doesn't use it) | $15 + $1.50 |
| Battery | [Li-ion pack, 3.7 V 10,050 mAh #5035](https://www.adafruit.com/product/5035): three 18650 cells in parallel, with protection built in. It plugs straight into the charger's battery port, so there are no holders to wire and no polarity to check. The [6,600 mAh pack #353](https://www.adafruit.com/product/353) ($24.50) also works, with two-thirds of the reserve. | $30 |
| Thermistor | [10k NTC thermistor #372](https://www.adafruit.com/product/372), taped to the battery pack | $4 |
| LED switch | [MOSFET driver #5648](https://www.adafruit.com/product/5648). It switches up to 1.5 A from a 3.3 V signal. Cut the On jumper on its back, or its power light runs day and night. | $4 |
| Door sensor | [Magnetic contact switch #375](https://www.adafruit.com/product/375): it closes when the magnet is within 13 mm, so it's closed while the door is shut. **Already have one?** Any wired magnetic contact works, whichever way round it switches: during the bench test, `door shut` tells the light which kind it is. On a three-wire contact, use the common wire and either of the others. A wireless Z-Wave or Zigbee door sensor can't plug in here. | $4 |
| Cable glands | Three [PG-7 cable glands #762](https://www.adafruit.com/product/762), for a bought box. The printed box doesn't need them: it has its own TPU grommets. | $6 |
| Capacitors | [0.1 µF ceramic capacitors #753](https://www.adafruit.com/product/753), 10-pack; you need two | $2 |
| Headers | [36-pin female headers #598](https://www.adafruit.com/product/598), 5-pack. Cut two 7-pin pieces for the XIAO to plug into. | $3 |
| Inserts | [M3 brass heat-set inserts #4255](https://www.adafruit.com/product/4255), only if you 3D-print the box | $6 |

**From Amazon**

| Job | What to buy | Price |
|---|---|---|
| Controller and radio | [Seeed XIAO nRF52840 & Wio-SX1262 kit](https://www.amazon.com/dp/B0FJWRHG8K): the Bluetooth board plus a LoRa radio board it plugs into, with an antenna. Without LoRa, a plain [XIAO nRF52840](https://www.amazon.com/dp/B09T9VVQG7) works too; the firmware switches LoRa off when it finds no radio. | see listing (plain XIAO $17) |
| House receiver | An ESP32 LoRa V4 board such as the [Heltec WiFi LoRa 32 V4](https://www.amazon.com/dp/B0FS1R4HXH), on USB power at the house. It runs ESPHome and passes the light's reports to Home Assistant. Only needed for LoRa. | see listing |
| Panel | [Voltaic 5.5 W 6 V ETFE panel](https://www.amazon.com/dp/B085W9KG6V): built for years outdoors, and it plugs into the charger through the adapter above. The cheaper choice is a [waveshare 6 V 5 W glass panel](https://www.amazon.com/dp/B07PNTRSNY). Its cable ends in a 3.5 × 1.35 mm plug, which fits neither the charger's 5.5 × 2.1 mm jack nor adapter #4287 (that takes a 3.5 × 1.1 mm plug, and a 1.35 mm one sits loose on its pin). Cut the plug off and screw the two wires into a [5.5 × 2.1 mm screw-terminal plug](https://www.amazon.com/dp/B01N38H40P). Before you tighten them, find + with a multimeter in daylight: it's the wire that reads about +6 V against the other. Put a dab of silicone where the cable leaves the panel. | $35 (or $25) |
| Light | [BTF-LIGHTING FCOB 5 V strip, 2700 K, CRI 90+](https://www.amazon.com/dp/B0F7HK7B28). It's a USB strip; cut the plug off. It isn't waterproof, so it goes inside a channel. | $7 |
| LED channel | [Muzata aluminium channel with milky diffuser](https://www.amazon.com/dp/B01M09PBYX), 6 × 1 m, or [3D-print one](enclosure/README.md#3-led-channel) in white PETG. Fits strips narrower than 12 mm. | $20 |
| Fuse | [Inline fuse holders](https://www.amazon.com/dp/B0DSBT9FL6) (pick the 5×20 mm option) and [2 A fast-blow 5×20 mm fuses](https://www.amazon.com/dp/B07Z6CMZM8) | $10 + $6 |
| Enclosure | [Zulkit IP65 box, 115×90×55 mm](https://www.amazon.com/dp/B083H9RRHM), or [3D-print one](enclosure/README.md) in PETG or ASA. Also [silica gel packs](https://www.amazon.com/dp/B0FHKJ4LDL). | $8 + $5 |

**Shop supplies from Amazon: skip what you already have**

| Job | What to buy | Price |
|---|---|---|
| Resistors | [1% metal-film kit](https://www.amazon.com/dp/B0F4P352BB). It includes the 100 kΩ and 1 MΩ you need: three 1 MΩ (R1, and two side by side as R2) and one 100 kΩ. | $6.50 |
| Wire | [22 AWG stranded wire, 6 colors](https://www.amazon.com/dp/B089CQHRDT) | $13 |
| Heat shrink | [Glue-lined 3:1 heat shrink kit](https://www.amazon.com/dp/B0GY1CYNH5) | $6.50 |
| Board | [Perfboard kit](https://www.amazon.com/dp/B072Z7Y19F) | $10 |
| Sealant | [Chip Quik neutral-cure silicone](https://www.amazon.com/dp/B07PLJ98WQ) | $10 |
| Lid seal | 2 mm solid silicone cord (sold as O-ring cord), about 55 cm. It seals the lid better than the printed TPU gasket. | $8 |

| Totals | |
|---|---|
| Adafruit order | about $75, plus shipping |
| Amazon parts | about $109, or $80 if you print the box and channel |
| Shop supplies | about $46 |

The totals leave out the LoRa kit and the house receiver.

## Wiring

The battery feeds everything directly; there are no voltage converters. The strip is a 5 V strip running
at the battery's 3–4.2 V, so it never gets its full voltage. That's fine: the light only ever uses a fraction of
the strip's brightness, and the firmware evens out the brightness as the battery drains.

The picture below shows every wire. Each board is drawn with its pins in the order printed on it, so you can
match the labels. The numbers on the wires match the list under the picture.

![Every wire in the build](docs/img/wiring.svg)

*Wires that cross aren't joined: insulated wires pass over each other and over the bare buses. The XIAO's
BAT+ and BAT− are flat pads on its underside, so they're drawn dashed, along with the wires that run under it.
The XIAO plugs into the kit's LoRa radio board, which plugs into the small board's sockets. The purple pins
belong to the radio, so keep your wiring off them. In the box, the two boards can sit any way round; the
driver is drawn turned so its pins face the small board.*

| # | From | To | Wire |
|---|---|---|---|
| 1 | Charger `LIPO` | The 2 A fuse, then the small board's + bus | red |
| 2 | Charger `GND`, the one next to `LIPO` | The small board's ground bus | black |
| 3 | Charger `VBUS` | `PANEL` pad, at R1 | yellow |
| 4 | Charger `THERM` and the `GND` next to `VBUS` | The thermistor's two legs, either way round | its own legs; extend them if short |
| 5 | Ground bus | Driver `GND` | black |
| 6 | + bus | Driver `V+` | red |
| 7 | XIAO `D7`, from the hole beside it | Driver `In` | blue |
| 8 | Driver `+` and `−` terminals | LED strip + and − | the strip's cable |
| 9 | `DOOR` pad (on `D6`) and `DOOR GND` pad | The door contact's two wires, either way round | the contact's cable |
| 10 | Panel | A 5.5 × 2.1 mm screw-terminal plug on its cut cable, + to +, then the charger's DC jack. A Voltaic panel plugs in through adapter #4287 instead. | the panel's cable; splice in two-core outdoor cable if it's short |
| 11 | Battery pack | The charger's `LIPO BATT` socket | it plugs in |
| – | XIAO `BAT+` and `BAT−` pads | + bus and ground bus | short red and black, soldered on before the XIAO goes into its sockets |
| – | XIAO `3V3`, from the hole beside it under the XIAO | The bottom leg of R3 | short jumper, any color |
| – | Radio board's antenna socket | The kit's antenna, stuck upright to the box wall, away from the battery | the antenna's own cable |

How it all fits in the box, with every wire routed and numbered the same way, is in
[enclosure/README.md](enclosure/README.md#wiring-inside-the-box):

[![The wiring in the box, from above](enclosure/img/wiring-top.svg)](enclosure/README.md#wiring-inside-the-box)

### What the small parts do

Six small parts sit next to the XIAO. A label like "100 kΩ to 3V3" is shorthand for a part with one leg
on that pin and the other on 3V3.

<img src="docs/img/door-input.svg" alt="The door input on D6" width="49%"> <img src="docs/img/dark-input.svg" alt="The darkness input on D0" width="49%">

**Door, on D6 (left).** With the door shut, the magnet holds the contact closed, which joins D6 straight to
ground: it reads 0 V. When the door opens, the contact opens and the only thing left on D6 is R3, which
pulls it up to 3.3 V. That rise is a visit. Some contacts work the other way round, open while the magnet is
near; `door shut` tells the light which kind you have. R3 is large so that, during the long hours the door
is shut, only 33 µA trickles through it: about 0.15% of what the lights use in a night. C2 soaks up the
electrical noise a long wire to the door picks up, and the bounce as the contact closes, so neither
looks like an opening.

**Darkness, on D0 (right).** The panel is the light sensor: in daylight it gives about 4 V while charging and
up to 9 V once the battery is full, and close to nothing at night. That's too much for a pin that takes at
most 3.3 V, so R1 and R2 divide it, and D0 sees one third of it. R2 is two 1 MΩ resistors soldered side by
side in the same two holes, which makes 500 kΩ. C1 holds a small, steady charge for the chip to sample,
because the large resistors alone can't charge its measuring circuit quickly enough. This part runs on the panel's own power,
about 6 µA, and takes nothing from the battery. To check it on the bench, unplug the panel: D0 should read
about 0 V, and `status` should show a panel reading near 0 V. A reading stuck near 9 V means D0 is being held
high: look for a missing R2 or a stray wire.

**The MOSFET driver** switches the strip on and off. The XIAO can't supply the strip's current itself, so D7 tells
the driver when to connect the strip's − to ground, thousands of times a second. The share of time it's on
sets the brightness.

**The fuse** sits right at the charger end of the red wire, so it protects everything after it. If the
strip's cable gets pinched or wet and shorts, the fuse blows instead of the wire overheating.

**The thermistor** is a resistor that changes with temperature. The charger reads it, and stops charging
below freezing and when the battery gets too hot, because charging a lithium battery in the cold damages it.
That matters on a clear, frosty Seattle morning. It only works once the THERM jumper is cut, as Adafruit's
guide for the board shows.

**3V3 and the BAT pads:** the battery feeds the XIAO through its BAT+ and BAT− pads, and the XIAO makes its
own 3.3 V from that. The 3V3 pin is that 3.3 V coming back out. Here it only feeds R3; never connect a power
source to it. The XIAO's GND pin and BAT− are the same ground inside the XIAO, so GND needs no wire.

**The radio board** is the Wio-SX1262 from Seeed's XIAO nRF52840 kit. The XIAO plugs into its sockets, and
it uses D1–D5 and D8–D10 to talk to its LoRa radio. That's why the door is on D6 and the LED driver on D7.
Its antenna works through the plastic box; keep it upright and a few centimetres from the battery pack and
the strip's cable. The full pin map is in the [reference](docs/reference.md#pin-map-seeed-xiao-nrf52840).

## Where things go

![Side view of the library](docs/img/placement.svg)

*Side view, with the door on the left. Both strips hide behind a lip and aim back at the book spines, so
nobody looks straight into an LED and the glass door shows no glare. The box stays in the shade under the
floor.*

## The box and the LED channel

The electronics go in a 3D-printed, gasketed box, and each strip goes in a printed channel with a diffuser.
**[enclosure/README.md](enclosure/README.md) has the full list of files to print, with a picture of each part,
and step-by-step assembly.** The short version:

| Print | Files |
|---|---|
| A test piece first, to check the boards fit (optional) | `fit_coupon.stl` |
| The box, in PETG or ASA | `base.stl`, `lid.stl` (a platform under it holds the battery down), `plate.stl` |
| Its seals, in TPU 95A | `gasket_TPU.stl` (or use 2 mm silicone cord instead), `port_gasket_TPU.stl`, `grommet_TPU.stl`, `strip_grommet_TPU.stl`, `door_grommet_TPU.stl` |
| One LED channel per strip, in white PETG | `led_channel_body.stl`, `led_channel_lid.stl`, `led_channel_cap.stl`, `led_channel_cap_cable.stl` |

[![The box, exploded](enclosure/img/box-assembly.svg)](enclosure/README.md#2-electronics-box)

## Keeping water out

- Every cable enters the box from below through a grommet (or gland), after dipping lower than it. Water
  runs off the bottom of the loop instead of into the box.
- Use **neutral-cure** silicone. The vinegar-smelling kind gives off acid that corrodes copper.
- Outside the box, every joint is soldered and covered with glue-lined heat shrink. Nothing bare.
- Seal each hole where a wire passes through the wood, from the outside.
- The strip isn't waterproof. Run it inside the channel with the diffuser on, and seal the channel's ends
  with silicone.
- Drop a silica gel pack in the box, and replace it whenever you open the box.
- Keep the box in the shade. Heat shortens the battery's life.

## Build order

Build and test everything on the bench before any of it goes into the library.

1. **Print the box and channels.** Follow [enclosure/README.md](enclosure/README.md). Print the fit coupon
   first and drop the real boards in.
2. **Charge the battery.** Plug the battery pack into the charger's battery port and charge it from the
   charger's USB port until its charge light goes out.
3. **Cut two jumpers.** On the charger, cut the THERM jumper: the thin trace between the two pads marked
   THM, beside its USB-C port. On the back of the MOSFET driver, cut the one marked On. Use a hobby knife,
   then check with a multimeter that each pair of pads is no longer connected.
4. **Stack the XIAO on its radio.** The kit's radio board has two 7-pin sockets on top, and the XIAO plugs
   into them with its USB end over the radio board's cut-out. If your XIAO has no pins yet, first solder two
   7-pin male headers onto it (0.1-inch, long side down). Before plugging it in, solder short red and black
   wires to the XIAO's BAT+ and BAT− pads underneath, and route them out the far end. Click the antenna cable
   onto the radio board's socket.
5. **Build the small board.** Follow the [wiring picture](#wiring). Look under the radio board: if its pins
   stick out 5 mm or more, plug two 7-pin socket strips onto them, set them in the perfboard with the USB end
   at the board's edge, and solder them; that fixes their spacing. Add the six small parts (R2 is two 1 MΩ
   resistors side by side), the solder trails, the two bare-wire buses, the D7 wire and the 3V3 jumper in
   the holes beside those pins. If the radio board's pins are too short to plug in, mount it flat beside the
   parts and run five short wires from its D0, D6, D7, 3V3 and GND pins to the same points instead. Either
   way, connect nothing to the purple radio pins. (For the printed box, cut the perfboard to 3 × 5 cm: see
   [enclosure/README.md](enclosure/README.md).)
6. **Wire the rest.** Connect the charger, the fuse, the thermistor and the MOSFET driver in the numbered
   order. Leave the panel, the strip and the door contact for the bench test.
7. **Flash the firmware.** See [Firmware](#firmware) below. Set your own PIN and LoRa key first.
8. **Test it on the bench.** With the panel unplugged, the board reads the sky as dark, so the glow fades in
   within a minute. Hold the door contact's magnet against it, and on your phone send `pin` and your code,
   then `door shut`: the light learns which way your contact works. Then pull the magnet away: the strip
   should jump bright, stay bright for 20 seconds after the magnet comes back, then ease down. On your phone,
   send `status`, then `preview`.
9. **Try daylight.** Plug in the panel outside in daylight. About 5 minutes later the glow fades off, and
   the charger's light shows it's charging.
10. **Check it before you seal the box.** Once the box is sealed, every fix means opening it again, so check
    these on the bench first:
    - Compare the battery and panel volts in `status` with a multimeter. If they differ by more than a few
      hundredths of a volt, adjust `kVbatRatio` or `kPanelRatio` in the sketch and reflash.
    - Read the panel in `status` at a grey midday and again at night. The grey-day reading must stay above
      `light`, and the night reading must fall below `dark`.
    - Watch a full dusk fade, both with the battery nearly full and nearly flat. The bottom of the fade
      should look smooth.
    - Power it off and on, and check that your settings are still there.
    - With the house receiver running, open and close the door: *Library door* in Home Assistant should
      follow within a second or two, and `lora` on your phone should show the reports acknowledged.
    - Send `history clear`, so the bench-test door openings don't count.
    - Last, check that `status` shows the clock set (the receiver sets it; if not, send `time` with today's
      date and time), then disconnect so it's saved.

    The [reference](docs/reference.md#before-you-seal-the-box) has the longer checklist.
11. **Install and seal.** Mount the strips, the contact, the box and the panel, then work through the
    [water checklist](#keeping-water-out).
12. **Calibrate on the first evening.** Stand at the library at the moment you'd like the glow to start and
    send `dusk`. That sets the darkness level from the real sky at your spot, including any streetlight.
    The glow then starts about 3 minutes after the sky gets that dark each evening.

## Firmware

The sketch is `firmware/little_free_library/little_free_library.ino`. Flash it from the Arduino IDE (or
`arduino-cli`):

1. In Settings, add this to *Additional boards manager URLs*:
   `https://files.seeedstudio.com/arduino/package_seeeduino_boards_index.json`
2. In Boards Manager, install **Seeed nRF52 Boards** 1.1.13. Not the one called "mbed-enabled".
3. In Library Manager, install **RadioLib** version **7.7.1** exactly. It drives the LoRa radio.
4. On an Apple Silicon Mac, install Rosetta once, because the board package's compiler is Intel-only:
   `softwareupdate --install-rosetta --agree-to-license`
5. In the sketch folder, copy `lfl_secrets.example.h` to `lfl_secrets.h` and change `kSettingsPin` in it to
   your own 6-digit code. Anyone near the library can connect over Bluetooth and read the status, but only
   the PIN lets them change settings. After three wrong tries the phone is disconnected, and from then on the
   light accepts only one PIN try per minute until someone enters the right one. Also set `kLoraKey` there
   (see [Reporting to Home Assistant](#reporting-to-home-assistant)). `lfl_secrets.h` is git-ignored, so
   every later build keeps your values. Without it the sketch still builds, with the example's PIN and its
   public LoRa key, and the compiler warns you.
6. Choose **Seeed XIAO nRF52840** (or **Seeed XIAO nRF52840 Sense**, to match your board; `arduino-cli
   board list` tells you), plug in USB, and upload. The battery can stay connected during the upload.
7. If the port doesn't appear or the upload times out, flash by file instead. Double-tap the XIAO's reset
   button until a `XIAO-SENSE` (or `XIAO-BOOT`) drive appears, then copy a UF2 onto it:

   ```sh
   python3 -I ~/Library/Arduino15/packages/Seeeduino/hardware/nrf52/1.1.13/tools/uf2conv/uf2conv.py \
     -c -f 0xADA52840 -o lfl.uf2 path/to/little_free_library.ino.hex
   cp -X lfl.uf2 /Volumes/XIAO-SENSE/      # a "copy failed" message at the end is normal: it rebooted
   ```

8. Unplug USB and let the light run on the battery, through the BAT+ and BAT− wires. While USB is plugged into the XIAO,
   its own small charger tops up the battery and holds the battery reading near 4.2 V, so the battery numbers
   in `status` mean nothing until you unplug it.
9. The sketch assumes the panel divider is 1 MΩ over 500 kΩ (two 1 MΩ side by side), a ratio of 3.0. If you
   used other resistors, change `kPanelRatio` to (top + bottom) / bottom before you flash.

`firmware/build.sh` runs the host tests (about 2,800 checks, plain g++), then compiles for both boards.

## Phone control

Install Adafruit's free **Bluefruit Connect** app (iPhone or Android), connect to **Little Free Pokemon
Center**, and open **UART**. Type a command and send it. Send `pin` and your code before any change; it
lasts until you disconnect. If your phone offers to pair, decline: the UART doesn't need pairing, and the
light refuses it so strangers can't store pairing records on it. For readable replies, tap the gear in the
UART screen and set the display mode to **Text**: the timestamp view gives every 20-byte packet its own row.

| Send | What it does |
|---|---|
| `status` | Sky reading, battery, light level, door, settings, visit counts and the clock. Works without the PIN. |
| `power` | Charge state (charging, full or discharging), estimated draw, energy used today, and days of runway with no sun. All estimates: the light has no current sensor, so it models the draw from the strip's brightness and infers charging from the panel and battery volts. Works without the PIN. |
| `energy` · `energy 7` | Energy used today and on each of the last days, 1–7 (3 by default), with hours lit. Kept in RAM only, so a restart clears it. Works without the PIN. |
| `history` | Today and the last 7 days: visits, visits after dark, and the battery's low and high. Works without the PIN. A day runs dawn to dawn, and `-1` is the last full day. Days count what was logged, not the calendar: a day without power leaves no entry, and the day after shows "partial". |
| `history 8` | 7 days starting 8 days back. The log keeps 364 days. |
| `weeks` · `weeks 9` | The same, added up per week, 8 weeks at a time. |
| `history clear` | Erases the log and the visit times. Send it when the build is finished, so bench tests don't count. Needs the PIN. |
| `time` | Shows the light's clock. Works without the PIN. With the house receiver running, the clock sets itself; the next row is the fallback. |
| `time 2026-10-24 19:42` | Sets the clock to your local time, 24-hour. Needs the PIN. Daylight saving changes by itself. A restart loses the clock, so set it again whenever `status` says `clock: NOT SET`. |
| `visits` · `visits 2` | The visits with their times, newest first, 20 a page: date, time, how long the door was open, and whether it was dark. Works without the PIN. |
| `when` · `when 7` · `when all` | Popular times: visits per hour of the day and per weekday, the busiest of each, and the typical stay. It covers the last 30 days by default, the last 7 with `when 7`, or everything since the last clear with `when all`. Works without the PIN. |
| `pin 123456` | Unlocks changes for this connection. |
| `glow 20` | Glow brightness, 0–100%. |
| `open 70` | Brightness while the door is open, 1–100%. |
| `hours 24` | How long to glow after dusk: 1–15 hours, 24 for all night, 0 for door-only. |
| `hold 20` | Seconds to stay bright after the door closes, 5–120. |
| `timeout 5` | Minutes the door may stay open before it counts as left open: the strip goes back to the glow and the light reports it. 1–60; `timeout 0` restores the default of 5. Needs the PIN. |
| `strip 300` | The strip's current at full brightness, in mA (1–1500; `strip 0` restores the 300 mA default). It sets the energy estimates. Measure it once: send `glow 100`, put a multimeter in series with the strip's supply, read the mA, send it here, then set `glow` back. Needs the PIN. |
| `dusk` | Sets "dark" to the sky right now. Send it at the moment you want the glow to start. If it's still too light, it replies "too light to calibrate" and changes nothing. |
| `dark 1.2` · `light 3.0` | Set the sky thresholds by hand, in panel volts. `light` can be at most 4.0 V, because the charger holds the panel near 4.3 V while it charges. |
| `preview` | 10 seconds of glow, then 5 seconds of open, even in daylight. |
| `door shut` | Send it with the door shut. The light learns whether your contact is closed or open then, so either kind works; `status` says "reversed contact" for the second. Needs the PIN. |
| `defaults` | Puts every setting back, except what `door shut` learned and the `strip` current. |
| `lora` | The radio link: reports sent and acknowledged, failures, when the house last answered, and its signal strength. Works without the PIN. |
| `lora send` | Sends a report to the house right now, to test the link. Needs the PIN. |
| `update now` | Saves, disconnects and restarts into Bluetooth update mode, to load new firmware from the phone (see [Updating over Bluetooth](#updating-over-bluetooth)). The light is off until the update ends. Needs the PIN. |
| `help` | Lists the commands. |

Once the clock is set, every opening is saved with its time. `when` then shows the library's popular times,
with one bar per hour of the day:

```
when, last 30 days: 212 visits
...
16 ########     15
17 ##########   19
18 ###########  21
19 ############ 23
20 #######      13
...
Mo 12 Tu 9 We 14 Th 11 Fr 20 Sa 31 Su 28
busiest: 19-20h, Sat
typical stay 40s
```

The light keeps the newest 1,024–2,048 timed visits, and per-hour counts since the last `history clear`. It
saves them once a day after dawn, along with the history. The [reference](docs/reference.md) covers every
command in more depth.

## Updating over Bluetooth

Once the light is at the library, new firmware goes on from your phone: no laptop, no USB cable.

1. **Build the update.** Build as usual (`firmware/build.sh`, or Verify in the Arduino IDE, with your
   `lfl_secrets.h` in place). Next to the `.hex` in the build folder is `little_free_library.ino.zip`:
   that zip is the update. Copy it to the phone (AirDrop, Files). It holds your PIN and LoRa key, so don't
   share it.
2. **Install nRF Connect** (Nordic Semiconductor, free). Bluefruit Connect can't do this one: its update
   module refuses this bootloader ("legacy bootloader ... not compatible").
3. **Put the light in update mode.** In Bluefruit Connect, send `pin <your code>`, then `update now`. The
   light saves anything pending, drops the connection, turns the strip off and restarts into its
   bootloader, which shows up as **AdaDFU**.
4. **Force-quit Bluefruit Connect** (swipe it away). While it stays connected, AdaDFU doesn't advertise
   and nRF Connect can't see it.
5. **Send the update.** In nRF Connect, scan, connect to **AdaDFU**, tap **DFU**, and pick the zip itself
   (not the `.bin` or `.dat` inside). Keep the phone awake until it finishes, about a minute. The light
   restarts on the new firmware and glows again; settings, history and visit times are kept.
6. **Check it.** Reconnect with Bluefruit Connect and send `status`: the uptime should be a minute or two.

Two things that matter:

- **No USB cable in the XIAO.** On the bench, two tries with USB plugged in failed at about 50%;
  unplugged, it went through with nRF Connect's default settings.
- **A failed transfer leaves the light off.** The board stays in its bootloader with no firmware to run,
  and needs a USB upload (it shows up as the `XIAO-SENSE` drive). Whether a retry over Bluetooth works from
  there isn't tested yet. Before a transfer starts, unplugging the battery for a few seconds leaves update
  mode with the old firmware.

## Reporting to Home Assistant

The light talks to a small receiver at the house over LoRa, a slow, long-range radio that costs the battery
almost nothing. 40 feet is easy for it, garage walls included. The receiver runs ESPHome, so the library
shows up in Home Assistant like any of your other ESPHome devices.

- **Door alerts within about a second.** The light sends a report the moment the door opens or closes, and
  another if it's left open longer than the timeout (5 minutes by default).
- **A check-in every 15 minutes** with the battery, panel, light level, visit counts and the power estimates.
  If the check-ins stop, Home Assistant shows the library as offline instead of trusting an old state.
- **Nothing gets lost quietly.** The receiver answers every report; if no answer comes, the light tries
  again three times.
- **The clock sets itself.** Each answer carries the time from Home Assistant, so after a flat battery the
  visit timestamps carry on without the `time` command.
- **Signed reports.** Both ends share a secret key, so another radio nearby can't fake a door alert or set
  the clock. LoRa carries data one way: nothing the house sends changes a setting.
- **About 1 mAh a day** of battery, against roughly 540 mAh for a night of light. The radio sleeps between
  reports.

### Set up the receiver

1. **Pick your own key.** In `lfl_secrets.h`, `kLoraKey` holds the 16-byte key. Make your own
   (`openssl rand -hex 16` prints one), put it there, and put the same bytes in your ESPHome
   `secrets.yaml` as `lfl_lora_key`: 32 hex digits in quotes. The [reference](docs/reference.md#the-lora-key)
   shows how to convert between the two forms. A light and receiver with different keys ignore each other.
2. **Check the receiver's revision.** The V4 board's antenna amplifier is switched on by pins that differ
   between revisions. Read the version printed on the board. V4.3 is the default (`GPIO5`); for a V4.2, set
   `fem_select_pin: GPIO46` under `substitutions:` at the top of `esphome/library-bridge.yaml`.
3. **Flash it.** Fit **both antennas before powering it**: the long one on the LoRa connector, the short one
   on the WiFi connector. A LoRa radio that transmits without an antenna can damage itself. The socket on the
   back, beside the ESP32 chip and its crystal, is the WiFi one. Then:

   ```sh
   cd esphome
   ln -s ../../config/secrets.yaml secrets.yaml     # or write your own secrets.yaml
   esphome run library-bridge.yaml                   # USB the first time, over WiFi after that
   ```

   `secrets.yaml` needs `wifi_ssid`, `wifi_password`, `esphome_api_encryption_key`, `esphome_ota_pass` and
   `lfl_lora_key`. When you update both ends, update the receiver first: newer lights send a longer report
   with extra fields, which an older receiver rejects.
4. **Add it to Home Assistant.** Settings > Devices & services. The bridge appears under *Discovered* as
   **Library**; click Add and paste the `esphome_api_encryption_key` when asked. Then send `lora send` from
   the phone (after `pin`) and check that `status` shows `lora: OK, ack ... ago` and that **Library Online**
   is on.
5. **Place it** anywhere on the front side of the house or garage with good WiFi and a USB charger. Its
   screen stays off.

### In Home Assistant

| Entity | What it shows |
|---|---|
| Library door | Open or closed, within about a second |
| Library door left open | On once the door has been open longer than the timeout (5 minutes by default) |
| Library online | Off if no report has arrived for 40 minutes (2 hours 10 minutes while the battery is in its lowest tier, when the light reports hourly) |
| Library battery, battery level, battery tier | Volts, percent, and normal, saver, door-only or off |
| Library panel, light level | Panel volts (near 0 at night) and how bright the strip is |
| Library visits today, visits total | The same counts as `status` |
| Library charge state, estimated draw, energy used today, hours lit today, runway with no sun | Estimates from the light, which has no current sensor: charging, full or discharging; the draw in mA; Wh used since dawn; hours the strip was on; and days the battery would last with no sun |
| Library clock set, last report, RSSI, SNR | Whether the light's clock is set, when it last reported, and how strong its signal is |

A notification when the door is left open, or when the library goes quiet, is an ordinary automation on
those entities:

```yaml
automation:
  - alias: Library door left open
    triggers:
      - trigger: state
        entity_id: binary_sensor.library_door_left_open
        to: "on"
    actions:
      - action: notify.notify
        data:
          message: "The library door has been left open."
  - alias: Library offline
    triggers:
      - trigger: state
        entity_id: binary_sensor.library_online
        to: "off"
        for: "00:30:00"
    actions:
      - action: notify.notify
        data:
          message: "The library light hasn't reported for over an hour."
```

The light and receiver use 903.9 MHz, the far end of the US band from the pergola remote's 915.9 MHz. The
light works exactly the same with no receiver at all; it just keeps its reports to itself.

## If something's off

| What you see | Check |
|---|---|
| `when` says the clock isn't set | The light restarted, for example after a flat battery, and lost its clock. Send `time` with the date and time. Visits since the restart get their times filled in. |
| Home Assistant shows the library offline | Send `lora` from your phone at the library. "No reply yet" or failures mean the receiver isn't hearing it or answering: check it's powered and on WiFi, that both antennas are attached, and that `kLoraKey` (in `lfl_secrets.h`) and `lfl_lora_key` hold the same bytes. "Off (no radio)" means the XIAO isn't seated on its radio board. "Off (radio hung)" means the radio stopped answering and the light restarted without it, so the lights keep working; reseat the radio board and power-cycle. |
| `lora` shows a weak signal (below about -90 dBm) with the receiver close by | Check that the receiver's long antenna is on its LoRa connector and not the WiFi one, and that both small antenna plugs are clicked fully down. At 2 m the light should read about -45 dBm. |
| Glow never comes on | Send `status` at dusk and look at the panel reading. Send `dusk` to set the threshold there. If the reading stays at 0 V even in daylight, check the D0 divider wiring. |
| Comes on too early or too late | Send `dusk` at the moment you prefer, or nudge `dark` up (earlier) or down (later). |
| Goes out in the middle of the night | `status` shows the battery tier. Saver or door-only means the battery is low: look for shade on the panel at midday, or add a second panel. |
| The door doesn't brighten it | Watch the door state in `status` while you open it. The magnet may sit too far from the contact; most contacts want it within about 12 mm. If `status` says open while the door is shut, send `door shut` with the door shut. |
| Flicker or stepping | Shouldn't happen. Check that the MOSFET driver's ground joins the battery's negative. |

Changes you send are written to the light's memory after your phone disconnects, and the visit history once
a day after dawn, so a power cut loses only what came since. `status` says if anything is still unsaved.
The PIN lockout resets. The battery wears out after about 3–5 years: when the glow starts shortening in good
weather, fit a new pack.

**Known limit:** a power cut in the middle of a flash save can corrupt the file system and make the board
reboot over and over until it's reflashed with the flash erased. Saves are short and happen about twice a day.

## Repo map

| Path | What |
|---|---|
| `firmware/little_free_library/` | The sketch and its header-only logic (`lfl_logic.h`, `lfl_commands.h`, `lfl_link.h`, `lfl_lora.h`, ...). Your PIN and LoRa key go in `lfl_secrets.h` (git-ignored; copy `lfl_secrets.example.h`) |
| `firmware/test/`, `firmware/run_tests.sh`, `firmware/build.sh` | Host unit tests and the compile check |
| `esphome/library-bridge.yaml` | The Home Assistant bridge |
| `enclosure/` | The printed box (`enclosure.py` and `dimensions.py`, built in Blender), the LED channel (`led_channel.py`), their STLs, and the [print and assembly guide](enclosure/README.md) |
| `docs/reference.md` | Full reference: commands, history, calibration, LoRa protocol, entities |
| `docs/img/` | The diagrams in this README |
| `docs/build-guide.html` | The same build guide as a single web page (open it in a browser) |
| `docs/2026-10-2*` | Design notes and specs |
