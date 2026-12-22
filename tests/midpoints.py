"""Exact halfway cases and perturbations smaller than one decimal ulp of the midpoint."""
from random import Random
rng=Random(740)
for f,b in ((52,1023),(23,127)):
    for e in range(1-b,b+1):
        for m in (rng.randrange(1<<f,2<<f), (2<<f)-1, 0 if e==1-b else 1<<f):
            k=e-f-1
            n=(2*m+1)*(5**(-k) if k<0 else 2**k)
            for delta in (-1,0,1):
                print(str(n*10**25+delta)+'e'+str(min(0,k)-25))

# Exercise decimal prefixes without exponent notation. The first two
# would be double-rounded through binary64, the others fit the fast path.
for text in ("0.50002321600914", "0.50003781914711", "0.50033852458",
             "0.50014975667", "1.00018876791", "1.00029951334"):
    print(text)

# Bracket binary32 midpoints (2m+1) * 2^(e-24) at each decimal scale.
# Integer arithmetic keeps values on either side distinct even when both
# decimals have the same nearest binary64 representation.
rng = Random(1729)
for e in range(-37, 43):
    for places in range(15):
        for i in range(48):
            m = rng.randrange(1 << 23, 1 << 24)
            scaled = (2 * m + 1) * 10**places
            lower = (scaled << max(0, e - 24)) >> max(0, 24 - e)
            for value in (lower, lower + 1):
                s = str(value).zfill(places + 1)
                if places:
                    s = s[:-places] + "." + s[-places:]
                print(("-" if i % 2 else "") + s)
