# ModifyUniques

Silencers on unique guns, keeping their look. For Vodka-Continued only, with GTA VI 1.0.2.1 (Xbox build) and VISE (tested with 0.9.7 and 1.2.2).

**State (30 December 2026): 0.8.9. New since 0.8.8: the backup scripts only cover the saves and this mod; the plugin itself only has a new version number. 0.8.9 passes the simulated tests; in the game, 0.8.8 loads and puts a suppressor on and off. 0.8.5 is confirmed in the game: silencers as Jason and as Lucia, also after saving and a restart, the weapon wheel's badge and fitting, and taking off the Chromium W-10's built-in silencer. Silencers went on nine uniques: Gun Nut SMS-01, Unpacked Comshot 12, Final Chapter KVGA-12, Mahi Nipper .38, Chromium W-10, Eris Fresh DSG, Drug Mule KZ-59, Smuggler Gorse 425, CPD Moreland 850.**

## Use

Hold a unique gun and press **F11**. Each press goes one step on: first silencer, second silencer (if the gun has two), off.
It covers 99 of the 130 uniques. The other 31 are on guns that have no silencer.

On the weapon wheel, hold **A** on the gun to fit or remove a silencer. This works once that gun has a silencer of its own:
the first F11 on it adds one (each of two silencers needs its own press). Save the game after that. Jason's and Lucia's guns count separately.

**Chromium W-10** (it comes with a silencer built in): F11 goes built-in one, none, first silencer, second silencer, built-in one.
Taking the built-in one off counts for both characters and is kept in `ModifyUniques.txt`, not in the save.

## Remove

1. In the game, press F11 until the silencer is off on every unique gun you used it on, then save.
2. Close the game and delete `ModifyUniques.asi` and, if it is there, `ModifyUniques.txt` from `%LOCALAPPDATA%\vodka-continued\plugins`.

Without `ModifyUniques.txt` the Chromium W-10 has its built-in silencer again; nothing else depends on it.

## Restore a save backup

The scripts put backups in `ModifyUniques save backups`, next to this folder. Each backup holds two folders: `saves`, and
`plugin` with this mod's installed files.

1. Close the game.
2. In the Vodka-Continued launcher, **Settings > Launcher > Folders** shows where your saves are. Rename the `saves` folder there.
3. Copy the `saves` folder from the backup into its place.

Older backups may also contain a `mod-progress` folder, which you can ignore.

## How it works

A gun's body gets its part slots from its item type. A unique body has a type without slots. The plugin gives it the
standard body's type in the game's memory while the game runs. The read-only check in `check-script` confirmed on
30 December that this would give all 99 uniques a silencer slot. The body's record holds both the
type's number and a pointer to it; the game goes by the pointer. If a part has a list of places it can go (the two
silencers tried have none), its entry for this gun names the unique body while the part is added. For the gun
you see, a unique body brings a fixed list of parts and the game skips all others, so the plugin adds the silencer to
that list (in memory) while it is fitted. No game file is changed. The silencer itself is an
item in your inventory, so the game stores it in the save.

Not known yet: whether each silencer lines up on the other unique bodies.

## Folders

- `plugin`: source, tests and `build.sh` (builds and tests, installs nothing). Uses code and data from Kerosene and VISE (both MIT).
- `update-plugin.ps1`: backs up the saves, checks the copy, then installs the built plugin.
- `tools`: the portable Zig compiler. Delete it if you don't need to build the plugin again.
- `backup-saves.ps1`: only makes a checked backup of the saves and this mod. Close the game first.
- `check-script`: see above.
- `README.txt`: manual install, for players.
- `AGENTS.md`: current state, release steps and rules, for coding agents.
