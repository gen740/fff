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
