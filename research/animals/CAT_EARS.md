# Cat ears and tail (research)

The idea: cat ears and a cat tail worn by Jason or Lucia, made from the game's own cats. Kerosene can't make a new
clothing item or copy a mesh, so the plan is a "donor cat":

- a cat ped, hidden from the world (no collision, no AI), attached to the player's head bone (ATTACH_ENTITY_TO_ENTITY):
  the attach offset and rotation are the Position controls;
- Body Shape's pose hook (bodyshape.cpp) extended to that cat's skeleton: every bone but the ears scaled to ~0, so the
  rest of the cat folds away inside the head. Ear bone scale is the Size control; one slider drives both ears, the
  left/right values mirrored (a mesh can't be copied and flipped, and a negative scale turns a mesh inside out);
- a second donor cat at the hips with everything but the tail folded away. Its idle animation may sway the tail;
- nothing in the save: the cats are script entities, made again from Kerosene's own ini after a load (as Body Shape).

## Step 1: what bones the cats have

Everything depends on the cat rig having separate ear and tail bones. `lab.run`:

    bones cats

spawns each cat model (domestic, feral, American shorthair, both bobcats) 3 m ahead, frozen, and writes
`<mods>\Kerosene\lab\bones_<model>.txt`, then deletes it. `bones MODEL` keeps the ped as `$ped`; `bones me` / `bones $ped`
dump a ped that's already there. Extra words after the target are more name guesses (`bones $ped skel_l_ear_a`).

Each line: index, parent, pose slot, x y z in metres from bone 0 in the cat's own frame (x right, y forward, z up), and
the names the game's own bone look-up (0x000746E0, joaat of the name) maps to that bone. GTA VI keeps no name list
Kerosene knows of, so names come from a few thousand guesses (skel_/ch_/fb_/facial_ prefixes, ear/tail/neck/spine,
numbered and sided). The dump also probes the skeleton data for a table of name strings and says where if it finds one.

Ears without a name still show by position: two short chains whose parent is the head (or a neck/head bone), above
and behind it, with x mirrored (one side +x, the other -x). The tail is a long chain behind the pelvis.

ViceHook.log gets `bodyshape: bones of ...` with the counts and the file, and every guessed ear/tail name that hit.

## Not known yet

- whether the cats have ear bones at all (if the ears are skinned to the head bone only, they can't be split off);
- how much of the ear's base is weighted to the head bone (the head can't go fully to 0 then: some fur would show);
- whether the pose hook sees an attached ped's skeleton every frame (an attached, frozen ped may be posed less often);
- shadows, LOD fade with distance, first person, and cutscenes with the cats attached.

## Worn Parts (in Kerosene, src/parts.cpp)

Wardrobe > Body Shape's neighbour **Worn Parts** puts cat ears (skel_head) or a cat tail (skel_pelvis) on the player:
a donor cat is spawned, attached to the bone, and Body Shape's pose hook folds every bone of the donor except the ear
chains (facial_l/r_ear1 and below) or the tail (SKEL_Tail0 and below) to a point at the anchor, with scale 1e-4. Size is
one value for both ears (mirrored), Spread and Tilt open them sideways. Settings are in `parts.ini`; nothing is written
to the save, and the parts come back when a save loads. Donors are named in the env var KEROSENE_PARTS_DONORS so an
Insert reload deletes the old ones.

The pose hook now chains: if another mod (Heavy Weight) hooked the pose routine first, Kerosene hooks on top of its jump
and logs `bodyshape: ... chained`. Heavy Weight's own installer isn't chain-aware yet, so load Heavy Weight first.

### Building on Linux

`build.sh` needs llvm-mingw (LLVM_MINGW=folder). `-Xclang -fasync-exceptions` gives MSVC's __except semantics (a fault
inside the same function is caught); clang crashes with it when C++ exception cleanups are present, so the build is
`-fno-exceptions`, and libc++ (not libstdc++, which turns `__try` into `if (true)`).
