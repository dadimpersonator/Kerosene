# Cat Bones (Kerosene addon)

Lists every bone of a cat's skeleton (or any ped's), for the cat ears and tail research in
[research/animals/CAT_EARS.md](../../research/animals/CAT_EARS.md). The same dump as Kerosene's lab command `bones`, as
an addon you drop in beside Kerosene. Game build 1.0.2.1 (Xbox Series) only; it reads game memory and changes nothing
but the cats it spawns.

## Install

Copy `CatBones.asi` into the mods folder next to `Kerosene.asi` (Kerosene 0.10.0 or later), then start the game or press
Insert. It shows under **Addons > Cat Bones**.

## Use

| Row | What it does |
|---|---|
| Cat | Domestic Cat, Feral Cat, American Shorthair, Bobcat, Black Bobcat |
| Keep Cat | Leaves the cat standing after the dump (frozen, invincible) so you can look at it |
| Spawn & Dump Cat | Spawns the cat 3 m ahead and writes its bones to a file |
| Dump Every Cat | All five, one after another, each deleted after |
| Delete Kept Cat | Deletes the cat Keep Cat left |
| Dump Ped You Control | The ped you are: become a cat in Kerosene's Model Changer to dump it while it moves |
| Dump Last Spawned Ped | The last ped Kerosene's Ped Spawner made |
| More Name Guesses | Extra bone names to try, separated by spaces |

The files go to `mods\Kerosene\addons\research.cat-bones\bones_<model>.txt`; ViceHook.log gets a summary line per dump
(with any ear or tail names that matched), tagged with the addon.

Each line of a file: bone index, parent, pose slot, x y z in metres from bone 0 in the ped's own frame (x right,
y forward, z up), then the names the game's bone look-up maps to that bone. The ears, named or not, are two short
chains off the head, above it, with x mirrored; the tail is a long chain behind the pelvis.

## Build

- Windows: `build.bat` (Visual Studio 2022 or the Build Tools, "Desktop development with C++").
- Linux: `build.sh` (clang, lld and MinGW-w64; Ubuntu: `apt install clang lld mingw-w64`).

`guards.cpp` holds every read of game memory and every game call, each under `__try` / `__except`, so a bad pointer is an
error line instead of a crash. MSVC builds it with `/EHa`, clang with `-fasync-exceptions`; without either, a faulting
read in the same function isn't caught.
