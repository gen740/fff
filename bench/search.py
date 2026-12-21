"""Generate instruction combinations and measure their paired distributions."""
import os, pathlib, shlex, subprocess, sys
from itertools import product
root=pathlib.Path('build')/sys.argv[1]
headers = subprocess.check_output(["sh", "bench/experiments/headers.sh", root], text=True).strip()
for mask,reduce in product(range(3),range(2)):
    options=[]
    if mask:options.append(f'-DFFF_STOPS={mask}')
    if reduce:options.append('-DFFF_EXPERIMENTAL_ASM')
    exe=root/f'k{mask}{reduce}'
    cmd=[os.environ['CXX'],'-std=c++20','-O3',os.environ['ARCH'],'-I'+headers,'-DFFF_PORTABLE',*options]
    subprocess.run([*cmd,'bench/bench.cpp','-o',exe],check=True)
    with exe.with_suffix('.csv').open('w') as out:
        subprocess.run([*shlex.split(os.getenv('PIN','')),exe,'5',*sys.argv[2:]],stdout=out,check=True)
    print(exe,exe.stat().st_size,flush=True)
