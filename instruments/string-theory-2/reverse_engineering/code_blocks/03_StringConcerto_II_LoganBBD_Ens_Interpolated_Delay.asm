; ins: ['in', 'delay'] outs: ['out']
; float smIntVarTemp         init=0.0 size=None
; int   smIntVarArrayIndex   init=0 size=None
; float smIntVarZero         init=0.0 size=None
; float index                init=0.0 size=None
; float intdelay             init=0.0 size=None
; float frac                 init=0.0 size=None
; float temp1                init=0.0 size=None
; float temp2                init=0.0 size=None
; float out1                 init=0.0 size=None
; float memmax               init=249.0 size=None
; float MAXDELAY             init=250.0 size=None
; float F0P499999            init=0.4999989867210388 size=None
; float F1                   init=1.0 size=None
; float F0                   init=0.0 size=None
; array mem                  init=None size=250
; float in                   init=0.0 size=None
; float delay                init=0.0 size=None
; float out                  init=0.0 size=None
    movaps xmm0,XMMWORD PTR index.0
    maxps  xmm0,XMMWORD PTR smIntVarZero.0
    minps  xmm0,XMMWORD PTR memmax.0
    movaps XMMWORD PTR smIntVarTemp.0,xmm0
    fld    DWORD PTR smIntVarTemp.0
    fistp  DWORD PTR smIntVarArrayIndex.0
    fld    DWORD PTR smIntVarTemp.1
    fistp  DWORD PTR smIntVarArrayIndex.1
    fld    DWORD PTR smIntVarTemp.2
    fistp  DWORD PTR smIntVarArrayIndex.2
    fld    DWORD PTR smIntVarTemp.3
    fistp  DWORD PTR smIntVarArrayIndex.3
    push   eax
    mov    eax,DWORD PTR smIntVarArrayIndex.0
    shl    eax,0x4
    fld    DWORD PTR in.0
    fstp   DWORD PTR mem[0][eax].0
    mov    eax,DWORD PTR smIntVarArrayIndex.1
    shl    eax,0x4
    add    eax,0x4
    fld    DWORD PTR in.1
    fstp   DWORD PTR mem[0][eax].0
    mov    eax,DWORD PTR smIntVarArrayIndex.2
    shl    eax,0x4
    add    eax,0x8
    fld    DWORD PTR in.2
    fstp   DWORD PTR mem[0][eax].0
    mov    eax,DWORD PTR smIntVarArrayIndex.3
    shl    eax,0x4
    add    eax,0xc
    fld    DWORD PTR in.3
    fstp   DWORD PTR mem[0][eax].0
    pop    eax
    movaps xmm0,XMMWORD PTR delay.0
    subps  xmm0,XMMWORD PTR F0P499999.0
    movaps XMMWORD PTR intdelay.0,xmm0
    movaps xmm0,XMMWORD PTR intdelay.0
    movaps XMMWORD PTR smIntVarTemp.0,xmm0
    fld    DWORD PTR smIntVarTemp.0
    frndint
    fstp   DWORD PTR smIntVarTemp.0
    fld    DWORD PTR smIntVarTemp.1
    frndint
    fstp   DWORD PTR smIntVarTemp.1
    fld    DWORD PTR smIntVarTemp.2
    frndint
    fstp   DWORD PTR smIntVarTemp.2
    fld    DWORD PTR smIntVarTemp.3
    frndint
    fstp   DWORD PTR smIntVarTemp.3
    movaps xmm0,XMMWORD PTR smIntVarTemp.0
    movaps XMMWORD PTR intdelay.0,xmm0
    movaps xmm0,XMMWORD PTR delay.0
    subps  xmm0,XMMWORD PTR intdelay.0
    movaps XMMWORD PTR frac.0,xmm0
    movaps xmm0,XMMWORD PTR index.0
    subps  xmm0,XMMWORD PTR intdelay.0
    movaps XMMWORD PTR temp1.0,xmm0
    movaps xmm0,XMMWORD PTR temp1.0
    subps  xmm0,XMMWORD PTR F1.0
    movaps XMMWORD PTR temp2.0,xmm0
    movaps xmm0,XMMWORD PTR temp1.0
    cmpltps xmm0,XMMWORD PTR F0.0
    
    movaps xmm1,xmm0
    andps  xmm1,XMMWORD PTR MAXDELAY.0
    movaps xmm2,XMMWORD PTR temp1.0
    addps  xmm2,xmm1
    movaps XMMWORD PTR temp1.0,xmm2
    movaps xmm0,XMMWORD PTR temp1.0
    maxps  xmm0,XMMWORD PTR smIntVarZero.0
    minps  xmm0,XMMWORD PTR memmax.0
    movaps XMMWORD PTR smIntVarTemp.0,xmm0
    fld    DWORD PTR smIntVarTemp.0
    fistp  DWORD PTR smIntVarArrayIndex.0
    fld    DWORD PTR smIntVarTemp.1
    fistp  DWORD PTR smIntVarArrayIndex.1
    fld    DWORD PTR smIntVarTemp.2
    fistp  DWORD PTR smIntVarArrayIndex.2
    fld    DWORD PTR smIntVarTemp.3
    fistp  DWORD PTR smIntVarArrayIndex.3
    push   eax
    mov    eax,DWORD PTR smIntVarArrayIndex.0
    shl    eax,0x4
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.0
    mov    eax,DWORD PTR smIntVarArrayIndex.1
    shl    eax,0x4
    add    eax,0x4
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.1
    mov    eax,DWORD PTR smIntVarArrayIndex.2
    shl    eax,0x4
    add    eax,0x8
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.2
    mov    eax,DWORD PTR smIntVarArrayIndex.3
    shl    eax,0x4
    add    eax,0xc
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.3
    movaps xmm0,XMMWORD PTR smIntVarTemp.0
    pop    eax
    movaps XMMWORD PTR temp1.0,xmm0
    movaps xmm0,XMMWORD PTR temp2.0
    cmpltps xmm0,XMMWORD PTR F0.0
    
    movaps xmm1,xmm0
    andps  xmm1,XMMWORD PTR MAXDELAY.0
    movaps xmm2,XMMWORD PTR temp2.0
    addps  xmm2,xmm1
    movaps XMMWORD PTR temp2.0,xmm2
    movaps xmm0,XMMWORD PTR temp2.0
    maxps  xmm0,XMMWORD PTR smIntVarZero.0
    minps  xmm0,XMMWORD PTR memmax.0
    movaps XMMWORD PTR smIntVarTemp.0,xmm0
    fld    DWORD PTR smIntVarTemp.0
    fistp  DWORD PTR smIntVarArrayIndex.0
    fld    DWORD PTR smIntVarTemp.1
    fistp  DWORD PTR smIntVarArrayIndex.1
    fld    DWORD PTR smIntVarTemp.2
    fistp  DWORD PTR smIntVarArrayIndex.2
    fld    DWORD PTR smIntVarTemp.3
    fistp  DWORD PTR smIntVarArrayIndex.3
    push   eax
    mov    eax,DWORD PTR smIntVarArrayIndex.0
    shl    eax,0x4
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.0
    mov    eax,DWORD PTR smIntVarArrayIndex.1
    shl    eax,0x4
    add    eax,0x4
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.1
    mov    eax,DWORD PTR smIntVarArrayIndex.2
    shl    eax,0x4
    add    eax,0x8
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.2
    mov    eax,DWORD PTR smIntVarArrayIndex.3
    shl    eax,0x4
    add    eax,0xc
    fld    DWORD PTR mem[0][eax].0
    fstp   DWORD PTR smIntVarTemp.3
    movaps xmm0,XMMWORD PTR smIntVarTemp.0
    pop    eax
    movaps XMMWORD PTR temp2.0,xmm0
    movaps xmm0,XMMWORD PTR F1.0
    subps  xmm0,XMMWORD PTR frac.0
    movaps xmm1,XMMWORD PTR F1.0
    addps  xmm1,XMMWORD PTR frac.0
    divps  xmm0,xmm1
    movaps XMMWORD PTR frac.0,xmm0
    movaps xmm0,XMMWORD PTR temp1.0
    subps  xmm0,XMMWORD PTR out1.0
    movaps xmm1,XMMWORD PTR frac.0
    mulps  xmm1,xmm0
    movaps xmm2,XMMWORD PTR temp2.0
    addps  xmm2,xmm1
    movaps XMMWORD PTR out.0,xmm2
    movaps xmm0,XMMWORD PTR out.0
    movaps XMMWORD PTR out1.0,xmm0
    movaps xmm0,XMMWORD PTR index.0
    addps  xmm0,XMMWORD PTR F1.0
    movaps XMMWORD PTR index.0,xmm0
    movaps xmm0,XMMWORD PTR index.0
    cmpltps xmm0,XMMWORD PTR MAXDELAY.0
    
    movaps xmm1,xmm0
    andps  xmm1,XMMWORD PTR index.0
    movaps XMMWORD PTR index.0,xmm1
