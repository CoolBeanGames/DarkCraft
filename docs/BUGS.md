# Bug queue

F1 writes a unique directory under `dev/bugs/`. Inspect the queue with `Get-ChildItem dev/bugs -Filter report.json -Recurse` and read the matching JSON records. A directory without JSON may indicate an interrupted capture. Preserve existing reports.

Status is new, triaged, in progress, fixed, verified, or blocked. Keep reproduction, investigation, fix revision and verification in each record. Designer verification follows developer verification. Build IDs come from the CMake configure option. The F1 description is optional and stored in the report JSON. The prototype has no log stream. Synthetic F1 smoke records live with the local benchmark output.

Seven older test reports were deleted at the designer’s request.

The designer also submits feature requests and adjustments through F1. Check the queue before each DarkCraft change. Read the note and screenshot together, track actionable work, and leave ambiguous records open with the known blocker.

## Android launch report

The designer reported a black screen on the first Android APK. The next preview reports loading and known EGL startup failures in the activity and dismisses the loading message only after a rendered terrain frame is presented. Device verification is blocked until ADB has a ready device or the APK can be tested on a phone.


## F1 requests queued during the creative build

| Report | Request | Status |
| --- | --- | --- |
| 1796234532243-0 | Cap ordinary stacks at 64, including existing saves with larger stacks. | Fixed |
| 1796234542330-0 | Shift-click a crafting result to craft as much as possible up to one stack, then move it to inventory. | Fixed |
| 1796234638415-0 | Face sheep in their direction of movement. | Fixed |
| 1796234647233-0 | Preview the captured screenshot in the F1 dialog and allow drawing and text annotations. | Fixed |

## F1 queue delivery

The following fixes are in 168b1d5, with the F1 editor in 74ca68c. Designer verification is pending.

- 1796234532243-0 — 64-item stack cap with legacy quantity recovery
- 1796234542330-0 — Shift-click batch crafting up to one output stack
- 1796234638415-0 — Sheep facing follows movement
- 1796234647233-0 — F1 screenshot preview, pen, and text annotations
- 1796234678144-0 — Instant tall-grass mining
- 1796234817862-0 — One instant creative break on release
- 1796234846687-0 — Supported source regeneration and raised-water placement guard
- 1796235021471-0 — Immediate contact extinguishing
- 1796235054080-0 — Creative name search
- 1796235152447-0 — Ctrl-right-click bypasses block interaction
- 1796235233147-0 — Adjacent faces render around shaped hoppers
- 1796235244578-0 — Hopper output follows clicked face
- 1796235388712-0 — Ladders have open geometry between rungs
- 1796235427880-0 — Arcing, colliding, embedding arrows
- 1796235452835-0 — Brine, skeleton, griefer, and chicken mechanics
- 1796235611302-0 — Reduced fire range and spread cadence
- 1796235622351-0 — Flatter plains and forests with rarer mountains
- 1796235659225-0 — Arrow impacts reduce block health
- 1796235718297-0 — Hostile drops, relative spawn cadence and roof shade

1796235608012-0 remains blocked as a standalone report. Its screenshot corroborates the related fire report and has no description identifying a separate issue.

## F1 follow-up

Developer fixes are in 0c79585. F1 annotation selection is in 50e1f82. Existing annotated reports were updated to open the marked images first. Both PNGs remain on disk. Designer review is pending.

- 1796236755990-0 — Chicken reacts to daylight, nearby light and flashlight.
- 1796236772382-0 — Mob legs animate from movement distance.
- 1796236846657-0 — Placement rays skip decorative tall grass.
- 1796236941873-0 — Annotated evidence for doorway face culling.
- 1796237069650-0 — Beds try supported alternate orientations and can displace water or tall grass.
- 1796237138840-0 — Hopper spout follows the stored output face.
- 1796237211316-0 — Solid blocks can be placed into source and flowing water.
- 1796237252630-0 — Creative search has a Clear button.
- 1796237283957-0 — Left drag splits a held stack evenly on release.
- 1796237420558-0 — Griefers charge, hiss, cancel, and break nearby blocks.
- 1796237514473-0 — Chicken melee and projectile hit areas cover its visible body.
- 1796237559072-0 — Hoe tilling, water hydration, wheat growth and bone meal.
- 1796237650153-0 — Translucent foliage selects the nearest exterior leaf surface.
- 1796237713843-0 — Craftable TNT with a torch-triggered in-game fuse.
- 1796237741618-0 — Screenshot corroborates the doorway culling report.
- 1796237747454-0 — Neighboring terrain faces render correctly around doors.


## Sorrow playtest reports

| Report | Change | Developer status |
| --- | --- | --- |
| 1796239789492-0 | Lighter fires require solid support and cannot be stacked. | Fixed |
| 1796239825942-0 | The saved frame is 5 × 6 outside. Rectangle detection handles that size and flat frames. | Fixed |
| 1796239981989-0, 1796240013234-0, 1796240022958-0 | Copied cave confirms moving gravel. Sliding grains needed side clearance and were triggering more slides in neighboring deposits. | Fixed and reproduced in copied save |
| 1796240206035-0, 1796240231311-0 | Door resolves its axis from jambs or player facing and retains it when toggled. | Fixed for new placement |
| 1796240236096-0 | Append to previous preserves screenshots and annotations under the latest report with a description. | Fixed |
| 1796240309087-0 | Griefer detonations and TNT play a dedicated low boom. | Fixed, sound balance needs playtest |
| 1796240336137-0 | Lava melts snow to 10% water and ice to 75% water. | Fixed |
| 1796240362330-0 | Lava converts adjacent sand into glass. | Fixed |
| 1796240469918-0 | Hostiles search for short dry detours and livestock check ahead for lava. | Fixed for local routes |
| 1796240504668-0 | Reduced the cave carving threshold by 25% in newly generated columns. | Fixed |

## Controller and paddock F1 reports

| Report | Resolution |
| --- | --- |
| 1796242138931-0 | Portal surfaces draw on their actual plane without per-cell side walls. |
| 1796242243418-0 | Fence no longer hides the supporting terrain face. |
| 1796242275762-0 | Fence no longer hides faces of adjoining terrain blocks. |
| 1796242287002-0 | Craftable fence gates toggle open and shut and use the fence collision height when closed. |
