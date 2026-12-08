/* Big-endian helpers for the native task kernel. Included by the PC host
 * check and by the Saturn runtime, after they define:
 *   cpu        the Cpu lvalue
 *   RAMB       64 KiB of work RAM, PAGE[256] the 68000 page table
 *   K_FLAG(x)  truth value of a stored flag (optional)
 * The kernel's own data is all in work RAM. */
#ifndef K_FLAG
#define K_FLAG(x) ((x)!=0)
#endif
static u32 r16(u32 a){a&=0xffff;return (u32)RAMB[a]<<8|RAMB[(a+1)&0xffff];}
static u32 r32(u32 a){return r16(a)<<16|r16(a+2);}
static void w16(u32 a,u32 v){a&=0xffff;RAMB[a]=(u8)(v>>8);RAMB[(a+1)&0xffff]=(u8)v;}
static void w32(u32 a,u32 v){w16(a,v>>16);w16(a+2,v);}
static u32 rom32(u32 a){const u8 *p=PAGE[(a>>16)&255]+(a&0xffff);return (u32)p[0]<<24|(u32)p[1]<<16|(u32)p[2]<<8|p[3];}
static void setw(u32 *r,u32 v){*r=(*r&0xffff0000u)|(v&0xffff);}
static u32 ccr(void){return (u32)K_FLAG(cpu.ccx)<<4|(u32)K_FLAG(cpu.ccn)<<3|(u32)K_FLAG(cpu.ccz)<<2|(u32)K_FLAG(cpu.ccv)<<1|(u32)K_FLAG(cpu.ccc);}
static void setflags(u32 w){cpu.ccx=!!(w&16);cpu.ccn=!!(w&8);cpu.ccz=!!(w&4);cpu.ccv=!!(w&2);cpu.ccc=!!(w&1);}
