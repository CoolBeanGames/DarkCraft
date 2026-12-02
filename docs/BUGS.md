# Bug queue

F1 writes a unique directory under `dev/bugs/`. Inspect the queue with `Get-ChildItem dev/bugs -Filter report.json -Recurse` and read the matching JSON records. A directory without JSON may indicate an interrupted capture. Preserve existing reports.

Status is new, triaged, in progress, fixed, verified, or blocked. Keep reproduction, investigation, fix revision and verification in each record. Designer verification follows developer verification. Build IDs come from the CMake configure option. The F1 description is optional and stored in the report JSON. The prototype has no log stream. Synthetic F1 smoke records live with the local benchmark output.

The seven title-update reports at seed 3810333414 show the same position and have no descriptions. They remain in the local queue with their original status.
