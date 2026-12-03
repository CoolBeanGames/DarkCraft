# DarkCraft Mob Creator pack format

`darkcraft.mob/1` is the first version. A pack is one directory containing a UTF-8 `mob.json` and its referenced PNG atlases. The manifest and textures are sufficient to reconstruct the model and preview animation in a separate runtime. The editor reads the authoritative schema 2 item catalog during authoring and validation.

## Run and import

From the repository root with Node.js 22 or newer:

```powershell
node tools/mob-creator/serve.mjs
```

Open **http://127.0.0.1:8765/** in Microsoft Edge or Chrome. The server listens on loopback. It serves the editor, samples, and catalog without build steps or package installation. Pass a different port as the first argument if needed.

- Select a sample or start with **New mob**. New mobs start with a root body and the current texture. Use **Add PNG** for your own 96 × 64 textures.
- Add parts from the role menu. In **Part**, set the parent, joint location, joint rotation and scale, and the box center and dimensions. Use **Create mirrored part** to link transforms. **Mirror UV assignments** applies texture reflection independently. Select the terminal leg link to edit its contact marker. **Fit ground contact** reports incompatible constraints.
- Use **Faces** to choose a face, texture ID, atlas panel or custom rectangle, rotation, and flips. **Sockets** and **Drops** share the same name search and icon preview. Make a limb socket primary to create a swing, then tune the swing in **Rig**. Use **Rig** for leg phases, arm swings, wing flap, collision, and the optional arm-chain, aim, and tuning fields.
- Click **Export pack** and choose a destination directory in the browser’s folder dialog. The editor writes a new timestamped child directory with texture files and writes `mob.json` last. Import it with **Import pack**, then select the child directory that directly contains `mob.json`. A successful import preserves local joints, IDs, links, textures, faces, sockets, and loot.

Validate from the repository root. The command returns exit code 1 for any rejected pack and reports the offending field or file.

```powershell
node tools/mob-creator/validate.mjs tools/mob-creator/samples/cinder-sentinel tools/mob-creator/samples/mossback tools/mob-creator/samples/lantern-wick tools/mob-creator/samples/dusk-kite
node tools/mob-creator/validate.mjs --catalog assets/catalog/catalog.json path/to/exported-pack
node tools/mob-creator/model.test.mjs --benchmark
```

`model.mjs` defines strict manifest validation and the reference pose evaluator. `validate.mjs` also checks file containment and PNG encoding. Unknown schema versions and unrecognized fields in version 1 are rejected with a diagnostic. Paths and manifest IDs compare case-sensitively. Pack assets use lowercase path components containing ASCII letters, digits, underscores, or hyphens. Reject absolute paths, traversal, platform-reserved names and symlinks resolving outside the pack. ID namespaces are per table. IDs start with a lowercase letter and contain at most 64 lowercase ASCII letters, digits, underscores or hyphens.

## Manifest fields

| Field | Meaning |
| --- | --- |
| `schema`, `id`, `name` | Literal `darkcraft.mob/1`, stable mob ID, display name. |
| `basis` | Exactly `{"units":"block","up":"+Y","right":"+X","front":"-Z"}`. |
| `textures[]` | Unique `id` and unique package-relative `path` to a 96 × 64 PNG. |
| `parts[]` | `id`, `role`, `parent`, `transform`, `center`, `dimensions`, `faces` and optional `symmetry`. |
| `chains[]` | `id`, `role` of `arm` or `leg`, ordered `parts` from attachment to terminal link, optional `side` of `left` or `right`, optional `region` of `fore` or `hind`. Each leg has a terminal-local `foot` marker. |
| `movement` | `type` of `grounded`, `hover` or `flying`, plus `height`, `bob_amplitude`, `bob_hz`, and `wings[]`. |
| `visual_bounds` | `min` and `max` XYZ corners of the rest-pose AABB over all transformed cuboid corners. |
| `collision` | Positive `height` and exactly one of positive `radius` or positive `box:[width,depth]`. Centered on the root XZ axis with base at local Y=0. |
| `aim` | Optional `{part,position}` marker in the named part’s local space. |
| `gait` | `cycle_seconds`, `stance`, horizontal `travel`, `legs[]` and `swings[]`. |
| `attack` | `null` or `{joint,socket,axis,seconds,peak,from,to}`. |
| `sockets[]` | `id`, `parent`, compatible `transform`, and optional numeric `default_item_id`. |
| `primary_attack_socket` | Socket ID or `null`. |
| `drops[]`, `drop_equipped` | Independent probability rolls and an equipment-drop policy. |
| `tuning` | Optional runtime hints. |

All fields in the table are required except those marked optional. Arrays can be empty unless required by the model, such as a leg gait assignment for each grounded chain. Visual bounds describe rest cuboids. Collision is authored independently and does not expand to match protrusions, animation, or equipment.

## Transforms and mirroring

Positions are XYZ block units. Part roles are `body`, `head`, `arm`, `leg`, `wing`, `tail`, and `decorative`. There is exactly one root body with `parent:null`, zero translation, identity orientation, and unit scale. Its local origin is the ground reference. Every other part references a parent. A transform holds `translation:[x,y,z]`, a normalized `rotation:[x,y,z,w]`, and a positive `scale:[x,y,z]`. With column vectors, local matrix order is `T × R × S` and the composed matrix is `parentWorld × local`. Positive angles obey the right-hand rule. Rotating +90° around +Y maps model front −Z to −X. The length of a stored quaternion or unit axis must be within 1e-6 of 1.

A part’s translation places its joint pivot. In that part’s local coordinates, the cuboid occupies `center ± dimensions/2` with strictly positive dimensions. Ancestor rotation and scaling affect both child geometry and child pivots. Compose full affine matrices through the hierarchy to preserve shear from combinations of rotated joints and nonuniform scales. Adapt the exported model front to game world yaw in the importer.

The optional `symmetry` field is reciprocal. Partners share a parent or have paired parents. Their local translation and box center reflect across X=0. Rotation `[x,y,z,w]` reflects to `[x,-y,-z,w]` and positive scale and dimensions carry over. Geometry is complete on both sides. An importer can evaluate partners independently. UV assignments remain per-face even on linked parts.

## Textures and UV winding

Each part has precisely six face records of the form `{"texture":"skin","rect":[0,0,32,32],"rotation":0,"flip_u":false,"flip_v":false}`. Rectangles use integer pixels from the top left, with strictly positive width and height and an exclusive far edge. Sample nearest neighbor and preserve PNG alpha where used. Use the table's local right and down axes to find geometry top-left, top-right, bottom-right, and bottom-left on the outward face. The cross product of right and down points out of the box.

| Face | Normal | Image right | Image down | Ordinary panel origin |
| --- | --- | --- | --- | --- |
| front | −Z | +X | −Y | [0,0] |
| top | +Y | +X | −Z | [32,0] |
| back | +Z | −X | −Y | [64,0] |
| bottom | −Y | +X | +Z | [0,32] |
| left | −X | −Z | −Y | [32,32] |
| right | +X | +Z | −Y | [64,32] |

Reflect the image along its source U/V axes first, then rotate the image clockwise by 0, 90, 180 or 270 degrees. Equivalently for corner mapping, label the source and destination corners TL, TR, BR, BL as 0–3. For each unflipped source corner, map it to destination `(corner + rotation/90) % 4`. For flip flags, swap the source corner pairs TL/TR and BL/BR for U, and TL/BL and TR/BR for V before applying the corner mapping. A custom rectangle can use any valid atlas pixels, and each face can bind a different texture ID. Mirroring UV assignments exchanges the two side faces and reflects the result horizontally after rotation.

## Ground contact and animation

With flying enabled movement is `flying` even when legs exist. Without it, a model with legs is `grounded` and a legless one is `hover`. All grounded leg links belong to contiguous chains. A leg chain attaches outside any other leg chain. Its `foot` is a point stored relative to the terminal joint. Default for a new one-piece leg is its cuboid bottom center. At rest, transform every marker through its terminal link and ancestors. Each resulting world Y must be within 1e-6 of zero.

To fit the authored rest pose, raise or lower the body box center and its first-level attachments by the negative Y of the lowest rest foot. Adjust each chain’s first joint in its parent space to set its marker to Y=0. Retain terminal-local markers, joint rotations, and all box dimensions and scales. The editor reports constraints that would break a linked pair or prevent contact.

Animation adds a post-multiplied quaternion to the stored local rotation. The rest transform still applies. All animation axis vectors are unit XYZ vectors, all angles and phases are degrees, and all times are seconds. Idle uses the rest pose. These preview clips are evaluated separately.

### Grounded walk

The common `cycle_seconds` is positive and `stance` is strictly between 0 and 1. `travel` is the horizontal floor displacement vector per cycle in the preview. In world space, the authored gait moves the root by `-travel × elapsedCycles`. `legs[]` has one entry `{chain,joint,phase,stride,stride_axis,lift,axis,degrees}` per grounded chain. `joint` must belong to that chain. `stride_axis` is a horizontal unit vector. A biped sample uses phases 0° and 180°. Mossback uses fore-left with hind-right at 0°, and the opposite diagonal at 180°. Use the explicit assignments and labels.

Let `c = time / cycle_seconds`, `p = fract(c + phase / 360)`, and `s = stance`. During stance `p < s`, set `u = p/s` and `d = 2u−1`. During swing set `u = (p−s)/(1−s)` and `d = 1−2u`. The target foot in model space starts at the rest foot, plus `travel × d × s/2`. During swing add `stride_axis × stride/2 × sin(2πu)` and `(0, lift × sin(πu), 0)`. Rotate the designated swing joint around `axis` by `degrees × d`. Compute the changed foot position, then translate the first leg joint by the remaining target delta transformed into its parent space. This contact technique preserves the cuboids and gets exact contacts, with a sliding leg attachment at large strides. A runtime can use the same foot targets as input to a constrained IK solver.

Optional motion of other joints is carried by the `swings[]` array. Each `{joint,phase,axis,degrees}` entry rotates its joint by `degrees × cos(2πc + phaseRadians)` before evaluating leg constraints. The scrolling preview grid shows the effect of forward travel on planted contacts.

### Hover and flight

Root lift is `height + bob_amplitude × sin(2π × bob_hz × time)`. Each entry in `wings[]` is `{part,axis,degrees,hz,phase}`. In flight the local flap angle is `degrees × sin(2π × hz × time + phaseRadians)`. Arrays may be empty. Hover and fly can be previewed independently of the exported movement type.

### Attack and sockets

Each socket is attached through `partWorld × socketTransform`. Its local −Z is its forward direction, and its +Y is up. An optional default item uses a catalog ID. The editor displays the item atlas’s front panel as a textured card through that socket’s matrix. For standalone catalog items, the preview keys out the black background from the catalog capture. The game can supply its own item geometry.

When attack data exists, `attack.socket` equals `primary_attack_socket` and `joint` is a non-root ancestor of that socket, including its direct parent. For time normalized to duration `seconds`, move linearly from angle `from` to angle `to` at normalized fraction `peak` and then linearly back to `from` at the end. The preview repeats the clip and also evaluates flight or hover when applicable. Socket matrices are evaluated after every parent animation transform. A primary socket may exist without a swing.

## Catalog, drops and tuning

Load the schema 2 catalog’s `items` array, independently of its block records. Catalog texture paths resolve relative to the catalog directory. Item display names and atlas icons are for authoring. Only numeric IDs are stored on sockets and drops. Validate every supplied ID against the catalog’s item IDs.

Each drop row `{item_id,min_quantity,max_quantity,chance}` rolls independently. On success, draw a uniform integer between the inclusive nonnegative quantity bounds. Chance is in [0,1], with 0 never and 1 always. Multiple rows may reference one item. The default `drop_equipped:false` produces no extra equipment drops. If true, each occupied socket may drop its actual equipped item once, except when its item ID appears in any configured drop row. Use an empty drop array for mobs with no table drops.

Optional `tuning` keys are `health` (positive), `speed`, `attack_reach` and `attack_damage` (nonnegative), `temperament` (stable tag), and `spawn_tags` (unique stable tags). Units for speed and reach are blocks per second and blocks respectively. Omitted numeric and temperament values use runtime defaults. Omitted tags are empty. Runtime AI and balance own those defaults.

## Examples and integration

| Example manifest | Coverage |
| --- | --- |
| [Cinder Sentinel](../tools/mob-creator/samples/cinder-sentinel/mob.json) | Two linked two-joint legs, alternating phases, asymmetric UVs, two atlases, two sockets, arm-chain weapon motion, and loot. |
| [Mossback](../tools/mob-creator/samples/mossback/mob.json) | Four legs with shorter hind links, explicit fore/hind labels, diagonal trot and box collision. |
| [Lantern Wick](../tools/mob-creator/samples/lantern-wick/mob.json) | Legless hover and empty loot. |
| [Dusk Kite](../tools/mob-creator/samples/dusk-kite/mob.json) | Flying without legs, linked wings and explicit flap axes. |

For a separate native importer patch, load and validate `mob.json` and its contained assets, index the part, chain, texture, and socket tables by ID, and topologically order parts. Build rest matrices from each joint, construct textured cuboids around their local box centers, and evaluate sockets and markers through their owning matrices. Apply model-to-world yaw at the root, then use collision and item IDs with the game’s systems. Use the sample manifests and evaluator tests to compare matrices, UV winding, contact phases, and socket poses before wiring spawning or AI. The current game revision has no mob-pack loading entry point.
