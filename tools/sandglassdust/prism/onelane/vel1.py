# velocity: the one-lane design at velocities 16..96 (pitch 61, 24 strikes) against Prism (tab/vel61.json), level change from 127
import m1_strikes, fitpart, json
V=json.load(open(m1_strikes.W+'/tab/vel61.json'))
ref=fitpart.analyse(61,'o',verbose=False,nmax=8)
for v in (16,40,64,96):
    m1_strikes.run(61,'ov%d_'%v,ns=24,vel=v/127.0); r=fitpart.analyse(61,'ov%d_'%v,verbose=False,nmax=8)
    d=[r[i]['power_off_db']-ref[i]['power_off_db'] for i in range(8)]; p=[V[str(v)][i]['power_off_db']-V['127'][i]['power_off_db'] for i in range(8)]
    print('velocity %3d, partials 1..8, dB from velocity 127: one-lane %s | Prism %s'%(v,' '.join('%+.1f'%x for x in d),' '.join('%+.1f'%x for x in p)),flush=True)
