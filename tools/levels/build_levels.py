"""Builds game/levels/level1.txt .. level6.txt (run from the repo root):

    python tools/levels/build_levels.py            # all levels
    python tools/levels/build_levels.py 3 5        # just these

Each level is checked (see levelkit.py) before it's written; the check prints
the gaps and how they're crossed, the big cats' ranges and the trees in them.
The design behind each level is in docs/design/levels.md. The demo level
(game/levels/demo.txt) is hand-made and not built here.

Fruit trees' shapes are seeded by their map cell, so moving one changes its
boughs; where a bough matters (a crossing, a python's perch) the column is
chosen for it: keep it, or re-check with the game's --dump-trees.
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from levelkit import G, Map  # noqa: E402

LEVELS = {}


def level(n):
    def reg(f):
        LEVELS[n] = f
        return f
    return reg


@level(1)
def first_fruit():
    # No enemies, no water: walk, jump, climb, gallop. Two sycamore figs (the
    # easiest climb: a low fork and broad boughs) and a tamarind to finish.
    m = Map(150, title="First fruit", comment="open savannah, no predators")
    m.put(4, 'P')
    m.put(10, 'b'); m.put(15, 'T')
    m.put(22, 'Y')                                   # the first tree, right by the start
    m.put(28, 'r')
    m.ground(34, 47, G - 1)                          # a one-tile rise: hop up
    m.put(37, 'M'); m.put(44, 'b')
    m.kopje(52, 70, G - 2)                           # a two-tile granite step: jump and grab the edge
    m.put(55, 'K'); m.put(62, 'Y'); m.put(68, 'r')  # a fig up on the rise
    m.put(78, 'O'); m.put(85, 'b'); m.put(91, 'r')
    m.note(94, "a long open run: try the gallop")
    m.put(106, 'T')
    m.ground(112, 114, G + 1)                        # a shallow dip
    m.put(121, 'b')
    m.put(128, 'A')                                  # the tamarind: one low bough, then up the trunk
    m.put(136, 'M'); m.put(143, 'T')
    return m


@level(2)
def streams():
    # Water: rivers widen from a hop to a gallop. Then the first predator, a lion
    # on a meadow between a river and a kopje, with a jackalberry (new: tall,
    # with high boughs) to wait it out in and the kopje cliff to climb out of
    # its reach. The fruit beyond the last river is over a galloping jump (or
    # a short, costly swim).
    m = Map(186, title="Across the streams", comment="rivers, and a lion")
    m.put(4, 'P')
    m.put(9, 'b'); m.put(16, 'Y'); m.put(21, 'r')
    m.river(26, 27)                                  # 2: a hop
    m.put(32, 'T'); m.put(40, 'A'); m.put(46, 'M')
    m.river(52, 54)                                  # 3: a jump
    m.put(58, 'b'); m.put(66, 'T'); m.put(72, 'r')
    m.river(80, 83)                                  # 4: a full trotting jump
    # the lion's meadow: from the river to the foot of the kopje
    m.put(88, 'T'); m.put(96, 'J'); m.put(102, 'b')
    m.put(112, 'L')
    m.put(118, 'M'); m.put(125, 'r')
    m.kopje(134, 146, G - 3)                         # kopje: three tiles up, too steep for the lion
    m.put(136, 'K'); m.put(141, 'Y'); m.put(145, 'r')
    m.note(134, "kopje cliff: the lion's range ends here; climb it to escape")
    m.river(150, 155)                                # 6: a galloping jump, or swim
    m.put(160, 'b'); m.put(168, 'Y'); m.put(175, 'T'); m.put(181, 'M')
    return m


@level(3)
def long_grass():
    # The cheetah: a long flat plain with nowhere to climb and no pit, between
    # the last fruit and the start. You can't outrun it; walk at it and display.
    # A lion first (now familiar), on ground with a tree and a river to use.
    m = Map(234, title="The long grass", comment="a lion, then the cheetah plain")
    m.put(4, 'P')
    m.put(9, 'b'); m.put(14, 'Y'); m.put(19, 'r')
    m.river(23, 25)
    m.put(30, 'A'); m.put(36, 'T')
    m.river(40, 41)
    # lion ground, bounded by the two rivers
    m.put(46, 'b'); m.put(50, 'J'); m.put(58, 'M')
    m.put(66, 'L')
    m.put(72, 'r'); m.put(78, 'b')
    m.river(83, 86)
    m.put(91, 'Y'); m.put(98, 'T')
    m.kopje(104, 113, G - 2)                         # a low kopje (cats can hop up this one)
    m.put(106, 'K'); m.put(109, 'A'); m.put(112, 'r')
    m.river(118, 120)
    # the plain: 80 tiles of grass, a baobab and termite mounds, nothing to climb
    m.put(126, 'b'); m.put(135, 'r'); m.put(144, 'O'); m.put(153, 'b'); m.put(160, 'M')
    m.put(168, 'r'); m.put(178, 'C'); m.put(186, 'b'); m.put(194, 'M'); m.put(200, 'r')
    m.note(122, "the plain: no tree, no pit; a cheetah can't be outrun")
    m.river(206, 209)
    m.put(214, 'b'); m.put(221, 'Y'); m.put(228, 'T')
    return m


@level(4)
def crocodile_river():
    # Crocodiles: a croc-free river to remind, then a croc river to gallop
    # over (don't stand on the edge), a lion's meadow with a wide croc river behind it,
    # an island with a tamarind between two croc channels, and a fallen log
    # over a croc river too wide to jump. A second lion guards the far bank.
    m = Map(180, title="Crocodile river", comment="crocodiles")
    m.put(4, 'P')
    m.put(9, 'b'); m.put(14, 'Y'); m.put(18, 'r')
    m.river(22, 25)
    m.put(30, 'A'); m.put(36, 'T'); m.put(41, 'M')
    m.river(46, 51, croc=48)                         # the first croc: 6 wide, gallop it
    m.put(54, 'b'); m.put(60, 'Y'); m.put(66, 'r')
    m.put(74, 'L')
    m.put(81, 'J'); m.put(87, 'M')
    m.river(92, 97, croc=95)                         # again, with the lion behind you
    m.put(100, 'b')
    m.river(104, 109, croc=106)
    m.put(113, 'A')                                  # the island: room for a run-up
    m.note(110, "island: a tamarind between two croc channels")
    m.river(118, 123, croc=120)
    m.put(126, 'r'); m.put(129, 'T')
    m.river(132, 141, croc=141)                      # 10 wide: too far to jump ..
    m.plat(133, 140, G)                              # .. but a fallen log lies across it, at bank height
    m.note(132, "the log: the croc gets under anyone who dawdles on it and bursts up")
    m.put(146, 'Y'); m.put(152, 'b')
    m.put(160, 'L')
    m.put(166, 'J'); m.put(172, 'M')
    return m


@level(5)
def forest_edge():
    # Into the forest: tall Ficus sur trees (new: high crowns, long boughs) and
    # the rock python lying up in them. The savannah half has a lion and a croc
    # river; the first Ficus sur is safe to learn on; pythons are further in.
    m = Map(252, title="The forest edge", comment="into the forest; rock pythons", forest=126)
    m.put(4, 'P')
    m.put(9, 'b'); m.put(14, 'Y'); m.put(19, 'r')
    m.river(24, 27)
    m.put(32, 'T'); m.put(38, 'A'); m.put(44, 'b')
    m.put(52, 'L')
    m.put(60, 'J'); m.put(66, 'M')
    m.kopje(71, 80, G - 3)                           # a kopje the lion can't climb ..
    m.put(73, 'K'); m.put(78, 'r')
    m.river(81, 86, croc=83)                         # .. and a croc river below its far side
    m.put(90, 'b'); m.put(94, 'Y'); m.put(102, 'O'); m.put(110, 'T'); m.put(118, 'r')
    # the forest
    m.put(127, 'f'); m.put(131, 'F'); m.put(134, 'd')
    m.put(140, 'S')                                  # first Ficus sur: no python
    m.put(146, 'f'); m.put(150, 'F')
    m.ground(154, 161, G - 2)                        # a raised bank with a ledge
    m.put(156, 'f'); m.put(159, 'd')
    m.plat(155, 158, 22)
    m.river(164, 169, croc=166)
    m.put(172, 'F'); m.put(175, 'f')
    m.put(184, 'S'); m.put(187, 'R', G - 8)          # the first python: a fork long enough to back off along
    m.put(189, 'd'); m.put(193, 'F'); m.put(197, 'f')
    m.plat(199, 202, 24)
    m.put(206, 'F'); m.put(210, 'd')
    m.put(216, 'F'); m.put(219, 'f')
    m.put(224, 'S'); m.put(220, 'R', G - 8)          # a second, deeper in
    m.put(230, 'F'); m.put(235, 'd'); m.put(240, 'f'); m.put(245, 'F')
    m.vines([129, 144, 158, 177, 196, 213, 233, 243])
    return m


@level(6)
def kopjes_and_rivers():
    # Everything: lion, the great river (crossed on the boughs of the fig and
    # tamarind that lean over it), the cheetah plain, then the forest with a
    # python, a croc river and, at the far end, the leopard. (The first leopard
    # this level used to open with, on the kopje, is gone: the kopje is now a
    # quiet start.)
    m = Map(300, title="Kopjes and rivers", comment="kopjes, rivers and the plain", forest=207)
    m.put(4, 'P')
    m.put(9, 'T'); m.put(14, 'b'); m.put(19, 'r'); m.put(23, 'A'); m.put(29, 'M')
    m.kopje(33, 39, 27)
    m.kopje(40, 53, 25)
    m.kopje(54, 58, 27)
    m.put(35, 'r', 27); m.put(41, 'K', 25); m.put(46, 'J', 25); m.put(52, 'K', 25); m.put(56, 'b', 27)
    m.put(62, 'b')
    m.river(65, 68)
    m.put(72, 'T'); m.put(78, 'Y'); m.put(84, 'r'); m.put(88, 'L'); m.put(93, 'M'); m.put(97, 'b')
    m.river(101, 104)
    # the great river: 11 tiles, too wide to jump even at a gallop; the boughs of
    # the fig and tamarind (columns chosen for them) reach to within a leap
    m.put(108, 'r'); m.put(113, 'b'); m.put(118, 'M')
    m.put(124, 'Y')
    m.river(125, 135, croc=130)
    m.put(136, 'A')
    m.note(125, "the great river: cross on the boughs (--at=8080,1420)")
    m.put(143, 'b'); m.put(151, 'r'); m.put(158, 'O'); m.put(166, 'b'); m.put(172, 'M'); m.put(176, 'C')
    m.put(183, 'r'); m.put(190, 'b'); m.put(196, 'r')
    m.river(201, 204)
    m.put(208, 'f'); m.put(213, 'F'); m.put(216, 'd')
    m.put(218, 'S'); m.put(222, 'R', G - 8)          # all of the fork's near end in the python's reach: back off, or be bitten
    m.put(227, 'f'); m.put(231, 'F')
    m.ground(234, 241, 27)
    m.put(236, 'f', 27); m.put(239, 'd', 27)
    m.plat(235, 238, 22)
    m.river(244, 249, croc=246)
    m.put(252, 'F'); m.put(256, 'f')
    m.put(262, 'J'); m.put(264, 'E'); m.put(259, 'd')
    m.put(270, 'F'); m.put(274, 'f'); m.put(279, 'd')
    m.put(285, 'F')
    m.put(291, 'F'); m.put(295, 'f')
    m.plat(274, 277, 24)
    m.vines([212, 226, 240, 255, 268, 281, 293])
    return m


def main():
    root = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
    which = [int(a) for a in sys.argv[1:]] or sorted(LEVELS)
    for n in which:
        m = LEVELS[n]()
        m.write(os.path.join(root, "game", "levels", "level%d.txt" % n), "level %d" % n)


if __name__ == "__main__":
    main()
