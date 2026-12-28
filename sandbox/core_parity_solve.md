# Some helpful notes

## Solving for the core parity blocks

Ignoring shifts for now.
Reminder that everything below is done over GF(2), so you should remember these two quirks about GF(2):
1. Addition and subtraction do the same thing. For example, Something like p1 = s0 - p0 is actually the same thing as p1 = s0 + p0. It is not a mistake.
2. Addition (and, by quirk 1, therefore subtraction as well ) is the same as XOR. That means adding something to that same thing equals zero. For example, p0 + p0 = 0.

### BG1

```
s0 = p0 + p1
s1 = p0 + p1 + p2 <- we don't need this
s2 = p2 + p3
s3 = p0 + p3

s0 + s1 + s2 + s3 = p0 + p1 + p0 + p1 + p2 + p2 + p3 + p0 + p3
s0 + s1 + s2 + s3 = p0 <- everything but p0 cancels out (see quirk 2)

p1 = s0 + p0
p3 = s3 + p0
p2 = s2 + p3
```

### BG2

```
s0 = p0 + p1
s1 = p1 + p2
s2 = p0 + p2 + p3 <- we don't need this
s3 = p0 + p3

s0 + s1 + s2 + s3 = p0 + p1 + p1 + p2 + p0 + p2 + p3 + p0 + p3
s0 + s1 + s2 + s3 = p0 <- everything but p0 cancels out (see quirk 2)

p1 = s0 + p0
p3 = s3 + p0
p2 = s1 + p1
```

Therefore, solving for p0, p1, and p3 is the same in BG1 and BG2, but solving for p2 is not.
