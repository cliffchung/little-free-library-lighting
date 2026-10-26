# LED channel with slide-in diffuser

Printed channel for the BTF FCOB 5 V strip (replaces the Muzata aluminum channel).
Four parts: `base`, `lid` (the diffuser), `cap_cable` (cable exit), `cap_solid`.

Regenerate with your measured strip width (calipers, mm):

    python3 -I make_channel.py --strip-w 8 --length 240 --cable-d 4.3

The STLs are in `stl/`. Cross-section is about 12.6 x 12.6 mm; the cavity is strip + 0.6 mm.

## Print on a Bambu X1C (256 x 256 bed)

| Part | Filament | Orientation | Settings |
|---|---|---|---|
| base | ASA (X1C is enclosed; keep the door shut) or PETG | upright as modeled | 0.2 mm layers, 3 walls, 20% infill, no supports. Groove roof bridges 0.8 mm. |
| lid | **natural/translucent PETG** (or white PETG) | flat | 0.2 mm layer, 100% infill, 5 top layers. Brim off. |
| caps | same as base | plate down (flat face on the bed) | 3 walls |

- Length defaults to 240 mm so the base fits the bed diagonally clear of the purge line. Longer: print two and butt them.
- Diffuser: print 0.6, 1.0 and 1.4 mm lids (`--lid-t`) and hold each over the lit strip at your 60% cap. Keep the smoothest. Thinner passes more light.
- Don't dry-fit tight: the groove has 0.2 mm slack and the lid 0.2 mm per side. If your lid binds, raise `gclr` in the script.
- Strip is not waterproof: seal both caps and the cable hole with neutral-cure silicone. The 2.5 mm weep hole near one end is the drain; mount that end low.
