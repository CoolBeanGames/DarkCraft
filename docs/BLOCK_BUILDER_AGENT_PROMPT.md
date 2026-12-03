# DarkCraft Block Builder agent handoff

Build a standalone editor for static DarkCraft blocks. It should feel like the Mob Creator's cuboid authoring workflow, with per-face texturing and transforms, plus named faces that DarkCraft can use later for connections, inputs and outputs. Deliver the editor, export specification, validator and example packs. Runtime integration is a separate patch.

## Workspace

Read AGENTS.md, the voxel-game-dev skill, docs/BLUEPRINT.md and docs/MOB_CREATOR_AGENT_PROMPT.md from the main DarkCraft workspace. A separate prefab builder already exists at revision `7095c5b` on `codex/prefab-builder`. Inspect `tools/prefab-builder/README.md`, `handoff.md`, `geometry.json` and its editor code. Reuse applicable cuboid, mesh, catalog and viewport code. Create a separate worktree on `codex/block-builder` from that revision, leave the existing prefab worktree alone, and own changes under `tools/block-builder/` and `docs/BLOCK_BUILDER_FORMAT.md`. Read the current schema 2 catalog from the main workspace as a read-only reference. Commit and push logical increments on your branch. Keep runtime C++, save files, the Mob Creator and the authoritative item catalog outside the editor patch.

## Editor requirements

- When creating a project, ask for a bounding box width, height and depth in block units. Default to **1 × 1 × 1**. Display the limits and floor in the viewport. The model can occupy any smaller volume inside that box.
- Add named static cuboids. Support editing dimensions, translating, rotating, scaling, duplicating and optionally mirroring parts. Provide front, top, and perspective views and clear selection. Use transformed vertices for fitting. Constrain edits or reject any edit that would put even a rotated corner outside the bounds. When resizing the envelope, reject sizes that would clip the existing model.
- After a geometry edit, automatically align the **lowest transformed vertex of the entire model** to Y=0. Preserve spacing between parts and designed overhangs. If the grounded arrangement cannot fit the height or horizontal envelope, keep the previous valid state and explain the issue.
- Select an individual face by clicking it or choosing its name. Assign an imported PNG, then select a standard atlas tile or an arbitrary valid pixel rectangle. Per-face controls include UV rotation in 90-degree steps and independent U/V flips. Use nearest-neighbor preview. Each exported texture is 96 × 64. The standard 32 × 32 layout is front, top, back on row one and bottom, left, right on row two.
- Give each visible face a stable ID and allow multiple editable tags and an optional port/connection name. Tags may be reused across faces. They are data, so preserve custom tags exactly. Use examples such as `connect:pipe`, `port:output`, `port:fuel`, and `port:input`. Support both tagging a decorative part face and identifying whether that face is an outward port intended for neighboring blocks. Show tag placement in the preview.
- Save and reopen editable projects. Export the entire block with its textures in one action as a portable folder or ZIP. Include every referenced PNG and a machine-readable manifest plus a preview image if available.

## Export contract

Document and validate a versioned static block manifest. Use block units, +Y up, +X right, front −Z. Anchor at bottom center. The envelope extends from X=−width/2 to +width/2, Y=0 to height, and Z=−depth/2 to +depth/2. Align normal axes with the catalog convention. Export dimensions and authored bounds separately from any optional collision boxes or block placement footprint. A decorative model or narrow connector never changes the requested placement size by itself.

Include:

- Stable project/block key, display name, schema version, authored size, anchor and visual bounds. Use a separate string key for a new custom block. Any optional existing block/item reference uses the existing numeric catalog ID. Do not reserve numeric IDs for new blocks.
- Unique part IDs, positive dimensions, geometry-center offset, and local translation, orientation and scale. For consistency with the mob handoff, use normalized quaternions `[x,y,z,w]` and `T × R × S`; static parts can be root-relative. Define all transforms precisely.
- A texture table mapping IDs to package-relative PNG paths. Every face contains its ID, canonical local side, texture ID, pixel rectangle `[x,y,width,height]` from the image's top left, rotation and flip flags. Document vertex and UV winding so the game can reproduce the preview without the editor. Both baked preview and editable UV data may be exported; the manifest is authoritative.
- Face tags separate from the material/texture fields. For an outward port, include a stable port ID, owning part/face, tag list, block-local center and unit outward normal, and an optional block side for axis-aligned attachments. Include enough information for the importer to rotate port positions and normals with block placement. Preserve tags on angled faces even if grid connection is unavailable. Leave what each tag does to the runtime.
- Validation for duplicate IDs, invalid transforms, out-of-bounds geometry, non-grounded exported geometry, invalid or missing UVs/textures, invalid catalog references, and paths outside the package. Keep existing `assets/catalog/catalog.json` and its texture references read-only. The source catalog distinguishes `blocks` and `items`; resolve texture paths relative to the catalog file's directory.

## Acceptance and handoff

Deliver sample exports for a full cube with six distinct face textures, a smaller grounded multipart block with a rotated piece, and a machine block with an input on top, fuel on the back and output below. Verify ground snapping after translate/scale/rotate, bounds checks using all transformed corners, custom face-tag round trips, asymmetric UV orientation, and reimport on a clean workspace with just the exported package. Include launch instructions, format/validator docs, exact sample paths, test results and commit IDs. Leave gameplay, collision integration, connection logic, and block behavior to the DarkCraft importer.
