# Bug queue

F1 writes a unique directory under `dev/bugs/`. Inspect the queue with `Get-ChildItem dev/bugs -Filter report.json -Recurse` and read the matching JSON records. A directory without JSON may indicate an interrupted capture. Preserve existing reports.

Status is new, triaged, in progress, fixed, verified, or blocked. Keep reproduction, investigation, fix revision and verification in each record. Designer verification follows developer verification. Build IDs come from the CMake configure option. The F1 description is optional and stored in the report JSON. The prototype has no log stream. Synthetic F1 smoke records live with the local benchmark output.

Seven older test reports were deleted at the designer’s request.

The designer also submits feature requests and adjustments through F1. Check the queue before each DarkCraft change. Read the note and screenshot together, track actionable work, and leave ambiguous records open with the known blocker.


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
