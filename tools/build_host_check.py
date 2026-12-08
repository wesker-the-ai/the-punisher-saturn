"""Build the PC host check: static map -> lifted C -> dispatcher -> punisher_host.exe.

Steps (each skipped when its output exists, unless --force):
  1. adapter copy with the kernel/trap/SR extension installed
  2. static code map from the base roots plus the MAME census targets
  3. whole-program lift, registers in memory
  4. dispatcher for computed jumps and task entry points
  5. clang build with -DHOST -DPREEMPT
All paths are parameters; nothing is written outside --out.
"""
import argparse,json,os,re,shutil,subprocess,sys
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument('--adapter',required=True,type=Path,help='Folder with learn_cfg68k.py, lift68k.py, punisher_call_abi.py, roots.txt')
p.add_argument('--program',required=True,type=Path);p.add_argument('--deps',required=True,type=Path)
p.add_argument('--targets',type=Path,action='append',default=[],help='targets_all.json from converge_static.py (repeatable)')
p.add_argument('--roots',default='',help='Extra hex roots, space separated')
p.add_argument('--roots-file',type=Path,action='append',default=[],help='Text file of extra hex roots; # starts a comment (repeatable)')
p.add_argument('--clang',required=True,type=Path)
p.add_argument('--include',default=os.environ.get('INCLUDE',''));p.add_argument('--lib',default=os.environ.get('LIB',''))
p.add_argument('--opt',default='-O1');p.add_argument('--out',required=True,type=Path)
p.add_argument('--force',action='store_true')
p.add_argument('--define',action='append',default=[],help='Extra C macro for a variant build, e.g. NOPOISON (repeatable)')
p.add_argument('--exe',default='punisher_host.exe',help='Executable name inside --out')
p.add_argument('--native',default='all',help='Functions kept as translated code: a file of addresses (tools/hot_functions.py --share 1), all, or none. The rest runs in the 68000 interpreter (saturn/punisher_interp.h). Use a different --exe for each choice')
a=p.parse_args();out=a.out.resolve();out.mkdir(parents=True,exist_ok=True)
tools=Path(__file__).resolve().parent;project=tools.parent
work=out/'adapter';work.mkdir(exist_ok=True)
def put(path,text):
    # Rewrite only on change so the lift is not repeated needlessly.
    if not path.exists() or path.read_text()!=text:path.write_text(text)
for f in list(a.adapter.glob('*.py'))+[tools/'punisher_kernel_abi.py',tools/'punisher_split_abi.py',tools/'punisher_flags_abi.py']:
    if f.name in ('lift68k.py','learn_cfg68k.py'):continue
    text=f.read_text()
    if f.name=='punisher_call_abi.py':
        # The inherited extension forces all five flags live at every instruction.
        # punisher_flags_abi supplies exact liveness instead.
        forced='return original_emit(fn,a,i,m,sz,all_flags,ccret,entry)'
        assert text.count(forced)==1
        text=text.replace(forced,"return original_emit(fn,a,i,m,sz,live if g.get('PUNISHER_EXACT_FLAGS') else all_flags,ccret,entry)")
    put(work/f.name,text)
lifter=(a.adapter/'lift68k.py').read_text()
hook='install(globals())\n'
assert lifter.count(hook)==1
put(work/'lift68k.py',lifter.replace(hook,hook+'from punisher_kernel_abi import install as install_kernel\ninstall_kernel(globals())\n'
    'from punisher_split_abi import install as install_split\ninstall_split(globals())\n'
    'from punisher_flags_abi import install as install_flags\ninstall_flags(globals())\n'))
# A direct JMP target must be a function entry: the lifter turns the jump
# into a tail call and does not follow it inside the caller's body.
mapper=(a.adapter/'learn_cfg68k.py').read_text()
entry_rule='if m in ("bsr", "jsr"):\n                        func_entries.add(target)'
assert mapper.count(entry_rule)==1
mapper=mapper.replace(entry_rule,entry_rule.replace('("bsr", "jsr")','("bsr", "jsr", "jmp")'))
# PEA of a PC-relative code address is a pushed return: the code after the
# following jump continues there, so it is reachable and a function entry.
lea_rule='                if m == "lea" and v is not None and 0x400 <= v < ROM_END:\n'
assert mapper.count(lea_rule)==1
mapper=mapper.replace(lea_rule,'                if m == "pea" and v is not None and "(pc)" in ops and 0x400 <= v < ROM_END and not v & 1:\n'
    '                    work.append(v)\n                    func_entries.add(v)\n'+lea_rule)
# Jump-table targets stay inside their function: punisher_flags_abi emits the
# table as a switch. Only tables used by JSR make entries (inherited rule).
put(work/'learn_cfg68k.py',mapper)
roots=(a.adapter/'roots.txt').read_text().split()+a.roots.split()
for path in a.roots_file:roots+=[word for line in path.read_text().splitlines() for word in line.split('#')[0].split()]
for path in a.targets:
    for targets in json.loads(path.read_text()).values():roots+=targets
roots=sorted({r.lower() for r in roots},key=lambda x:int(x,16))
put(work/'roots.txt',' '.join(roots))
env=dict(os.environ,PYTHONPATH=str(a.deps.resolve()),PUNISHER_PROGRAM=str(a.program.resolve()),LEARN_OUT=str(out/'cfg'),PUNISHER_SCAN='0',PUNISHER_FOLLOW_POINTERS='1',PUNISHER_IO_SITES=str(project/'configs'/'punisher.io_sites.txt'))
(out/'cfg').mkdir(exist_ok=True)
stamp=out/'cfg'/'roots.used'
if a.force or not (out/'cfg'/'cfg.json').exists() or not stamp.exists() or stamp.read_text()!=mapper+' '.join(roots):
    text=subprocess.run([sys.executable,'-u',str(work/'learn_cfg68k.py'),'build'],env=env,capture_output=True,text=True,check=True).stdout
    print('\n'.join([line for line in text.splitlines() if line.startswith(('reachable','unresolved'))][-2:]),flush=True)
    stamp.write_text(mapper+' '.join(roots));(out/'lift'/'lifted_mem.c').unlink(missing_ok=True)
lifted=out/'lift'/'lifted_mem.c'
if a.force or not lifted.exists() or lifted.stat().st_mtime<max(f.stat().st_mtime for f in work.glob('*.py')):
    r=subprocess.run([sys.executable,'-u',str(work/'lift68k.py'),str(out/'lift'),'mem'],env=env,capture_output=True,text=True)
    if r.returncode:sys.exit(r.stdout+r.stderr)
    print(r.stdout.strip()[-600:],flush=True)
text=lifted.read_text()
defined={int(x,16) for x in re.findall(r'^void f_([0-9a-f]+)\(void\)\{',text,re.M)}
declared={int(x,16) for x in re.findall(r'^extern void f_([0-9a-f]+)\(void\);',text,re.M)}
missing=sorted(declared-defined)
# Translated code or interpreter, function by function (tools/punisher_cold.py).
import punisher_cold
sets=json.loads((out/'lift'/'dispatch_sets.json').read_text())
keep={0xaa6}|{int(x,16) if isinstance(x,str) else x for x in sets['cont']}
text,compiled,stubs=punisher_cold.apply(text,punisher_cold.read_list(a.native),keep&defined)
# Study hooks of punisher_host.c (PUNISHER_START_STAGE / PUNISHER_START_AREA), where the Saturn build has its own.
_l=text.splitlines(True)
for _site,_call in (('L7c76:;P(0x7c76u);','host_stage_hook();'),('P(0xa06u);','{u32 t_=host_area_jump(a7);if(t_){a7=host_area_sp;punisher_interp(t_);return;}}')):
    _at=[i for i,l in enumerate(_l) if l.startswith(_site)]
    if len(_at)==1:_l[_at[0]]=(_site+_call+_l[_at[0]][len(_site):]) if _site.startswith('P(0xa06u') else _l[_at[0]].rstrip('\n')+_call+'\n'
for _a in [x for x in os.environ.get('PUNISHER_HOST_NOTES','').split(',') if x]:    # study: say when these addresses run
    _at=[i for i,l in enumerate(_l) if f'P(0x{_a}u);' in l]
    for _i in _at:_l[_i]=_l[_i].replace(f'P(0x{_a}u);',f'P(0x{_a}u);host_note(0x{_a}u);',1)
_at=[i for i,l in enumerate(_l) if l.startswith('P(0x7da2u);{if(fz)goto L7de2;}')]
if len(_at)==1:_l[_at[0]]=_l[_at[0]].replace('if(fz)','if(fz||host_area_force())',1)
for _w,_b in (('10790','1077a'),('107ae','10798'),('107cc','107b6')):
    _at=[i for i,l in enumerate(_l) if l.startswith('P(0x%su);{if(!fz)goto L%s;}'%(_w,_b))]
    if len(_at)!=1:continue    # interpreted in this build
    _l[_at[0]]=_l[_at[0]].replace('if(!fz)','if(!fz&&!host_area_arrived())',1)
for _w,_b in (('10742','10732'),('10758','10748')):
    _at=[i for i,l in enumerate(_l) if l.startswith('P(0x%su);{if(!0){d7='%_w)]
    if len(_at)!=1:continue    # interpreted in this build
    _l[_at[0]]=_l[_at[0]].replace('if(!0)','if(host_area_hurry())d7&=0xffff0000u;if(!0)',1)
_l[0]+='extern int host_area_hurry(void);extern int host_area_force(void);extern int host_area_arrived(void);extern void host_note(u32);extern void host_stage_hook(void);extern void host_area_hook(void);extern u32 host_area_jump(u32);extern u32 host_area_sp;void punisher_interp(u32 pc);\n';text=''.join(_l)
import punisher_lang_sites
text,_lang_sites=punisher_lang_sites.apply(text)   # LANGUAGE: saturn/punisher_lang.c
tag='' if a.native=='all' else '-'+Path(a.exe).stem
lifted=out/'lift'/f'lifted_run{tag}.c';put(lifted,text)
put(out/f'dispatch{tag}.c',punisher_cold.dispatch(compiled,stubs,missing,sets))
exe=out/a.exe;variant=''.join('-'+d for d in a.define)
sources=[lifted,out/f'dispatch{tag}.c',tools/'host'/'punisher_host.c',project/'saturn'/'punisher_decimal.c',project/'saturn'/'punisher_board.c',project/'saturn'/'punisher_eeprom.c',project/'saturn'/'punisher_lang.c',tools/'host'/'video_check.c',tools/'host'/'picture.c',tools/'host'/'video_model.c',project/'saturn'/'punisher_video.c',project/'saturn'/'punisher_gfx_store.c',project/'saturn'/'punisher_inflate.c',project/'saturn'/'punisher_unpack.c',project/'saturn'/'cpsdash_scroll.c',project/'saturn'/'punisher_maps.c',project/'saturn'/'punisher_cells.c',project/'saturn'/'punisher_hud.c',project/'saturn'/'cpsdash_objects.c']
headers=[project/'saturn'/n for n in ('punisher_kernel_body.h','punisher_kernel_mem.h','punisher_board.h','punisher_cpu.h','punisher_video.h','punisher_gfx_store.h','cpsdash_objects.h','punisher_lang.h','punisher_lang_data.h','punisher_textfit_data.h','punisher_langsite_data.h','punisher_hudfit.h')]
objects=[]
cenv=dict(os.environ,INCLUDE=a.include,LIB=a.lib)
for source in sources:
    obj=out/(source.stem+variant+'.obj');objects.append(obj)
    newest=max(f.stat().st_mtime for f in [source]+(headers if source.parent!=out/'lift' and source.parent!=out else [project/'saturn'/'punisher_interp.h',project/'saturn'/'punisher_lang_code.h'] if source.parent==out/'lift' else []))
    if not a.force and obj.exists() and obj.stat().st_mtime>newest:continue
    r=subprocess.run([str(a.clang),a.opt,'-g','-DHOST','-DPREEMPT',*['-D'+d for d in a.define],'-w','-I',str(project/'saturn'),'-I',str(tools/'host'/'stub'),'-c',str(source),'-o',str(obj)],env=cenv,capture_output=True,text=True)
    if r.returncode:sys.exit((r.stdout+r.stderr)[-6000:])
r=subprocess.run([str(a.clang),'-g','-fuse-ld=lld',*map(str,objects),'-o',str(exe)],env=cenv,capture_output=True,text=True)
if r.returncode:sys.exit((r.stdout+r.stderr)[-6000:])
print(json.dumps(dict(functions=len(defined),translated=len(compiled),interpreter_stubs=len(stubs),undefined_stubs=[f'{x:x}' for x in missing],exe=str(exe))))
