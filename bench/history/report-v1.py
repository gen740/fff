"""Build descriptive statistics and paired histograms with the standard library."""
import csv
import math
from collections import defaultdict
from pathlib import Path
from statistics import quantiles, median

root = Path('results')
data = {}
limits = defaultdict(float)
checks = {}
for path in sorted(root.glob('*-*.csv')):
    groups = defaultdict(list)
    with path.open() as source:
        for row in csv.DictReader(source):
            key = row['case'], row['mode']
            case_id = row['case'], row['batch'], row['count']
            signature = row['count'], row['bytes'], row['checksum']
            if checks.setdefault(case_id, signature) != signature:
                raise ValueError((path, case_id, signature))
            groups[key].append(tuple(float(row[f]) for f in ('fast_float', 'fff', 'bytes', 'count')))
    data[path.stem] = groups
    for key, rows in groups.items():
        for series in list(zip(*rows))[:2]:
            limits[key] = max(limits[key], quantiles(series, n=100, method='inclusive')[98])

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

def panel(key, rows, x, y):
    a,b,_,_ = zip(*rows)
    step = math.ceil(limits[key]*1.08/4)*4/40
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
    height = 90+230*(len(groups)//2)
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1020" height="{height}" font-family="sans-serif">',
           '<defs><pattern id="stripe" width="5" height="5" patternUnits="userSpaceOnUse"><path d="M0 5L5 0" stroke="#e67816" stroke-width="2"/></pattern></defs>',
           '<rect width="100%" height="100%" fill="white"/>',
           f'<text x="25" y="32" font-size="22">{name}   /   double</text>',
           '<text x="25" y="55" font-size="14">Share of batches per bin · medians and paired speedup · last bin includes overflow</text>']
    for i,(key,rows) in enumerate(groups.items()):
        svg.append(panel(key,rows,25+500*(i%2),92+230*(i//2)))
    (root/(name+'.svg')).write_text('\n'.join(svg+['</svg>']))

lengths = defaultdict(dict)
for path in sorted((root/'lengths').glob('*.csv')):
    target,variant = path.stem.rsplit('-',1)
    values = defaultdict(list)
    with path.open() as source:
        for row in csv.DictReader(source):
            key = row['case'], row['batch']
            signature = row['count'], row['bytes'], row['checksum']
            if checks.setdefault(key, signature) != signature:
                raise ValueError((path,key))
            values[row['mode'],int(row['case'])].append(float(row['fast_float'])/float(row['fff']))
    lengths[target][variant] = {k:median(v) for k,v in values.items()}

def plot_lengths(choices, filename):
    ceiling = math.ceil(max(max(v.values()) for t in lengths.values() for v in t.values()))
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="1050" height="{110+len(lengths)*290}" font-family="sans-serif">',
           '<rect width="100%" height="100%" fill="white"/>',
           '<text x="30" y="35" font-size="22">Median speedup over fast_float by token length</text>',
           '<text x="30" y="62" font-size="15">72 paired batches per point · 4096 decimals each · 1× = parity · length includes sign and decimal point</text>']
    for j,(target,variants) in enumerate(lengths.items()):
        for i,mode in enumerate(('single','stream')):
            svg.append(f'<g transform="translate({60+510*i} {105+290*j})" font-size="13">')
            svg.append(f'<text font-size="17">{target} / {mode}</text>')
            for k in range(ceiling+1):
                y = 215-175*k/ceiling
                color = '#46556a' if k==1 else '#dae2ed'
                svg.append(f'<text x="-24" y="{y+4}">{k}×</text><path d="M0 {y}h425" stroke="{color}"/>')
            for k in range(3,21):
                svg.append(f'<text x="{25*(k-3)-5}" y="235">{k}</text>')
            for n,(variant,color,dash) in enumerate(choices):
                if variant not in variants:
                    continue
                points = ' '.join(f'{25*(k-3)},{215-175*variants[variant][mode,k]/ceiling}' for k in range(3,21))
                svg.append(f'<polyline fill="none" stroke="{color}" stroke-width="2.5" stroke-dasharray="{dash}" points="{points}"/>')
                svg.append(f'<text x="{225+n*85}" fill="{color}">{variant}</text>')
            svg.append('<text x="165" y="255">Token bytes</text></g>')
    (root/filename).write_text('\n'.join(svg+['</svg>']))

if lengths:
    plot_lengths([('intrinsic','#095ba1','none'),('assembly','#c65500','6 3')], 'lengths-partial.svg')
    plot_lengths([('intrinsic','#095ba1','none'),('full3','#c65500','6 3')], 'lengths.svg')
    plot_lengths([('intrinsic','#095ba1','none'),('swar','#c65500','6 3')], 'lengths-swar.svg')
    plot_lengths([('full1','#095ba1','none'),('full2','#c65500','6 3'),('full3','#663f95','2 2')], 'lengths-full.svg')
