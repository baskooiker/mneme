"""Prototype of the Mneme three-channel percussion generator.

Three identical channels each hold a set of firing steps in a two-bar, 32-step
pattern. A step is scored on groove, on what the linked channel is playing, and
on a random part that is re-rolled when the density moves. No channel has a
fixed role.
"""
import random

STEPS = 32
FREE, TOGETHER, COUNTER = "independent", "together", "counter"

# Preferred 16ths in one bar, strongest first
STRAIGHT = [
    [0, 8, 4, 12],                  # four on the floor
    [2, 10, 6, 14],                 # offbeats
    [4, 12, 14, 6],                 # backbeat
    [0, 4, 8, 12, 2, 6, 10, 14],    # eighths
    [2, 6, 10, 14, 3, 7, 11, 15],   # offbeat pairs
    [0, 8, 10, 2],                  # half time
]
SYNCOPATED = [
    [0, 6, 3, 8, 14, 11],           # 3+3+2
    [0, 3, 6, 9, 12],               # threes from the one
    [2, 5, 8, 11, 14],              # threes from the offbeat
    [0, 3, 6, 10, 12],              # son clave
    [4, 12, 7, 15],                 # pushed backbeat
    [3, 11, 6, 14],                 # late offbeats
]

ROLL = 0.22          # size of the re-rolled random part, the same in both bars
BAR_ROLL = 0.08      # extra random part that makes bar 2 differ from bar 1
LINK = 1.5           # pull towards, or push away from, the linked channel
SWAP_MARGIN = 0.15   # a hit only moves if the new step is this much better
SWAPS_PER_BAR = 1


def style_weight(style, step):
    s = step % 16
    if s in style:
        return 1.0 - 0.05 * style.index(s)
    return 0.35 if s % 2 == 0 else 0.2


class Channel:
    def __init__(self, rng):
        self.rng = rng
        self.straight = self.syncopated = 0
        self.roll = [0.0] * STEPS
        self.hits = set()
        self.falling = False
        for s in range(16):
            self.reroll(s)

    def reroll(self, step):
        """New random part for one 16th, in both bars unless a hit holds it."""
        value = self.rng.uniform(-ROLL, ROLL)
        for s in (step % 16, step % 16 + 16):
            if s not in self.hits:
                self.roll[s] = value + self.rng.uniform(-BAR_ROLL, BAR_ROLL)


class Gates:
    def __init__(self, seed=1):
        self.rng = random.Random(seed)
        self.channels = [Channel(self.rng) for _ in range(3)]
        self.groove = 0.0          # 0 straight, 1 syncopated
        self.pair, self.relation = (0, 1), FREE
        self.deal()

    def deal(self):
        """Hand out styles without repeats, so any channel can get any role."""
        a, b = (self.rng.sample(range(len(t)), 3) for t in (STRAIGHT, SYNCOPATED))
        for c, x, y in zip(self.channels, a, b):
            c.straight, c.syncopated = x, y

    def deal_one(self, i):
        """Give one channel styles that no channel is using now."""
        c = self.channels[i]
        for name, table in (("straight", STRAIGHT), ("syncopated", SYNCOPATED)):
            used = {getattr(o, name) for o in self.channels}
            setattr(c, name, self.rng.choice([k for k in range(len(table)) if k not in used]))

    def link(self, pair, relation):
        self.pair, self.relation = pair, relation

    def score(self, i, step):
        c = self.channels[i]
        w = ((1 - self.groove) * style_weight(STRAIGHT[c.straight], step)
             + self.groove * style_weight(SYNCOPATED[c.syncopated], step))
        w += c.roll[step]
        lead, follower = self.pair
        if self.relation == TOGETHER and i == follower:
            if step in self.accents(lead):
                w += LINK
        elif self.relation == COUNTER and i in self.pair:
            if step in self.channels[lead if i == follower else follower].hits:
                w -= LINK
        return w

    def accents(self, i):
        """The stronger half of a channel's hits."""
        hits = self.channels[i].hits
        ranked = sorted(hits, key=lambda s: self.score(i, s), reverse=True)
        return set(ranked[:(len(hits) + 1) // 2])

    def set_density(self, i, count):
        """Add or drop hits. The hits that stay never move.

        Turning up after turning down deals a new style, so the pattern that
        comes back is not the one that left.
        """
        c = self.channels[i]
        if count == len(c.hits):
            return
        rising = count > len(c.hits)
        while len(c.hits) > count:
            c.hits.remove(min(c.hits, key=lambda s: self.score(i, s)))
        for s in range(16):
            c.reroll(s)
        if len(c.hits) < count and c.falling:
            self.deal_one(i)
        while len(c.hits) < count:
            free = [s for s in range(STEPS) if s not in c.hits]
            c.hits.add(max(free, key=lambda s: self.score(i, s)))
        c.falling = not rising

    def bar(self):
        """Once per bar: move at most a couple of hits to better steps."""
        for i, c in enumerate(self.channels):
            c.reroll(self.rng.randrange(16))
            for _ in range(SWAPS_PER_BAR):
                free = [s for s in range(STEPS) if s not in c.hits]
                if not free or not c.hits:
                    break
                worst = min(c.hits, key=lambda s: self.score(i, s))
                best = max(free, key=lambda s: self.score(i, s))
                if self.score(i, best) - self.score(i, worst) < SWAP_MARGIN:
                    break
                c.hits.remove(worst)
                c.hits.add(best)
