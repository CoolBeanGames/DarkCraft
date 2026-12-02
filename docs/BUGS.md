# Bug queue

F1 writes a unique directory under `dev/bugs/`. Inspect the queue with `Get-ChildItem dev/bugs -Filter report.json -Recurse` and read the matching JSON records. A directory without JSON may indicate an interrupted capture. Preserve existing reports.

Status is new, triaged, in progress, fixed, verified, or blocked. Keep reproduction, investigation, fix revision and verification in each record. Designer verification follows developer verification. Build IDs come from the CMake configure option. The F1 description is optional and stored in the report JSON. The prototype has no log stream. Synthetic F1 smoke records live with the local benchmark output.

The seven title-update reports at seed 3810333414 show the same position and have no descriptions. They remain in the local queue with their original status.

The designer also submits feature requests and adjustments through F1. Check the queue before each DarkCraft change. Read the note and screenshot together, track actionable work, and leave ambiguous records open with the known blocker.


## F1 requests queued during the creative build

| Report | Request | Status |
| --- | --- | --- |
| 1796234532243-0 | Cap ordinary stacks at 64, including existing saves with larger stacks. | Triaged |
| 1796234542330-0 | Shift-click a crafting result to craft as much as possible up to one stack, then move it to inventory. | Triaged |
| 1796234638415-0 | Face sheep in their direction of movement. | Triaged |
| 1796234647233-0 | Preview the captured screenshot in the F1 dialog and allow drawing and text annotations. | Triaged |
