## Summary

<!-- Describe what this PR changes and why. -->

## Related Issues

<!-- Link related issues (e.g., Fixes #123, Related to team-osp/sonarlib#4). -->

## Target Branch

- [ ] This PR targets `staging` (not `master`; `master` is updated via `staging` promotion PRs).

## Testing

<!-- Describe the platform/compiler and tests you ran locally (e.g., `./preburst test`, Windows CLANG64, in-game check). -->

## Checklist

- [ ] `decomp/` is untouched; all game changes are overrides (`override/` + `port.lock`), shadows (`include/`), or seams (`seam/`).
- [ ] Shared engine/UI/input/rendering fixes belong in `team-osp/sonarlib`, not workarounds here.
- [ ] Every edit in `port.lock` uses the proper `kind` (`seam`, `portability`, `interpolation`, `enhancement`, or `change`).
- [ ] Files use LF line endings, start with `SPDX-License-Identifier: GPL-3.0-or-later`, and contain no game data or local paths.
