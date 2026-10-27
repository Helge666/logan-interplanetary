; ins: ['in'] outs: ['out']
; float F0P99                init=0.9900000095367432 size=None
; float FM0P99               init=-0.9900000095367432 size=None
; float in                   init=0.0 size=None
; float out                  init=0.0 size=None
    movaps xmm0,XMMWORD PTR F0P99.0
    minps  xmm0,XMMWORD PTR in.0
    movaps XMMWORD PTR out.0,xmm0
    movaps xmm0,XMMWORD PTR FM0P99.0
    maxps  xmm0,XMMWORD PTR out.0
    movaps XMMWORD PTR out.0,xmm0
