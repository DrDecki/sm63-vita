"""A level code made to break the player: hostile.py <seed>. The format is right
(fuzz.c covers the reader), what is in it isn't: huge, tiny or missing numbers,
wrong words, one item a thousand times, cuts on top of each other."""
import random, sys
from make import code
R = random.Random(int(sys.argv[1]))
NUMBERS = ['', '0', '1', '-1', '2', '0.0001', '-0.5', '1e7', '-1e7', '99999999999', 'NaN', 'Infinity', '-0', '32', '300', '-99999', '360', '1e-30', '45', '0x10']
WORDS = ['Right', 'Left', 'Up', 'Down', 'Both', 'none', 'Gold', 'Black', '@Start#', '#', '@silverstar', '%u0000%00%0A', 'a' * 300, '%41' * 200, '%', '%u', 'Kamek%3B%3Dx']
w, h = R.choice([(24, 16), (999, 16), (50, 30), (24, 999), (120, 40)]), 0
w, h = w
t = {}
top = R.randint(h // 2, h - 1)
for x in range(w):
    if R.random() < 0.9:
        for y in range(top, min(h, top + 6)):
            t[x, y] = R.choice([101, 103, 103, R.randint(101, 1023)])
for _ in range(R.choice([0, 20, 2000])):
    t[R.randrange(w), R.randrange(h)] = R.choice([R.randint(101, 760), R.randint(150, 182), 181, 293, 470, 536])


def field():
    r = R.random()
    return str(R.randint(-50, 400)) if r < 0.4 else R.choice(NUMBERS) if r < 0.8 else R.choice(WORDS)


def item(n):
    near = R.random() < 0.8
    x = str(R.randint(0, 900)) if near else field()
    y = str(top * 32 - R.randint(20, 200)) if near else field()
    return ','.join([str(n), x, y] + [field() for _ in range(R.randint(0, 20))])


items = [f'1,{R.randint(0, 600)},{top * 32 - 60},{field()},{field()},{R.choice(WORDS)}'] if R.random() < 0.9 else []
kind = R.random()
if kind < 0.3:
    n = R.randint(2, 145)
    items += [item(n) for _ in range(R.choice([50, 700, 7000]))]
else:
    items += [item(R.randint(0, 150)) for _ in range(R.randint(1, 120))]
if R.random() < 0.3:
    items += [f'43,{R.choice([R.randint(0, w * 32), 64, 65, 96])},0' for _ in range(R.randint(1, 90))]
sys.stdout.write(code(t, w, h, items, R.choice([0, 2, 18, 19, 9999]), R.choice([0, 1, 8, 12, 14, 15, 16, 9999]), R.choice(WORDS)))
