# DarkCraft Mob Creator agent handoff

Build a standalone editor for composing original DarkCraft mobs out of textured cuboids. Deliver the editor, a documented export format, sample mob packs, and a validator. The game must be able to reconstruct and animate the export without the editor or its UI.

## Workspace and ownership

Use DarkCraft revision `d016c86` as your starting reference. Create an isolated worktree and branch `codex/mob-creator`. Own `tools/mob-creator/`, `docs/MOB_CREATOR_FORMAT.md`, and original fixtures under the tool. Read `AGENTS.md`, the voxel-game-dev skill, and `docs/BLUEPRINT.md`. Use `src/render.cpp`, `src/combat.hpp`, `src/livestock.*`, `src/mob_motion.hpp`, `src/inventory.hpp`, and `assets/catalog/` as read-only references. Keep the editor and format work independent from the runtime and follow the repository's commit and push workflow. Coordinate any later runtime importer in a separate patch after I review the format and sample exports.

## Editor workflow

- Add a body, head, arm, leg, wing, tail, or decorative part. Each has a stable ID, role and parent. The first body is the root. Newly added limbs parent to it automatically. Allow reparenting to build chains such as upper arm, forearm and hand while preventing cycles.
- Place, translate, rotate and scale each cuboid. Let me edit the joint pivot separately from the geometry center. Preview parent transforms, the floor grid, collision bounds, and sockets.
- Offer optional left/right symmetry across the body midline. Mirrored parts have distinct IDs and linked transforms. Mirror the parent-local geometry and orientation; make mirroring UVs a separate option so asymmetric details and lettering stay intentional.
- Apply a PNG texture to individual cuboid faces in the preview. Allow selecting a 32 × 32 atlas panel or an explicit pixel rectangle, rotating UVs in 90° steps, and flipping either axis. Different faces may use different texture IDs. Use nearest-neighbor sampling. Keep every exported texture file at 96 × 64. The ordinary six-panel layout is front, top, back on the first row and bottom, left, right on the second. A dedicated face may point anywhere valid in a same-size PNG.
- Add named weapon sockets to any limb. A socket has a local position and orientation and inherits the limb's animation. Preview an optional equipped item from the catalog. A socket can exist without a default item, and more than one socket is allowed.
- Show a drops editor driven by the existing DarkCraft item catalog. Browse by name and preview the icon, then export the numeric item ID. Support min/max quantity and probability per drop. Preview equipped weapons using the same catalog picker.
- Provide a flying toggle. If disabled, mobs with legs are grounded and mobs with zero legs hover. Flying can be used with or without legs. Preview idle, walk, hover, fly, and attack, including a weapon swing attached to the selected socket.

## Shared data conventions

Use exported model coordinates in block units, with +Y up, +X to the right, and model front −Z. Face normals are front −Z, top +Y, back +Z, bottom −Y, left −X, right +X. This follows the catalog face convention. Existing placeholder mobs have their own runtime-facing conventions, so record this basis explicitly and leave world-yaw adaptation to the game importer.

Use a single root transform at the ground origin. Store translation and normalized quaternion `[x,y,z,w]` relative to the parent with transform order `T × R × S`. Use positive cuboid dimensions and scale. Define each part's local origin as its joint pivot and store any geometry-center offset separately. For a non-root part, its translation locates that pivot in parent space. Document the local axes and rotation sign in the format so a runtime preview can be checked against the editor.

Each grounded leg chain defines an explicit foot contact marker on the lowest link. For a one-piece leg, default to the bottom-center of its cuboid. After scaling and rotating, solve the rest-pose feet to the same Y=0 plane. Keep custom leg lengths by fitting per-leg attachment/pivot heights and deriving the body height from leg geometry. Surface any pose that cannot satisfy the constraint instead of silently changing body dimensions. Foot markers, not the body box, establish ground height. The editor should preview animated planted feet; export limb and phase data so the game can reproduce the gait and constrain ground contact at runtime.

## Export contract to document and validate

Define a versioned, human-readable manifest and write example JSON plus a schema or equivalent strict validator. Include at least:

- `schema`, stable mob `id`, display name, and explicit coordinate basis and units.
- A texture table with unique IDs and package-relative PNG paths. Each part's face map records a texture ID, pixel rectangle `[x,y,width,height]` from top-left, rotation and flip flags. Document UV winding.
- Part IDs, their roles, parents, joint transforms, box dimensions, box-center offsets, and optional symmetry partner IDs. Include optional arm/leg chains, left/right labels, and fore/hind labels for quadrupeds.
- Foot markers, grounded/hover/flying movement type, visual bounds, a centered collision radius or box, collision height, and optional eye or aim marker. Keep collision independent from visual protrusions and expose it for editing.
- Gait assignments, per-leg phase offsets, stride/swing amplitudes and axes. A biped alternates 180 degrees; a quadruped can use diagonal pairs for a trot. Use role and explicit phase data rather than interpreting part names. Export attack animation data indicating which joint swings, its local rotation axis, timing and rotation range, plus the socket driven by that limb. For hovering and flying, record hover height, bobbing, and optional wing joints/flap settings.
- Weapon sockets with IDs, parent part IDs, local transforms, optional default item IDs and an explicit primary attack socket. The socket transform must follow its parent through walking and attack animation.
- Drops with stable catalog `item_id`, inclusive `min_quantity` and `max_quantity`, and independent `chance` in [0,1]. Define whether dying mobs drop the equipped weapon separately, with a default that does not duplicate a configured drop. Allow an empty table.
- Optional runtime tuning fields such as health, movement speed, attack reach/damage, temperament and spawn tags. Document defaults. Avoid hardcoding one AI archetype in the pack.

Read `assets/catalog/catalog.json` (schema 2). Use its **items** array for loot and equipment, with entries including `id`, `name`, `texture`, `material_id`, `tool`, `tier`, and `durability`. Block and item records are separate. Resolve catalog texture paths relative to the catalog directory. Never assign new IDs, use display names as foreign keys, or edit the authoritative catalog. Validate nonempty item IDs against the catalog and report unresolved IDs clearly.

Reject duplicate IDs, missing references, cycles, non-finite transforms, invalid scales/UV rectangles, out-of-range loot values, and texture paths outside the exported pack. Importing your own export must round-trip geometry, links, face assignments, sockets, and loot. Preserve unknown future fields or explicitly reject newer schemas with a clear message.

## Acceptance and handoff

Provide sample packs for a two-leg mob with a weapon swing, a four-leg mob with a different foot length on one pair, a legless hovering mob, and a flying mob. Exercise asymmetric UVs, mirrored parts, each gait, ground contact at rest and during planted walk phases, socket inheritance, valid/invalid catalog IDs, and export/import round-trips. Document how to run the tool and validator and provide exact import steps, schema/version, sample pack paths, commit IDs, and test results. Leave runtime loading, AI, and item balance to the integration pass.
