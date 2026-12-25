# ScamTrainer External

External trainer for *Scam With Your Friends*, written in C++17 with Dear ImGui and DirectX 11. It reads and writes the game's memory from a separate window: no injection and no changes to the game files.

## Features

| Key | Action |
|---|---|
| F5 | Add team money (counts towards the quota) |
| F7 | Add personal money |
| F9 | Freeze the day timer |
| F10 | God mode |
| F11 | Speed (x1 to x6) |

High jump, low gravity and +60 seconds are available in the window.

## Limits

- Works only when **you are the host**. The host controls money and health in this game.
- Disabled in public lobbies and in competitive mode. Use it alone or with friends who agree to it.
- Toggles are restored when you turn them off or close the trainer. **Added money stays**, so back up your save first.

## Build

1. Install Visual Studio with the **Desktop development with C++** workload.
2. Open `ScamTrainer.vcxproj`.
3. Build **Release | x64**. The result is `build\ScamTrainer.exe`.

## Usage

1. Start the game and host a private or friends-only lobby.
2. Run `ScamTrainer.exe` and wait until it shows **Ready**.

If it shows "Access denied", run it as administrator.

## Compatibility

Made for the Unity 6000.3.26f1 (Mono) build of the game. Classes and fields are found by name, so ordinary updates should not break it. If the game's Mono runtime changes, the trainer reports it and does nothing.

## Code

| File | Purpose |
|---|---|
| `src/process.h` | Process memory access |
| `src/mono.h` | Finds Mono classes and fields by name |
| `src/game.h` | Trainer features |
| `src/main.cpp` | Window and interface |

## License

MIT, see [LICENSE](LICENSE). Dear ImGui is included under its own MIT license, see [imgui/LICENSE.txt](imgui/LICENSE.txt).

This is an unofficial project. It is not affiliated with the developers of the game.

Developed by morlock
