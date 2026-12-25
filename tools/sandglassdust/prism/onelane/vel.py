from r_strikes import *
import fitpart, json
res={}
for v in (16,40,64,96,127):
    tag='v%d_'%v
    if not os.path.exists(W+'/nrt/%s61.wav'%tag): strikes(61,ns=24,vel=v,tag=tag)
    rows=fitpart.analyse(61,tag,verbose=False,nmax=8)
    res[v]=rows; print(v,' '.join('%.2f:%.1f'%(r['ratio'],r['power_off_db']) for r in rows[:8]),' decay1 %.1f'%rows[0]['decay_db_s'],flush=True)
json.dump(res,open(W+'/tab/vel61.json','w'),indent=1)
