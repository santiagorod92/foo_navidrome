---
name: release-pipeline
description: How a foo_navidrome release is built and published (semantic-release, CI jobs, packaging, manual release). Use when releasing or when a release job fails.
---

# Release pipeline

### Release pipeline
`.github/workflows/release.yml` on push to `main`, via [semantic-release](https://semantic-release.gitbook.io/) reading [Conventional Commits](https://www.conventionalcommits.org/) (config `.releaserc.json`):
- `feat:` → minor · `fix:`/`perf:`/`refactor:` → patch · `chore:`/`docs:`/`style:`/`test:`/`ci:` → no release · `!`/breaking footer → major.
- Jobs: `version` (`semantic-release --dry-run`; exec's `verifyReleaseCmd` exports `next_version`) → in parallel `build-windows` (reusable `build-windows.yml`: one MSBuild job per arch — x64 / ARM64EC / Win32 matrix, unit tests on the x64 leg — then a Linux `package` job zips the Windows-only component, all stamped with that version) and `build-mac` (`make mac-test` + `mac-ci-build.sh <next_version>`, artifact `mac-component`) → `release` (Linux: semantic-release for real; its prepare step `scripts/release-package.sh` merges the mac component + Windows DLLs into the one asset, and fails if the mac build isn't stamped with the real next version) → `notify-n8n`. Nothing is published unless both platforms built.
- Plugin chain: `commit-analyzer` → `exec` (`verifyReleaseCmd` checks the CHANGELOG section, `generateNotesCmd` = `scripts/release-notes.sh <version>`, `prepareCmd` = `release-package.sh <version>`, merges the prebuilt mac + Windows builds into the `.fb2k-component`) → `github` (tag + release + asset; notes = the CHANGELOG section, see Shared conventions › Changelog = release notes). No `git`/`changelog` plugins: nothing is committed back — every build derives its version from the tags (see Versioning). `CHANGELOG.md` is kept by hand: add the next version's entry in the release commits themselves (heading `## [x.y.z](compare link) (date)` with the version the top commit type will produce).
- **Preparing a release (standing rule, asked for 2026-10-15): the CHANGELOG entry and the commits are part of the work, not an afterthought.**
  1. **CHANGELOG first-class.** Add the next version's entry at the top of `CHANGELOG.md` in the release commits: heading `## [x.y.z](compare link vPREV...vNEXT) (date)`, then `### Features`, `### Bug Fixes`, and (when there's internal work worth naming) `### Code Refactoring`, each bullet starting with a bold scope (`**windows:**`, `**macOS:**`, `**browser:**`…). Write for users: what changed, where it lives in the UI (menu paths, prefs pages), what they need to do (e.g. re-add tracks, re-toggle a switch), limits and server requirements, issue links. One bullet per user-visible change; nothing that only matters to us outside *Code Refactoring*. Check every user-visible item of the release against the README too.
  2. **One logical change per commit**, Conventional Commits, each with a body that says *why* (what was wrong or missing, the decision taken) — never "misc fixes". Split mixed work tree changes into separate commits even when it takes hunk-level staging; verify each intermediate commit still builds and passes `make test`. Fold in any open docs-only PR the release should carry (keep its author/message) and close it after the merge.
  3. **Order the commits for semantic-release**: the push's *top* commit type decides the release, so the highest-impact commit (`feat` > `fix`/`perf`/`refactor`) goes last; a trailing `docs:`/`chore:` commit skips the release. The CHANGELOG commit goes before it.
  4. Before pushing: full test/smoke round on every platform (Wine, Win11, Mac VM), README updated, version = what the top commit type will produce from the last `v*` tag.
- SDK cloned from `reupen/foobar2000-sdk-unmodified` into the sibling layout at CI time (see Shared conventions › SDK).
- **`release.yml` only checks the push's top commit type** — a `chore:` HEAD (or a PR squash-merged as `ci:`/`docs:`) skips release even with a `feat`/`fix` underneath it; dispatch the workflow by hand then.
- First-time setup needs a starting tag (`git tag v<x.y.z> && git push --tags`) or semantic-release treats next release as v1.0.0.

### Manual release (bypasses CI)
```bash
./scripts/mac-dev-build.sh --patch --new-release
```
