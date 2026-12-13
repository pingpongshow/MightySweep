# MightySweep manual

For the NanoVNA-F V2. What is different on the F V3, the original F and the NanoVNA-H4 is in [MODELS.md](MODELS.md). To put it on the analyser, see [INSTALL.md](INSTALL.md).
The pictures come from the simulator, with simulated parts.

- [Five-minute start](#five-minute-start)
- [Getting around](#getting-around)
- [Calibrate](#calibrate)
- [Antenna](#antenna)
- [Full VNA](#full-vna)
- [Cable](#cable)
- [Filter / Amp](#filter--amp)
- [Component](#component)
- [Saved sweeps](#saved-sweeps)
- [Display and settings](#display-and-settings)
- [With a computer](#with-a-computer)
- [What the messages mean](#what-the-messages-mean)
- [Words used here](#words-used-here)

> **Protect the analyser.** Never transmit into it, and never connect it to an antenna that sits next to a transmitter
> in use. Discharge long wires and big antennas first. Put an attenuator after an amplifier before connecting it to
> Port 2.

## Five-minute start

1. Switch on. The first time, touch the four crosses with something pointed.
2. Tap **Calibrate**, then **All ranges**. Fit the open, the short and the 50 Ω load on Port 1 as the screen asks, and
   tap **Measure** each time. Tap **Finish**.
3. Go Home (top left) and tap **Antenna**. Connect the antenna to Port 1.
4. Tap **Change band** and choose the band. The big number is the SWR at your target frequency; the line under it says
   whether to lengthen or shorten.

## Getting around

![Home](screenshots/home.png)

Home has five tools. The house at the top left always brings you back. Along the top are the calibration in use and the
battery; the thin line under it shows the sweep's progress.

**Touch**

| Where | What it does |
|---|---|
| The chart | Moves the marker; drag to follow |
| The box above the big number | Type the frequency (in Cable: choose the cable type) |
| The scale at the left of an SWR chart | Changes its scale |
| A trace's name (Full VNA, Expert) | Selects the trace; tap again to change what it shows |

**The three keys** do everything too:

| Key | On a chart | In menus and lists |
|---|---|---|
| Left, right | Move the marker; hold to go faster | Choose a button |
| Middle, short | Go to the buttons along the bottom | Press the chosen button |
| Middle, held half a second | Back | Back or close |

## Calibrate

Calibration removes the analyser's own errors and those of the cable you calibrate through. Without it the readings are
only a rough guide, and the top line says so.

![The ranges](screenshots/calibrate-ranges.png)

| Choice | Covers | For |
|---|---|---|
| HF | 1.5–31 MHz | Short-wave antennas and filters |
| VHF/UHF | 48–460 MHz | 6 m to 70 cm, airband, marine |
| 800–1300 MHz | 800–1310 MHz | 33 cm, 23 cm, LoRa 868 and 915 |
| Whole range | 50 kHz–3 GHz | Everything else; its points are further apart |
| Cable tests | 200 kHz–1.4 GHz | The Cable tool, Port 1 only |
| Just the current sweep | What the tool shows now | The closest match for one job |
| **All ranges** | The first five | Doing it once, with each part fitted only once |

Each measurement takes 401 points per range, so All ranges needs about a minute per part on Port 1, and about a minute
and a half for each S21 step. Later, the analyser picks the narrowest calibration that covers the whole sweep. The top
line shows which, for example *Cal: HF*.

**The steps**

1. **Open**, **short** and **50 Ω load** on Port 1, finger-tight, with Port 2 empty. Use the best load you have: it sets
   the accuracy. If you measure through a cable, fit the parts at the end of that cable.
2. **Finish** here for antennas and cables. Choose **Add S21 steps** for filters, amplifiers and the series fixture.
3. **Through**: join Port 1 to Port 2 with the cables you will measure with. Their own loss then counts as zero.
4. **Isolation**: take the through cable off, put the load on Port 1 and leave Port 2 empty. It only helps with very weak
   signals, so you can **Skip** it.

| | |
|---|---|
| ![Through](screenshots/calibrate-through.png) | ![Isolation](screenshots/calibrate-isolation.png) |

If a reading doesn't look like the part asked for, the wizard says so before going on:

![Wrong part](screenshots/calibrate-wrong-part.png)

*Use it anyway* keeps the reading. *Redo last* goes one step back. *Cancel* stops; ranges whose old calibration was
already being replaced then show as not done.

Calibrate again after a large change of temperature, with another test cable, or when the 50 Ω load no longer reads an
SWR close to 1.

## Antenna

![Antenna](screenshots/antenna.png)

Connect the antenna to **Port 1**. Tap **Change band**, or step with the arrows. There are 20 bands, from 160 m to
23 cm, with airband, marine and LoRa.

- **The big number** is the SWR at the target frequency. Tap the box above it to type another, or drag along the chart.
- **The advice** compares the target with the frequency of the lowest SWR: *Lengthen*, *Shorten* or *On target*. The
  percentage is a starting point for a simple wire or whip. Cut less than it says, then measure again.
- **Under 2 : 1** is the part of the sweep with an SWR below 2.
- **All bands** gives the best SWR in each band. Tap a bar to open that band.

![All bands](screenshots/antenna-all-bands.png)

**Trim with a comparison.** Tap **Save**, change the antenna, then tap **Compare**: the saved curve stays as a dotted
line while the new one moves.

![Compare](screenshots/antenna-compare.png)

**Expert** shows SWR, resistance, reactance and the Smith chart together. Under **More**, **L-match** works out two
coil-and-capacitor networks that match the antenna to 50 Ω at the target frequency. They are ideal values: real parts
have losses, and need to stand the power.

| | |
|---|---|
| ![Expert](screenshots/antenna-expert.png) | ![L-match](screenshots/l-match.png) |

A low SWR means that the antenna accepts the power, not that it radiates it. Hands, masts and cables nearby change the
reading, so measure the antenna where it will be used.

## Full VNA

![Full VNA](screenshots/full-vna.png)

- **Start** and **Stop** set the sweep. **Range** has centre, span, zoom around the marker and ready-made ranges.
- **Four traces.** Tap a name to select it, again to choose what it shows: SWR, S11 LogMag, Smith, phase, resistance,
  reactance, |Z|, delay, and S21 LogMag, phase and delay. The scale on the left belongs to the selected trace.
- **Four markers.** Each stays at a frequency or follows the lowest SWR. **Center sweep here** moves the sweep to it.
- **More** has the points (51 to 801), averaging (1, 4 or 16 sweeps), **Hold sweep**, compare, L-match, saved sweeps,
  display and calibration.

| | |
|---|---|
| ![Markers](screenshots/markers.png) | ![Trace](screenshots/trace.png) |

More points show more detail and take longer: about 15 ms a point with S21.
*raw* beside an S21 trace means that no through was measured for this range.

## Cable

![Cable](screenshots/cable.png)

Connect one end to **Port 1**. Leave the far end open, or short it.

1. Tap the box at the top and choose the cable type. This sets the **velocity factor**, and the length is only as right
   as that factor. For another cable choose *Custom*, or measure it (below).
2. Choose a **range** longer than the cable: 25, 50 or 150 m. Tap *Metres* for feet.

The chart shows how much comes back, and from how far. The far end makes the tall peak; anything before it is a joint,
damage or a change of cable. Drag the cursor to read any distance. Two faults close together can look like one.

- **Loss table** gives the loss on each band, for this cable and per 100 m. It needs the far end open or shorted, and
  no fault before it.
- **Z0 and VF** measures the impedance: once with the far end open, once shorted. Type the length you measured with a
  tape to get the velocity factor too, then tap **Use this VF**.

| | |
|---|---|
| ![Loss](screenshots/cable-loss.png) | ![Z0](screenshots/cable-z0.png) |

## Filter / Amp

![Filter](screenshots/filter.png)

Connect the input to **Port 1** and the output to **Port 2**. The big number is the smallest loss, or the highest gain,
in the range. Below it are the −3 dB points, the bandwidth, and the ripple and rejection measured against your limits.

- **Range** must reach well past both sides of the filter.
- **Limits** sets a pass or fail test: the pass band, the most loss allowed in it and the least rejection outside it.
- **Through / Set zero** takes the loss of your cables out for this range. Join them, wait for a whole sweep and tap it.
- If S21 isn't calibrated, the level shown is good to about 2 dB.

**Amplifiers.** Always put an attenuator (a pad) between the amplifier's output and Port 2: 20 or 30 dB, rated for the
power. Set **Pad** to the same value, and the gain shown already allows for it. *Receiver overloaded* means that more is
needed. Check that the amplifier stands the analyser's signal at its input.

![Amplifier](screenshots/amplifier.png)

## Component

![Component](screenshots/component.png)

Connect the part to **Port 1** with leads as short as possible. The analyser shows what it is, its value at the test
frequency, its Q, and where it resonates with itself. Tap the box at the top to change the test frequency; well below
the self-resonance the value is right.

- **Fixture**: *On Port 1* suits roughly 1 Ω to 1 kΩ. *Series, 1 to 2*, with the part between the two ports, reads high
  impedances better, such as chokes. It needs the S21 steps of the calibration.
- **Graph** switches between |Z|, the value (L or C) and Q.

A Q above about 100 is hard to measure this way: read it as "high".

## Saved sweeps

**Save** in any tool writes a Touchstone file, `SWEEPnnn.S1P` or `.S2P`, on the analyser's drive. Any VNA program can
open them. **Saved sweeps** on Home shows the latest; tap one to see it again. *Delete all* asks twice.

To copy the files, hold the middle key while switching on: the drive appears on the computer, as it does for an update.
Eject it before you switch off.

## Display and settings

| | |
|---|---|
| ![Daylight](screenshots/daylight.png) | ![Night red](screenshots/night-red.png) |

**Display** on Home has three looks (dark, daylight, night red), the brightness, the touch panel set-up and
**Hardware**, which lists the chips found inside. Have that page ready when you report a problem. Settings are kept when
you switch off.

## With a computer

Connect by USB and the analyser appears as a serial port. It answers the stock firmware's commands, so programs made for
the NanoVNA-F V2 should find it. It reports command set 0.6.0 for that reason; `info` gives MightySweep's own version.

**[MightyVNA](https://github.com/pingpongshow/MightyVNA)** is a free, native macOS app for these analysers, by the same
author. Its own driver is part of MightySweep's tests, and has been run against the real analyser.

While a program is reading, the analyser waits for it. Its own sweep goes on five seconds after the last command.

- A program that asks for corrected readings gets the calibration of the range it sweeps. Without a through, S21 arrives
  raw: about 10 dB high on the F V2, and up to 20 dB near 3 GHz.
- Calibrating from a program replaces the calibration in use on the analyser.
- `help` in a serial terminal lists the commands.

## What the messages mean

| Message | Meaning |
|---|---|
| Not calibrated, No calibration, Outside cal | No calibration covers this whole sweep. Calibrate that range, or choose a narrower one. |
| Resonance is below / above this sweep | The lowest SWR is at the edge. Choose a wider range or the next band. |
| Receiver overloaded | Too much signal at Port 2. Add an attenuator. |
| No signal reaches Port 2 | Nothing joins the ports, or the part blocks the whole range. |
| S21 is not calibrated here | Add the S21 steps in Calibrate, or set the zero on a through cable. |
| No reflection found (Cable) | The far end is terminated, or nothing is connected. |
| Signal still reaches Port 2 | The through cable is still on during the isolation step. |
| High impedance | The part is beyond what Port 1 reads well: use the series fixture. |

## Words used here

| Word | Meaning |
|---|---|
| S11 | What comes back from Port 1, compared with what was sent |
| S21 | What arrives at Port 2, compared with what Port 1 sent |
| SWR | How well the antenna matches 50 Ω: 1 is perfect, below 2 is usually fine |
| Return loss | The same as a level: 20 dB means 1 % of the power comes back |
| Velocity factor | The speed of a signal in the cable, compared with light |
| Smith chart | Resistance and reactance on one round chart; the centre is 50 Ω |
