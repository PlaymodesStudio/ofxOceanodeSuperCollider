    # ---- replacement for the body of `elif idx==9:` in tools/sandglassdust/gen.py (rhythm) ----
    # Sampled TRK-01 bar (unchanged) -> blackholes (gate 14 ms behind the grid) -> LiveBuffer's FILTER RAMPS, switched on all the time
    # (decoded preset of note 82, tools/sandglassdust/rhythm/REPORT.md) -> CompressorPro (refit with the filter in place) -> MSMax.
    # Filter Ramps, as decoded and measured:
    #   cutoff = a new value on every 1/8 note, P = 92.43 - 73.25 * u, u = Reaktor's own random (32-bit LCG, seed 0) mapped 0..1;
    #            steps land on one sample (Reaktor: about 3 ms after the grid, no glide), driven here by an audio cable (no parameter lag);
    #   filter = Reaktor Multi/HP 4-Pole, its 2-pole band-pass output, Res 0.70 -> CompensatedSVF BP Res 0.75 (shape within 1 dB, 45 Hz..4.5 kHz);
    #   then LiveBuffer's waveshaper on the same notes (soft limiting of the band-pass peaks) -> SoftSaturator 0.5621, and its low-pass -> Filter4Pole LP 118 / Q 2.
    #   The model runs 4.72 dB above Reaktor's level: folded into CompressorPro's Threshold / Makeup (exact for a linear detector).
        bar=np.load(os.path.join(HERE,'nrt','trk.npy') if os.path.exists(os.path.join(HERE,'nrt','trk.npy')) else os.path.join(HERE,'data','trk01_dry_9bars.npy'))[int(3.0*SR):int(6.0*SR)]      # the second bar of the dry Reaktor render (starts on a bar line)
        os.makedirs(os.path.join(OUT,'samples'),exist_ok=True)
        wavwrite(os.path.join(OUT,'samples','trk01_bar.wav'),np.stack([bar[:,0],bar[:,0]],1))   # REAPER's pins fed the chain TRK-01's left output on both channels
        ttl=track(STRIPNAMES[idx],idx,isWaveTrack=True,waveTrackHeight=48.0,channelSource='SC_Timeline_Wave_Track_1',channelCanvas=canvas)
        ttl['clips']=[clip('TRK-01 bar',0.0,BEATS,[],waveFilePath=REL+'samples/trk01_bar.wav',waveFileDurationBeats=4.0,contentDurationBeats=4.0,waveGain=1.0,waveLoop=True,
            contentOffsetBeats=0.0,waveCrossfadeCurve="Equal power",waveFadeInTension={"inflection":0.5,"steepness":2.0},waveFadeOutTension={"inflection":0.5,"steepness":2.0},
            waveFadeInBeats=0.0,waveFadeOutBeats=0.0)]
        mc.add('SC Timeline Wave Track',1,{"Mute_When_Stopped":"0","Playback_Rate":"1","Volume":"1","Wave_Track":"0","expanded":True,"Channel_Track":"root#tl_1|"+ttl['id']},X(0))
        tp=transport_pins(mc,mkey,-380.0)
        # blackholes as in this chain's saved state: a roll every 1/32 note, about half of them pass
        lg,rv=blackholes(mc,tp,1,0.5,2,X(1),roll_dy=-860.0)
        # Reaktor's blackholes switches 14 ms after the grid in REAPER (every edge, 5 renders): delay the roll, not the audio
        cd='SC_ChannelDuplicator*_1'
        dl=mc.add('SC Delay*',1,{"N_Chan":"2","Delayms":[14.0],"Mix":[1.0],"expanded":True},(X(1)[0]+1380.0,X(1)[1]-860.0))
        mc.conn[cd]['Out'].pop(lg); mc.cable(cd,'Out',dl,'In'); mc.cable(dl,'Out',lg,'In1')
        # FILTER RAMPS cutoff: 1/8-note pulses -> Reaktor's random (LCG seed 0) -> -1..1 mapped to P 92.43..19.18 -> audio cable into Cutp
        sy=X(1)[1]-420.0
        pt=mc.add('SC TransportPulse*',2,{"Barbeats":4.0,"Beattransport":0.0,"Bpm":BPM,"Division":5,"N_Chan":"1","On":"1","Playing":0.0,"expanded":True},(X(1)[0],sy))
        for r_,port in zip(tp,('Beattransport','Bpm','Playing')): mc.cable(r_,'Value',pt,port)
        cr=mc.add('SC CongruentialRandom*',1,{"Mode":0,"N_Chan":"1","On":"1","Reset":0,"Seed":0.0,"Trigger":0,"expanded":True},(X(1)[0]+460.0,sy))
        c2=mc.add('SC ChannelDuplicator*',2,{"Idx":[0,0],"N_Chan":"2","On":"1","expanded":True},(X(1)[0]+920.0,sy))
        mp=mc.add('SC Mapper*',1,{"N_Chan":"2","Mininput":[-1.0],"Maxinput":[1.0],"Minoutput":[92.43],"Maxoutput":[19.18],"Iquantize":[0],"expanded":True},(X(1)[0]+1380.0,sy))
        mc.cable(pt,'Out',cr,'Trigger'); mc.cable(cr,'Out',c2,'In'); mc.cable(c2,'Out',mp,'In')
        sv=mc.add('SC CompensatedSVF*',1,{"N_Chan":"2","Cutp":[56.0],"Res":[0.75],"Type":[1],"expanded":True},X(2))
        ss=mc.add('SC SoftSaturator*',1,{"N_Chan":"2","Amount":[0.5621],"Mix":[1.0],"expanded":True},X(3))
        lp=mc.add('SC Filter4Pole*',1,{"N_Chan":"2","Cutp":[118.0],"Q":[2.0],"Type":[0],"Mix":[1.0],"Fm_in":[0.0],"expanded":True},X(4))
        mc.cable(mp,'Out',sv,'Cutp')
        mc.comments=[('BLACKHOLES GATE: a roll every 1/32 note, about half pass; Delay = the original gate switches 14 ms after the grid',X(1)[0]-40.0,-900.0,1880.0,330.0),
                     ('FILTER RAMPS (LiveBuffer, preset of note 82, always on): every 1/8 a new random cutoff (Reaktor\'s random, P 92.4..19.2) -> band-pass Cutp',X(1)[0]-40.0,-460.0,1880.0,330.0)]
        # LiveBuffer + ReaComp: CompressorPro fitted against REAPER's ReaComp with the filter engaged (Threshold -23.35 / Makeup 8.84 at Reaktor's level, minus/plus 4.72 dB)
        mc.add('SC CompressorPro*',1,{"N_Chan":"2","Threshold":-28.07,"Ratio":12.95,"Knee":6.21,"Attack":2.99,"Release":68.0,"Range":60.0,"Makeup":13.56,
            "Automakeup":0,"Link":1.0,"Rms":1.0,"Schpf":102.75,"Keysource":0,"Lookahead":0,"Mix":1.0,"Rmswindow":29.8,"Sclpf":505.0,"expanded":True},X(5))
        # MSMAX as the MSMax SynthDef: nulls against REAPER's MSMAX at -107 dB
        mc.add('SC MSMax*',1,{"N_Chan":"2","Amount":[6.0],"Max":1,"Release":[100.0],"Mix":[0.5],"Limit":1,"Limitrelease":[100.0],"expanded":True},X(6)); mc.add('Router ScBus',1,router_out(),X(7))
        mc.cable('SC_Timeline_Wave_Track_1','Out',lg,'In2'); mc.cable(lg,'Out',sv,'In'); mc.cable(sv,'Out',ss,'In'); mc.cable(ss,'Out',lp,'In')
        mc.cable(lp,'Out','SC_CompressorPro*_1','In'); mc.cable('SC_CompressorPro*_1','Out','SC_MSMax*_1','In'); mc.cable('SC_MSMax*_1','Out','Router_ScBus_1','Value')
        strip(idx,tr['vol']*SQ2)
    # ---- end of the branch ----
    #
    # One more line outside this branch (the mute tracks are built after the track loop): the track's MIDI note 3 (72.0-72.56 s) closes
    # Reaktor's blackholes for one beat in REAPER (72.0-72.75 s silent in all renders). To match, replace the rhythm mute line by:
    #   tracks.append(mute_track('rhythm mute',[(a,72.75 if abs(b-72.0)<0.01 else b) for a,b in env_mutes(9)],False,[TID[9]]))
