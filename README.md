<p align="center">
  <img src=".github/hero.png" alt="ECU Tuning" width="100%">
</p>

# ECU Tuning

Plugin that adds an ECU Tuning section to the garage's Tuning screen, set per vehicle.

- **Ignition timing, fuel map, boost pressure:** power, against heat and fuel use, and they shape how the exhaust behaves. 0.50 is stock.
- **Cooling boost:** 0 is stock, 1.0 cools 50% faster.
- **Dyno sheet:** the power and torque curve follows your tune.
- **Anti-lag** on turbo cars: above the RPM you set, after a lift, the turbo stays spun up for a moment. Touching the brake cancels it.
- **Pops and bangs** with their own kinds, chance and timing, after a lift. A rich or retarded map fires more often and for longer.
- **Exhaust flames** from the real exhaust sockets, with colour shift and light on the surroundings.
- **Turbo flutter** on lift from above half revs, on engines that rev to 4000 or more. Bigger turbos are louder.
- **DPF delete** on diesels: an on/off switch, heavier and longer smoke.
- **Supercharger whine** for supercharger intakes.
- **Hold H** in the panel to rev the engine and hear it.

## Exhaust

The Exhaust tab builds the exhaust part by part, per vehicle. The parts and their sizes shape its sound and the flames, not the power.

- **Headers:** equal or unequal length. The catalytic converter comes off here too.
- **Resonator:** none, short or long.
- **Pipe:** single or twin, H-pipe or X-pipe crossover, diameter and length.
- **Drone pipe:** a closed side pipe that takes out one engine speed's drone.
- **Muffler:** none, glasspack or chambered, its size and packing, and a valve that opens at low or high revs.
- **Tips:** diameter, and twin tips for the flames.
- **Presets:** street and race setups to start from, and a drawing with the sound curve that follows every change.

It reads the engine that is fitted: cylinders, size, turbo and supercharger. The setup is stored on the car, so other players who have
the plugin hear it too.

This was a plugin of its own, Exhaust Tuning. If you have that one, delete `mt_plugin_ExhaustTuning.dll` and `qxZap_ExhaustTuning_P.pak`:
the Exhaust tab here stays off while it is installed. Exhausts you already built are kept.

## Notes

Rows follow the engine fitted: electric cars get no section, and turbo, diesel and backfire rows only show where they apply.

The engine rows take effect in single player or as host only. Pops, flames and sounds work anywhere.

## Install

Needs [Plugin Loader](https://github.com/qxZap/mt-plugin-loader) (`version.dll`) in
`MotorTown\Binaries\Win64\`. Put `mt_plugin_ECUTuning.dll` in `MotorTown\Binaries\Win64\plugins\`.

The released download also has the pak `qxZap_ECUTuning_P`: the 3D flame models, the turbo flutter, the supercharger whine and the
in-game panel's widgets. The exhaust parts are only in that panel: without the pak, exhausts already on cars still sound. Supercharger intakes come with MoreTuning. If a sound is not there, that effect stays silent.

Settings: `ecu_tuning.ini` in the same folder, and `exhaust_tuning.ini` for the exhausts.

Made for Motor Town 0.7.21.

## Build

`build.bat` (MSVC 2022, x64) writes `out\mt_plugin_ECUTuning.dll`.
