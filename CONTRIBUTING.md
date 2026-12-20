# Contributing to Vulkanizator

Thank you for helping improve Vulkanizator! Whether you are fixing a bug, adding a feature, or submitting game compatibility entries, please follow these guidelines.

## Code of Conduct & Open Source License

By submitting a pull request, you agree that your contributions will be licensed under **GNU GPL v3.0** (see [LICENSE](LICENSE)).

## Pull Request Workflow

1. Fork the repository and create a branch from `main` (e.g., `feat/gog-detection`, `fix/pe-import-bounds`, `db/add-game-name`).
2. Keep pull requests focused and minimal — avoid bundling unrelated refactors with feature changes or database updates.
3. Follow the formatting rules in [`.clang-format`](.clang-format) and [`.editorconfig`](.editorconfig):
   - C++20, 4-space indentation, 100-column limit, LF line endings.
   - Document public classes, methods, and structs in `src/` with Doxygen comments (`/** ... */`).
4. Build and run unit tests before opening your PR:
   ```powershell
   cmake --preset mingw-ucrt64-debug
   cmake --build --preset mingw-ucrt64-debug
   ctest --preset mingw-ucrt64-debug
   ```
5. Fill out `.github/PULL_REQUEST_TEMPLATE.md` accurately, including tests executed and any manual verification done.

## Submitting Compatibility Database Entries

Game compatibility reports live in [`data/compatibility_db.json`](data/compatibility_db.json) and **must** conform to [`data/compatibility_db.schema.json`](data/compatibility_db.schema.json).

### Guidelines for Game Entries
- Always verify the **exact** executable filename(s), Steam AppID, and/or Epic AppName when available.
- Set `status` conservatively:
  - `verified`: Tested cleanly with no known major bugs or crashes.
  - `playable`: Works well with minor issues or required config tweaks.
  - `issues`: Launches but has significant visual glitches, stutters, or crashes.
  - `broken`: Fails to launch or is unplayable.
  - `anticheat_blocked`: Protected by anti-cheat that blocks or bans proxy DLLs.
- **Anti-Cheat Integrity:** If a game uses kernel-level or tamper-detecting anti-cheat (EAC, BattlEye, Vanguard, Ricochet, etc.), always set `antiCheat.blocksTranslationLayers` to `true`. If an offline-only single-player bypass exists (e.g., Elden Ring offline mode), set `offlineBypassPossible: true` and explain clearly in `antiCheat.details` — **never** include instructions that circumvent anti-cheat in online multiplayer.
- Validate JSON syntax before committing:
  ```powershell
  Get-Content data/compatibility_db.json -Raw | ConvertFrom-Json | Out-Null
  ```
  (CI also validates `data/compatibility_db.json` against `data/compatibility_db.schema.json` using Python `jsonschema`.)

## Adding Anti-Cheat Signatures

Heuristic signatures live in [`data/anticheat_signatures.json`](data/anticheat_signatures.json). Prefer specific directory/file patterns that minimize false positives. Add a matching test case in `tests/test_anticheat_detector.cpp` whenever adding a new signature.

## Commit Message Style

Use clear, conventional-style commit prefixes:
- `feat:` — new user-facing capability
- `fix:` — bug fix
- `db:` — compatibility database or anti-cheat signature update
- `docs:` — documentation only
- `test:` — unit test additions or fixes
- `refactor:` — internal code restructuring without behavior change
- `ci:` — build or GitHub Actions updates
