"""Check that the gate prototype does what the design says."""
from statistics import mean
from gates import COUNTER, FREE, STEPS, TOGETHER, Gates

RUNS = 200


def overlap(g):
    a, b = g.channels[0].hits, g.channels[1].hits
    return len(a & b) / min(len(a), len(b))


for n, m in ((8, 8), (6, 14), (12, 12), (16, 16), (20, 20)):
    row = []
    for rel in (TOGETHER, FREE, COUNTER):
        vals = []
        for seed in range(RUNS):
            g = Gates(seed)
            g.groove = seed % 5 / 4
            g.link((0, 1), rel)
            for i, k in enumerate((n, m, 8)):
                g.set_density(i, k)
            vals.append(overlap(g))
        row.append(f"{rel} {mean(vals):.2f} (min {min(vals):.2f} max {max(vals):.2f})")
    print(f"density {n}/{m}: shared hits:", ", ".join(row))

for rel in (FREE, TOGETHER, COUNTER):
    for channel in (0, 1):
        for low in (0, 4):
            new, same = [], []
            for seed in range(RUNS):
                g = Gates(seed)
                g.groove = seed % 5 / 4
                g.link((0, 1), rel)
                for i in range(3):
                    g.set_density(i, 8)
                before = set(g.channels[channel].hits)
                for k in range(7, low - 1, -1):
                    g.set_density(channel, k)
                survivors = set(g.channels[channel].hits)
                for k in range(low + 1, 9):
                    g.set_density(channel, k)
                after = g.channels[channel].hits
                assert survivors <= after
                new.append(len(after - before))
                same.append(after == before)
            print(f"{rel}, {('lead', 'follower')[channel]}, 8 -> {low} -> 8: "
                  f"{mean(new):.1f} of 8 hits new, identical in {mean(same):.1%}")

for start, end in ((TOGETHER, COUNTER), (COUNTER, TOGETHER)):
    curve = [[] for _ in range(9)]
    for seed in range(RUNS):
        g = Gates(seed)
        g.link((0, 1), start)
        for i in range(3):
            g.set_density(i, 8)
        g.link((0, 1), end)
        for b in range(9):
            curve[b].append(overlap(g))
            g.bar()
    print(f"{start} -> {end}, shared hits per bar:", [round(mean(c), 2) for c in curve])

changes = []
for seed in range(RUNS):
    g = Gates(seed)
    for i in range(3):
        g.set_density(i, 8)
    for _ in range(8):
        g.bar()
    total = 0
    for _ in range(32):
        old = [set(c.hits) for c in g.channels]
        g.bar()
        total += sum(len(c.hits - o) for c, o in zip(g.channels, old))
    changes.append(total / 32)
print(f"steady scene: {mean(changes):.2f} hits move per bar over all three channels")

for groove, seed in ((0, 3), (0, 4), (0.5, 5), (1, 6), (1, 7)):
    for rel in (FREE, TOGETHER, COUNTER):
        g = Gates(seed)
        g.groove = groove
        g.link((0, 1), rel)
        for i, k in enumerate((8, 10, 6)):
            g.set_density(i, k)
        print(f"groove {groove}, {rel}")
        for c in g.channels:
            row = "".join("x" if s in c.hits else "." for s in range(STEPS))
            print("  ", " ".join(row[k:k + 4] for k in range(0, STEPS, 4)))
