# DarkCraft static block manifest v1

A package contains `block.json` at its root plus the referenced PNG files. It can be a directory or a ZIP. The editor writes stored ZIP32 entries and can reopen those ZIPs directly. Extract other ZIPs into a directory first. The manifest is authoritative for both re-editing and rendering.

## Coordinate space

`format` is `darkcraft-block` and `version` is `1`. `key` is the custom block's stable string key and `name` is its display name. Stable IDs and keys use ASCII letters, digits, periods, underscores and hyphens and start with a letter or digit. Changing `key` changes the identity of the exported block.

`basis` is `{"units":"block","right":"+X","up":"+Y","front":"-Z"}`. `anchor` is `[0,0,0]` at the bottom center. `size` is the authored width, height and depth in block units. `authoredBounds` and `visualBounds` both use `[minX,minY,minZ,maxX,maxY,maxZ]`.

- The authored envelope is `[-width/2,0,-depth/2,width/2,height,depth/2]`.
- Visual bounds enclose the transformed corners of every part. Their minimum Y is zero. The validator allows `1e-7` absolute floating-point error for geometric comparisons.
- This format defines static render geometry. The authored size is explicit. Collision and placement footprint are independent importer data and are outside v1.

The optional `catalogRef` contains `{"table":"blocks","id":19}` or a reference into `items`. Its ID is a number from the corresponding schema 2 catalog array. Custom keys use the independent string namespace above. A copied catalog atlas is physically included in the package. Source texture paths resolve relative to the source catalog's directory.

## Parts and geometry

Each `parts` record contains `id`, `name`, three positive `dimensions` and `scale` components, root-relative `translation`, normalized quaternion `orientation` as `[x,y,z,w]`, `center`, and six `faces`. `center` is the geometry center offset in part-local space before scale and rotation. Vectors have three components. Quaternion rotation is right-handed and active. The editor's numeric Euler controls apply X, then Y, then Z, and only the quaternion is stored.

For a corner index vector `c` whose components are each 0 or 1, compute the block-local vertex as:

```text
v = translation + rotate(orientation, scale * (center + dimensions * (c - 0.5)))
```

The two products of vectors are component-wise. This is `T × R × S` on a column vector. Each cuboid receives six faces, including any surfaces concealed by other parts. Faces have globally unique IDs within the block. Part IDs are unique within the part table. Duplicating and mirroring allocate new IDs.

## Face winding and textures

The `textures` array maps unique `id` values to package-relative PNG `path` values, such as `textures/atlas.png`. All atlas images are 96 × 64. Paths use forward slashes and safe ASCII segments. Absolute paths, traversal, Windows device names, case-insensitive duplicates and filesystem links that resolve outside the pack are rejected.

Each face has `id`, canonical local `side`, `material`, and `tags`. The material holds `texture`, integer `rect: [x,y,width,height]`, `rotation` in `{0,90,180,270}`, and booleans `flipU` and `flipV`. Rectangles originate at the PNG top left and may have any positive integer size within the image. The standard tile positions in pixels are listed below.

| Side | Normal | Unit cube corners in order | Tile origin |
| --- | --- | --- | --- |
| front | −Z | 000, 010, 110, 100 | 0, 0 |
| top | +Y | 010, 011, 111, 110 | 32, 0 |
| back | +Z | 101, 111, 011, 001 | 64, 0 |
| bottom | −Y | 001, 000, 100, 101 | 0, 32 |
| left | −X | 001, 011, 010, 000 | 32, 32 |
| right | +X | 100, 110, 111, 101 | 64, 32 |

The corner digits are X, Y, Z. Triangles `[0,1,2]` and `[0,2,3]` face outward. Assign base UVs `[(0,1),(0,0),(1,0),(1,1)]` to the four corners in table order. These UVs increase rightward and downward. Apply `flipU` as `u = 1-u` and `flipV` as `v = 1-v`. Then apply the inverse lookup `(u,v) = (v,1-u)` once per 90° of clockwise artwork rotation. Sample at `(x+0.5+u*(width-1), y+0.5+v*(height-1))` in pixel space. Divide by the PNG dimensions for normalized coordinates and reflect the normalized V if the target API loads rows in the opposite order. Use nearest-neighbor sampling. The editor shades faces by side and composites transparent texels on a neutral backing for inspection.

## Face metadata and ports

Every face supplies a `tags` array of strings. Preserve order, Unicode, whitespace and repeated values. Samples include `connect:pipe`, `port:input`, `port:fuel` and `port:output`. Consumers interpret these strings. Tags can appear on any face.

An outward port adds `port: {"id":"port.housing.top","name":"input"}` to a face. The ID is stable and the name may be null. The top-level `ports` table contains one record for each opted-in face:

```json
{
  "id": "port.housing.top",
  "name": "input",
  "part": "housing",
  "face": "housing.top",
  "tags": ["port:input", "connect:pipe"],
  "center": [0, 1, 0],
  "normal": [0, 1, 0],
  "blockSide": "top"
}
```

The center uses the same vertex formula with `c = (localSideNormal + 1) / 2`. The normal is the normalized rotation of the canonical local side normal. Axis-aligned cuboid normals remain valid under positive nonuniform local scale. `blockSide` is present when the resulting unit normal matches a canonical block axis within the validation tolerance. It reports orientation. Attachment reach and occlusion are for the importer to evaluate. Angled faces retain their ports and tags without a grid side.

For placement with orientation `Q` and position `P`, transform the port center by `P + rotate(Q, center)` and the normal by `rotate(Q, normal)`. Derive the placed axis side from the rotated normal if needed.

## Validation

`node tools/block-builder/validate.mjs <pack> [catalog.json]` accepts a folder or a ZIP written by this editor. It returns exit code 1 with an error when validation fails. Pass the schema 2 catalog for packs that contain `catalogRef`. The validator checks identifiers, transforms, the entire authored envelope, visual bounds, ground contact, UV ranges, required files, PNG headers and decoded scanlines, ZIP consistency, paths, catalog references and derived port records. The optional `preview` identifies a PNG relative to the package root and carries no model data.

Examples are in `tools/block-builder/samples/`. See the [editor README](../tools/block-builder/README.md) for launch and verification commands.
