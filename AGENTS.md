This is a Blood package (`package.blood` + `.blood` files).
Run `blood guide` for syntax/laws, `blood guide std` for typed stdlib signatures, and `blood guide list` for all topics.
Run `blood check` and `blood test` after edits (both auto-sync disk).

Run `./build.ps1` to build the app into `dist/`. To look at a change without opening a window, run
`dist/radio-blood.exe --demo --screenshot out.png` (add `--history` for the other tab).

- Keep `update` in `src/model.blood` pure. Network, audio and texture work belongs in `src/sync.blood`.
- Keep `native/host_win.c` thin: it never calls back into Blood, and Blood polls it.
- UI text, comments and docs are in English.
- Don't commit album covers or the station's logo. README screenshots come from `--demo --play --cover FILE`;
  the halftone U2 cover in them is the one exception.
