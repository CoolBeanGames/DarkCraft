# Bug queue

F1 writes a unique directory under `dev/bugs/`. Inspect the queue with `Get-ChildItem dev/bugs -Filter report.json -Recurse` and read the matching JSON records. A directory without JSON may indicate an interrupted capture. Preserve existing reports.

Status is new, triaged, in progress, fixed, verified, or blocked. Keep reproduction, investigation, fix revision and verification in each record. Designer verification follows developer verification. Build IDs come from the CMake configure option. The prototype has no log stream or note field. Synthetic F1 smoke records live with the local benchmark output.
