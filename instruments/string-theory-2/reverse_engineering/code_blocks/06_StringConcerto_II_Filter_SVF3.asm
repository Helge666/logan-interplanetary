; ins: ['input', 'cutoff', 'resonance'] outs: ['highpass']
; float rez                  init=0.0 size=None
; float f                    init=0.0 size=None
; float lp1                  init=0.0 size=None
; float hp1                  init=0.0 size=None
; float bp1                  init=0.0 size=None
; float multi                init=0.0 size=None
; float x                    init=0.0 size=None
; float x2                   init=0.0 size=None
; float x3                   init=0.0 size=None
; float x5                   init=0.0 size=None
; float x7                   init=0.0 size=None
; float F0P333333            init=0.33333298563957214 size=None
; float F1                   init=1.0 size=None
; float F0P000453515         init=0.00045351500739343464 size=None
; float F3P14159             init=3.141590118408203 size=None
; float F0P0263158           init=0.026315800845623016 size=None
; float F2                   init=2.0 size=None
; float F0P166667            init=0.16666699945926666 size=None
; float F0P00833333          init=0.008333330042660236 size=None
; float F0P000198413         init=0.00019841300672851503 size=None
; float F1eM009              init=9.999999717180685e-10 size=None
; float resonance            init=0.0 size=None
; float cutoff               init=0.0 size=None
; float input                init=0.0 size=None
; float highpass             init=0.0 size=None
    movaps xmm0,XMMWORD PTR F0P333333.0
    movaps XMMWORD PTR multi.0,xmm0
    movaps xmm0,XMMWORD PTR F1.0
    subps  xmm0,XMMWORD PTR resonance.0
    movaps XMMWORD PTR rez.0,xmm0
    movaps xmm0,XMMWORD PTR F0P000453515.0
    maxps  xmm0,XMMWORD PTR cutoff.0
    movaps XMMWORD PTR cutoff.0,xmm0
    movaps xmm0,XMMWORD PTR F1.0
    minps  xmm0,XMMWORD PTR cutoff.0
    movaps XMMWORD PTR cutoff.0,xmm0
    movaps xmm0,XMMWORD PTR cutoff.0
    mulps  xmm0,XMMWORD PTR F0P0263158.0
    movaps xmm1,XMMWORD PTR F3P14159.0
    mulps  xmm1,xmm0
    movaps xmm2,xmm1
    mulps  xmm2,XMMWORD PTR F2.0
    movaps xmm3,xmm2
    mulps  xmm3,XMMWORD PTR F3P14159.0
    movaps XMMWORD PTR x.0,xmm3
    movaps xmm0,XMMWORD PTR x.0
    mulps  xmm0,XMMWORD PTR x.0
    movaps XMMWORD PTR x2.0,xmm0
    movaps xmm0,XMMWORD PTR x2.0
    mulps  xmm0,XMMWORD PTR x.0
    movaps XMMWORD PTR x3.0,xmm0
    movaps xmm0,XMMWORD PTR x3.0
    mulps  xmm0,XMMWORD PTR x2.0
    movaps XMMWORD PTR x5.0,xmm0
    movaps xmm0,XMMWORD PTR x5.0
    mulps  xmm0,XMMWORD PTR x2.0
    movaps XMMWORD PTR x7.0,xmm0
    movaps xmm0,XMMWORD PTR x3.0
    mulps  xmm0,XMMWORD PTR F0P166667.0
    movaps xmm1,XMMWORD PTR x.0
    subps  xmm1,xmm0
    movaps xmm2,XMMWORD PTR x5.0
    mulps  xmm2,XMMWORD PTR F0P00833333.0
    addps  xmm1,xmm2
    movaps xmm2,XMMWORD PTR x7.0
    mulps  xmm2,XMMWORD PTR F0P000198413.0
    subps  xmm1,xmm2
    movaps xmm2,XMMWORD PTR F2.0
    mulps  xmm2,xmm1
    movaps XMMWORD PTR f.0,xmm2
    movaps xmm0,XMMWORD PTR input.0
    addps  xmm0,XMMWORD PTR F1eM009.0
    movaps XMMWORD PTR input.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR bp1.0
    movaps xmm1,XMMWORD PTR lp1.0
    addps  xmm1,xmm0
    movaps XMMWORD PTR lp1.0,xmm1
    movaps xmm0,XMMWORD PTR input.0
    subps  xmm0,XMMWORD PTR lp1.0
    movaps xmm1,XMMWORD PTR rez.0
    mulps  xmm1,XMMWORD PTR bp1.0
    subps  xmm0,xmm1
    movaps XMMWORD PTR hp1.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR hp1.0
    movaps xmm1,xmm0
    addps  xmm1,XMMWORD PTR bp1.0
    movaps XMMWORD PTR bp1.0,xmm1
    movaps xmm0,XMMWORD PTR hp1.0
    movaps XMMWORD PTR highpass.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR bp1.0
    movaps xmm1,XMMWORD PTR lp1.0
    addps  xmm1,xmm0
    movaps XMMWORD PTR lp1.0,xmm1
    movaps xmm0,XMMWORD PTR input.0
    subps  xmm0,XMMWORD PTR lp1.0
    movaps xmm1,XMMWORD PTR rez.0
    mulps  xmm1,XMMWORD PTR bp1.0
    subps  xmm0,xmm1
    movaps XMMWORD PTR hp1.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR hp1.0
    movaps xmm1,xmm0
    addps  xmm1,XMMWORD PTR bp1.0
    movaps XMMWORD PTR bp1.0,xmm1
    movaps xmm0,XMMWORD PTR highpass.0
    addps  xmm0,XMMWORD PTR hp1.0
    movaps XMMWORD PTR highpass.0,xmm0
    movaps xmm0,XMMWORD PTR input.0
    subps  xmm0,XMMWORD PTR F1eM009.0
    movaps XMMWORD PTR input.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR bp1.0
    movaps xmm1,XMMWORD PTR lp1.0
    addps  xmm1,xmm0
    movaps XMMWORD PTR lp1.0,xmm1
    movaps xmm0,XMMWORD PTR input.0
    subps  xmm0,XMMWORD PTR lp1.0
    movaps xmm1,XMMWORD PTR rez.0
    mulps  xmm1,XMMWORD PTR bp1.0
    subps  xmm0,xmm1
    movaps XMMWORD PTR hp1.0,xmm0
    movaps xmm0,XMMWORD PTR f.0
    mulps  xmm0,XMMWORD PTR hp1.0
    movaps xmm1,xmm0
    addps  xmm1,XMMWORD PTR bp1.0
    movaps XMMWORD PTR bp1.0,xmm1
    movaps xmm0,XMMWORD PTR highpass.0
    addps  xmm0,XMMWORD PTR hp1.0
    movaps xmm1,xmm0
    mulps  xmm1,XMMWORD PTR multi.0
    movaps XMMWORD PTR highpass.0,xmm1
