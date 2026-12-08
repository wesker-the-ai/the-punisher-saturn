#ifndef PUNISHER_CPU_H
#define PUNISHER_CPU_H
/* 68000 state shared by the lifted code, the task kernel and the runtimes.
 * Same layout as the structure the lifter declares in its own output. */
typedef unsigned char u8;typedef unsigned short u16;typedef unsigned int u32;
typedef signed char s8;typedef short s16;
typedef struct{u32 d[8];u32 a[8];u32 ccz,ccn,ccc,ccv,ccx;}Cpu;
#endif
