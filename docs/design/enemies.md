# Enemies: design choices

Baboo is a game, not a simulation, but it is grounded in real olive baboon
ecology (as the fruit trees are). Every enemy below is a real predator of
baboons in Tanzania, and each mechanic is chosen so that the *right response*
to it differs: run, climb, stand your ground, or watch carefully.

## Health

- The baboon has a health bar. Each successful attack takes a chunk off it.
- Injury is not shown on the baboon: health is HUD-only.
- What happens at zero health (respawn point, lost fruit, ...) is still to
  be decided.

## Speed and stamina

Real top speeds keep the same order as the game, just compressed:
cheetah ~100 km/h > lion ~80 > leopard ~58 > baboon ~45.

| Animal | Game speed | What that forces |
| --- | --- | --- |
| Baboon | trot / gallop (gallop drains the energy bar) | - |
| Leopard | between trot and gallop | trotting isn't enough; galloping escapes, but it can follow up trees |
| Lion | gallop speed | can't be outpaced, only out-lasted to a tree before energy runs out |
| Cheetah | faster than gallop | running fails: stand and display |
| Crocodile | barely leaves the water | a crossing / timing hazard, not a chaser |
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

## Readability

Enemy state matters more than enemy AI. Every enemy shows clear,
animation-first tells for: unaware / stalking / committed (charging) /
tiring / giving up. Sound will add to this later.

## Habitat

Each animal lives where it does in reality, and this also introduces them one
at a time along the level's savannah-to-forest structure:

- **Savannah:** lion, cheetah
- **Forest / woodland, kopjes:** leopard, python
- **Water** (anywhere): crocodile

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
  "giving up" tell), leap, skid, turnaround.

### Leopard

- The olive baboon's main real predator.
- Speed between trot and gallop. **Can climb trees**, and may spawn resting in
  one. Real tell: a tail hanging down from a bough.
- **Can't follow onto thin outer boughs**: leopards are heavy, and baboons
  really do escape them along thin terminal branches. Trees stay a refuge,
  but with rules (get past the fork and out along a bough).
- The display makes it **pause** but not flee (baboons mob leopards; leopards
  back off without panicking). A pause is a window to get away.

### Cheetah

- Fastest; can't climb. Open savannah only.
- **Scared off for good if the display is timed right.** This is the most
  realistic part of the design: cheetahs are timid, avoid fights (an injury
  means starvation), and male baboons are known to chase them away.
- Timing window: cheetahs stalk low, then explode into the sprint. The crouch
  just before the sprint is the window. Display too early and it isn't
  committed yet; too late and you're caught.
- Inverts the player's flight instinct (you can't outrun it, so stand
  your ground), which should make it memorable.

### Crocodile

- Pits become rivers and ponds.
- Real basis: Nile crocodiles take baboons at the water's edge, and baboons
  are visibly nervous when drinking.
- **Barely leaves the water.** The danger is a fast, short ambush lunge from
  the bank, not a slow chase on land.
- Tell: eyes and nostrils at the surface, or a V-shaped ripple.
- To decide: is water swimmable (slow and exposed; real baboons swim
  reluctantly) or simply deadly?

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

## Possible later addition

- **Crowned eagle**: really does take young primates in forest canopies. A
  threat from above that punishes staying high: a counterweight to "trees are
  safe".

## Build order

1. Health bar (HUD reference).
2. Lion: creature design and procedural animation, then the "get to a tree"
   behaviour. This proves out the caught / health rules and the telegraphing.
3. Fierce display action, then the cheetah (the pure timing test).
4. Leopard, python, crocodile (with water).
