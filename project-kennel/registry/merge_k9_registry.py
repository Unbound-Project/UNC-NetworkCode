import argparse,csv,io
from pathlib import Path
p=argparse.ArgumentParser();p.add_argument('--base-assets',required=True);p.add_argument('--output',required=True);a=p.parse_args()
base=Path(a.base_assets).resolve();out=Path(a.output).resolve();here=Path(__file__).resolve().parent
assert out!=base and base not in out.parents,'Use an output directory outside the base asset tree'
with (base/'mp/gametypestable.csv').open(newline='',encoding='utf-8-sig') as f:rows=list(csv.reader(f))
with (here/'k9_gametype_row.csv').open(newline='') as f:new=next(csv.reader(f))
found=[i for i,r in enumerate(rows) if len(r)>1 and r[1]=='k9'];assert len(found)<=1,'Duplicate existing k9 rows'
if found:
    old=rows[found[0]];new[5]=old[5];rows[found[0]]=new
else:
    used={int(r[5]) for r in rows if len(r)>5 and r[5].isdigit()}
    if int(new[5]) in used:new[5]=str(max(used,default=0)+1)
    rows.append(new)
    for r in rows:
        if r and r[0] in ('maxnum_gametype','total_filesharegametype'):
            assert len(r)>1 and r[1].isdigit(),'Review nonnumeric mode counter';r[1]=str(int(r[1])+1)
registry=(base/'maps/mp/gametypes/_gametypes.txt').read_text()
assert sum(line.strip()=='k9' for line in registry.splitlines())<=1,'Duplicate k9 registry entries'
if not any(line.strip()=='k9' for line in registry.splitlines()):registry=registry.rstrip()+'\nk9\n'
targets=[out/'mp/gametypestable.csv',out/'maps/mp/gametypes/_gametypes.txt']
assert not any(x.exists() for x in targets),'Output already exists; inspect it before regenerating'
for t in targets:t.parent.mkdir(parents=True,exist_ok=True)
with targets[0].open('w',newline='') as f:csv.writer(f).writerows(rows)
targets[1].write_text(registry)
print('Generated copies only. Review branch-specific UI ID',new[5],'and counters before merging. Base files unchanged.')
