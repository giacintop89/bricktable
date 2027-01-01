#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
"""Builds 8-frame wavetables from the Adventure Kid Waveforms zip (CC0, Kristoffer Ekstrand).
Usage: make_akwf_tables.py AKWF.zip output-folder. Reads the zip in memory, extracts nothing."""
import cmath,collections,io,math,pathlib,struct,sys,wave,zipfile
FAMILIES={'ebass':'EL BASS','dbass':'DOUBLE BASS','eguitar':'EL GUITAR','aguitar':'AC GUITAR','epiano':'EL PIANO',
 'piano':'PIANO','clavinet':'CLAVINET','eorgan':'EL ORGAN','hvoice':'HUMAN VOICE','fmsynth':'FM SYNTH','cello':'CELLO',
 'violin':'VIOLIN','altosax':'SAX','flute':'FLUTE','clarinett':'CLARINET','oboe':'OBOE','theremin':'THEREMIN',
 'vgame':'VIDEO GAME','distorted':'DISTORTED','granular':'GRANULAR'}
SIZE=2048
def cubic(x,at):
    i=int(at);t=at-i;n=len(x);a,b,c,d=x[(i-1)%n],x[i%n],x[(i+1)%n],x[(i+2)%n]
    return b+.5*t*(c-a+t*(2*a-5*b+4*c-d+t*(3*(b-c)+d-a)))
archive=zipfile.ZipFile(sys.argv[1]);out=pathlib.Path(sys.argv[2]);out.mkdir(parents=True,exist_ok=True)
groups=collections.defaultdict(list)
for name in sorted(archive.namelist()):
    if name.lower().endswith('.wav') and '/' in name:groups[name.split('/')[-2].replace('AKWF_','')].append(name)
for family,title in FAMILIES.items():
    waves=[]
    for name in groups[family]:
        with wave.open(io.BytesIO(archive.read(name))) as w:
            if w.getsampwidth()!=2 or w.getnchannels()!=1 or not 100<=w.getnframes()<=4096:continue
            x=[v/32768 for (v,) in struct.iter_unpack('<h',w.readframes(w.getnframes()))]
        n=len(x);bins=[]
        for h in range(1,33):
            step=cmath.exp(-2j*math.pi*h/n);phase=1;total=0
            for v in x:total+=v*phase;phase*=step
            bins.append(total)
        energy=sum(abs(b)**2 for b in bins)
        if energy<1e-6:continue
        bright=sum((h+1)*abs(b) for h,b in enumerate(bins))/sum(map(abs,bins))
        # Start every cycle where its fundamental rises, so neighbouring frames morph without cancelling.
        shift=(-cmath.phase(bins[0])-math.pi/2)/(2*math.pi)*n if abs(bins[0])**2>energy*1e-4 else 0
        waves.append((bright,name,x,shift))
    waves.sort(key=lambda w:w[:2]);frames=[]
    for k in range(8):
        _,_,x,shift=waves[round(k*(len(waves)-1)/7)];n=len(x)
        frames+=[cubic(x,(i*n/SIZE+shift)%n) for i in range(SIZE)]
    top=max(map(abs,frames));data=b''.join(struct.pack('<h',round(v/top*32000)) for v in frames)
    marker=b'<!>2048 01000000 wavetable (AKWF CC0)'.ljust(48)
    body=b'WAVE'+b'fmt '+struct.pack('<IHHIIHH',16,1,1,44100,88200,2,16)+b'clm '+struct.pack('<I',48)+marker+b'data'+struct.pack('<I',len(data))+data
    (out/(title+'.wav')).write_bytes(b'RIFF'+struct.pack('<I',len(body))+body)
    print(f'{title}: 8 frames from {len(waves)} waves')
(out/'LICENSE-AKWF.txt').write_text('Tables made from the Adventure Kid Waveforms by Kristoffer Ekstrand, CC0 1.0 (public domain).\nhttps://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/\n')
