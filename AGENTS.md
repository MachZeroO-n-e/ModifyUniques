# Notes for agents working on this repository

Read this first. Players should read `README.txt`; how the mod works is in `README.md`.

## Current state (30 December 2026)

- Current version: **0.8.9**. Published 30 December 2026 as release `v0.8.9` at
  github.com/MachZeroO-n-e/ModifyUniques, with `ModifyUniques.asi`, `README.txt` and both license files attached.
  0.8.8 was published the same day.
- The mod is a VISE plugin, one file: `ModifyUniques.asi`. It puts suppressors on unique guns in GTA VI story mode.
- It is for Vodka-Continued only, with game version 1.0.2.1 and VISE (tested with 0.9.7 and 1.2.2).
- All simulated tests pass. In the real game, 0.8.8 loads and puts a suppressor on and off (Gun Nut SMS-01). The other
  features were confirmed by the author with 0.8.5, and their code hasn't changed since.

## What happened to the Git history

On 30 December 2026 the history was replaced on purpose, at the author's request. There was one earlier local commit, made
before the project's files were cleaned up. It had never been pushed. The first commit you see now is the real starting
point, and nothing is missing. If you have an older clone or copy, don't merge or push it: start from this one.

The repository uses the **SHA-256** hash algorithm. GitHub rejects pushes from SHA-1 repositories, so a local repo made
with a plain `git init` will not push until it is re-created with `git init --object-format=sha256` and the commit made
again.

Changed since that earlier commit (version 0.8.5):

- The name is **ModifyUniques** everywhere: plugin file, settings file, log messages and documents.
- On-screen messages always say "suppressor", the game's own word. Before, some said "silencer".
- `README.txt` was added: manual install for players, with a note that the mod was made with AI assistance.
- Old builds were taken out. Save backups and the compiler's cache are now kept outside this folder.

## Publishing a release

`ModifyUniques.asi` is **not in Git**, because `plugin/out/` is ignored. Attach it to the release separately.

| File to include | Where it is |
|---|---|
| `ModifyUniques.asi` | `plugin/out/` in the author's folder |
| `README.txt` | this folder |
| `LICENSE-Kerosene.txt` | `plugin/` |
| `LICENSE-VISE.txt` | `plugin/sdk/` |

SHA-256 of the 0.8.9 file that passed the simulated tests; it has not been run in the game yet:
`26ae0714933b69fd85f0160d1a6b814f3ecfaaf7aad66e4f0e6471be3129067d`

If the hash differs, the file was rebuilt: run the tests, and ask the author before publishing it.
Don't include `test.exe`, `test-plugin.dll`, `tools/` or any save backups.

## Rules from the author

1. Use only the name ModifyUniques. Don't bring back an earlier name in any file.
2. No personal data: no real names, email addresses, Windows user names, or paths under `C:\Users`. Commits use the
   anonymous identity set in this repository.
3. Keep the AI assistance note in `README.txt`, and the credits and license files for Kerosene and VISE.
4. Keep the documents about Vodka-Continued only. Backing up saves is an optional install step.
5. Never change the game's own files. Back up the saves before installing a build on the author's PC:
   `update-plugin.ps1` does both, and stops if the game is running.
6. Agent roles: one agent develops the mod — source, version numbers, tests. The other agent publishes it to
   GitHub — verification, commit, push, the release and its assets, and the published notes. The publishing agent
   builds only when the handoff or the author asks it to, and does not change the mod's source or version
   numbers unless asked.

## Changing the code

- Source: `plugin/src/plugin.cpp`, supported guns: `plugin/src/guns.inc`, tests: `plugin/test/test.cpp`.
- `sh plugin/build.sh` (Git Bash) builds the plugin and runs all tests in about 30 seconds. It installs nothing. It needs the
  Zig compiler in `tools/zig/`, which is not in Git.
- For a new version, change the number in `plugin.cpp` (twice), `README.txt` (twice), `README.md` and this file,
  and the hash above.
- The two `.ps1` scripts look for saves where the author keeps them. They are not meant for players.
