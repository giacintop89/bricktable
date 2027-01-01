#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
"""Builds, tests and packages BrickTable. What each target does is in docs/DEVELOPMENT.md.
The SDL link stub made for the console is never packaged."""
import argparse, os, pathlib, re, shlex, shutil, struct, subprocess, sys, tempfile, zipfile

ROOT=pathlib.Path(__file__).resolve().parent
SOURCE,TESTS,APP=ROOT/'source',ROOT/'tests',ROOT/'Apps/BrickTable'
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('target',choices=['trimui','mac','test','test-app','png','zip'])
parser.add_argument('--build-dir',type=pathlib.Path,default=ROOT/'build')
args=parser.parse_args()
build=args.build_dir.resolve();build.mkdir(parents=True,exist_ok=True)
flags=['-std=c11','-D_POSIX_C_SOURCE=200809L','-O3','-ffp-contract=fast','-fno-math-errno','-Wall','-Wextra','-I'+str(SOURCE)]
core=[SOURCE/(name+'.c') for name in ('synth','tables','import','presets','bank','phrase','perform','control','effects')]
application=[*core,SOURCE/'audio.c',SOURCE/'app.c']
sdl=pathlib.Path(os.environ.get('SDL2_PREFIX','/opt/homebrew/opt/sdl2'))
sdl_flags=['-I'+str(sdl/'include/SDL2'),'-L'+str(sdl/'lib'),'-Wl,-rpath,'+str(sdl/'lib'),'-lSDL2','-lm','-lpthread']
desktop=build/'BrickTable-mac'

def run(command,**more):
    print(shlex.join(map(str,command)),flush=True)
    subprocess.run(list(map(str,command)),check=True,**more)

def phrase(path,bpm,root,notes):
    """A MIDI file as the app writes them: a grid of 1/16, notes as (step, key, steps)."""
    def length(n):return bytes([n]) if n<128 else bytes([128|n>>7,n&127])
    text=f'BrickTable root {root} grid 3 steps 16'.encode()
    track=b'\x00\xff\x51\x03'+(60000000//bpm).to_bytes(3,'big')+b'\x00\xff\x01'+bytes([len(text)])+text;now=0
    for step,key,steps in notes:
        track+=length(step*24-now)+bytes([0x90,key,90])+length(steps*24)+bytes([0x80,key,64]);now=(step+steps)*24
    track+=length(16*24-now)+b'\xff\x2f\x00'
    path.write_bytes(b'MThd'+struct.pack('>IHHH',6,0,1,96)+b'MTrk'+struct.pack('>I',len(track))+track)

def filter_presets():return [line for line in (APP/'Presets/FILTER.txt').read_text().splitlines() if line[:1]!='#']

def stage(folder,prove=False):
    """Files the app finds when it is tried on a computer: presets, tables, one more preset for each table, two phrases."""
    presets,tables,phrases=(folder/name for name in ('P','T','PH'))
    presets.mkdir();phrases.mkdir()
    shutil.copy(APP/'Presets/FILTER.txt',presets);shutil.copytree(APP/'Tables',tables)
    values=filter_presets()[0].split('|')[4];names=sorted(path.relative_to(tables).as_posix() for path in tables.rglob('*.wav'))
    if prove:(presets/'TEST.txt').write_text(''.join(f'TEST|TABLE {i+1}|{name}|{name}|{values}\n' for i,name in enumerate(names)))
    phrase(phrases/'ALPHA.mid',86,60,[(0,60,3),(3,67,1),(4,70,2),(8,65,2),(11,63,1),(12,58,3)])
    phrase(phrases/'TEST.mid',120,48,[(0,48,1),(2,48,1),(4,60,1),(6,51,2),(8,48,1),(10,55,1),(12,58,1),(13,60,2)])
    return {**os.environ,'BRICKTABLE_TABLES':'T','BRICKTABLE_PRESETS':'P','BRICKTABLE_PHRASES':'PH'}

def make_desktop():
    run(['clang',*flags,*application,*sdl_flags,'-o',desktop])

if args.target=='test':
    run(['clang',*flags,*core,TESTS/'test_synth.c','-lm','-o',build/'test_synth']);run([build/'test_synth',build/'test-settings.cfg'])
    run(['clang',*flags,TESTS/'test_queue.c','-lpthread','-o',build/'test_queue']);run([build/'test_queue'])
elif args.target=='test-app':
    program=build/'test_app'
    run(['clang',*flags,'-w','-g','-fsanitize=undefined','-fno-sanitize-recover=undefined',*core,SOURCE/'audio.c',TESTS/'test_app.c',*sdl_flags,'-o',program])
    with tempfile.TemporaryDirectory(dir=build) as folder:
        folder=pathlib.Path(folder);env=stage(folder,True);os.mkfifo(folder/'in');(folder/'out.mid').touch()
        run([program],cwd=folder,env={**env,'SDL_VIDEODRIVER':'dummy','SDL_AUDIODRIVER':'dummy','BRICKTABLE_MIDI_IN':'in','BRICKTABLE_MIDI_OUT':'out.mid'})
elif args.target=='mac':
    make_desktop()
elif args.target=='png':
    make_desktop();shots=ROOT/'docs/screenshots'
    with tempfile.TemporaryDirectory(dir=build) as folder:
        folder=pathlib.Path(folder);env=stage(folder)
        lines=filter_presets()
        (folder/'P/USER.txt').write_text('\n'.join('|'.join([group,name,*lines[i].split('|')[2:]]) for i,(group,name) in enumerate((('USER','LONG LEAD'),('USER','NIGHT PAD'),('LIVE SET','INTRO BASS'),('LIVE SET','VERSE PAD'))))+'\n')
        for name,page,*more in (('1-wave',0),('2-osc',1),('3-amp',2),('4-filter',3),('5-mod1',4),('6-mod2',5),
                                ('7-fx',6),('8-eq',7),('9-arp',8),('10-seq',9),('11-seq-write',9,'--play'),('12-pad',10,'--chord',2),
                                ('13-pad-play',10,'--play'),('17-pad-sound',10,'--play','--pads',40),('14-setup',11),('15-preset-menu',12),('16-rename',13)):
            subprocess.run([str(desktop),'--screenshot','a.bmp','--page',str(page),'--preset','0',*map(str,more)],check=True,cwd=folder,env=env,stdin=subprocess.DEVNULL,stderr=subprocess.DEVNULL)
            subprocess.run(['sips','-s','format','png',str(folder/'a.bmp'),'--out',str(shots/(name+'.png'))],check=True,stdout=subprocess.DEVNULL)
elif args.target=='zip':
    version=re.search(r'BrickTable (\d+\.\d+\.\d+)',(SOURCE/'audio.c').read_text())[1]
    assert ('BrickTable '+version).encode() in (APP/'bricktable').read_bytes(),'bricktable is not of this version: build.py trimui'
    out=ROOT/'dist'/f'BrickTable-{version}-TrimUI.zip';out.parent.mkdir(exist_ok=True)
    with zipfile.ZipFile(out,'w',zipfile.ZIP_DEFLATED) as package:
        for path in sorted(APP.rglob('*')):
            if path.is_file() and not path.name.startswith('.'):package.write(path,path.relative_to(ROOT))
    print(out)
else:
    zig=[sys.executable,'-m','ziglang','cc','-target','aarch64-linux-gnu.2.28','-mcpu=cortex_a53']
    text='\n'.join(path.read_text() for path in application)
    symbols=set(re.findall(r'\b(SDL_[A-Za-z0-9_]+)\s*\(',text))|{'SDL_memset','SDL_SaveBMP_RW','SDL_RWFromFile'}
    stub=build/'sdl_link_stub.c'
    stub.write_text('\n'.join('void '+name+'(void) {}' for name in sorted(symbols))+'\n')
    library=build/'libSDL2-2.0.so.0'
    run([*zig,'-shared','-fPIC','-Wl,-soname,libSDL2-2.0.so.0',stub,'-o',library])
    out=APP/'bricktable'
    run([*zig,*flags,'-flto','-I'+str(SOURCE/'vendor/SDL2'),*application,library,'-Wl,--allow-shlib-undefined','-Wl,-z,now','-lm','-lpthread','-s','-o',out])
    out.chmod(0o755);shutil.copyfile(ROOT/'docs/MANUAL.md',APP/'README.txt');shutil.copyfile(ROOT/'LICENSE',APP/'LICENSE.txt')
