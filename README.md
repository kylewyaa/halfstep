# Halfstep

A VST3 / Audio Unit plugin that shows the key, tempo and tuning of whatever is playing through it. It never changes the audio.

## Using it

Put it on a track and press play, or drop an audio file onto it.

- **Key** appears after about 4 seconds, with its Camelot code. When two keys score nearly the same, both are shown.
- **Tempo** can come out at half or double the count you have in mind. **÷2** and **×2** fix that.
- **Tuning** is how far the music sits from A = 440 Hz. At +32 cents, tune the sample down 32 cents to match your project.
- **Start over** clears everything. Live audio also restarts by itself after 2 seconds of silence.

## Getting the plugin

1. Create a new repository on GitHub and upload this folder, including the hidden `.github` folder.
2. Open the **Actions** tab and wait for "Build plugin" to finish.
3. Open the finished run and download **Halfstep-Mac** or **Halfstep-Windows**.

Copy the plugin here, then rescan plugins in your DAW:

| | |
|---|---|
| Mac, VST3 | `~/Library/Audio/Plug-Ins/VST3` |
| Mac, Logic and GarageBand | `~/Library/Audio/Plug-Ins/Components` (`Halfstep.component`) |
| Windows | `C:\Program Files\Common Files\VST3` |

The Mac build isn't notarized by Apple, so macOS may block it until you run this once in Terminal:

    xattr -cr ~/Library/Audio/Plug-Ins/VST3/Halfstep.vst3 ~/Library/Audio/Plug-Ins/Components/Halfstep.component

## Building it yourself

Needs CMake 3.22+ and Xcode or Visual Studio. JUCE 9.0.7 downloads automatically.

    cmake -B build
    cmake --build build --config Release

## Code

| File | What it does |
|---|---|
| `Source/Analyser` | The detection. Plain C++, no JUCE. |
| `Source/Listener` | Runs it on a background thread, for live audio and dropped files |
| `Source/PluginProcessor` | Connects to the DAW, saves results with the project |
| `Source/PluginEditor`, `Source/Look.h` | The interface |
| `Tests` | Command-line detector and a simulated DAW session |

## Licences

JUCE is AGPLv3 or commercial. To sell or share Halfstep without publishing its source, you need a JUCE licence: https://juce.com/get-juce. The typeface, Schibsted Grotesk, is under the SIL Open Font License (see `Assets`).
