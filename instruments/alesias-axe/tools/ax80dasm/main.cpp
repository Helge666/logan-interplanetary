// SPDX-License-Identifier: BSD-3-Clause
// ax80dasm: disassemble a uPD7811 image with MAME's disassembler. Usage: ax80dasm <file> <base_hex> [start_hex end_hex]
#include "emu.h"
#include "upd7810_dasm.h"
#include <cstdio>
#include <vector>
#include <sstream>
struct buf : util::disasm_interface::data_buffer {
  std::vector<u8> d; u32 base;
  u8 r8(offs_t pc) const override { u32 o=pc-base; return o<d.size()?d[o]:0xff; }
  u16 r16(offs_t pc) const override { return r8(pc)|(r8(pc+1)<<8); }
  u32 r32(offs_t pc) const override { return r16(pc)|(u32(r16(pc+2))<<16); }
  u64 r64(offs_t pc) const override { return r32(pc)|(u64(r32(pc+4))<<32); }
};
int main(int argc,char**argv){
  if(argc<3) return 1;
  buf b; b.base=strtoul(argv[2],0,16);
  FILE*f=fopen(argv[1],"rb"); int c; while((c=fgetc(f))!=EOF) b.d.push_back(c); fclose(f);
  u32 s=b.base, e=b.base+b.d.size();
  if(argc>4){ s=strtoul(argv[3],0,16); e=strtoul(argv[4],0,16); }
  upd7810_disassembler da;
  for(u32 pc=s; pc<e;){
    std::ostringstream os; u32 r=da.disassemble(os,pc,b,b); u32 n=r&0xffff; if(!n) n=1;
    printf("%04X: ",pc); for(u32 i=0;i<4;i++) if(i<n) printf("%02X ",b.r8(pc+i)); else printf("   ");
    printf(" %s\n",os.str().c_str()); pc+=n;
  }
}
