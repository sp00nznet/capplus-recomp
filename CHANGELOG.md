# Changelog

## Unreleased

- 2026-12-23: first lift. `CAPWIN.EXE` (Windows, April 1997): 5,246 functions,
  0 lift errors, 0 unresolved imports, built at /O1 on the netlab farm.
- 2026-12-24: in game. The tutorial with its speech, a new game, building a
  store, buying and selling, saving, loading, a scenario, quitting. CD audio
  from the disc image, effects by DirectSound.
- A crash of the original's on today's Windows is fixed: from the first saved
  game on, it stopped before the main menu ([docs/bringup.md](docs/bringup.md)).
- A wider city map, 15 columns instead of 9 (`--wide`, or F10).
- The controller's other buttons: speeds, firms, stock market, settings.
- The game no longer stops for up to 15 seconds when the disk is busy: writing
  the log could hold it up.
- `launcher/launcher.json` for the recomp launcher.
- "Fastest" is 30 days a second at most (`--fastest`). As fast as the machine
  goes was 640.
