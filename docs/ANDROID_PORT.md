# Android port

The Windows baseline is `d8f1147` on `codex/first-playable`. Development is on `codex/android-parity`. Keep all previous builds. The Android APK currently admits preview worlds and exercises the native gameplay core. Full feature parity is still an acceptance gate.

## Build

Install CMake 3.24 or later, a JDK, Android SDK Platform 35, Build Tools 35.0.0, NDK 27.2.12479018 and the SDK CMake 3.22.1 package (used for its Ninja executable). From the repository root:

```powershell
./android/build-preview.ps1 -SdkRoot 'C:/Android/sdk' -JavaHome 'C:/path/to/jdk'
```

The script compiles ARM64 and x86-64, packages the game assets and world picker, and signs and verifies the APK. Its test signing key lives in the selected output directory. Use the same output directory to keep installing updates with that key. The preview is for Android 8.0 or later.

Build Windows separately with CMake and Visual Studio, using a new output directory. Do not overwrite or delete the existing playtest.

## Current implementation and acceptance

| System | Android preview | Parity gate |
| --- | --- | --- |
| World picker | Android launcher opens New World and an existing-world list. Name and numeric/word seed or random seed launch gameplay in the same Android task. Back returns to the list. Delete moves the folder to a recoverable directory. | Validate create, reopen, return and delete on Android and test controller focus. Windows uses a separate launcher implementation. |
| World and saves | Android uses the same terrain streaming, voxel ticks, movement, collision and checkpoint codec as Windows. Save data lives under app-private storage. | Validate background and resume, cross-platform save compatibility, and long-distance streaming on device. Picker metadata remains Android-specific. |
| Controls and interactions | Touch and controller move/look/jump, hotbar selection, mining and block use share the Windows block interaction code. | Unify combat, active pickups rendering, doors/stations UI, controller menus, recipes, quick transfer, and world interactions exposed only in the Windows session. |
| Rendering | Android uses an EGL/OpenGL ES colored terrain mesh and HUD preview. | Finish and compare texture, shape, lighting, flashlight, entities, portals, water, effects and HUD on-device. |
| Audio and tools | The assets are packaged. | Wire Android audio output and lifecycle, including the night drone and glitch loop. Add Android adaptations for game capture and F1 reporting. |
| Session orchestration | Android opens the Overworld. | Share realm transitions, survival and combat orchestration, day test, creative, death, persistence and debug actions. |

Shared source lives in `src/player.hpp`, `src/player_checkpoint.cpp` and `src/world_actions.*`. The Android native surface is `src/android_main.cpp`. The title picker is `android/src/com/coolbeangames/darkcraft/WorldPickerActivity.java`. A world selected in the picker is passed to the native activity by intent; the world directory ID is validated before reaching the save path.
