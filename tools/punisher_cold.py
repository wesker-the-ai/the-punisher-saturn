"""Translated code for the functions that run; the 68000 interpreter for the rest.

Shared by build_host_check.py and build_boot.py. Works on the text of
lifted_mem.c, which stays as the lifter wrote it:

  apply(text, native, keep)  the functions outside `native` lose their body.
      Those that translated code (or `keep`) still calls by name become a
      one-line stub that enters saturn/punisher_interp.h; the others vanish,
      and are reached through f_dispatch. native=None keeps every function.
  dispatch(...)              dispatch.c: one sorted table of the translated
      functions; an address outside it is interpreted.

A list of native functions comes from tools/hot_functions.py --share 1.
"""
import re

HEAD=re.compile(r'^void f_([0-9a-f]+)\(void\)\{')
CALL=re.compile(r'\bf_([0-9a-f]+)\(\)')


def read_list(path):
    """File of hexadecimal addresses, or the words all / none."""
    word=str(path)
    if word=='all':return None
    if word=='none':return set()
    return {int(x,16) for x in open(path).read().split('#')[0].split()}


def apply(text,native,keep=()):
    lines=text.splitlines(True);out=[];cold={};body=[];name=None;defined=set()
    for line in lines:
        m=HEAD.match(line) if name is None else None
        if m:
            name=int(m[1],16);defined.add(name);body=[line]
            if native is None or name in native:out.append(line);body=None
            continue
        if name is not None:
            if body is None:out.append(line)
            if line.rstrip('\n')=='}':
                if body is not None:cold[name]=len(out);out.append('')
                name=None
            continue
        out.append(line)
    assert name is None
    if native is not None:assert native<=defined,sorted(f'{x:x}' for x in native-defined)[:8]
    used={int(x,16) for x in CALL.findall(''.join(out))}|set(keep)
    stubs=set()
    for x,at in cold.items():
        if x in used:out[at]=f'void f_{x:x}(void){{punisher_interp(0x{x:x}u);}}\n';stubs.add(x)
    first=out[0];assert first.startswith('typedef')
    out[0]=first+'extern void punisher_interp(u32);\n'
    out.append('\n#include "punisher_interp.h"\n')
    return ''.join(out),defined-set(cold),stubs


def dispatch(compiled,stubs,missing,sets):
    generic=set(sets.get('generic',sets['indirect']));indirect=set(sets['indirect'])
    text=['typedef unsigned int u32;extern void f_badjump(u32),f_unhandled(u32),punisher_interp(u32);\n']
    text+=[f'extern void f_{x:x}(void);\n' for x in sorted(compiled|stubs)]
    text+=[f'void f_{x:x}(void){{f_unhandled(0x{x:x}u);}}\n' for x in missing]
    # Two sorted tables. `taken`: the address-taken translated functions (bit 0 of the key:
    # generic), searched at every computed jump. `every`: all translated functions, for the
    # interpreter and to tell translated code from the rest when `taken` has no entry.
    taken=sorted(compiled&indirect)
    # The tables are large and searched in a dozen steps: `recent` remembers the last entry found per address slot, so a
    # repeated jump costs one look, and the build may keep the tables in slow memory (DISPATCH_TABLE: a section attribute).
    text.append('typedef struct{u32 key;void(*run)(void);}Entry;\n#ifndef DISPATCH_TABLE\n#define DISPATCH_TABLE\n#endif\n'
        'DISPATCH_TABLE static const Entry taken[]={\n'+''.join(f'{{0x{x|(x in generic):x}u,f_{x:x}}},\n' for x in taken)+'{0xffffffffu,0}};\n'
        'DISPATCH_TABLE static const Entry every[]={\n'+''.join(f'{{0x{x:x}u,f_{x:x}}},\n' for x in sorted(compiled))+'{0xffffffffu,0}};\n'
        'static const Entry *recent[2][256];\n'
        'static const Entry *find(const Entry *table,const Entry **slot,unsigned high,u32 a){unsigned low=0;\n'
        'slot+=(a>>1)&255u;if(*slot&&((*slot)->key&~1u)==a)return *slot;\n'
        'while(low<high){unsigned mid=(low+high)>>1;u32 key=table[mid].key&~1u;\n'
        'if(key==a)return *slot=table+mid;if(key<a)low=mid+1;else high=mid;}\nreturn 0;}\n'
        '#define TAKEN(a) find(taken,recent[0],sizeof taken/sizeof taken[0]-1,a)\n'
        '#define EVERY(a) find(every,recent[1],sizeof every/sizeof every[0]-1,a)\n'
        '/* Computed jumps: a translated function must be one the flag analysis allowed there;\n'
        ' * anything else is interpreted from that address: code that is not translated, and translated\n * functions the analysis did not expect there (their translation may not keep what this caller reads). */\n'
        'static void other(u32 a){punisher_interp(a);}\n'
        'void f_dispatch(u32 a){const Entry *e=TAKEN(a);if(e&&(e->key&1u))e->run();else other(a);}\n'
        'void f_dispatch_any(u32 a){const Entry *e=TAKEN(a);if(e)e->run();else other(a);}\n'
        '/* For the interpreter, which keeps every flag: any translated function. 0: there is none at a. */\n'
        'int f_dispatch_try(u32 a){const Entry *e=EVERY(a);if(!e)return 0;e->run();return 1;}\n')
    text.append('void f_dispatch_ret(u32 a){switch(a){\n'+''.join(f'case 0x{x:x}u:f_{x:x}();return;\n' for x in sorted(set(sets['cont'])&(compiled|stubs)))+'default:f_badjump(a);}}\n')
    return ''.join(text)
