# Dynasty Warriors 4 Complete Edition

<a href="https://recomplauncher.com"><picture><source media="(prefers-color-scheme: dark)" srcset="https://recomplauncher.com/assets/press/launcher/badge-light.svg"><img alt="Get it on RecompLauncher" src="https://recomplauncher.com/assets/press/launcher/badge-dark.svg" height="48"></picture></a>

Dynasty Warriors 4, Xtreme Legends and Empires in one native Windows game. No emulator: the games' own code is translated to C++ on
your PC and compiled there, from your own discs.

**No part of the games is in here.** You need your own copy of Dynasty Warriors 4: Xtreme Legends (USA) as an `.iso` or `.chd` file. All of Dynasty
Warriors 4 is on that disc too, so its own disc is not needed. Dynasty Warriors 4: Empires (USA) is optional: it adds Empire Mode, its
officer editor, and the moves and voices of the officers. Dynasty Warriors 2 (USA, a `.cue` with its `.bin`, or an `.iso`) is optional too: it adds DW2 Mode.
So is Samurai Warriors: Xtreme Legends (USA, `.iso` or `.chd`): it adds its 19 characters.

## Thank you

A big thank you to the Musou Warriors discord. Credit to RonHughMan26 and Moni for all the help with bugs, feedback, and great suggestions for the recomp. Thanks to Michael for the inspiration to make it.

## How to install

### [Download DW4-Complete-Edition-Windows-x64.zip](../../releases/latest/download/DW4-Complete-Edition-Windows-x64.zip) (about 100 MB)

That one file is all there is to download, for new and old PCs alike. Everything the setup needs is in it; it does not use the internet.

1. Unpack the zip into a folder of its own (right-click it, **Extract All**).
2. Double-click **Dynasty Warriors 4 Complete Edition**. If Windows asks because the file is from the internet: *Run*, or *More info* and
   *Run anyway*.
3. Drop your disc images, or the folder they are in, onto the window.
4. Choose **SET UP**. Your PC makes the game from your discs. That takes about 1 to 10 minutes and is needed only once.
5. Choose **PLAY**.

Nothing is installed into Windows and no administrator rights are needed. To remove everything, delete the folder (your saves are in
`native\saves`). For an update, close the game, unpack the new zip over the old folder, start
**Dynasty Warriors 4 Complete Edition** again and choose **UPDATE**; your saves and settings stay.

What is new in each version: [CHANGELOG](CHANGELOG.md).

**With RecompLauncher:** the same download works with [RecompLauncher](https://recomplauncher.com). It asks for your discs, makes the game
and starts it, and has the settings on the game's page. Saves are then in `recompdata\saves`, where it can back them up.

**With Steam:** set the game up first. Then, in Steam: *Games*, *Add a Non-Steam Game to My Library*, *Browse*, and choose
**Play DW4 Complete Edition.exe** in the folder of the game. Leave the file where it is. For full screen write `--fullscreen` into the
launch options.

(The green **Code** button gives you only the source code, not the game.)

**What you need:** Windows 10 or 11 (64-bit), a graphics card with Direct3D 12 or Vulkan, 8 GB of memory, 2 GB of free space besides the
discs. The setup makes the game to match your processor; newer ones (Intel since 2013, AMD since 2015) are the fastest. Other versions
of the discs (European, Japanese) do not work, and neither do `.zip` files or other packed images than `.chd`. A `.chd` is unpacked once, which
takes 4 GB more for each.

## What is new

At first the game plays as it did on the PlayStation 2; only the horse whistle and the battle fixes are on already. The rest is up to you, in the game's own option menus:

- **One game:** all modes of the three games from one main menu, with one memory card. It starts right in the menu. No disc swapping, no "load original".
- **Characters of Samurai Warriors (optional, needs your disc of Samurai Warriors: Xtreme Legends):** all 19, in a row of their own on the character select screen, with their own bodies,
  weapons, moves, voices and two costumes each. They keep their own weapons, which grow with experience, and have the effects of their own game.
  Their Musou attacks work as they do there: everybody but the officers slows down, and you can go on with your normal attacks until the gauge is empty.
  In Empires they turn up as free officers, can be recruited or lead a force of their own, and are all in VS MODE.
- **DW2 Mode (optional, needs your disc of Dynasty Warriors 2):** its eight battlefields in Xtreme Legends' main menu, on a timeline from 184 to 234. Each battle opens
  when the one before it is won, and you can fight on either side. The land, castles, gates, water, sky, weather and armies are those of Dynasty Warriors 2, the people
  those of Dynasty Warriors 4. No scenes, just army against army.
- **Bigger battles:** up to 384 soldiers on screen, squads of up to 20, and whole armies that join the fight at once.
- **Picture:** true 16:9, a field of view up to 90 degrees, a higher camera, more view distance, more detail for soldiers and scenery far away, sharper resolution, a texture filter, anti-aliasing, FSR upscaling, vsync on or off, FPS unlock (more than 60 pictures a second at the same game speed), frame skip for slow PCs.
- **Enhanced graphics:** shadows, ambient occlusion, lighting, surfaces, glow, sunbeams, depth of field, colors and anti-aliasing, together or one by one.
- **ReShade:** effects that need depth (ambient occlusion, depth of field, outlines) find a depth buffer in battles, with ReShade's own settings for it.
  To keep the life bars, the map and the messages in front of the effects: copy `DW4CE_HUD.fx` from the folder `reshade` of the download into ReShade's `reshade-shaders\Shaders`,
  switch on **DW4CE HUD 1: remember** and **DW4CE HUD 2: put back** in the game, and drag the first to the top of the list and the second to the bottom. No add-on is needed.
- **Officer Edit:** the models, voices and motions of Empires' editor in Xtreme Legends' own: six models with portraits and the game's own two, twelve voices, the motions of all 42 characters, the two of Fu Xi and Nu Wa, and the plain sword, spear and pike,
  room for 52 officers, and the same ones in every mode.
- **Bodyguard Edit** (Extreme Legends): room for 16 units of bodyguards instead of 4, all on one page.
- **Unique Officers:** over a hundred of the better known generic officers get weapons that suit them, and the most famous a look and portrait of their own. In story cutscenes they keep the weapons they always had.
- **Additional Officers:** the generic officers of every kingdom are playable, with the moves Empires has for them.
- **Sound:** many more sounds at once, so big fights do not cut each other off.
- **Horse whistle:** L3, or up on the D-pad if you prefer it, calls your horse: the one of your harness, else the one you rode last, else a plain one. Hold the button and you get on as soon as it is there.
- **Weapon locks:** a bar that shows who is winning, a camera that circles the two as in Dynasty Warriors 3, and a shockwave from the winner that throws back those around. Three settings, each on its own.
- **Story scenes without black bars,** if you like: they then fill the whole picture.
- **Battle fixes:** mistakes of the original in some attacks are corrected. Kills by the bolt of the lightning orb count for you, the last blow of Xiahou Dun's Musou and Zhang Fei's sixth hit more often,
  Zhou Yu's fourth charge always goes on to its end, the third charge of Sun Quan, Yuan Shao, Yue Ying and Zhu Rong has its element, Lu Bu's Musou ends with a smash on the ground, his and Zhang Fei's shout break a guard, and more.
- **Weapon loot** (Extreme Legends): defeated officers drop weapons with random bonuses, and weapons no longer level up. Each officer leaves one thing, a weapon or what the game drops otherwise. All of them go into one inventory, and everybody can use all of them.
  Under EQUIPMENT you give a weapon up to put one of its bonuses on another. The harder the stage and the difficulty, the better the finds.
- **Rare weapon loot** (Extreme Legends): the 10th and 11th weapons are found the same way, instead of being won by special conditions.
- **Stage difficulty** (Extreme Legends): in Free Mode you choose with left and right how hard a stage is.
- **Bodyguard force** (Extreme Legends): in place of the bodyguards you lead up to six squads. Which soldiers you can choose, how many squads, and whether officers lead them depends on your rank; some kinds have to be earned. With weapon loot on as well, the squads gain levels and carry weapons and items of their own.
  With the order to attack they march the way you face.
  In Empires, up to six squads come on top of your army (a setting of its own).
- **Names and life:** the names and life bars of people near you stay on the screen.
- **Health bars:** as in the original, slim ones as in Dynasty Warriors 2, or one for each squad that shows how many of it are left. Allied soldiers can have them too.
- **Musou pause:** off lets the battle go on while a Musou attack or a True Musou begins, without the turn of the camera.
- **Charge reward:** filling the Musou gauge by hand, from half or less, gives some life and a random bonus for 30 seconds.
- **Smarter CPU:** computer officers have a real parry, and those with a sword go past their fourth blow.
- **Gate walls:** off lets you go in through the gates enemy reinforcements come from, on foot and on a horse.
- **Turn lock:** off lets you turn your attacks the way Empires does.
- **Camera:** turn it with the right stick (up and down can be inverted), or bring it behind you with L1, in the middle of an attack too.
- **Buttons:** the pictures of a PlayStation or an Xbox controller.
- **As it was:** everything above is a setting of its own. With all of them off a battle plays as it does on the disc. (Up to 1.13 there was a switch ORIGINAL GAME for that; whoever had it on starts with everything off.)

## Keys

A game controller works at once. On the keyboard: **W A S D** moves, the arrow keys are the D-pad, **I J K L** is the right stick, the
mouse buttons, **Space**, **E**, **Q**, **R**, **F** and **Shift** are the buttons, **Esc** is Start.

**F5** quick save · **F8** quick load · **F9** report a problem · **F11** full screen (also OPTIONS, GRAPHICS, SYSTEM, and the game remembers it). All settings are in the games' own options; other keyboard keys: `native/saves/keys.ini`.

## When something goes wrong

- **The setup stops:** press **Try again**; what is done already is kept. **Open the log** shows what happened.
- **"This copy was changed":** the image was patched before. An unchanged copy of the disc is needed.
- **The game does not start:** update the driver of your graphics card.
- **Windows blocks it and offers no *Run anyway*:** that is Smart App Control of Windows 11, which refuses every program without a paid
  signature, so also the one your PC has just made.
- **It is slow on an older PC:** keep *Soldiers*, the squad size and *Effects* at their original settings; a lower *Resolution* (GRAPHICS, SYSTEM) helps too.
- **It is slow with the biggest armies:** lower *Soldiers* (GRAPHICS, DETAIL), or raise *CPU power* (GRAPHICS, SYSTEM).

Still wrong? [Tell us here](../../issues/new/choose); the form asks for what is needed. This is young software that has been played on few
PCs so far, so "everything works" is worth a report too, above all with AMD or Intel graphics.

## For the curious

`native/setup.py` makes the game: it reads the discs (`discs.py`), prepares the programs (`game.py`, `mods/`), translates them to C++ and
compiles that with the small compiler in the zip. `native/ps2-native-recomp` is the recompiler and the runtime, with our own code in
`host/dw4ce*.cpp`. The zip has the runtime compiled already; to build all of it from this source, install Git for Windows, CMake, Ninja,
Python and [llvm-mingw](https://github.com/mstorsjo/llvm-mingw), put them on the `PATH` in a file `native/local.sh`, and run
`bash native/setup.sh "D:/My discs"` in Git Bash.

## Credits and licence

See [CREDITS.md](CREDITS.md). MIT, see [LICENSE](LICENSE).

A fan project, not connected with or endorsed by KOEI TECMO or Sony. Dynasty Warriors is a trademark of KOEI TECMO; PlayStation is a
trademark of Sony Interactive Entertainment. Please buy the games.
