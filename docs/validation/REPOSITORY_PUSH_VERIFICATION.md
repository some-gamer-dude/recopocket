# RecoPocket Repository Push Verification

This record is written **after** the baseline commit, so that the commit does not need to contain
its own hash. The preparation and validation record is in
`docs/engineering/REPOSITORY_INITIALIZATION_REPORT.md`.

**Date:** 2026-12-14
**Remote:** `https://github.com/some-gamer-dude/recopocket.git`
**Branch:** `main`

---

## 1. Commit

| Field | Value |
|---|---|
| Local commit SHA | `bb62ba2c9230d33da3f92be77bd4a16a55c375f0` |
| Short SHA | `bb62ba2` |
| Subject | `Initial RecoPocket baseline with hardened native link transport` |
| Parent commit | `d78f26e7ee2bbbfd603b2ea5c0c13a74300e99c9` ("Initial commit" — the owner's pre-existing commit) |
| Author | `some dude <lowresnoodles@gmail.com>` |
| Committer | `some dude <lowresnoodles@gmail.com>` |
| Files changed | 149 added, 2 deleted (the README expansion), 14 945 insertions total in the tree |
| Root commit | `d78f26e` — the owner's original commit remains the first commit in the history |

The baseline was committed as a **descendant** of the owner's existing commit. The owner's commit,
license and authorship are all preserved in the history; nothing was overwritten and no history was
rewritten.

## 2. Push

A **normal, non-forced** push was used:

```
$ git push origin main
To https://github.com/some-gamer-dude/recopocket.git
   d78f26e..bb62ba2  main -> main
```

The range `d78f26e..bb62ba2` is a fast-forward. No `--force`, no `--force-with-lease`, no history
rewrite, and no destructive Git command was used at any point in this assignment.

## 3. Independent remote verification

Success was **not** inferred from the absence of an error message. The remote was inspected directly:

```
$ git ls-remote origin
bb62ba2c9230d33da3f92be77bd4a16a55c375f0	HEAD
bb62ba2c9230d33da3f92be77bd4a16a55c375f0	refs/heads/main
```

| Check | Local | Remote | Result |
|---|---|---|---|
| Branch `main` SHA | `bb62ba2c9230d33da3f92be77bd4a16a55c375f0` | `bb62ba2c9230d33da3f92be77bd4a16a55c375f0` | **equal** |
| `HEAD` SHA | — | `bb62ba2c9230d33da3f92be77bd4a16a55c375f0` | **equal** |

The pushed state was then fetched back from GitHub into a separate clone and audited there, so the
verification does not depend on the local repository's own bookkeeping:

```
$ git fetch origin main
   d78f26e..bb62ba2  main       -> origin/main
$ git ls-tree -r --name-only FETCH_HEAD | wc -l
150
```

**150 files** on the remote: the 149 baseline files plus the inherited `LICENSE`.

## 4. Upstream configuration

```
$ git rev-parse --abbrev-ref --symbolic-full-name '@{u}'
origin/main
$ git rev-list --left-right --count origin/main...main
0	0
```

`main` tracks `origin/main` and is **0 ahead, 0 behind** — local and remote are in sync.

## 5. Remote-side content audit

The remote tree was audited directly, not inferred from the local `.gitignore`:

| Audit | Result |
|---|---|
| Binaries (`.exe`, `.dll`, `.obj`, `.o`, `.lib`, `.a`, `.pdb`) | **none** |
| Game content (`.ngc`, `.ngp`, `.npc`, `.sav`, `.srm`, `.bin`, `.raw`, `.dump`) | **none** |
| Media and assets (`.mp3`, `.ogg`, `.wav`, `.png`, `.pdf`) | **none** |
| Excluded directories (`roms/`, `rip/`, `audio_diff/`, `build/`, `reports/`, `docs/NGPC/`, `docs/TOSHIBA/`, `docs/DEVREF/`) | **none** |
| `LICENSE` blob vs the original remote commit | `1ae24d24d5cc2ced2503016d31f70286b6e6df2e` — **identical, unaltered** |

Remote tree composition:

| Path | Count |
|---|---|
| `tools/` | 95 |
| `src/` | 18 |
| `tests/` | 18 |
| `docs/` | 12 |
| `logs/progress.md` | 1 |
| root (`README.md`, `LICENSE`, `.gitignore`, `.gitattributes`, `CMakeLists.txt`, the architectural plan) | 6 |

## 6. Repository visibility

The repository remains **private**. This was not changed: no visibility, permission or
collaborator command was issued at any point. An unauthenticated GitHub API request for the
repository returns `404 Not Found`, which is the expected response for a private repository (a
public repository would return `200`).

## 7. Post-push working tree

```
$ git status --short
(clean)
```

There are no unstaged modifications to tracked production source, and no untracked files remain
outside the intentional exclusions.

## 8. Follow-up commit

This verification record is itself committed and pushed as a second, separate commit so that the
baseline commit `bb62ba2` remains exactly as it was verified above. The record is therefore
self-referential in the baseline's favour: it documents a commit whose SHA it does not need to
contain.
