# Decisions

- Start with C++20, CMake, MSVC, Win32 input and Windows OpenGL. No third-party downloads are needed for the first build. Evaluate a modern GPU buffer path before scaling the world.
- Keep the first environment finite and deterministic. Establish a measured render baseline before adding streaming or physics.
- Use the supplied images for atmosphere and materials. Create original geometry and pixel textures.
- Dec 2 playtest feedback set full-block clearance as the jump criterion, moved the full-black fog threshold to 14 units of view depth, and added a default-on flashlight prototype. Future inventory will control flashlight availability.

- Use an indexed block catalog for shared material metadata and sparse overrides for block health and stress. Keep ten direct-select hotbar slots. The prototype admits no mining drop when a new stack cannot fit. Structured loads will drive stress when that solver lands.
