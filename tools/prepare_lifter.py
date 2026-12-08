"""Prepare private, reproducible Punisher adapters from the user's AvP tools.

The upstream files remain untouched. This recipe is not an upstream licence
grant; consult the supplied repository's NOTICE before redistributing its code.
"""
from pathlib import Path
import argparse
import hashlib
import json


def replace_once(text, before, after):
    if text.count(before) != 1:
        raise ValueError(f'Upstream changed: expected exactly one {before[:70]!r}')
    return text.replace(before, after, 1)


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--avp',required=True,type=Path)
    parser.add_argument('--out',required=True,type=Path)
    parser.add_argument('--call-abi',action='store_true')
    parser.add_argument('--native',nargs='*',default=[],help='Hex entry PCs supplied by native adapters')
    args=parser.parse_args()
    args.out.mkdir(parents=True,exist_ok=True)
    hashes={}
    for name in ('learn_cfg68k.py','lift68k.py'):
        original=(args.avp/'tools'/name).read_bytes()
        hashes[name]=hashlib.sha256(original).hexdigest()
        text=original.decode('utf-8-sig')
        if name=='learn_cfg68k.py':
            text=replace_once(text,'OP = (BASE / "decrypted_opcodes_2m.bin").read_bytes()',
                'OP = pathlib.Path(os.environ["PUNISHER_PROGRAM"]).read_bytes()')
            text=replace_once(text,'PR = (BASE / "decrypted_program_2m.bin").read_bytes()','PR = OP')
            text=replace_once(text,'ROM_END = 0x200000','ROM_END = len(OP)')
            text=text.replace('0x200000 - 12','ROM_END - 12').replace('0x200000 - 4','ROM_END - 4')
            text=replace_once(text,'roots.update(filter_roots(list(roots), scan_roots()))',
                'if os.environ.get("PUNISHER_SCAN") == "1":\n        roots.update(filter_roots(list(roots), scan_roots()))')
            text=replace_once(text,'if followed and depth < 6:',
                'if followed and depth < 6 and os.environ.get("PUNISHER_FOLLOW_POINTERS") == "1":')
            text=replace_once(text,'json.dump(dict(seen=',
                'json.dump(dict(roots={f"{k:x}": v for k, v in roots.items()}, seen=')
            text=replace_once(text,'unresolved = collections.Counter()',
                'unresolved = collections.Counter()\n    unresolved_sites = []')
            text=replace_once(text,'unresolved[f"{m}_indirect"] += 1',
                'unresolved[f"{m}_indirect"] += 1\n                        unresolved_sites.append(dict(address=a, mnemonic=i.mnemonic, operands=ops))')
            text=replace_once(text,'json.dump(dict(roots=',
                'json.dump(dict(unresolved_sites=unresolved_sites, roots=')
            # No Punisher task-exit trap semantics have been established yet.
            text=replace_once(text,'elif m == "trap" and hexval(ops.replace("#", "$")) in (1, 2, 9):',
                'elif False: # AvP-specific task-exit trap assumption disabled')
        else:
            natives={int(value,16) for value in args.native}
            text=replace_once(text,'NATIVE = {0xd86}', 'NATIVE = '+repr(natives))
            text=replace_once(text,'return c is not None and (0x400000 <= c < 0x410000 or 0x618000 <= c < 0x61a000 or 0x800000 <= c < 0x810000 or 0x660000 <= c < 0x664000)',
                'return c is not None and (0x800000 <= c < 0x810000 or 0xf18000 <= c < 0xf1a000 or 0xf1c000 <= c < 0xf1c008 or 0xf1e000 <= c < 0xf20000)')
            text=replace_once(text,'if m[2] == "5":','if False: # A5 may vary outside the measured IRQ; use register access')
            text=replace_once(text,'const < 0x200000','const < 0x180000')
            if args.call_abi:
                text=replace_once(text,"if __name__ == \"__main__\":",
                    'from punisher_call_abi import install\ninstall(globals())\n\nif __name__ == "__main__":')
        compile(text,name,'exec')
        (args.out/name).write_text(text,encoding='utf-8')
    if args.call_abi:
        (args.out/'punisher_call_abi.py').write_text(
            Path(__file__).with_name('punisher_call_abi.py').read_text(encoding='utf-8'),encoding='utf-8')
    # Boot continuations explicitly read from LEA/BRA pairs in this ROM.
    # They cover the A4/A6 return convention that a direct JSR-only walk misses.
    (args.out/'roots.txt').write_text('578 61a 622 62a 632 63a 654 66e aa6 b98 d00 4db4 9be76 6b94\n')
    (args.out/'adapter_provenance.json').write_text(json.dumps({
        'upstream_sha256':hashes,'board':'CPS Dash','program_bytes':0x180000,
        'a5_constant_folding':False,'native_replacements':args.native,
        'logical_call_abi':args.call_abi,
        'task_exit_trap_assumptions':False,
        'raw_scan_opt_in':'PUNISHER_SCAN=1',
        'pointer_scan_opt_in':'PUNISHER_FOLLOW_POINTERS=1',
        'limits':'Static recovery is a lower bound, not a proof of gameplay coverage.'},indent=2))
    print('Prepared',args.out.resolve())


if __name__=='__main__': main()
