# Contributing

Issues and pull requests are welcome.

- Never commit game files: nothing from `game\` or `work\`, and no lifted C
  (`src/recomp/gen/`). `.gitignore` covers them; check `git status` anyway.
- No IDA or other commercial tools; pcrecomp's own pipeline only.
- Fixes that help other recomps go to pcrecomp, not here.
- Contributions must be your own work or MIT-compatible.
- Never run the original program. Test runs are headless and muted
  ([docs/STATUS.md](docs/STATUS.md#running-it)).

Before a pull request:

1. `py -3 run_lift.py` reports 0 lift errors.
2. `build\capplus.exe` (dry run) prints 0 unresolved imports.
3. The scripts in `docs/STATUS.md` still reach the game.
