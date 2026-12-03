# Android port

The Windows baseline is `d8f1147` on `codex/first-playable`. Development is on `codex/android-parity`. Keep all previous builds. The Android APK currently admits preview worlds and exercises the native gameplay core. Full feature parity is still an acceptance gate.

## Build

Install CMake 3.24 or later, a JDK, Android SDK Platform 35, Build Tools 35.0.0, NDK 27.2.12479018 and the SDK CMake 3.22.1 package (used for its Ninja executable). From the repository root:

```powershell
./android/build-preview.ps1 -SdkRoot 'C:/Android/sdk' -JavaHome 'C:/path/to/jdk'
```

The script compiles ARM64 and x86-64, packages the game assets and world picker, and signs and verifies the APK. Pass the previous preview's signing key with `-SigningKey` to build into a new output directory and retain compatibility with installed previews. The preview targets Android 8.0 or later.

Build Windows separately with CMake and Visual Studio, using a new output directory. Do not overwrite or delete the existing playtest.

## Current implementation and acceptance

| System | Android preview | Parity gate |
| --- | --- | --- |
| World picker | Android launcher opens New World and an existing-world list. Name and numeric/word seed or random seed launch gameplay in the same Android task. Back returns to the list. Delete moves the folder to a recoverable directory. | Validate create, reopen, return and delete on Android and test controller focus. Windows uses a separate launcher implementation. |
| World and saves | Android uses the same terrain streaming, voxel ticks, movement, collision and checkpoint codec as Windows. Save data lives under app-private storage. | Validate background and resume, cross-platform save compatibility, and long-distance streaming on device. Picker metadata remains Android-specific. |
| Controls and interactions | Touch and controller move/look/jump, hotbar selection, mining and block use share the Windows block interaction code. Inventory and station menus use the shared slot, crafting and transfers logic. | Exercise menus, recipes, station and controller input on-device. Finish the remaining Windows session actions. |
| Rendering | EGL renders textured terrain and item icons, shared block shapes, fog, and basic actor and drop geometry. A Java overlay reports world loading, waits for the first actual game frame, and displays covered startup errors. | Reproduce the reported black screen on device. Compare flashlight, lighting modes, entity models, liquids, effects and HUD with Windows. |
| Audio and tools | Android SoundPool plays gameplay sounds and schedules the Overworld night drone. | Test audio and lifecycle on device. Port glitch audio, capture and F1 reporting. |
| Session orchestration | The native host ticks combat, livestock, furnaces, hoppers and realm travel. Both hosts use the same portal-link registry. | Complete ranged combat, player death and respawn, creative mode, pause and settings, and touch access to debug actions. |

Shared source lives in `src/player.hpp`, `src/player_checkpoint.cpp` and `src/world_actions.*`. The Android native surface is `src/android_main.cpp`. The title picker is `android/src/com/coolbeangames/darkcraft/WorldPickerActivity.java`. A world selected in the picker is passed to the native activity by intent; the world directory ID is validated before reaching the save path.

The first preview showed a black screen on the designer's device. The replacement surfaces startup progress and failures, but still needs a launch on Android to verify the report. On the Windows development machine, ADB listed no ready device. The emulator reported that its hypervisor driver was missing, and its software-mode process exited with Windows access violation status `0xC0000005` before boot.
