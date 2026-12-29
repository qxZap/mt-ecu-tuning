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
- **With [Exhaust Tuning](https://github.com/qxZap/mt-exhaust-tuning)** installed, the exhaust you fitted shapes the flames. Hold H in the panel to rev the engine.

Rows follow the engine fitted: electric cars get no section, and turbo, diesel and backfire rows only show where they apply.

The engine rows take effect in single player or as host only. Pops, flames and sounds work anywhere.

## Install

Needs [Plugin Loader](https://github.com/qxZap/mt-plugin-loader) (`version.dll`) in
`MotorTown\Binaries\Win64\`. Put `mt_plugin_ECUTuning.dll` in `MotorTown\Binaries\Win64\plugins\`.

The released download also has the pak `qxZap_ECUTuning_P`: the 3D flame models, the turbo flutter, the supercharger whine and the
in-game panel's widgets. Supercharger intakes come with MoreTuning. If a sound is not there, that effect stays silent.

Works on Motor Town 0.7.21.

## Build

`build.bat` (MSVC 2022, x64) writes `out\mt_plugin_ECUTuning.dll`.
