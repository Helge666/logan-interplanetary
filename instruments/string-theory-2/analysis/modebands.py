import numpy as np, sys
sys.path.insert(0,".")
from ab_bands import bands, CENTERS
segs={"O":(1.0,4.2),"ACC":(6.4,9.6),"SOLO":(11.4,14.8),"ORCH":(16.6,20.3),"ORGAN":(22.4,26.4)}
B={k:bands("../../../../research/string-theory-2/audio/Cello_w_ensemble_variations.wav",*v) for k,v in segs.items()}
ref=B["ACC"].max()
print("band Hz      "+" ".join(f"{c:6.0f}" for c in CENTERS))
for k,v in B.items():
    print(f"{k:6s} abs  "+" ".join(f"{x-ref:6.1f}" for x in v))
print()
for k in ("O","SOLO","ORCH","ORGAN"):
    d=B[k]-B["ACC"]
    print(f"{k:6s}-ACC "+" ".join(f"{x:6.1f}" for x in d))
