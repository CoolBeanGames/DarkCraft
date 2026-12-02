# Current handoff

Only out/f1-queue is retained as a build folder. Launch out/f1-queue/Release/DarkCraft.exe with its sibling assets folder. Gameplay source is 168b1d5 and the F1 editor is 74ca68c. Start in the selected world. F4 toggles creative and Tab opens the searchable catalog in creative. Hold Ctrl while right-clicking to place against a station. Creative breaks a block on release. F1 shows the current screenshot and offers a pen, text labels, and a report description.

Nineteen actionable F1 requests have developer fixes. Review the queue before each change and preserve the remaining screenshot-only capture as related evidence until its separate intent is known. The seven legacy tests were deleted on request. The prefab builder assignment is in PARALLEL.md.

Player save v5 preserves extra counts from old oversized stacks while enforcing a 64-item limit on ordinary stacks. Existing terrain files remain authoritative. Hostile and passive creature models are placeholders, and standing arrows currently remain for one minute. F2 recording integration remains pending.

All six CTest suites and the title, overworld and archive smoke runs passed. A live Windows interaction test saved an original screenshot, a marked PNG and annotation metadata in an isolated workspace. The warmed desktop p99 was 2.41 ms in the overworld and 1.76 ms in the archive at 1080p. Evidence is in dev/reports/f1-queue/.
