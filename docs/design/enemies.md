# Enemies: design choices

Baboo is a game, not a simulation, but it is grounded in real olive baboon
ecology (as the fruit trees are). Every enemy below is a real predator of
baboons in Tanzania, and each mechanic is chosen so that the *right response*
to it differs: run, climb, stand your ground, or watch carefully.

## Health

- The baboon has a health bar. Each successful attack takes a chunk off it.
- Injury is not shown on the baboon: health is HUD-only. A hit does get a
  momentary reaction, about a second long. The baboon yelps and flinches:
  it crumples, its head snaps back, and it is jolted out of sitting. Then
  it cowers, head ducked and shuddering, with a pain grimace: lips drawn
  back off clenched teeth, eyes squeezed, brow knitted, ears flat.
- **Zero health restarts the level**, as drowning does: fruit, predators,
  health and energy are all reset.
- A hit knocks the baboon away (off a wall or trunk too) with ~0.35 s of
  ignored input, then 1.2 s of immunity.

## Speed and stamina

Real top speeds keep the same order as the game, just compressed:
cheetah ~100 km/h > lion ~80 > leopard ~58 > baboon ~45.

| Animal | Game speed | What that forces |
| --- | --- | --- |
| Baboon | trot / gallop (gallop drains the energy bar) | - |
| Leopard | between trot and gallop | trotting isn't enough; galloping escapes, but it can follow up trees |
| Lion | gallop speed | can't be outpaced, only out-lasted to a tree before energy runs out |
| Cheetah | faster than gallop | running fails: stand and display |
| Crocodile | never leaves the water; outswims the baboon | a crossing / timing hazard, not a chaser |
| Python | very slow | an ambush strike from cover, not a chase |

**Big cats are sprinters, not stayers.** Each cat runs a burst-then-tire
cycle (a real cheetah chase lasts 20-30 s; lions give up after a short dash).
This mirrors the baboon's own gallop energy and keeps chases fair.

## Fierce display (new action)

A dedicated key makes the baboon perform a threat display. It is drawn from
real baboon threat behaviour, which the procedural rig can show:

- the canine "yawn" (mouth wide, canines bared)
- the eyebrow flash (brows raised to expose the pale upper eyelids)
- ground slap / short lunge
- the two-note "wahoo" bark (once there is audio)
- branch shaking when displaying in a tree

To stop it being spammed, the display **costs gallop energy** (and/or has a
cooldown): you can't sprint and display on the same breath. Only some
enemies respect it, so spending energy on it is a real decision.

**As built** (Shift, or X on a pad):

- Costs a quarter of the energy bar (the HUD bar, now labelled "energy",
  has a tick at the cost). Not enough energy: nothing happens and the bar
  flashes.
- Plays for 1.1 s while the baboon holds its ground (input ignored), then
  a 1 s cool-off before the next. Only when standing: on the ground or a
  bough, not climbing or in the air. A hit breaks it off.
- Sequence: a quick gather, a short lunge with one hand raised and slapped
  down (dust), the eyebrow flash (brows up, pale lids shown), then the
  canine yawn with the head thrown up; the shoulder mane bristles
  throughout.
- Enemies read `Baboon::display_threat()`: 1 from the slap to the end of
  the yawn (0.22-1.0 s), the window a timed scare has to land in. The lion
  ignores it, as designed: displaying at a lion only holds you still.
## Readability

Enemy state matters more than enemy AI. Every enemy shows clear,
animation-first tells for: unaware / stalking / committed (charging) /
tiring / giving up. Sound will add to this later.

## Habitat

Each animal lives where it does in reality, and this also introduces them one
at a time along the level's savannah-to-forest structure:

- **Savannah:** lion, cheetah
- **Forest / woodland, kopjes:** leopard, python
- **Water** (anywhere): crocodile. The cats don't swim, so a river is an
  escape from them

## The animals

### Lion

- Mature male with a full mane (lionesses do most real hunting, but the male
  silhouette reads instantly and is the classic image).
- Real basis: lions ambush, chase briefly and lose interest; baboons escape
  lions by climbing.
- Gallop speed with a burst-then-tire stamina cycle. Can't climb. Can't be
  scared.
- **Gives up if the baboon stays up a tree long enough.** Waiting must not be
  dead time: the lion visibly loses interest in stages (pacing below → lying
  down → yawning → walking off). The tree should hold fruit to collect, or a
  canopy route onward, and the wait could be shorter while hidden in the crown.
- Possible late-game twist: Tanzania's Lake Manyara and Tarangire are famous
  for tree-climbing lions.

**Visual design** (`src/lion_rig.cpp`, procedural like the baboon):

- Scale ~120 px per metre: ~1.2 m at the shoulder, ~2.2 m head and body, a
  tail just over half that with a black tuft. Roughly twice the baboon's
  height.
- Dark Serengeti mane (manes darken with age and condition, and females
  prefer darker-maned males): golden at the face, rich brown, near-black
  tips. Shaggy locks that fall back and down and stream back at speed. A
  lighter ruff frames the face.
- Gaits as real cats move: a lateral-sequence walk with the shoulder blades
  rolling up through the back line, a trot, and a rotary double-suspension
  gallop with strong spine flex.
- Heavy limbs and big paws; a long metatarsus with a high hock; a deep chest
  over a tucked waist; a swinging belly pouch.
- Long, straight nose bridge into a square muzzle; hooded amber eyes with the
  pale patch beneath and the dark tear line.
- Poses: stand, sphinx lie-down, yawn (canines shown; this doubles as the
  "giving up" tell), leap, skid, turnaround; hunting adds a stalking crouch
  (belly low, head low and level, shoulder blades up), a snarl (jaw part
  open, ears flat, brow down), panting, and the head raised to watch prey in
  a tree.

**Behaviour** (`src/lion.cpp`, placed with `L` in the level map):

- Keeps to a home range: the ground either side of its start up to a pit or
  a wall it can't hop (it leaps one- and two-tile steps). Crossing a pit gets
  you out of its range; in the demo level the range runs between the two pits, with
  the jackalberry inside it.
- Rests (pacing) until the baboon is within ~820 px and reachable, stops and
  stares (~0.7 s), then stalks low and slow; within ~520 px, or if the baboon
  gallops away, it charges at full speed.
- Charging drains stamina over ~3.6 s (each pounce costs more); then it pants
  and only walks for ~3.5 s.
- Pounces from ~240 px when running (a short spring when close). The claws
  reach from under the chest to just past the nose, up to ~1.5 m above its
  feet: a 0.3 hit with knockback. Jumping over a pounce works. After each
  strike or miss it stands and snarls for ~1.1 s: the window to get away.
- Out of reach (more than ~150 px up, or outside its range): it walks under
  the baboon and watches (~3.5 s), paces below (~3 s), lies down still
  watching, yawns, and after 10 s walks home and ignores the baboon for ~22 s.
  Coming down while it waits brings it straight back.
- Climbing takes about a second to get out of reach, so a baboon that
  starts up the trunk only when the charge starts can still be caught.
### Leopard

- The olive baboon's main real predator.
- Speed between trot and gallop. **Can climb trees**, and may spawn resting in
  one. Real tell: a tail hanging down from a bough.
- **Can't follow onto thin outer boughs**: leopards are heavy, and baboons
  really do escape them along thin terminal branches. Trees stay a refuge,
  but with rules (get past the fork and out along a bough).
- The display makes it **pause** but not flee (baboons mob leopards; leopards
  back off without panicking). A pause is a window to get away.

**Its ground** (demo level, columns 241-297): the forest past the last pit,
with two climbable trees. It lies up in the jackalberry (column 252), the
first tree you meet, so it watches the way through; the tall Ficus sur
(column 279) is the other tree in its range.

**Visual design** (`src/leopard_rig.cpp`, on the shared `CatRig`, checked
against photos):

- A little taller than the baboon and much longer (~0.65 m at the shoulder):
  stocky and low, a long body on short, strong legs with big paws, a heavy
  chest, a thick neck and a broad head carried low.
- Golden coat with open black rosettes (darker tawny inside) over the back
  and flanks; solid spots on the head, neck, legs, rump and the pale lower
  flanks; white throat, belly and whisker pads; small round ears with black
  backs; yellow-green eyes; no tear marks.
- Long, thick tail, spotted, white underneath toward the end, the curled tip
  black on top.
- Poses: the cat gaits, stalk, the pause (crouched back, ears flat,
  snarling), lying up on a fork with the **tail hanging straight down** (the
  tell), and climbing: turned head-up against the trunk, bounding up it.

**Behaviour** (`src/leopard.cpp`, placed with `E` in the level map; it lies up
in the nearest tree):

- Notices the baboon within ~800 px (on its ground or up a tree in its range),
  gets up and stares (~0.8 s), leaps down, stalks, then rushes from ~380 px at
  470 px/s (between the baboon's trot and gallop) for up to 3.5 s and pounces:
  0.3 damage with knockback. Galloping away works if there's room.
- **Climbs**: if the baboon goes up a tree in its range, it runs to the trunk
  and bounds up at 230 px/s (the baboon climbs at 170), swiping at a baboon
  just above it. A slow climber is caught on the trunk.
- **On the fork it keeps to the thick wood** (within 15 px of the trunk) and
  swipes about 120 px out, up to ~190 px above it. Out along a long bough, or
  a tier or two up the crown, the baboon is out of reach: it watches, lies
  down with its tail hanging, and gives up after 12 s (in its own tree it
  stays lying up and ignores the baboon for 12 s; in another tree it leaps
  down and goes home). A baboon on a low bough below the fork is followed
  down the trunk; one within reach of the ground is struck from below.
- **The display** (at its fiercest, facing it, within ~700 px) stops it for
  2.5 s, crouched and snarling; then it presses on regardless for 4 s. Not
  while it's lying up or in mid-pounce.

### Cheetah

- Fastest; can't climb. Open savannah only.
- **Scared off if the display is timed right.** This is the most
  realistic part of the design: cheetahs are timid, avoid fights (an injury
  means starvation), and male baboons are known to chase them away.
- Timing window: cheetahs stalk low, then explode into the sprint. The window
  is just before the sprint, and only from close up. Display too early or too
  far off and it isn't impressed; too late and you're caught.
- Inverts the player's flight instinct (you can't outrun it, so stand
  your ground), which should make it memorable.

**Its ground** (demo level, columns 130-193): a 64-tile (~4,100 px) flat, open
plain after the tamarind, bounded by a 4-tile pit at each end (rivers for the
crocodile later) and with nothing to climb or jump up onto: bushes, rocks and
termite mounds only. Crossing it at a gallop takes ~7 s and most of the
energy bar, so running is not an answer in the middle of it; the pits only
help near the ends.

**Visual design** (`src/cheetah_rig.cpp`; the body and gaits are shared with
the lion through `BigCat` / `CatRig`, checked against photos):

- About two thirds of the lion's height: ~0.8 m at the shoulder, with long,
  thin legs, a level back, a deep chest over a greyhound waist, and a small,
  round head on a slim neck, carried low.
- Golden coat with solid black spots (not rosettes) spaced about their own
  width apart over the body, legs, shoulder, thigh and neck; cream belly; a
  white throat, chin and muzzle; bold black tear marks from the eye to the
  mouth corner; small, wide-set ears with black backs.
- Long tail, hanging low with an upturned tip: spotted near the root, black
  rings in the last third, white tip.
- Gallop with a longer stride and more spine flex than the lion. Poses: lying
  on watch, the stalking crouch, the set (haunches gathered, tail tip
  twitching), panting, a hiss with ears flat, and a bolt with the tail low.

**Behaviour** (`src/cheetah.cpp`, placed with `C` in the level map):

- Lies on watch in the middle of the plain. Notices the baboon within
  ~1,250 px, stares (~0.6 s), then stalks low and slow.
- Within ~850 px it stops and **sets**: gathered to sprint, but still too far
  off to scare. If the baboon keeps its distance it springs after 1.5 s; if the
  baboon bolts, after 0.3 s. It has to be walked up to.
- Within 560 px its nerve goes and it **wavers**: it rears up out of the crouch
  with a hiss and a stomp that kicks up dust (real cheetahs bluff like this).
  That's the cue. It springs 0.6 s later regardless.
- Sprints at 1,050 px/s (the baboon gallops at 600) for up to 4 s. A swipe
  that trips the prey does 0.25 with knockback; then it snarls for ~0.9 s and,
  if it still has the legs, sets again: another chance to scare it.
- **The display**, at its fiercest (0.22-1.0 s into the display) and facing
  it from within 560 px:
  - during the set, or the first 0.15 s of the sprint: it hisses, bolts for
    the far end of its range (leaping the pit) and leaves;
  - while it's only stalking (too early): it hesitates ~0.7 s, ears back, then
    carries on;
  - from further off, or later in the sprint: no effect.
- **How it plays**: walk straight at it while it gathers itself, and display
  the moment it rears up. The display takes 0.22 s to reach its fiercest, so
  there is about half a second to press it. Standing off and displaying
  doesn't work. Boldness wins, as with real baboons.
- **Tuned with a bot** (`src/cheetah_bot.h`) that sees the cheetah only after
  a human reaction time, which varies, with some slow lapses. Share of first
  meetings on level 3 where it scared the cheetah off unhurt (60 each):

  | How it plays | Mean reaction | Unhurt |
  |---|---|---|
  | Trots in, displays on the waver | 0.25 s | 100% |
  | | 0.30 s | 96% |
  | | 0.36 s | 95% |
  | | 0.42 s | 86% |
  | Same, but gallops in once it sets | 0.30 s | 95% |
  | Trots in, judges the distance by eye | 0.30 s | 95% |
  | Stops when it gets up, trots in once it sets | 0.30 s | 96% |
  | Displays while it's stalking, then again on the waver | 0.30 s | 65% |
  | Displays as soon as it sets | 0.30 s | 0% |
  | Stands its ground and displays | 0.30 s | 0% |

  Before this tuning every one of these scared it off unhurt every time.
  Rerun from `game/` with `godot --headless --fixed-fps 60 -- --level=3
  --start=130 --no-lions --demo=cheetah-bot --bot-style=bold
  --bot-react=0.3`. `--cheetah-tune=waver_time:0.5,..` tries other values.
- **It comes back**, lying up at its usual spot, when the baboon respawns.
  Otherwise it stays away long enough to trot clear of the plain with time to
  spare (1.5 times the trot across its range, at least 30 s), and then
  returns only while its spot is off screen and beyond its notice range.
- A spent sprint leaves it lying down panting for ~6 s; then it backs off and
  stalks again. Out of reach (outside its range) for half a second, it watches
  the edge, then goes home.

### Crocodile

- Real basis: Nile crocodiles take baboons at the water's edge, and baboons
  are visibly nervous when drinking.
- **Never leaves the water.** The danger is a fast, short lunge from the
  river at the bank, and the water itself, not a chase on land.
- Crocodiles are a major threat. Swimming should still give a small chance
  of escape after misjudging a jump into a pit.

**As built:**

- **Only the head and neck are ever seen.** A crocodile drawn whole at
  the baboon's scale would never fit a river the baboon can jump, and a
  small one looks like a toy. So the head is drawn at a big crocodile's
  scale, and the body hangs down behind it into the murk (and under the
  banks), its length left to the imagination. A shader turns everything
  below the surface into a dark shape that dissolves with depth and toward
  the tail.
- Looks, from reference photos: a long, deep wedge of a skull. The eye is
  small and hooded, set under a bony brow with the lid cutting straight
  across it (a round, bright eye looks comic). The jaw line is wavy and curls
  up behind the eye, with a few big uneven teeth outside it and a notch for
  the lower jaw's fourth tooth. Raised nostrils, pebbled neck, keeled armour
  on the nape and back; muddy olive, wet along the top edges. No legs are
  drawn: in the water they're folded back out of sight.
- 'N' markers in the map put one in the river below. There are crocodiles in
  the river between the plain and the forest (widened to 6 columns) and the
  forest river. The first three rivers have none, so swimming (and escaping
  cats into the water) is learnt safely first.
- **Lurking:** only the eyes and nostrils above the surface, drifting along
  the river. It hardly ever blinks, and sits lower once it has seen you. With a baboon within ~500 px of the river it shadows it,
  heading for the nearer bank. It turns round by sinking out of sight and
  coming back up facing the other way.
- **Bank lunge:** a baboon within ~120 px of the edge of a low bank (one no
  more than ~130 px above the water) sets it off. Tell: the eyes sink and
  narrow, it draws back, and rings spread from its head (0.4 s).
  Then it rears up out of the water over the edge, jaws wide, and snaps:
  0.35 health and the baboon is thrown back up the bank. Walking to the edge
  and stopping gets you bitten. A galloping jump is past before the jaws
  arrive. A high bank (the forest river's left bank) is out of reach.
- **Under a log:** a baboon out on a log (a one-way platform at bank height)
  over its river draws it underneath. It lines its lunge up on where the
  baboon stands, then gives the same tell and bursts up out of open water.
  A brisk trot across draws a lunge that falls behind you. Stopping on the
  log gets you bitten (level 4).
- **In the water:** after a short reaction (0.4 s if it was watching, 0.8 s
  if not) it swims after a baboon in its river, faster than the baboon can
  swim. Close in, a short tell (0.3 s), a lurch and a snap,
  aimed most of the way to where the swimmer is heading. If that lands it
  is a **death roll**: the baboon is dragged under in its jaws and drowns,
  which restarts the level. Displays don't scare it.
- **The escape:** misjudge a jump and get straight out (swim hard for the
  nearer bank and climb out), and you usually make it. A turn, a
  missed snap or a lunge still in progress all buy time. Snapped at while
  hauling out, the baboon is nipped (0.35 health) but not held.
- **Tuned with a bot** (`src/croc_bot.h`) that falls in over and over, sees
  things only after a reaction time (0.3 s on average) and tries to get out in
  one of several ways. The aim is that getting straight out usually works but
  may cost health, and that every second in the water makes it worse. Before,
  a snap at a baboon hauling out did nothing, and one at a baboon swimming
  toward the jaws closed behind it, so long swims were safer than short ones.
  Taken, over 2400 falls: making straight for a bank about 1 in 3 (as
  before); 2-3 s in the water 85% (was 68%); over 3 s 63% (was 39%). Snapped
  at but unhurt: under 1% (was 16%). Run it with `--headless --fixed-fps 60 --
  --level=4 --bot-croc=0 --demo=croc-bot --no-lions`;
  `--croc-tune=bite_lead:0.5,..` tries other values.

### Water and swimming (done, before the crocodile)

- The pits are rivers: '~' cells fill their lower rows. The surface sits a
  little below the banks, and the murky water is drawn in front of the
  baboon, so it is half hidden.
- **Baboons swim, slowly and reluctantly.** The baboon dog-paddles at about a
  third of trotting speed, body flat with the head out. Swimming drains
  energy (a full bar lasts about 5 s) with no regen in the water.
- **Getting out:** no jumping out of the water. Swim into the side and climb
  out: a low bank is hauled over (from the water the arms reach a little
  higher than on land), and a high one is clung to and climbed like any wall.
  Climbing back down a bank into the river puts you back in the water.
- **Out of energy, the baboon drowns.** Scrabbling, it goes under, and after
  about 1.5 s the level starts again: fruit, predators, health and energy are
  all reset. (If the last fruit is already gathered the level is won, and it
  just goes back to the bank.)
- **Big cats don't swim** (true of the African big cats; it's tigers that
  take to water easily). A swimming baboon is out of their reach, so a river
  is an escape from a cat. It waits on the bank, though, and the energy
  bar is running down.

### Python (African rock python)

- Very slow; in trees; climbs; can't be scared; hard to see.
- Real basis: mainly a ground and water-edge ambusher, but climbs; predation
  on baboons is documented, if rare. Baboons alarm-call and mob snakes when
  they spot them.
- Threat is **a strike from cover**, not a chase.
- **Hard to see, but never invisible.** Subtle but readable on a second look:
  tongue flick, a coil shifting, a leaf moving without wind.
- **The baboon notices**: when one is near, the baboon pauses, stares and
  barks. That's realistic and teaches the player to watch the character.

**As built:**

- Looks, from reference photos: a heavy body (as deep as the baboon's), olive-
  brown with dark saddle blotches rimmed in pale gold over the back, smaller
  dark spots low on the flank, a pale belly; the head barely wider than the
  neck, with a dark spearhead on the crown, a thin pale line from the snout
  over the eye, a dark band from the eye back to the jaw, a dark wedge under
  the eye, pale lips with heat pits, and a slit pupil. About 4.5 m long.
- **Lies up along a bough**, the forebody stretched along it toward the
  trunk and the rest draped off the outer end in a hanging loop, the tail
  tucked under. 'R' markers in the map put one on the nearest bough, draped
  off its end nearer the marker. One per level, each on a fruit-bearing bough
  of the tall Ficus sur where the forest begins, so it guards fruit.
- **Hard to see:** it lies still in the leaves, a few of the tree's leaves
  hanging over it (they stir when it moves). The tells: a tongue flick now and
  then, the loop slowly shifting.
- **The baboon spots it first** (about 520 px away): it stops sitting, stares
  at it (head turned up or down to it, if it's ahead) and gives the two-note
  alarm bark, mouth open and brows flashed, again every few seconds.
- **Raises the S** at about 380 px: the forebody lifted in a striking S, the
  head following the baboon, the tongue flicking often.
- **Strikes** at a baboon within about 240 px of where the forebody leaves
  the bough. The tell: the S draws tighter for 0.6 s. Then it is committed,
  and lunges, jaws wide, where the baboon will be. The jaws reach about
  245 px. A bite is 0.3 health, and tears the baboon off the bough (or the
  trunk). It can't be scared, and it never leaves its bough.
- **Baiting:** edge into range, skip back at the tell and the strike falls
  short. Then it draws back (0.85 s), gathers itself (1.1 s) and must give the
  tell again (0.6 s): about 2.7 s in all from the miss to the next bite, the
  window to get past it, or to its fruit, and back.
- **Tuned with a bot** that plays the bait-and-grab with human failings: a
  reaction time, hesitation before each move, misjudged distances, the odd
  mistimed jump (`src/python_bot.h`). The aim is that knowing the trick is
  what matters, not fast hands:

  | Player | Fruit, unhurt |
  | --- | --- |
  | average (reacts in 0.3 s, hesitates 0.25 s) | over 90% |
  | slow (0.4 s, hesitates 0.4 s) | 75-90%, by tree |
  | skips the bait and rushes up | never |
  | stops dead at the tell, without backing off | never |

  Before this (a 0.4 s tell, a 2 s window) the average player hardly ever
  got away unhurt. Rerun it after changing the python, or a tree it lies in:
  `godot --headless --fixed-fps 60 --path game -- --level=5
  --demo=python-bot --bot-python=0`. `--python-tune=draw_time:0.5,..` tries
  other values without a rebuild.
- **The perch matters as much as the timing.** The way up to it (the fork)
  needs a stretch out of its reach to back off along: the fork's far end at
  least 300 px from where the forebody leaves the bough. Its near end must be
  well inside the reach, under 200 px, or a baboon can stop at the edge and
  let every strike fall short. The bot prints the
  distances. Drape it off the bough's outer end: off the trunk end, it covers
  the whole fork and can't be baited at all.

## Possible later addition

- **Crowned eagle**: really does take young primates in forest canopies. A
  threat from above that punishes staying high: a counterweight to "trees are
  safe".

## Build order

1. Health bar (HUD reference).
2. Lion: creature design and procedural animation, then the "get to a tree"
   behaviour. This proves out the caught / health rules and the telegraphing.
   (Done: first pass, tuning values above.)
3. Fierce display action (done), then the cheetah (done: the pure timing test).
4. Leopard (done), then water and swimming (done), crocodile (done), python (done).
