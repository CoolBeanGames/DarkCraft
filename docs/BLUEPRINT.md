# Architecture blueprint

| Boundary | Paths | Contract |
| --- | --- | --- |
| Material catalog | src/blocks.hpp | Stable byte IDs index shared mass, durability, resistance, tool and held-block bonuses, contact damage, tint, emission and range. Append IDs and preserve their order for save compatibility. |
| Local block state | src/world.hpp, src/world.cpp | Damage and stress overrides are sparse. Untouched blocks use catalog health and zero stress. Removal or material replacement clears the override. No load solver owns stress yet. |
| Inventory | src/inventory.hpp, src/inventory_menu.hpp | Ten hotbar slots, 30 storage slots, six equipment slots and a cursor stack. Shared layout drives both drawing and hit testing. Gestures transfer whole stacks or one item, and incompatible slots preserve the carried stack. |
| World pickups | src/drops.hpp, src/drops.cpp | The game thread owns a bounded field of loose stacks. Mining and discarding spawn them. Nearby drops fall onto voxel terrain, and walking into them transfers as many items as fit. A discarded stack becomes eligible once the player steps away. |
| Terrain | src/terrain.hpp, src/terrain.cpp | Seeded world-space rules for desert, plains, forest, rolling hills, ridges, caves and three tree forms. Generate 8 × 8 columns from Y −64 through 127. Sea level is 0 and Y 128 is the exclusive ceiling. Tree roots outside a column are considered before writing its canopy. |
| Streaming and storage | src/overworld.hpp, src/overworld.cpp | A single worker generates or reads one requested column at a time. The game thread owns at most 64 resident columns and biases the square four columns ahead in the last travel direction. Unloaded terrain blocks collision and mining until available. |
| Rendering | src/render.hpp, src/render.cpp | Context-local display lists, one per outdoor column. Mesh work is capped at two columns per frame. Edits invalidate the changed column, affected faces and nearby lighting dependencies. World-space coordinates are rebased to the camera column for rendering. |
| Game shell and evidence | src/main.cpp, src/bugs.* | Win32 input and 120 Hz player movement. F1 captures game image and metadata with the correct world ID. Default game opens the overworld. The archive is available through `--interior`. |
| Verification | tests/, --benchmark | Headless world, inventory and streaming tests. The graphics benchmark checks mining and placement, wheel wrap, player checkpoints, one-block jumps and consecutive F1 captures. |

## Persistence

The Windows save root is `%LOCALAPPDATA%/DarkCraft/saves/overworld-7241`. A per-world Windows file handle excludes simultaneous game writers. Each column file has a magic header, version, seed and signed coordinates, followed by 12,288 material bytes and sparse records for health and stress. Lights are derived from the material IDs. Generated data is saved by the worker before publication. Dirty columns checkpoint during play and save before eviction and clean shutdown. Each write replaces a file via a temporary sibling. Bad data raises an error and stays on disk. Players, station inventories, loose pickups and custom spawn points checkpoint together on clean shutdown. An abrupt process exit can leave player and chunk checkpoints from different times.

## Lighting

Indoor and outdoor rendering share the same ambient baseline, local-light falloff, camera spotlight, and full blackout after 14 blocks of view depth. There is no outdoor sky fill. Lamp lighting uses occlusion-checked radial vertex shading. Cached voxel light propagation remains open.

## Geological materials and block updates

Terrain layers combine broad hills and ridges with shorter relief, variable surface layers and world-space gravel, dirt and limestone patches. Fresh 8 × 8 columns generate 4–16 coal ore blocks in local veins. Chunk files still take precedence over generation so existing player edits survive. Material IDs were appended. Inventory maps Stone to Cobblestone, grass to Dirt, and coal ore to non-placeable Coal at the pickup boundary.

src/block_sim.cpp owns de-duplicated, budgeted gravity and grass queues. Loaded columns and edits enqueue relevant cells. Sand and gravel fall one voxel per update when the cell below is empty, carrying health and stress. Grass spreads over exposed dirt in a horizontally adjacent column within one block of height. Chunk transitions discard inactive simulation entries, and edits use the normal chunk mesh and save paths.

## Distant illumination and slot painting

Each loaded terrain mesh has an ambient/depth list and an optional sparse list of illuminated faces. The ambient pass blacks out at 14 blocks, while the sparse pass fades from 20 to 42 within resident terrain. Lighting uses a face-to-source obstruction check and terrain depth prevents distant lamps from showing through intervening walls. Torch falloff is 9 blocks, cyan growth is 8, and the flashlight fades out at 16. Light lookup and mesh invalidation derive their chunk radius from the catalog. The resident window and its generation budget are shared with regular terrain.

The mining ray reaches 9 blocks and the placement ray reaches 6. Inventory right-drag visits each slot once per gesture and intersects the pointer path to fill even slots crossed between mouse events. Right-click with no cursor stack still splits a stack in half.

## Experimental lighting variants

src/lighting.cpp samples local voxel neighbors per face vertex for ambient occlusion. Terrain and light lists share the AO-selected triangle split and the flashlight consumes the same vertex weights. A CMake setting, DARKCRAFT_BOUNCES, starts each Windows executable with zero, one, or two diffuse reflection passes. The first pass uses a bounded set of probes reflected off surfaces hit by lamp rays. The second traces a bounded set of reflected probes from the first pass. Receivers apply material tint, attenuation, face orientation and voxel obstruction checks. Reflections bake on mesh rebuild. The renderer retains the same fade distances and uses the same three-column dependency reach for all variants.

The fixed, editable lighting lab starts with the flashlight off. Run DarkCraft.exe --lighting-lab to explore it, or --benchmark-lighting with an output folder to measure fixed-camera frame time and eight mesh rebuilds. The lab does not open the overworld save.

## Runtime graphics and test daylight

src/options.hpp defines the four lighting presets and the three view stops. The game thread pauses simulation on menu entry. Lighting changes invalidate existing meshes through the renderer budget. View stops keep 8 × 8, 12 × 12 or 16 × 16 resident overworld columns. F3 daylight uses at least the medium window, a sky-colored fog and ambient test light. It suppresses the flashlight during daylight. The F3 cycle is session-only. Graphics presets persist separately from world state.

## Stations, combat and survival

src/crafting.cpp owns normalized grid recipes, transactional crafting output and timed fuel budgets. src/stations.cpp maps right-click interaction to 2 × 2 personal crafting or a 3 × 3 table, 40-slot chest halves and three-slot furnaces. Pair lookup is reciprocal and orders the combined visible inventory consistently. Player saves store crafting inputs, station inventory and furnace progress. World block material still determines the placed form. Open door halves admit collision and light rays; furnaces swap to the emitting material only during cooking. Station state and chunk checkpoints are separate files.

src/combat.hpp owns tool speed, tier gates, melee hits and fall damage. Tool compatibility affects timed voxel damage. The player moves on the fixed 120 Hz step and measures descent from the apex. The prototype spawns one nearby night hostile; melee uses a short ray with voxel obstruction. The death screen waits for input before respawning at the last used bed or the starting point. Ladders and stairs use fixed placement orientation in this iteration.

## Survival systems and content catalog

Player save v4 persists tool wear, bed spawn and directional hoppers, and loads v1 through v3. Chest destruction and death scatter stacks. Tab opens inventory; left-click deposits a full carried stack, right-click or drag deposits one, and Shift-click uses the open station or moves between hotbar and storage. Hoppers insert smeltable input above the furnace, load fuel at its fixed rear and pull output below. New veins only generate in newly discovered columns.

The game exports canonical block and item IDs, metadata and 96 × 64 atlases with six 32 × 32 faces to assets/catalog. Future external tooling should read stable IDs and relative PNG paths. The external catalog must be regenerated with each content change.

## Fluids and ecology

src/ecology.cpp owns bounded queues for flow, fire and flora. Water and lava prioritize falling at 100% and spread along supported horizontal faces, losing 30 percentage points per step. Source attribution prevents branches from the same source being counted twice. Supported water flows totaling 140% form a persistent source. Fluid states are saved by material ID and attribution is rebuilt in active columns. Buckets collect sources; dirt, stone and cobblestone can plug either liquid. Oceans remain future work and should use source blocks. Wet sand must dry in a furnace before it can become glass. Water surface height drives swimming, half-speed submerged mining and fall protection.

Coal ignited by lava or fire burns indefinitely and emits light. Fire checks obstructions along its spread rays within nine blocks. Nearby lamps enable sapling growth. Timber removal schedules leaf support checks. Tall grass uses an upright billboard.

## Sound and animals

src/game_audio.* plays game-owned WAV assets through XAudio2. The drone and nearby active furnaces loop. Material hits, movement, damage, swings, breaking tools, pickups, mobs and chests use one-shots. src/livestock.* owns nearby prototype sheep and cows. The charged bow resolves a line-of-sight hit and displays a short arrow trail. Melee and arrows apply knockback and damage flashes.

## Title screen and world sessions

src/title.* owns the Windows title and world picker. The original overworld-7241 folder appears as Overworld. New worlds reserve independent save directories and atomically publish a UTF-8 name and unsigned 32-bit seed in world.txt. A word seed hashes its UTF-8 bytes and the original text is kept for display. The game uses that seed for terrain, spawn, biome labels and bug reports. Sibling lock files exclude simultaneous sessions and deletion. Confirmed deletion moves the save to the adjacent deleted-worlds folder. Quit to title and Quit to Windows both flush the active world and player before releasing the session.

Mining in src/main.cpp tracks partial progress on the active player and target only. The damage rate is 75% of the previous rate. Release, aim change, tool change and menus cancel the stroke. The persistent block-state API still stores independent damage and stress.


## Material simulation and spawn

Sand, wet sand, gravel and fluids advance on the shared 150 ms block tick. A grain stages one downward or downward-diagonal move when the target cell is empty. Loose pickups try horizontal displacement, then upward displacement, when a block occupies their cell. Liquids expose only the part of a face above the neighboring surface, and full-strength or stacked liquid fills the whole cell. The walking, swimming and mob motion integrators are separate from block updates. Ordinary fire expires after about 16 seconds of active ticks; burning coal stays lit. Enemy mobs and livestock take lava and fire damage as well as fall damage.

Fresh chunks use seed-dependent springs away from the spawn area. Candidate starts are checked for short walkable approaches in multiple directions. Previously saved chunks still take precedence. A new bed reserves two supported, unobstructed cells and combines oriented foot and head halves with half-block collision.

## Six-face assets

Keep every texture file at 96 × 64 pixels with six 32 × 32 panels. From top left across the first row, use front (−Z), top (+Y), back (+Z). The second row is bottom (−Y), left (−X), right (+X). Furnaces use a mouth on the front and smaller ports above and at the rear. The catalog uses schema 2 and exposes the original atlas paths. The current monster, sheep and cow read their placeholder atlas from assets/entities. Each placeholder model applies that atlas to the geometry; a future entity model can use a layer of part-specific UV mapping when final art is supplied.

Mining uses transient crack stages at 25%, 50% and 75%. Tool slots show remaining uses. Shift-click commits the entire transfer only if all of it fits. F1 saves the scene first, then opens a game-owned note dialog whose optional text is encoded in the local JSON report.


## Creative mode

F4 switches the current session between creative and survival. Double-tapping Space toggles flight only in creative. The creative catalog uses the existing inventory hit-testing and drag gestures, pages through the canonical item definitions, and omits transient states such as burning fire and flowing liquid levels. Stations retain their normal interaction screen. Creative hotbar sources make a reusable cursor template; each station deposit transfers up to one 64-count stack or one unstackable item and retains the template. Leaving creative materializes the hotbar as finite stacks and restores tool durability. The backpack keeps its existing contents. Checkpoints persist ordinary stacks and reopen in survival. F5 now toggles diagnostics.

## F1 queue gameplay and capture changes

Runtime stack capacity is 64 for stackable items. Save v5 persists recovered quantities from legacy oversized stacks until the player's inventory can accept them. Shift-click commits up to one stack of whole recipe batches. Creative search matches item names case-insensitively. Ctrl-right-click routes directly to placement before station interaction. Creative mining breaks on release; tall grass breaks on its first survival hit.

Hoppers retain their clicked output face and permit adjacent terrain faces to render. Ladders model separate rails and rungs. Water immediately removes adjacent ordinary fire. Regenerating sources require support, and placement into existing water does not add a layer above it. Fire now spreads over two blocks at a slower rate. New plains and forest columns favor gentler terrain and rarer mountain ridges.

Physical arrows integrate gravity at the player update rate, use swept collision and lodge temporarily in solid blocks. A hit removes some block health. Brine, skeletons and griefers share hostile motion; skeletons fire arrows, griefers require exposure before exploding, and brine and skeletons take damage only with open sky in daylight. Chickens join the passive animals and lay eggs. Creature visuals are provisional.

The F1 editor preserves the original screenshot. It scales a preview and stores normalized pen points and text positions. When there are annotations, the report also links the full-resolution annotated PNG.

## Farming, blast handling and visual follow-up

Hoe tools till soil through right-click interaction. Seeds plant a staged crop on soil or farmland. Wet farmland uses the 150 ms block tick and rolls a 10% chance while next to water. Bone meal has a 50% chance to grow wheat or a sapling immediately. TNT uses the same bounded voxel blast as the griefer and a torch starts its fuse.

Griefers hold still while charging and cancel their fuse and hiss when the player leaves range or gets fully behind cover. Their blast tends to drop affected blocks and leaves station contents recoverable. Killing a griefer disables its loot. Mob gait follows traveled distance, and the chicken mesh receives a local-light and flashlight probe.

A leaf depth prepass selects only the nearest exterior foliage surface, followed by one translucent blend. Adjacent door faces and hopper outlet mesh shapes use the canonical orientation data without culling nearby solid surfaces. Placement rays skip decorative plants. Solid blocks can displace water and beds test alternate supported directions.


## Oceans, realms and portal frames

Fresh Overworld columns include ocean basins and separated seeded islands. The ocean is filled with source voxels through Y 0 and has a grass-free floor. Tundra and ice mountains use snow and ice, and caves use 75% of the previous noise acceptance threshold. Existing saved columns keep their shape. The ocean fish are lightweight visual actors derived from deep source-water columns near the camera.

A Sorrow save uses the same seed and an independent chunk store under the selected world's sorrow directory. Lava oceans fill to Y 0. Sorrow stone encloses the cavern, with a continuous bed at Y -64 and roof through Y 127. Dimension switches flush the outgoing world, preserve shared player inventory and health, reload realm-local stations and drops, and reset mesh and actor state. The active realm and portal registry persist at the world root.

src/portals.hpp resolves rectangular obsidian frames on any of the three coordinate planes in loaded terrain. The hollow opening is at least 2 × 3, in either orientation. Width, height and plane are persisted in the portal registry. Legacy records default to an upright 4 × 5 outer frame. Sister portals use the 1:8 Overworld-to-Sorrow horizontal scale, and the reciprocal link preserves the original entrance. Falling through a flat portal triggers transit without the upright dwell. F6 performs debug travel without building a portal. Alt+Enter toggles borderless fullscreen.

Lighter ignition needs solid support for ordinary fire. Larger portal frames can consume fire already inside when they activate. Direct lava contact melts snow to 10% water and ice to 75% water, and turns sand into glass. Fluid claims use 5% units internally, while existing saved voxel IDs continue to represent their original levels. Hostile movement checks for lava ahead, searches up to four cells from the actor for a dry detour, and stops when no route can make progress. Livestock check ahead before taking a step. Moving lava still casts direct light and no longer competes for the bounded reflection budget. Reflection candidates are ordered by coordinates.

Door variants append stable material IDs for the second axis. Placement uses nearby jambs first and facing as the fallback. Upper and lower parts preserve their axis when toggled, and both orientations yield the same door item. Older doors keep their stored orientation and can be broken and placed again.

F1 Append to previous stores a second self-contained capture under the latest report with a description at attachments/<capture-id>/. The attachment retains its frame metadata and both screenshot versions when annotated, with an appended_to reference. Successive attachments resolve to the same original note until a newer described report is saved.

Left drag on an already held stack commits equal shares to compatible slots on release. Remainders stay on the cursor. Creative search has a Clear button. F1 reports prefer the annotated image as their primary screenshot and retain an explicit original_screenshot reference.

## Granular cave stability

Chunk activation resumes straight gravity. Ordinary edits can also wake diagonal slides when both the side cell and landing cell are empty. Settling grains wake vertical dependents and continue their own fall without starting diagonal slides in neighboring deposits. A supported vertical stack reserves destinations from the bottom up and moves at most one voxel per 150 ms tick within the existing move budget.

## Windows controller input

src/gamepad.hpp and src/gamepad.cpp poll the first available Windows XInput slot and normalize sticks with radial deadzones. Trigger hysteresis preserves stable press and release edges. Gamepad buttons already held on reconnect or focus return must be released before firing a new action. Gameplay combines pad axes with the existing movement path and routes trigger actions through the regular interaction and mining logic. Inventory and pause use the shared menu actions and layouts. The title polls separately to move Win32 focus. Text entry remains keyboard-based.

The tagged Sorrow laptop playtest and separate controller preview use independent build directories. Synthetic input is covered by the Windows benchmark fixture. Physical controller verification is pending.

## Controller recipes, daylight, and animal pens

The Win32 session tracks the last effective input device. Controller button legends vary by gameplay, pause, inventory, recipe book, title, and respawn. D-pad navigation selects slots from the current inventory layout. The right bumper opens the starter recipe book in crafting menus. Recipe autofill stages inventory first and commits only after it can supply every ingredient. The existing StationInventory path handles crafting and transfer.

The Overworld F3 cycle has 600 seconds of day and 300 seconds of night. Sleeping during a cycle night sets the clock to dawn. Bed healing still uses its own timer. Perpetual darkness remains the F3-off state.

Livestock has a bounded active roster with passive spawns and managed animals. Wheat primes matching adult pairs, advances juvenile growth, and leaves a post-breeding cooldown. Managed animals persist in player checkpoint v6 per realm. Shears and milk buckets use appended item IDs. Sheep regrow wool after 60 seconds, and juvenile growth takes 300 seconds before feeding bonuses.

Fences and closed gates occupy one build voxel with 1.55-block collision shared by players and mobs. Open gates leave a passable cell. Fences and gates do not hide adjacent terrain faces. The portal renderer emits only the two faces aligned with the portal plane and skips each cell's side walls.

## Night ambience and F9 glitch pass

The Overworld toggles the existing drone voice when actual darkness changes. Default perpetual night and the nighttime portion of the F3 cycle use the same loop. Daylight, death and other realms release the voice, and the pause menu pauses the audio engine. GameAudio initializes and balances COM on the owning thread before creating XAudio2 voices.

F9 toggles a session-local effect. src/glitch.cpp owns the framebuffer copy, rolling scanlines, horizontal tears, per-channel offsets, and color interference. The pass runs after rendering the game and HUD, before evidence capture or presentation. It reuses its OpenGL texture and skips the copy and draw work while disabled.

F9 hard bursts now move wider bands, copy displaced tiles from elsewhere in the same frame, and add larger channel offsets and dropouts. The external mob editor handoff is in docs/MOB_CREATOR_AGENT_PROMPT.md. It defines authoring and runtime export conventions for textured parts, sockets, grounded gaits and catalog IDs without changing the current mob renderer.

The F9 toggle also controls a separate XAudio2 loop using assets/audio/glitch-static.wav. The loop mixes quiet noise and short bursts and is released when F9 turns the effect off. It is independent of the night drone. The standalone static block editor handoff is in docs/BLOCK_BUILDER_AGENT_PROMPT.md and uses the existing prefab builder as a starting point.

## Android platform boundaries

src/player.hpp, src/player_checkpoint.cpp and src/world_actions.* own reusable player state, save format, and block action rules. Windows passes render, audio, station and sleep hooks into those actions. Android uses the same rules from the NativeActivity host. Its Java world picker owns app-private world metadata and passes the selected world ID and seed by intent. docs/ANDROID_PORT.md tracks remaining integration and device verification.

src/realm_links.* owns the persisted mapping between paired portals, and src/world_geometry.hpp supplies block geometry to both renderers. Android's DarkCraftActivity owns the startup overlay, bitmap atlas assembly and SoundPool lifecycle. The native host owns EGL and signals the activity after presenting populated terrain.
