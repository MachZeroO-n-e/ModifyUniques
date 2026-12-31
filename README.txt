MODIFYUNIQUES 0.8.9
===================

Put silencers on unique weapons in GTA VI story mode while keeping their
unique look. It works on 99 of the game's 130 unique weapons, for both Jason
and Lucia. (In the game, silencers are called suppressors.)

This mod is for Vodka-Continued only.

The mod works in memory while the game runs. It does not change any game files.


WHAT YOU NEED
-------------

- Vodka-Continued, with GTA VI version 1.0.2.1 (Xbox build). The mod does not
  load on any other game version.
- VISE installed in Vodka-Continued. Tested with VISE 0.9.7 and 1.2.2.
- The file ModifyUniques.asi. It comes with the mod's download. In the full
  project folder it is in plugin\out once the mod has been built.


MANUAL INSTALL
--------------

1. Close the game completely.

2. Optional: back up your saves. In the Vodka-Continued launcher, Settings >
   Launcher > Folders shows where they are. Copy that folder somewhere safe.

3. Open the VISE plugins folder. Press Windows + R, paste this and press Enter:

       %LOCALAPPDATA%\vodka-continued\plugins

   If your copy of Vodka-Continued is somewhere else, open the "plugins"
   folder there instead.

4. Copy ModifyUniques.asi into that folder. Put it directly in "plugins",
   not in a subfolder.

5. Start the game and load your save.

To check that it loaded, open vise.log in the Vodka-Continued folder and look
for this line:

       [ModifyUniques] 0.8.9 loaded

To update, close the game and replace ModifyUniques.asi with the new one.


HOW TO USE IT
-------------

1. Hold a unique weapon and press F11. This adds a silencer and puts it on.
   Each further press goes one step on: the second silencer (if that weapon
   has two), then no silencer.

2. SAVE THE GAME. The silencer is stored in your save. If you quit without
   saving, it will be gone next time.

3. After that, you can also put it on or take it off from the weapon wheel:
   hold A on the weapon. The wheel only works once F11 has been used on that
   weapon.

Jason and Lucia have separate weapons, so do this once for each of them.

Chromium W-10: this one comes with a silencer built in. F11 takes it off, then
goes through the two regular silencers, then puts the original back. Taking it
off counts for both characters. It is remembered in ModifyUniques.txt, which
the mod creates in the plugins folder.


WHICH WEAPONS WORK
------------------

Unique versions of these weapons:

  Duke 1922                           Hawk & Little Mediator
  Girardi ES9                         Hillinger M306 TMR
  Girardi ES18                        Wortham W-14
  Klose K17                           Wortham W-22
  Klose K17 MCD                       Fortune & Son Gorse 425
  Schlamm DRX                         Fortune & Son Moreland 850
  Scorpio Nipper .38                  Girardi AZ1200
  Deever Tech DSG                     Girardi Super400
  Schlamm DW-9                        Girardi Verro
  Vom Feuer VF5                       Goodwin Comshot 12
  Vom Feuer VF5C                      Kozlov KVGA-12
  Wortham W-10                        Mason & Keen Longshot
  Zhang Wu Type 9                     Fairview FF-50
  AdB FRA                             Fairview FF-SR
  Duke 556                            Fortune & Son Laird 350
  Hillinger Heathen                   Shrewsbury SM-69
  Kozlov Hind                         Shrewsbury SMS-01
  Kozlov KZ-59                        Goodwin LMG 6
  Vom Feuer VF-G1

The other 31 uniques are not supported, because the game has no silencer for
them. They include the unique revolvers, sawed-offs, knives and bats.

Tried in the game so far: Gun Nut SMS-01, Unpacked Comshot 12, Final Chapter
KVGA-12, Mahi Nipper .38, Chromium W-10, Eris Fresh DSG, Drug Mule KZ-59,
Smuggler Gorse 425 and CPD Moreland 850. On the others, the silencer might not
line up perfectly with the barrel.


UNINSTALL
---------

1. In the game, take the silencers off all your unique weapons, as both Jason
   and Lucia, and save.
2. Close the game.
3. Delete ModifyUniques.asi from the plugins folder, and ModifyUniques.txt if
   it is there.

Keep the mod installed as long as a save has a silencer on a unique weapon.
Loading such a save without the mod has not been tested.


MADE WITH AI ASSISTANCE
-----------------------

This mod was created with the help of AI. The code, the automated tests and the
documentation, including this file, were written with Claude, an AI assistant
made by Anthropic. The mod's author came up with the idea, directed the work
and tested the mod in the real game.

Use it at your own risk, and keep a backup of your saves.


CREDITS
-------

- Kerosene, by ACDevkit and the Kerosene contributors: weapon data and the
  method for adding weapon parts (MIT license, see LICENSE-Kerosene.txt).
- VISE, by letilav0: the plugin system this mod runs on (MIT license, see
  LICENSE-VISE.txt).

If you share this mod, include both license files with it.

This is an unofficial fan project. It is not affiliated with or endorsed by
Rockstar Games or Take-Two Interactive.
