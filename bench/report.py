"""Build descriptive statistics and paired histograms with the standard library."""
import csv
import math
from collections import defaultdict
from pathlib import Path
from statistics import quantiles, median

root = Path('results/independent')
data = {}
limits = defaultdict(float)
checks = {}
# Raw sums include the platform errc value. WASI ERANGE is 68, Darwin/Linux 34.
ranges = {(case, batch):int(n) for case,batch,n in csv.reader((root/'ranges.csv').open())}

def category(name):
    tag=name.split('-')[-1].lower()
    if tag=='packed': return 'int'
    return tag if tag in ('float','int','uint','axes') else 'double'

for path in sorted(root.rglob('*-*.csv')):
    label = path.stem if path.parent==root else path.parent.name+'-'+path.stem
    kind=category(label)
    groups = defaultdict(list)
    with path.open() as source:
        for row in csv.DictReader(source):
            key = row['case'], row['mode']
            case_id = kind, row['case'], row['batch'], row['count']
            checksum=int(row['checksum'])
            if kind=='float' and label.startswith('wasm-'):
                checksum-=34*ranges.get((row['case'],row['batch']),0)
            signature = row['count'], row['bytes'], checksum
            if checks.setdefault(case_id, signature) != signature:
                raise ValueError((path, case_id, signature))
            groups[key].append(tuple(float(row[f]) for f in ('fast_float', 'fff', 'bytes', 'count')))
    data[label] = groups
    for key, rows in groups.items():
        for series in list(zip(*rows))[:2]:
            limits[kind,key] = max(limits[kind,key], quantiles(series, n=100, method='inclusive')[98])

def quartiles(values):
    return [round(x, 4) for x in quantiles(values, method='inclusive')]

with (root/'summary.csv').open('w') as out:
    w = csv.writer(out)
    w.writerow(['build','case','mode','pairs'] +
               [f'{name}_{q}' for name in ('fast_float_ns','fff_ns','speedup')
                for q in ('q1','median','q3')] + ['fast_float_GBs','fff_GBs'])
    for name, groups in data.items():
        for key, rows in groups.items():
            a, b, _, _ = zip(*rows)
            speed = [x/y for x,y,_,_ in rows]
            rates = [round(median(r[2]/r[3]/r[i] for r in rows), 4) for i in (0,1)]
            w.writerow([name,*key,len(rows),*quartiles(a),*quartiles(b),*quartiles(speed),*rates])

def panel(key, rows, x, y, kind):
    a,b,_,_ = zip(*rows)
    step = math.ceil(limits[kind,key]*1.08/4)*4/40
    parts = [f'<g transform="translate({x} {y})">']
    def label(x,y,s,c='#203349',size=13):
        parts.append(f'<text x="{x}" y="{y}" fill="{c}" font-size="{size}">{s}</text>')
    label(0,0,f'{key[0]} / {key[1]}   ·   n = {len(rows)} pairs',size=16)
    label(0,22,f'fast_float  {median(a):.2f} ns','#095ba1')
    label(162,22,f'fff  {median(b):.2f} ns','#b44a00')
    label(300,22,f'{median(x/y for x,y in zip(a,b)):.2f}×')
    for pct in (0,50,100):
        h = 148-pct
        label(0,h+4,f'{pct}%')
        parts.append(f'<path d="M40 {h}h410" stroke="#d0dae4"/>')
    for i in range(0,41,10):
        label(36+10*i,168,f'{i*step:g}' if i!=40 else f'≥{i*step:g}')
    for series,color,fill in [(a,'#095ba1','#85bde9'),(b,'#bf5000','url(#stripe)')]:
        bins = [0]*41
        for v in series:
            bins[min(40,int(v/step))]+=1
        for i,n in enumerate(bins):
            if n:
                h = 100*n/len(series)
                parts.append(f'<rect x="{40+i*10}" y="{148-h}" width="10" height="{h}" fill="{fill}" stroke="{color}"/>')
    label(142,190,'Batch mean (ns/number)')
    return ''.join(parts)+'</g>'

for name, groups in data.items():
    if name.startswith(("search-","tune-","int-trials-","sign-")):continue
    height = 90+230*(len(groups)//2)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1020" height="{height}" font-family="sans-serif">',
           '<defs><pattern id="stripe" width="5" height="5" patternUnits="userSpaceOnUse"><path d="M0 5L5 0" stroke="#e67816" stroke-width="2"/></pattern></defs>',
           '<rect width="100%" height="100%" fill="white"/>',
           f'<text x="25" y="32" font-size="22">{name}   /   {category(name)} vs {"8.0.2" if name.endswith("-v8") else "9.0.1"}</text>',
           '<text x="25" y="55" font-size="14">Share of batches per bin · medians and paired speedup · last bin includes overflow</text>']
    for i,(key,rows) in enumerate(groups.items()):
        svg.append(panel(key,rows,25+500*(i%2),92+230*(i//2),category(name)))
    (root/(name+'.svg')).write_text('\n'.join(svg+['</svg>']))

# Compact per-axis comparison. Paired median speedup, blue for isolated
# spans and orange for streams. Every row has the same pair of scales.
targets=[name for name in data if name.endswith('-axes')]
if targets:
    cases=list(dict.fromkeys(k[0] for k in data[targets[0]]))
    svg=[f'<svg xmlns="http://www.w3.org/2000/svg" width="{165+310*len(targets)}" height="{138+len(cases)*32}" font-family="sans-serif">',
         '<rect width="100%" height="100%" fill="white"/>',
         '<text x="20" y="28" font-size="20">Double · median speedup over 9.0.1</text>',
         '<text x="20" y="53" fill="#095ba1">● Single</text><text x="115" y="53" fill="#bb5000">◆ Stream</text>',
         '<text x="230" y="53">72 pairs per point · dashed line at parity</text>']
    for i,case in enumerate(cases):
        y=116+i*32
        svg.append(f'<text x="20" y="{y}" font-size="14">{case}</text>')
        if i==0 or case.rstrip("0123456789-")!=cases[i-1].rstrip("0123456789-"):
            svg.append(f'<path d="M14 {y-21}h1080" stroke="#bac6d2"/>')
    for j,target in enumerate(targets):
        x=150+310*j
        svg.append(f'<text x="{x}" y="84" font-weight="bold">{target[:-5]}</text>')
        svg.append(f'<path d="M{x+52} 98v{32*len(cases)}" stroke="#738294" stroke-dasharray="3 3"/>')
        for i,case in enumerate(cases):
            for m,(mode,c) in enumerate([('single','#095ba1'),('stream','#b44a00')]):
                v=median(a/b for a,b,_,_ in data[target][case,mode])
                pos=x+52*v
                y=107+i*32+10*m
                mark=f'<circle cx="{pos}" cy="{y}" r="4"/>' if m==0 else f'<path d="M{pos} {y-5}l5 5 -5 5 -5 -5Z"/>'
                svg.append(f'<g fill="{c}"><rect x="{x}" y="{y-1}" width="{52*v}" height="2"/>{mark}<text x="{x+202+46*m}" y="{y+4}" font-size="12">{v:.2f}×</text></g>')
    (root/'axes.svg').write_text('\n'.join(svg+['</svg>']))
