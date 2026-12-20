## Summary

<!-- Briefly describe what this PR changes and why. -->

## Type of Change

- [ ] Bug fix (`fix:`)
- [ ] New feature (`feat:`)
- [ ] Compatibility database / anti-cheat signature update (`db:`)
- [ ] Refactor / cleanup (`refactor:`)
- [ ] Documentation (`docs:`)
- [ ] CI / Build (`ci:`)

## Checklist

- [ ] Changes follow `.clang-format` / `.editorconfig` and repository invariants in `AGENTS.md`.
- [ ] Public APIs in `src/` include Doxygen comments.
- [ ] No upstream binaries (`.dll`, `.7z`, `.tar.gz`, `.tar.zst`, `.zip`) are committed.
- [ ] `src/core/` does not depend on `Qt6::Widgets` / `Qt6::Gui` / `src/ui/`.
- [ ] Anti-cheat warnings and safety guardrails are preserved.
- [ ] If `data/compatibility_db.json` was modified, it conforms to `data/compatibility_db.schema.json`.
- [ ] Unit tests were added/updated as appropriate.

## Verification Performed

<!-- List commands run (e.g., cmake build, ctest, JSON schema check) and their results. -->
- [ ] Build succeeded (`cmake --build ...`)
- [ ] Tests passed (`ctest ...`)
- [ ] Manual testing on Windows (specify game, GPU, layer version if applicable)
