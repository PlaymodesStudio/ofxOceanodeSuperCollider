import json,glob,os,collections
B=os.path.expanduser('~/Documents/OF/of_playmodes/openFrameworks/apps/Playmodes/OceanAudio/bin/data/nodeSnapshots/PolycombBetaBox/banks')
snd={r['key']:r for r in json.load(open('sounddefaults.json'))}
mp=json.load(open('mapdefaults.json'))
def d(k): return snd[k]['def'] if k in snd else mp[k][0]
def nd(s,k):
    if k not in s or isinstance(s[k],list): return False
    try: return abs(float(s[k])-float(d(k)))>1e-6
    except: return False
F={
 'Ring mod':['Ring_Mod'],
 'SubOSC':['Sub_Level'],
 'Delta source':['Delta_Gain'],
 'Osc sine vibrato (1.7)':['Osc_Sine_Vibrato'],
 'Comb 1.7 loop extras':['Comb_Post_Saturator','Comb_Extra_Samples'],
 'Output gain':['Output_Gain'],
 'Pan law not default':['Pan_Law'],
 'Fold shaper':['Shaper'],
 'Tremolo PolycombBox law':['Trem_Law'],
 'Amp law PolycombBox':['Amp_Law'],
 'Comb saturation/mix law':['Comb_Saturation','Comb_Mix_Law'],
 'FM index model':['FM_Index'],
 'Osc level':['Osc_Level'],
 'Velocity':['Velocity'],
 'Harmony steps':['Pitch_Steps'],
 'Random index':['Osc_Map_Random','Comb_Map_Random'],
 'Random octave':['Osc_Map_Oct_Random','Comb_Map_Oct_Random'],
 'Random key (comb)':['Comb_Map_Key_Random'],
 'Random transpose':['Osc_Map_Tr_Random'],
 'Scale glide':['Osc_Map_Glide','Comb_Map_Glide'],
 'Voice glide':['Osc_Map_Voice_Glide','Comb_Map_Voice_Glide'],
 'Key follow':['Osc_Map_Key_Follow','Comb_Map_Key_Follow'],
 'Whole keys':['Osc_Map_Whole_Keys','Comb_Map_Whole_Keys'],
 'Round pitch':['Osc_Map_Round','Comb_Map_Round'],
 'Waves/Reverse/Group':['Osc_Map_Waves','Comb_Map_Waves','Osc_Map_Reverse','Comb_Map_Reverse','Osc_Map_Group','Comb_Map_Group'],
 'Detune wide':['Osc_Map_Detune_Wide','Comb_Map_Detune_Wide'],
 'Vibrato law PolycombBox':['Pitch_Vibrato_Law'],
}
rows=[];banks=collections.defaultdict(int)
for f in sorted(glob.glob(B+'/*.json')):
    b=os.path.basename(f)[:-5]
    for s in json.load(open(f))['slots']:
        if isinstance(s,dict) and s: rows.append((b,s)); banks[b]+=1
print('banks',dict(banks))
for name,keys in F.items():
    hit=[b for b,s in rows if any(nd(s,k) for k in keys)]
    c=collections.Counter(hit)
    print(f"{name:28s} {len(hit):4d}  "+' '.join(f"{k}:{v}" for k,v in sorted(c.items())))
# custom shapes
cu=sum(1 for b,s in rows if nd(s,'Osc_Map_Shape') and int(float(s['Osc_Map_Shape']))==3 or (nd(s,'Comb_Map_Shape') and int(float(s['Comb_Map_Shape']))==3))
print('Custom shape',cu)
