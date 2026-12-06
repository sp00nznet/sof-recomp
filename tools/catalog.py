#!/usr/bin/env python3
"""RTTI classes and the function catalog, for every module in tools/modules.py.

Runs pcrecomp's cpp/rtti.py then disasm/disasm32.py on each module copy in
work/modules/, all modules in parallel (one process each: disasm32 is
single-threaded Python). Exports seed disasm32 by themselves; RTTI vtable
slots go in as seeds, since a method only ever called virtually is named by
no `call` anywhere (gamex86.dll's AI is C++). The ut2004 recomp's catalog.py,
unchanged in substance.

    py -3 tools/catalog.py                     # every module, skipping finished ones
    py -3 tools/catalog.py gamex86.dll --force
Output: work/<module>.rtti.json, .seeds.json, .functions.json, .catalog.log
"""
import os
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from modules import NAMES  # noqa: E402

TOOLS = os.path.join(os.environ.get('PCRECOMP', os.path.join(ROOT, '..', 'pcrecomp')), 'tools')
WORK = os.path.join(ROOT, 'work')


def one(name, force):
    img = os.path.join(WORK, 'modules', name)
    rtti, seeds, cat = (os.path.join(WORK, name + s) for s in ('.rtti.json', '.seeds.json', '.functions.json'))
    if os.path.exists(cat) and not force:
        return name, 'skipped (done)'
    log = open(os.path.join(WORK, name + '.catalog.log'), 'w')
    run = lambda *a: subprocess.run([sys.executable, *a], stdout=log, stderr=subprocess.STDOUT).returncode  # noqa: E731
    if run(os.path.join(TOOLS, 'cpp', 'rtti.py'), img, '-o', rtti, '--seeds', seeds):
        return name, 'rtti.py failed, see work/%s.catalog.log' % name
    extra = ['--seed-functions', seeds] if os.path.exists(seeds) else []
    if run(os.path.join(TOOLS, 'disasm', 'disasm32.py'), img, '-o', cat, *extra):
        return name, 'disasm32.py failed, see work/%s.catalog.log' % name
    tail = [ln for ln in open(log.name) if 'Functions:' in ln or 'coverage' in ln]
    return name, ' '.join(ln.strip() for ln in tail)


def main():
    force = '--force' in sys.argv
    names = [a for a in sys.argv[1:] if not a.startswith('--')] or list(NAMES)
    # Biggest first, so gamex86.dll is not the one left running alone at the end.
    names.sort(key=lambda n: -os.path.getsize(os.path.join(WORK, 'modules', n)))
    with ThreadPoolExecutor(max(1, min(len(names), os.cpu_count() or 1))) as ex:
        for name, msg in ex.map(lambda n: one(n, force), names):
            print('%-12s %s' % (name, msg), flush=True)


if __name__ == '__main__':
    main()
