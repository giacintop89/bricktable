# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
"""What every button does, in each mode: docs/maps/*.png, around the pictures of docs/screenshots.

python3 build.py png && python3 docs/maps.py     (needs Google Chrome; CHROME gives its path)
"""
import base64,os,pathlib,subprocess,tempfile
DOCS=pathlib.Path(__file__).resolve().parent;OUT=DOCS/'maps';OUT.mkdir(exist_ok=True)
CHROME=os.environ.get('CHROME','/Applications/Google Chrome.app/Contents/MacOS/Google Chrome')
K=1.75
def P(x,y):return 476+(x-330)*K,30+(y-90)*K

def console():
    """The console from above and from the front: a plain drawing, with the buttons where they are."""
    s=[]
    def box(x,y,w,h,r,fill,line='#b9c1c5'):
        a,b=P(x,y);s.append(f'<rect x="{a}" y="{b}" width="{w*K}" height="{h*K}" rx="{r*K}" fill="{fill}" stroke="{line}" stroke-width="2"/>')
    def disc(x,y,r,fill,line='#aab3b8'):
        a,b=P(x,y);s.append(f'<circle cx="{a}" cy="{b}" r="{r*K}" fill="{fill}" stroke="{line}" stroke-width="2"/>')
    for x,w in ((377,56),(435,33),(557,33),(592,56)):box(x,99,w,26,6,'#c3cace')
    box(342,119,344,42,9,'#e6eaec');box(491,107,43,12,3,'#9aa4a9')
    box(340,196,346,522,26,'#f3f5f6');box(342,198,342,266,10,'#101417','#101417')
    x,y=P(408,523);a,b=11*K,40*K
    s.append(f'<path d="M{x-a},{y-b}h{2*a}v{b-a}h{b-a}v{2*a}h{a-b}v{b-a}h{-2*a}v{a-b}h{a-b}v{-2*a}h{b-a}z" fill="#d5dbde" stroke="#aab3b8" stroke-width="2" stroke-linejoin="round"/>')
    for x,y in ((616,491),(584,523),(648,523),(616,555)):disc(x,y,15,'#d5dbde')
    for x in (440,587):disc(x,617,32,'#c3cace');disc(x,617,23,'#e2e6e8')
    for x in (472,512,552):disc(x,685,10,'#d5dbde')
    for x in (380,608):
        for k in range(12):disc(x+k%6*6+k//6*3,682+k//6*6,1.2,'#5b6a71','#5b6a71')
    return ''.join(s)

# side, height of the label, place on the console; 1: the line goes across and then up
BUTTONS={'L1':('l',62,(400,108)),'L2':('l',134,(451,110),1),'R1':('r',62,(628,108)),'R2':('r',134,(574,110),1),
 '↑':('l',640,(408,495)),'→':('l',706,(437,523)),'←':('l',772,(379,523)),'↓':('l',838,(408,551)),
 'X':('r',640,(616,491)),'Y':('r',706,(584,523)),'A':('r',772,(648,523)),'B':('r',838,(616,555)),
 'TRIMUI':('l',1112,(472,685)),'SELECT':('l',1178,(512,685),1),'START':('r',1112,(552,685))}
STYLE='''*{box-sizing:border-box;margin:0}body{width:1600px;height:1440px;background:#fff;color:#172024;font:500 20px/1.15 -apple-system,Helvetica,Arial;position:relative;overflow:hidden}
svg{position:absolute;inset:0;fill:none;stroke-width:3}.scr{position:absolute;border-radius:3px}
.ti{position:absolute;left:46px;top:250px;width:420px}.ti h1{font-size:46px;line-height:1.05;margin-bottom:16px}.ti p{font-size:23px;line-height:1.35}
.lb,.st,.ch{background:#eef1f2;border:2px solid #cfd6d9;border-radius:12px}.lb{position:absolute;width:400px;height:54px;display:flex;align-items:center;gap:12px;padding:0 16px}.lb b{font-size:24px;min-width:34px}.lb span{font-size:21px}
.st{position:absolute;top:880px;width:400px;padding:10px}.st h4{font-size:17px;color:#5b6a71;margin:0 6px 6px}.st div{padding:7px 10px;font-size:20px}.st b{display:inline-block;width:104px}
.bt{position:absolute;left:46px;right:46px;top:1226px}.bt h3{font-size:23px;margin-bottom:12px}.g{display:grid;grid-template-columns:repeat(4,1fr);gap:10px}.ch{padding:10px 14px;font-size:19px}.ch b{margin-right:10px}'''

def draw(name,shot,color,title,about,buttons,left,right,select):
    lines=[];labels=[]
    def line(side,y,at,across=0):
        x,out=(446,22) if side=='l' else (1154,-22);bx,by=P(*at)
        lines.append(f'<path d="M{x},{y} L{bx if across else x+out},{y} L{bx},{by}" stroke="#3d4a50"/><circle cx="{bx}" cy="{by}" r="6" fill="#3d4a50"/>')
        return 'right:1154px' if side=='l' else 'left:1154px'
    for key,place in BUTTONS.items():
        labels.append(f'<div class=lb style="{line(*place)};top:{place[1]-27}px"><b>{key}</b><span>{buttons[key]}</span></div>')
    for side,stick,click,does,x in (('l','LEFT STICK','L3',left,440),('r','RIGHT STICK','R3',right,587)):
        rows=''.join(f'<div><b>{k}</b>{d}</div>' for k,d in zip(('↑ ↓','← →',click+' click',click+' held'),does))
        if does[:2]==FX:rows=f'<div>{FX[0]}</div><div>{FX[1]}</div><div><b>{click} click</b>{does[2]}</div>'
        labels.append(f'<div class=st style="{line(side,972,(x,617))}"><h4>{stick}</h4>{rows}</div>')
    chips=''.join(f'<div class=ch><b>{k}</b>{d}</div>' for k,d in select)
    picture=base64.b64encode((DOCS/'screenshots'/(shot+'.png')).read_bytes()).decode();x,y=P(349,205)
    html=f'''<meta charset=utf8><style>{STYLE}</style><svg width=1600 height=1440>{console()}</svg>
<img class=scr style="left:{x}px;top:{y}px;width:{327*K}px;height:{242*K}px" src="data:image/png;base64,{picture}"><svg width=1600 height=1440>{"".join(lines)}</svg>
<div class=ti><h1 style="color:{color}">{title}</h1><p>{about}</p></div>{"".join(labels)}{'<div class=bt><h3>With SELECT held</h3><div class=g>'+chips+'</div></div>' if select else ''}'''
    with tempfile.TemporaryDirectory() as folder:
        page=pathlib.Path(folder)/'page.html';page.write_text(html)
        subprocess.run([CHROME,'--headless=new','--disable-gpu','--hide-scrollbars','--window-size=1600,1440',f'--screenshot={OUT/(name+".png")}',page.as_uri()],check=True,capture_output=True)
    print(name+'.png')

def keys(text):return dict(zip(('L1','L2','R1','R2','↑','↓','←','→','X','Y','A','B','SELECT','START'),text.split('|')),TRIMUI='leave the app and save')

BPM=('← / →','tempo −1 / +1 BPM');TR=('↑ / ↓','transpose the keys');HOME=('Y','reset transposition');GROUP=('A / B','group of presets');KNOBS=('START','knobs to initial values');PANIC=('START','panic: stop everything')
FX=('↑ delay  ·  ↓ chorus','← low cut  ·  → drive')
RS=(*FX,'HOLD on / off')
def page(name,shot,color,title,about,l2,l1,r2,r1,l3,sel,select,start='preset menu'):
    draw(name,shot,color,title,about,keys(f'{l1}|{l2}|{r1}|{r2}|previous page|next page|value −|value +|tap tempo|panic|next preset, keys|previous preset, keys|{sel}|{start}'),('cursor','cursor',l3,'MIDI Learn'),RS,select)
N=[GROUP,BPM,TR,HOME,KNOBS]
page('1-normal','1-wave','#172024','NORMAL','Every page except<br>PAD, SEQ and EQ','next preset folder','test note','keys −1 semitone','keys +1 semitone','–','save preset · held: reload',N)
page('2-pad-page','12-pad','#b86e00','PAD PAGE','L3: play the pads<br>with the console','inversion · off the pads: folder','try the pad','pads −1 semitone','pads +1 semitone','PLAY THE PADS','save preset · held: reload',N)
draw('3-playing-pads','13-pad-play','#4d8a12','PAD: PLAY','L3 to enter and leave.<br>D-pad and buttons are notes.<br>Right: pitch.<br>Left: timbre, ↑ loud and<br>open, ↓ soft and closed',
 keys('held: an octave above|inversion of the last pad|pads +1 semitone|pads −1 semitone|pad 2|pad 3|pad 1|pad 4|pad 6|pad 5|pad 8|pad 7|save the preset of the keys|menu of the pad sound'),
 ('expression of the pads','depth of LFO1','back to parameters','MIDI Learn'),('bend','chord of the next pad','HOLD on / off'),
 [('X','tap tempo'),('A / B','preset of the keys + / −'),('L3','range of the bend'),('R3','how many pads it moves'),PANIC,BPM,TR,HOME])
page('4-seq-page','10-seq','#1b6fa3','SEQ PAGE','L3: write the phrase','next preset folder','listen to the phrase','keys −1 semitone','keys +1 semitone','WRITE THE PHRASE','save phrase · held: reload',N)
draw('5-writing-phrase','11-seq-write','#1b6fa3','SEQ: WRITE','L3 to enter and leave.<br>The keys of the MiniLab write<br>and move on',
 keys('listen to the phrase|twice: clear the phrase|accent on the note|double the phrase|note +1 semitone|note −1 semitone|shorter note|longer note|tie the note|panic|rest|delete and go back|save the phrase|preset menu'),
 ('note ±1 octave','previous / next step','end','MIDI Learn'),(*FX,'repeat the previous note'),
 [('↑ / ↓','transpose the whole phrase'),('← / →','move the phrase by 1 step')])
page('6-eq-page','8-eq','#172024','EQ PAGE','L3: spectrum on / off','next preset folder','test note','keys −1 semitone','keys +1 semitone','SPECTRUM ON / OFF','save preset · held: reload',N)
draw('7-preset-menu','15-preset-menu','#6b46b8','PRESET MENU','START from any page.<br>While playing the pads you<br>choose theirs, otherwise the<br>one of the keys',
 keys('test note|new folder / move|up by 10 presets|down by 10 presets|up|down|go to the folders|go to the presets|rename|panic|load|back, then close|save the sound here|close'),
 ('previous / next folder','folders / presets','twice: delete'),RS,[])
draw('8-typing-name','16-rename','#6b46b8','TYPING A NAME','Renaming a preset or a<br>folder, or saving a phrase',
 keys('test note|not used|not used|not used|letter above|letter below|letter to the left|letter to the right|not used|panic|type the letter|delete the last one|cancel|confirm'),
 ('choose the letter','choose the letter','close without saving'),RS,[HOME])
