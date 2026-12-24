# Model strikes against Prism strikes: per pitch and partial, frequency (cents), decay (%), power at note-off (dB), coherent part, spread
import json,sys,numpy as np,pmodel
W=pmodel.W
def cmp(tag='m',verbose=True):
    tg=pmodel.targets(); R={}; rows=[]
    for p in pmodel.PITCHES:
        a=json.load(open(W+'/tab/s%d.json'%p)); b=json.load(open(W+'/tab/%s%d.json'%(tag,p)))
        for k in range(13):
            # nearest model partial to Prism's
            j=min(range(len(b)),key=lambda i:abs(b[i]['freq']-a[k]['freq']))
            if abs(1200*np.log2(b[j]['freq']/a[k]['freq']))>30: continue
            rows.append((p,k+1,1200*np.log2(b[j]['freq']/a[k]['freq']),100*(b[j]['decay_db_s']/a[k]['decay_db_s']-1),b[j]['power_off_db']-a[k]['power_off_db'],b[j]['power_off_db']-tg[p][k][2],b[j]['coherent'],a[k]['coherent'],b[j]['sd_db'],a[k]['sd_db'],b[j]['keydown_db'],a[k]['keydown_db'],b[j].get('energy_db',0)-a[k].get('energy_db',0)))
    r=np.array(rows)
    if verbose:
        print('partial: n | freq cents mean/max | decay %% mean/max | power dB model-Prism raw mean, sd | model-smoothed target mean, sd | coherent model/Prism | sd dB model/Prism | keydown model/Prism | energy over the note, model-Prism mean, sd')
        for k in range(1,14):
            m=r[r[:,1]==k]
            print('%2d: %2d | %+.2f / %.2f | %+.2f / %.2f | %+.2f sd %.2f | %+.2f sd %.2f | %.2f / %.2f | %.1f / %.1f | %+.1f / %+.1f | %+.2f sd %.2f'%(k,len(m),m[:,2].mean(),np.abs(m[:,2]).max(),m[:,3].mean(),np.abs(m[:,3]).max(),m[:,4].mean(),m[:,4].std(),m[:,5].mean(),m[:,5].std(),m[:,6].mean(),m[:,7].mean(),m[:,8].mean(),m[:,9].mean(),m[:,10].mean(),m[:,11].mean(),m[:,12].mean(),m[:,12].std()))
        print('all: power model-Prism mean %+.2f dB, sd %.2f; model-target mean %+.2f sd %.2f; |freq| max %.2f cents; |decay| max %.2f %%'%(r[:,4].mean(),r[:,4].std(),r[:,5].mean(),r[:,5].std(),np.abs(r[:,2]).max(),np.abs(r[:,3]).max()))
    print('energy over the note, all partials and pitches: model-Prism mean %+.2f dB, sd %.2f'%(r[:,12].mean(),r[:,12].std()))
    return r
if __name__=='__main__': cmp(sys.argv[1] if len(sys.argv)>1 else 'm')
