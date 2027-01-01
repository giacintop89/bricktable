/* SPDX-License-Identifier: GPL-3.0-only */
/* Copyright (C) 2026 giacintop89 */
/* The whole app, driven by a virtual joystick and MIDI events: pages, manager, play mode, sequencer, settings.
   build.py test-app prepares the files it expects and runs it. */
#define main app_main
#include "app.c"
#undef main
static SDL_Joystick *vj;static int fails;
#define OK(x) do{if(!(x)){fails++;printf("FAILED line %d: %s\n",__LINE__,#x);}}while(0)
#define P(i) bt_choice(i,app.synth->p[i])
static void b(int n,int v){SDL_JoystickSetVirtualButton(vj,n,v);SDL_Delay(120);}
static void press(int n){b(n,1);b(n,0);}
static void ax(int n,int v){SDL_JoystickSetVirtualAxis(vj,n,(Sint16)v);SDL_Delay(120);}
static void flick(int n,int v){ax(n,v);ax(n,0);}
static void hat(int v){SDL_JoystickSetVirtualHat(vj,0,(Uint8)v);SDL_Delay(120);}
static void tap(int v){hat(v);hat(0);}
#define SU flick(1,-32000)
#define GIU flick(1,32000)
#define SX flick(0,-32000)
#define DX flick(0,32000)
#define L2 do{ax(2,32767);ax(2,-32768);}while(0)
#define R2 do{ax(5,32767);ax(5,-32768);}while(0)
#define LEARN_L3 do{b(9,1);SDL_Delay(650);b(9,0);}while(0)
#define HOLD_SELECT do{b(6,1);SDL_Delay(900);b(6,0);}while(0)
static void *driver(void*u){(void)u;while(!app.audio)SDL_Delay(20);SDL_Delay(300);
 int id=SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER,6,15,1);vj=SDL_JoystickOpen(id);SDL_Delay(400);
 axis.left_x=0;axis.left_y=1;axis.right_x=3;axis.right_y=4;axis.l2=2;axis.r2=5;left_click=9;right_click=10;app.page=0;
 /* d-pad: pages and values */
 tap(SDL_HAT_DOWN);OK(app.page==1);tap(SDL_HAT_UP);tap(SDL_HAT_UP);OK(app.page==PAGE_SETUP);tap(SDL_HAT_DOWN);OK(app.page==0);
 hat(SDL_HAT_DOWN);SDL_Delay(1300);hat(0);OK(app.page>=3&&app.page<=5);app.page=PAGE_OSC;app.selected=2;
 float v=app.synth->p[MIX_B];tap(SDL_HAT_RIGHT);OK(app.synth->p[MIX_B]>v);tap(SDL_HAT_LEFT);tap(SDL_HAT_LEFT);OK(app.synth->p[MIX_B]<v);
 hat(SDL_HAT_RIGHT);hat(SDL_HAT_RIGHTUP);hat(SDL_HAT_UP);hat(0);OK(app.page==PAGE_OSC); /* diagonal: the page does not change */
 /* cursor */
 app.selected=0;DX;OK(app.selected==1);DX;OK(app.selected==1);GIU;OK(app.selected==3);GIU;GIU;OK(app.selected==5);SX;OK(app.selected==4);SU;SU;SU;OK(app.selected==0);
 ax(1,32000);SDL_Delay(900);ax(1,0);OK(app.selected==4);ax(1,12000);ax(1,0);OK(app.selected==4);app.selected=0;ax(0,20000);ax(1,30000);ax(0,0);ax(1,0);printf("diagonal: %d\n",app.selected);
 /* right stick: delay and chorus, drive and low cut; it goes back to the centre */
 float cut=app.synth->p[CUTOFF];int page=app.page;ax(3,32767);ax(4,-32768);SDL_Delay(200);OK(app.synth->stick[0]>.95f&&app.synth->stick[1]>.95f&&app.synth->p[CUTOFF]==cut&&app.page==page);
 ax(3,-32768);ax(4,32767);SDL_Delay(200);OK(app.synth->stick[0]<-.95f&&app.synth->stick[1]<-.95f&&app.page==page);ax(3,2000);ax(4,-2000);OK(app.synth->stick[0]==0&&app.synth->stick[1]==0);ax(3,0);ax(4,0);
 {b(4,1);ax(4,-32768);SDL_Delay(300);OK(app.synth->thrown.echo&&app.synth->thrown.sweep==0);ax(4,32767);SDL_Delay(200);OK(app.synth->thrown.sweep>.9f);ax(4,0);SDL_Delay(200);OK(app.synth->thrown.sweep==0);b(4,0);SDL_Delay(200);OK(app.synth->thrown.echo);press(2);OK(!app.synth->thrown.echo&&app.synth->idle);}
 /* buffer in SET */
 app.page=PAGE_SETUP;app.selected=1;GIU;OK(app.selected==3&&selected_param()==UI_BUFFER);OK(app.audio_spec.samples==256);
 tap(SDL_HAT_RIGHT);SDL_Delay(400);OK(app.audio_spec.samples==512&&app.controls.buffer==512);tap(SDL_HAT_RIGHT);SDL_Delay(300);OK(app.audio_spec.samples==512);
 tap(SDL_HAT_LEFT);SDL_Delay(300);tap(SDL_HAT_LEFT);SDL_Delay(300);tap(SDL_HAT_LEFT);SDL_Delay(300);OK(app.audio_spec.samples==128&&app.controls.buffer==128);app.message[0]=0;press(9);OK(app.controls.learn==-1&&!*app.message);LEARN_L3;OK(app.controls.learn==-1&&strstr(app.message,"CANNOT BE ASSIGNED"));
 tap(SDL_HAT_RIGHT);SDL_Delay(300);OK(app.audio_spec.samples==256);
 /* SELECT saves the preset, X is the tempo */
 {lock_audio();bt_preset(app.synth,32);unlock_audio();}int n0=bt_preset_count();press(6);OK(bt_preset_count()==n0+1&&app.synth->preset==n0&&!strcmp(bt_preset_group(n0),"USER")&&strstr(app.message,"NEW PRESET"));
 press(6);OK(bt_preset_count()==n0+1&&strstr(app.message,"UPDATED"));OK(app.audio_spec.samples==256);
 for(int bpm=70;bpm<=200;bpm+=65){for(int i=0;i<7;i++){Uint32 t0=SDL_GetTicks();SDL_JoystickSetVirtualButton(vj,3,1);SDL_Delay(40);SDL_JoystickSetVirtualButton(vj,3,0);while(SDL_GetTicks()-t0<60000u/bpm)SDL_Delay(1);}
  printf("tap %d -> %d\n",bpm,40+P(ARP_BPM));OK(abs(40+P(ARP_BPM)-bpm)<=(bpm>150?4:2));SDL_Delay(1800);}
 /* the chord of one pad */
 app.page=PAGE_PAD;app.selected=0;SU;OK(app.cursor_pad==0);SU;OK(app.cursor_pad==8);DX;DX;OK(app.cursor_pad==10);GIU;OK(app.cursor_pad==2);
 for(int i=0;i<3;i++)tap(SDL_HAT_RIGHT);OK(P(PAD_KIND+2)==3&&P(PAD_KIND+1)==0);b(4,1);OK(bt_active(app.synth)==3);b(4,0);SDL_Delay(100);
 lock_audio();bt_perform_midi(&app.perform,app.synth,0x99,41,100);app.last_pad_ms=SDL_GetTicks();unlock_audio();SDL_Delay(200);OK(app.cursor_pad==5); /* hitting a pad moves the cursor there */
 lock_audio();bt_perform_midi(&app.perform,app.synth,0x89,41,0);unlock_audio();
 DX;OK(app.cursor_pad==6);GIU;OK(app.cursor_pad==-1&&app.selected==1);
 SU;tap(SDL_HAT_UP);tap(SDL_HAT_DOWN);OK(app.page==PAGE_PAD&&app.cursor_pad==-1);

 /* L2: inversion of the pad under the cursor */
 {int k=P(PAD_KIND+2);app.cursor_pad=2;L2;OK(P(PAD_TURN+2)==5&&P(PAD_KIND+2)==k&&!*app.message);L2;OK(P(PAD_TURN+2)==6);L2;OK(P(PAD_TURN+2)==2);L2;L2;OK(P(PAD_TURN+2)==4);
  b(4,1);OK(bt_active(app.synth)>=3);L2;OK(P(PAD_TURN+2)==5&&app.perform.count==1);b(4,0);OK(app.perform.count==0);
  b(2,1);SDL_Delay(1000);b(2,0);OK(P(PAD_TURN+2)==0&&P(PAD_KIND+2)==0);for(int i=0;i<k;i++)tap(SDL_HAT_RIGHT);OK(P(PAD_KIND+2)==k);
  app.cursor_pad=4;L2;OK(P(PAD_TURN+4)==0&&strstr(app.message,"ONE NOTE"));app.cursor_pad=-1;app.selected=0;
  int d=bt_pad_note(app.synth->p,36);tap(SDL_HAT_RIGHT);OK(bt_pad_note(app.synth->p,36)==d+1);tap(SDL_HAT_LEFT);OK(bt_pad_note(app.synth->p,36)==d);DX;GIU;OK(selected_param()==PAD_NEAR);tap(SDL_HAT_RIGHT);OK(P(PAD_NEAR)==1);tap(SDL_HAT_LEFT);OK(P(PAD_NEAR)==0);L2;OK(app.perform.apart&&app.pads->preset==bt_preset_jump(app.synth->preset,1));lock_audio();pads_take(-1);unlock_audio();}
 app.page=PAGE_PAD;app.selected=0;app.cursor_pad=3;tap(SDL_HAT_RIGHT);tap(SDL_HAT_RIGHT);OK(P(PAD_KIND+3)==2&&P(PAD_KIND+2)==3);b(4,1);OK(bt_active(app.synth)>0);press(2);OK(bt_active(app.synth)==0&&P(PAD_KIND+3)==2);b(4,0);SDL_Delay(900);OK(P(PAD_KIND+3)==2);
 b(2,1);SDL_Delay(300);OK(P(PAD_KIND+3)==2);SDL_Delay(700);OK(P(PAD_KIND+3)==0&&P(PAD_KIND+2)==3&&!strcmp(app.message,"PAD A4 FOLLOWS THE SCALE"));b(2,0);
 app.cursor_pad=2;b(2,1);DX;SDL_Delay(900);b(2,0);OK(P(PAD_KIND+2)==3); /* moving the cursor cancels it */
 {lock_audio();bt_set(app.synth,TRANSPOSE,30/48.f);unlock_audio();}app.cursor_pad=2;b(6,1);press(2);b(6,0);OK(P(TRANSPOSE)==24&&P(PAD_KIND+2)==3);{lock_audio();bt_set(app.synth,TRANSPOSE,30/48.f);unlock_audio();}
 app.cursor_pad=-1;b(6,1);press(2);b(6,0);OK(P(TRANSPOSE)==24);
 /* the rest */
 /* R1 R2 transpose the keys, held too; L2 next folder; L3 Learn; SELECT held with another button does not save */
 app.page=PAGE_OSC;app.selected=0;press(5);press(5);R2;OK(P(TRANSPOSE)==25&&strstr(app.message,"TRANSPOSED"));b(5,1);SDL_Delay(1000);b(5,0);{int e=P(TRANSPOSE);OK(e>27);SDL_Delay(300);OK(P(TRANSPOSE)==e);}{lock_audio();bt_set(app.synth,TRANSPOSE,.5f);unlock_audio();}
 {int at=app.synth->preset;L2;OK(app.synth->preset==bt_preset_jump(at,1)&&app.synth->preset!=at);}press(9);OK(app.controls.learn==-1);b(9,1);SDL_Delay(300);OK(app.controls.learn==-1);SDL_Delay(300);OK(app.controls.learn==WT_A&&!app.play);b(9,0);OK(app.controls.learn==WT_A);press(9);OK(app.controls.learn==WT_A);LEARN_L3;OK(app.controls.learn==-1);LEARN_L3;DX;OK(app.controls.learn==-1);LEARN_L3;OK(!app.play&&app.page==PAGE_OSC&&app.controls.learn==WT_B);LEARN_L3;OK(app.controls.learn==-1);
 /* L3 held: Learn in every page, without entering what is inside it */
 {BTControls was=app.controls;float p1[BT_PARAMS];memcpy(p1,app.synth->p,sizeof p1);
  #define KNOB(c,v) do{lock_audio();bt_controls_midi(&app.controls,&app.perform,app.synth,0xb0,c,v);unlock_audio();SDL_Delay(40);}while(0)
  static const int where[6][3]={{PAGE_EQ,4,EQ_BAND+2},{PAGE_SEQ,6,SEQ_GATE},{PAGE_PAD,2,PAD_CHORD},{PAGE_ARP,3,ARP_GATE},{PAGE_SETUP,1,TRANSPOSE},{PAGE_WAVE,3,GLIDE}};int band=app.band,spectrum=app.controls.spectrum;app.band=0;
  for(int k=0;k<6;k++){app.page=where[k][0];app.selected=where[k][1];app.cursor_pad=-1;app.message[0]=0;OK(selected_param()==where[k][2]);LEARN_L3;OK(app.controls.learn==where[k][2]&&!app.play&&!app.perform.writing&&app.controls.spectrum==spectrum);KNOB(93,64);OK(app.controls.learn==-1&&app.controls.bindings[93]==where[k][2]);}
  app.page=PAGE_PAD;app.cursor_pad=3;LEARN_L3;OK(app.controls.learn==PAD_KIND+3&&!app.play);KNOB(93,80);OK(app.controls.bindings[93]==PAD_KIND+3);app.cursor_pad=-1;app.selected=7;LEARN_L3;OK(app.controls.learn==-1&&strstr(app.message,"CANNOT BE ASSIGNED"));
  app.selected=1;press(9);OK(app.play);LEARN_L3;OK(app.play&&app.controls.learn==PAD_SCALE);press(9);OK(!app.play&&app.controls.learn==-1);
  app.page=PAGE_SEQ;app.selected=6;press(9);OK(app.perform.writing);LEARN_L3;OK(app.perform.writing&&app.controls.learn==SEQ_GATE);press(9);OK(!app.perform.writing&&app.controls.learn==-1);
  b(9,1);press(7);SDL_Delay(700);b(9,0);OK(app.manager.mode&&app.controls.learn==-1&&!app.manager.confirm);press(7);OK(!app.manager.mode&&!app.perform.writing);
  app.band=band;lock_audio();app.controls=was;memcpy(app.synth->p,p1,sizeof p1);unlock_audio();app.page=PAGE_OSC;app.selected=1;app.message[0]=0;}
 unlink("settings.cfg");press(6);OK(access("settings.cfg",0)==0&&(strstr(app.message,"NEW PRESET")||strstr(app.message,"UPDATED")));unlink("settings.cfg");app.page=PAGE_PAD;app.cursor_pad=-1;app.selected=0;
 b(6,1);tap(SDL_HAT_UP);tap(SDL_HAT_UP);tap(SDL_HAT_DOWN);OK(P(TRANSPOSE)==25);press(2);OK(P(TRANSPOSE)==24);
 {lock_audio();bt_preset(app.synth,0);unlock_audio();}press(1);press(1);press(1);press(1);OK(app.synth->preset==96);{int n=bt_preset_count();b(6,0);OK(access("settings.cfg",0)!=0&&bt_preset_count()==n&&app.synth->preset==96);}
 {BTControls c0;lock_audio();app.controls.bend=5;app.controls.shift=3;app.controls.slide=2;app.controls.buffer=512;strcpy(app.controls.phrase,"ALPHA");c0=app.controls;app.controls.bindings[74]=PAN;unlock_audio();
 b(6,1);press(7);b(6,0);OK(strstr(app.message,"PROFILE")!=NULL);OK(!memcmp(app.controls.bindings,c0.bindings,sizeof c0.bindings)&&app.controls.bend==5&&app.controls.shift==3&&app.controls.slide==2&&app.controls.buffer==512&&!strcmp(app.controls.phrase,"ALPHA")); /* only the assignments */
 lock_audio();app.controls.bend=2;app.controls.shift=1;app.controls.slide=0;app.controls.buffer=0;*app.controls.phrase=0;unlock_audio();}
 app.page=PAGE_WAVE;app.selected=0;b(4,1);hat(SDL_HAT_RIGHT);SDL_Delay(3000);hat(0);SDL_Delay(500);{int e=P(TABLE_A);OK(e>BT_BUILTIN&&app.synth->slot_entry[app.synth->slot[0]]==e);}b(4,0);
 app.page=PAGE_OSC;app.selected=0;tap(SDL_HAT_DOWN);OK(app.page==PAGE_AMP&&selected_param()==ATTACK);app.selected=5;OK(selected_param()==PAN);b(4,1);SDL_Delay(300);OK(app.level[0]>.01f&&app.level[1]>.01f);b(4,0);tap(SDL_HAT_LEFT);OK(app.synth->p[PAN]<.5f);tap(SDL_HAT_RIGHT);OK(fabsf(app.synth->p[PAN]-.5f)<.001f);SDL_Delay(3000);OK(app.level[0]<.003f);tap(SDL_HAT_DOWN);OK(app.page==PAGE_FILTER);app.selected=2;OK(selected_param()==FENV_ATTACK);{float a=app.synth->p[ATTACK],e=app.synth->p[FENV_ATTACK];tap(SDL_HAT_RIGHT);OK(app.synth->p[FENV_ATTACK]>e&&app.synth->p[ATTACK]==a);}app.selected=4;GIU;OK(app.selected==6&&selected_param()==FENV_AMOUNT);
 app.page=PAGE_MOD;app.selected=0;DX;OK(selected_param()==LFO_SYNC);tap(SDL_HAT_RIGHT);OK(P(LFO_SYNC)==1);SX;{float h=bt_lfo_hz(app.synth->p,0);tap(SDL_HAT_RIGHT);OK(bt_lfo_hz(app.synth->p,0)>h);}DX;tap(SDL_HAT_LEFT);OK(P(LFO_SYNC)==0);
 {lock_audio();bt_preset(app.synth,0);unlock_audio();}app.page=PAGE_MOD2;app.selected=5;OK(P(LFO2_DEST)==TO_FILTER);tap(SDL_HAT_LEFT);OK(P(LFO2_DEST)==TO_B);tap(SDL_HAT_UP);OK(app.page==PAGE_MOD);app.selected=5;OK(P(LFO_DEST)==TO_A);tap(SDL_HAT_DOWN);OK(app.selected==5);tap(SDL_HAT_LEFT);OK(P(LFO2_DEST)==TO_B);tap(SDL_HAT_LEFT);OK(P(LFO2_DEST)==TO_B);
 app.selected=2;tap(SDL_HAT_RIGHT);OK(P(LFO2_SHAPE)==TRIANGLE);DX;tap(SDL_HAT_RIGHT);tap(SDL_HAT_RIGHT);OK(P(LFO2_SIDE)==UPWARD);
 app.page=PAGE_FX;app.selected=9;GIU;OK(app.selected==11&&selected_param()==WIDTH);SU;SU;OK(app.selected==7&&selected_param()==ECHO_SYNC);tap(SDL_HAT_RIGHT);OK(P(ECHO_SYNC)==1);tap(SDL_HAT_LEFT);OK(P(ECHO_SYNC)==0);app.selected=0;tap(SDL_HAT_RIGHT);OK(app.synth->p[DRIVE]>0);DX;tap(SDL_HAT_RIGHT);OK(P(DRIVE_KIND)==DRIVE_HARD);
 tap(SDL_HAT_DOWN);OK(app.page==PAGE_EQ);app.selected=0;tap(SDL_HAT_RIGHT);OK(app.band==1);app.selected=4;OK(selected_param()==EQ_BAND+6);tap(SDL_HAT_RIGHT);OK(P(EQ_BAND+4)==EQ_BELL&&P(EQ_BAND+6)==37);
 app.selected=2;tap(SDL_HAT_RIGHT);OK(P(EQ_BAND+4)==EQ_LOW_SHELF);app.selected=3;press(9);OK(app.controls.learn==-1&&!app.controls.spectrum);press(9);OK(app.controls.spectrum);press(3);OK(app.controls.spectrum&&strstr(app.message,"TAP"));b(4,1);SDL_Delay(700);{int k=0;for(int i=0;i<SPECTRUM;i++)k+=app.spectrum[i];OK(k>20);OK(app.scope_on);}b(4,0);
 app.selected=6;OK(selected_param()==UI_SPECTRUM);tap(SDL_HAT_LEFT);SDL_Delay(80);OK(!app.controls.spectrum&&!app.scope_on);tap(SDL_HAT_RIGHT);SDL_Delay(80);OK(app.scope_on);press(9);SDL_Delay(80);OK(!app.controls.spectrum&&!app.scope_on);press(9);SDL_Delay(80);OK(app.scope_on);app.page=PAGE_FX;SDL_Delay(80);OK(!app.scope_on);{lock_audio();bt_preset(app.synth,0);unlock_audio();}app.band=0;
 /* R3: HOLD */
 {lock_audio();bt_set(app.synth,ARP_MODE,2/6.f);bt_set(app.synth,ARP_HOLD,0);unlock_audio();}press(10);OK(P(ARP_HOLD)==1&&P(ARP_MODE)==2&&!strcmp(app.message,"HOLD ON: KEYS, ARP AND SEQ"));
 {uint8_t n[BT_HELD];lock_audio();bt_perform_midi(&app.perform,app.synth,0x90,60,100);unlock_audio();SDL_Delay(100);lock_audio();bt_perform_midi(&app.perform,app.synth,0x80,60,0);unlock_audio();SDL_Delay(300);OK(bt_arp_notes(&app.perform,app.synth->p,n)==1);
 press(10);SDL_Delay(200);OK(P(ARP_HOLD)==0&&bt_arp_notes(&app.perform,app.synth->p,n)==0);}{lock_audio();bt_set(app.synth,ARP_MODE,0);unlock_audio();}press(10);OK(P(ARP_HOLD)==1&&!strcmp(app.message,"HOLD ON: KEYS, ARP AND SEQ"));press(10);OK(!strcmp(app.message,"HOLD OFF"));
 /* START: preset menu */
 #define M app.manager
 {lock_audio();bt_preset(app.synth,40);unlock_audio();}press(7);OK(M.mode==BROWSING&&M.folder==1&&M.item==8&&M.column==1);
 int page0=app.page;tap(SDL_HAT_DOWN);OK(M.item==9&&app.synth->preset==40);tap(SDL_HAT_DOWN);OK(M.item==10);press(1);OK(app.synth->preset==42&&M.mode);OK(app.page==page0);
 press(3);OK(M.mode==BROWSING&&strstr(app.message,"FACTORY"));L2;OK(M.moving<0);press(9);OK(!M.confirm&&M.mode==BROWSING);
 b(1,1);SDL_Delay(900);b(1,0);OK(app.synth->preset==42);
 int n1=bt_preset_count(),mine0=bt_folder_count()-1;press(6);OK(bt_preset_count()==n1+1&&bt_folder_mine(M.folder)&&M.folder==mine0&&bt_folder_first(M.folder)+M.item==app.synth->preset);
 /* renames the preset: deletes everything, types AB */
 press(3);OK(M.mode==TYPING&&!strcmp(M.text,"SYNC LEAD 2"));for(int i=0;i<12;i++)press(0);OK(!*M.text&&M.mode==TYPING);press(7);OK(M.mode==TYPING);
 press(1);DX;press(1);OK(!strcmp(M.text,"AB"));SX;SX;tap(SDL_HAT_DOWN);press(1);OK(!strcmp(M.text,"ABT"));b(4,1);OK(bt_active(app.synth)>0);press(2);OK(M.mode==TYPING&&!bt_active(app.synth));b(4,0);press(7);OK(M.mode==BROWSING&&!strcmp(bt_preset_name(app.synth->preset),"ABT"));
 /* new folder, move */
 press(0);OK(!M.column);L2;OK(M.mode==TYPING&&!*M.text);press(1);press(1);press(7);OK(M.folder==mine0+1&&!strcmp(bt_folder_name(M.folder),"AA"));
 DX;OK(!M.column);SU;DX;for(int i=0;i<20;i++){if(bt_folder_first(M.folder)+M.item==app.synth->preset)break;tap(SDL_HAT_DOWN);}L2;OK(M.moving==app.synth->preset&&!M.column);GIU;press(1);OK(M.moving<0&&M.folder==mine0+1&&!strcmp(bt_preset_group(app.synth->preset),"AA")&&!strcmp(bt_preset_name(app.synth->preset),"ABT"));
 L2;OK(M.moving>=0);{int n=bt_preset_count();press(6);OK(M.moving>=0&&bt_preset_count()==n);}press(0);OK(M.moving<0&&M.column==1&&M.mode);
 b(4,1);press(2);OK(!bt_active(app.synth)&&M.mode==BROWSING&&M.moving<0);b(4,0);M.column=0;L2;OK(M.mode==TYPING);press(5);L2;R2;OK(M.mode==TYPING&&P(TRANSPOSE)==24);press(6);OK(M.mode==BROWSING);M.column=0;L2;OK(M.mode==TYPING);press(9);OK(!M.mode);press(7);{lock_audio();manager_show(app.synth->preset);unlock_audio();}M.column=1;
 /* delete: L3 twice; any other button cancels */
 int n2=bt_preset_count();press(9);OK(M.confirm);tap(SDL_HAT_UP);OK(!M.confirm);press(9);OK(bt_preset_count()==n2);press(9);OK(bt_preset_count()==n2-1&&!M.column&&bt_folder_size(M.folder)==0);
 press(9);press(9);OK(bt_folder_count()==mine0+1);
 {FILE*f=fopen("P/USER.txt","r");char l[2048];int k=0;while(f&&fgets(l,sizeof l,f))k+=strstr(l,"ABT")||strstr(l,"AA");if(f)fclose(f);OK(f&&!k);}
 press(7);OK(!M.mode);press(7);press(0);press(0);OK(!M.mode);{int q=app.synth->preset;SDL_Delay(600);OK(app.synth->preset==q);}
  /* list: R1 and R2 jump by 10, the left stick changes folder */
 press(7);{lock_audio();manager_show(32+4);unlock_audio();int f0=M.folder;ax(5,32767);ax(5,-32768);OK(M.item==14);press(5);press(5);OK(M.item==0);for(int i=0;i<5;i++){ax(5,32767);ax(5,-32768);}OK(M.item==bt_folder_size(f0)-1&&M.folder==f0);
 GIU;OK(M.folder==f0+1&&M.item==0&&M.column==1);SU;SU;OK(M.folder==f0-1&&M.column==1);b(4,1);SDL_Delay(100);OK(bt_active(app.synth)>0);b(4,0);press(7);OK(!M.mode);}
 /* L3 in the PAD page: the console plays the pads */
 #define HELD(k) (sounding[k]-1)
 {lock_audio();bt_preset(app.synth,0);bt_set(app.synth,PAD_FIXED,0);bt_set(app.synth,PAD_VELOCITY,76/126.f);bt_set(app.synth,PAD_CHORD,0);unlock_audio();}app.page=0;app.cursor_pad=-1;
 app.page=PAGE_PAD;app.selected=0;press(9);OK(app.play&&app.page==PAGE_PAD&&!M.mode&&strstr(app.message,"VELOCITY 77"));
 {int q=app.synth->preset,hats[4]={SDL_HAT_LEFT,SDL_HAT_UP,SDL_HAT_DOWN,SDL_HAT_RIGHT},but[4]={2,3,0,1};float pr[BT_PARAMS];memcpy(pr,app.synth->p,sizeof pr);
 for(int i=0;i<8;i++){if(i<4)hat(hats[i]);else b(but[i-4],1);OK(app.perform.count==1&&app.perform.held[0].source_note==i&&app.perform.held[0].velocity==77&&HELD(i)==i);if(i<4)hat(0);else b(but[i-4],0);OK(app.perform.count==0);}
 hat(SDL_HAT_LEFT);SDL_Delay(900);hat(SDL_HAT_LEFTUP);OK(app.perform.count==2);hat(SDL_HAT_UP);OK(app.perform.count==1&&HELD(1)==1);b(1,1);SDL_Delay(900);OK(app.perform.count==2);
 b(4,1);OK(app.perform.count==2);b(2,1);OK(HELD(4)==12&&app.perform.count==3);b(4,0);b(2,0);b(1,0);hat(0);OK(app.perform.count==0);
 OK(app.page==PAGE_PAD&&app.synth->preset==q&&!memcmp(pr,app.synth->p,sizeof pr));
 /* panic on START, without Learn; SELECT still combines */
 b(2,1);OK(app.perform.count==1);b(6,1);press(7);b(6,0);OK(app.perform.count==0&&!bt_active(app.synth)&&app.controls.learn==-1&&app.controls.slide==0&&!strstr(app.message,"PROFILE")&&P(TRANSPOSE)==24);b(2,0);
 {int w[6]={2,3,4,5,7,1};b(6,1);for(int i=0;i<6;i++){press(10);OK(app.controls.shift==w[i]&&!P(ARP_HOLD));if(i==2){SDL_Delay(60);OK(app.perform.pad_shift==4);printf("%s\n",app.message);}}b(6,0);OK(!bt_phrase_count()||app.play);}
 /* SELECT + R3 with a pad held and the right stick to the right: the note rises at once */
 b(2,1);ax(3,32767);SDL_Delay(80);{float n[2]={0,0};for(int k=0;k<2;k++){lock_audio();for(int i=0;i<BT_VOICES;i++)if(app.synth->voice[i].active&&app.synth->voice[i].key)n[k]=app.synth->voice[i].next;unlock_audio();if(!k){b(6,1);press(10);b(6,0);}}
  printf("R3 while holding: %.0f -> %.0f semitones\n",n[0],n[1]);OK(n[0]>0&&n[1]>n[0]);}ax(3,0);b(2,0);b(6,1);while(app.controls.shift!=1)press(10);b(6,0);
 /* L3: parameters and back; R3: HOLD */
 press(9);OK(!app.play&&app.page==PAGE_PAD&&app.controls.learn==-1);press(1);OK(!app.perform.count&&app.synth->preset==q+1);press(0);OK(app.synth->preset==q);press(9);OK(app.play);b(1,1);OK(app.perform.count==1);press(9);OK(!app.play&&!app.perform.count);b(1,0);OK(app.synth->preset==q);press(9);OK(app.play);
 {int s0=app.controls.shift,b0=app.controls.bend;press(10);OK(P(ARP_HOLD)==1&&app.controls.shift==s0&&app.controls.bend==b0&&!M.mode&&app.controls.slide==0&&app.play);press(10);OK(!P(ARP_HOLD)&&app.play);}
 {int b0=P(ARP_BPM);b(6,1);tap(SDL_HAT_UP);OK(P(TRANSPOSE)==25&&!app.perform.count&&app.page==PAGE_PAD);tap(SDL_HAT_DOWN);tap(SDL_HAT_RIGHT);OK(P(ARP_BPM)==b0+1&&strstr(app.message,"TEMPO"));tap(SDL_HAT_LEFT);tap(SDL_HAT_LEFT);OK(P(ARP_BPM)==b0-1);hat(SDL_HAT_RIGHT);SDL_Delay(900);OK(P(ARP_BPM)>b0+1);hat(0);int n=P(ARP_BPM);SDL_Delay(300);OK(P(ARP_BPM)==n&&P(TRANSPOSE)==24&&app.page==PAGE_PAD);lock_audio();bt_set(app.synth,ARP_BPM,b0/200.f);unlock_audio();}b(6,0);OK(app.perform.count==0);
 /* R1 R2 transpose */
 #define DO bt_pad_note(app.synth->p,36)
 {int d=DO;press(5);OK(DO==d+1);R2;R2;OK(DO==d-1);b(5,1);SDL_Delay(1000);b(5,0);int e=DO;OK(e>d+3&&e<d+9);SDL_Delay(300);OK(DO==e);printf("held: %d\n",e-d);ax(5,32767);SDL_Delay(1000);ax(5,-32768);int g=DO;OK(g<e-3);SDL_Delay(300);OK(DO==g);/* releasing R1 does not stop R2; changing page does */
  b(5,1);ax(5,32767);b(5,0);g=DO;SDL_Delay(800);OK(DO<g);ax(5,-32768);b(5,1);app.page=PAGE_OSC;app.play=0;SDL_Delay(60);int tr=P(TRANSPOSE);g=DO;SDL_Delay(700);OK(DO==g&&P(TRANSPOSE)==tr);b(5,0);app.page=PAGE_PAD;app.play=1;while(DO<d)press(5);while(DO>d)R2;OK(DO==d);}
 /* tap on SELECT + X, bend on SELECT + L3 */
 {int t0=P(ARP_BPM);SDL_Delay(1800);b(6,1);for(int i=0;i<6;i++){Uint32 at=SDL_GetTicks();SDL_JoystickSetVirtualButton(vj,3,1);SDL_Delay(40);SDL_JoystickSetVirtualButton(vj,3,0);while(SDL_GetTicks()-at<600)SDL_Delay(1);}b(6,0);OK(!app.perform.count&&app.controls.slide==0);
 OK(abs(40+P(ARP_BPM)-100)<=2);int b0=app.controls.bend;b(6,1);press(9);b(6,0);OK(app.controls.bend==3&&app.play);app.controls.bend=b0;lock_audio();bt_set(app.synth,ARP_BPM,t0/200.f);unlock_audio();}
 /* L2 while playing: the inversion of the last pad, held too */
 {lock_audio();bt_set(app.synth,PAD_CHORD,1/8.f);unlock_audio();b(2,1);OK(app.perform.count==1);int low=app.perform.held[0].chord[0];L2;OK(P(PAD_TURN+4)==5&&app.perform.count==1&&app.perform.held[0].chord[0]>low&&strstr(app.message,"INVERSION 1"));printf("%s\n",app.message);L2;L2;OK(P(PAD_TURN+4)==2&&app.perform.held[0].chord[0]<low&&strstr(app.message,"BELOW"));printf("%s\n",app.message);
  b(2,0);OK(app.perform.count==0);L2;L2;OK(P(PAD_TURN+4)==4&&strstr(app.message,"ROOT POSITION"));lock_audio();bt_set(app.synth,PAD_CHORD,0);bt_set(app.synth,PAD_TURN+4,0);unlock_audio();L2;OK(P(PAD_TURN+4)==0&&strstr(app.message,"ONE NOTE"));}
 b(6,1);press(7);b(6,0);OK(!app.perform.count&&app.play);
 {int w[8]={3,5,7,12,24,1,2,3};OK(app.controls.bend==2);b(6,1);for(int i=0;i<7;i++){press(9);OK(app.controls.bend==w[i]&&!M.mode);}b(6,0);OK(app.play&&strstr(app.message,"+-2 SEMITONES"));}
 /* right: bend, and sideways the pad beside; left: expression and modulation; no morph, no cursor */
 #define T(i) app.synth->touch[i]
 #define S(i) app.synth->stick[i]
 {int c0=app.selected;ax(4,-32768);SDL_Delay(80);OK(fabsf(T(0)-2)<.01f&&T(1)==0&&T(2)==0&&T(3)==0);ax(4,32767);SDL_Delay(80);OK(fabsf(T(0)+2)<.01f);ax(4,3000);SDL_Delay(80);OK(T(0)==0);ax(4,0);
  ax(3,32767);SDL_Delay(80);OK(T(2)>.99f&&T(0)==0&&S(0)==0);ax(3,-32768);SDL_Delay(80);OK(T(2)<-.99f);ax(3,0);
  /* one direction at a time: the one pushed the most */
  ax(4,-30000);ax(3,20000);SDL_Delay(80);OK(T(0)>1&&T(2)==0);ax(3,32000);SDL_Delay(80);OK(T(0)>1&&T(2)==0);ax(4,-20000);SDL_Delay(80);OK(T(0)==0&&T(2)>.9f);ax(4,0);ax(3,0);SDL_Delay(80);OK(T(0)==0&&T(2)==0);
  /* left: expression and modulation, together too */
  ax(1,-32768);SDL_Delay(80);OK(T(3)>.99f&&T(0)==0&&S(1)==0);ax(0,32767);SDL_Delay(80);OK(T(3)>.99f&&T(1)>.99f);ax(0,0);ax(1,32767);SDL_Delay(80);OK(T(3)<-.99f);
  ax(1,0);ax(0,32767);SDL_Delay(500);OK(T(1)>.99f&&T(0)==0);ax(0,-32768);SDL_Delay(80);OK(T(1)<-.99f);ax(0,0);SDL_Delay(80);OK(T(1)==0&&S(0)==0&&S(1)==0&&app.selected==c0&&app.cursor_pad==-1);
  /* right: the chord beside */
  /* glide and velocity: entries of the page, and they also count outside this mode */
  press(9);OK(!app.play);app.selected=5;OK(selected_param()==UI_SLIDE);tap(SDL_HAT_LEFT);OK(app.controls.slide==0);for(int i=1;i<7;i++){tap(SDL_HAT_RIGHT);OK(app.controls.slide==(i<5?i:5));if(i==3){SDL_Delay(60);float want=30.f/(40+P(ARP_BPM));OK(fabsf(app.perform.pad_slide-want)<1e-4f);}}
  for(int i=0;i<5;i++)tap(SDL_HAT_LEFT);SDL_Delay(60);OK(app.controls.slide==0&&app.perform.pad_slide==0);
  app.selected=4;OK(selected_param()==UI_TOUCH&&!P(PAD_FIXED)&&P(PAD_VELOCITY)==76);tap(SDL_HAT_RIGHT);OK(P(PAD_FIXED)&&P(PAD_VELOCITY)==76);tap(SDL_HAT_RIGHT);OK(P(PAD_VELOCITY)==77);tap(SDL_HAT_LEFT);tap(SDL_HAT_LEFT);OK(P(PAD_VELOCITY)==75);
  hat(SDL_HAT_RIGHT);SDL_Delay(4500);OK(!P(PAD_FIXED)&&P(PAD_VELOCITY)==99);hat(0);tap(SDL_HAT_LEFT);OK(P(PAD_FIXED)&&P(PAD_VELOCITY)==99);hat(SDL_HAT_LEFT);SDL_Delay(4500);hat(0);OK(!P(PAD_FIXED)&&P(PAD_VELOCITY)==99);lock_audio();bt_set(app.synth,PAD_VELOCITY,76/126.f);unlock_audio();press(9);OK(app.play);}
 /* SELECT saves the preset of the keys while playing too; held it does nothing */
 {int n3=bt_preset_count();unlink("settings.cfg");press(6);OK(bt_preset_count()==n3+1&&app.play&&access("settings.cfg",0)==0);HOLD_SELECT;OK(bt_preset_count()==n3+1&&app.synth->preset==n3);lock_audio();bt_preset(app.synth,q);unlock_audio();}
 /* the menu inside this mode: the buttons are its own, then they are pads again */
 b(3,1);press(7);OK(M.mode==BROWSING&&M.pads&&app.perform.count==0);b(3,0);tap(SDL_HAT_DOWN);OK(M.item==1&&!app.perform.count);press(7);OK(!M.mode&&app.play);
 /* the pads with a preset of their own, while HOLD keeps a note of the keys */
 #define BASS (app.perform.count>=1&&app.perform.held[0].note==48&&bt_active(app.synth)>=1)
 #define PADS (app.perform.apart?app.pads->preset:-1)
 {int k0,count=bt_preset_count();float p0[BT_PARAMS];lock_audio();bt_preset(app.synth,10);bt_set(app.synth,SUSTAIN,1);bt_set(app.synth,ARP_HOLD,1);bt_set(app.synth,ARP_MODE,0);bt_set(app.synth,SEQ_ON,0);
 bt_perform_midi(&app.perform,app.synth,0x90,48,100);bt_perform_midi(&app.perform,app.synth,0x80,48,0);k0=app.synth->preset;memcpy(p0,app.synth->p,sizeof p0);unlock_audio();SDL_Delay(100);OK(BASS&&PADS==-1);
 #define KEYS_SAME (BASS&&app.synth->preset==k0&&!memcmp(p0,app.synth->p,sizeof p0))
 pads_choose(k0);OK(PADS==k0-1&&!strncmp(app.message,"SOUND OF THE PADS: ",19)&&strstr(app.message,bt_preset_name(k0-1))&&KEYS_SAME&&app.play&&!M.mode);
 /* L1 held: the pads of the MiniLab play the row above too, both rows; each release always finds its note */
 #define PADKEY(n,v) do{lock_audio();MIDI(n,v);unlock_audio();SDL_Delay(60);}while(0)
 #define MIDI(n,v) enqueue_midi(&app,(v)?0x99:0x89,n,v)
 {int low,high;PADKEY(37,100);low=app.perform.held[1].note;OK(app.perform.count==2);b(4,1);OK(app.play_bank);PADKEY(37,0);OK(app.perform.count==1);PADKEY(37,100);high=app.perform.held[1].note;OK(app.perform.count==2&&high==low+12&&app.perform.last_pad_in==45);
 b(4,0);PADKEY(37,0);OK(app.perform.count==1&&KEYS_SAME);PADKEY(45,100);OK(app.perform.held[1].note==high);PADKEY(45,0);b(4,1);PADKEY(45,100);OK(app.perform.held[1].note==high+12);PADKEY(45,0);b(4,0);PADKEY(37,100);OK(app.perform.held[1].note==low);PADKEY(37,0);OK(app.perform.count==1);}
 b(1,1);OK(bt_active(app.pads)>0&&KEYS_SAME&&app.perform.count==2);ax(4,-32768);SDL_Delay(80);OK(app.pads->touch[0]>1.9f&&app.synth->touch[0]==0);ax(4,0);ax(1,32767);SDL_Delay(80);OK(app.pads->touch[3]<-.99f&&app.synth->touch[3]==0);ax(1,0);b(1,0);OK(app.perform.count==1);
 save_settings();{char l[128];int k=0;FILE*f=fopen("settings.cfg","r");while(f&&fgets(l,128,f)){l[strcspn(l,"\n")]=0;if(!strncmp(l,"pads ",5))k=!strcmp(l+5,bt_preset_name(k0-1));}if(f)fclose(f);OK(k);}
 lock_audio();pads_take(-1);BTControls c0=app.controls;unlock_audio();OK(PADS==-1);{BTControls c;BTSynth*z=calloc(1,sizeof*z);bt_init(z,48000);OK(bt_controls_load(&c,z,"settings.cfg")>=2&&bt_preset_find(c.pads)==k0-1);free(z);}(void)c0;
 /* SELECT held alone, while playing: nothing */
 pads_choose(k0+2);HOLD_SELECT;OK(PADS==k0+1&&app.controls.slide==0&&KEYS_SAME); /* held alone it does nothing */
 /* the parameters of the page: stick cursor, d-pad values and pages, L2 the sound of the pads, while the note goes on */
 press(9);OK(!app.play&&KEYS_SAME);app.page=PAGE_PAD;app.cursor_pad=-1;app.selected=2;ax(1,32000);SDL_Delay(60);OK(app.pads->touch[0]==0&&app.pads->touch[3]==0);ax(1,0);OK(app.selected==4);GIU;OK(app.selected==6);tap(SDL_HAT_RIGHT);OK(PADS==k0+2);tap(SDL_HAT_LEFT);OK(PADS==k0+1);
 DX;tap(SDL_HAT_LEFT);OK(app.controls.pads_level==-1);tap(SDL_HAT_RIGHT);OK(app.controls.pads_level==0&&app.perform.count==1&&KEYS_SAME);hat(SDL_HAT_LEFT);SDL_Delay(700);hat(0);OK(app.controls.pads_level<-3);lock_audio();pads_level(0);unlock_audio();
 L2;OK(PADS==32);L2;OK(PADS==64);for(int i=0;i<20&&PADS;i++)L2;OK(PADS==0&&KEYS_SAME);
 {int d=DO,n=bt_preset_count();press(5);OK(DO==d+1&&PADS==0&&BASS);R2;OK(DO==d&&bt_preset_count()==n);b(5,1);SDL_Delay(1000);b(5,0);int e=DO;OK(e>d+3);SDL_Delay(300);OK(DO==e);while(DO>d){R2;}OK(DO==d);lock_audio();memcpy(app.synth->p,p0,sizeof p0);unlock_audio();
  press(6);OK(DO==d&&bt_preset_count()==n+1);lock_audio();bt_preset(app.synth,k0);memcpy(app.synth->p,p0,sizeof p0);bt_perform_midi(&app.perform,app.synth,0x90,48,100);bt_perform_midi(&app.perform,app.synth,0x80,48,0);unlock_audio();count=n+1;SDL_Delay(80);OK(KEYS_SAME);}
 app.cursor_pad=2;{int own=P(PAD_KIND+2);tap(SDL_HAT_RIGHT);OK(P(PAD_KIND+2)==own+1);tap(SDL_HAT_LEFT);OK(P(PAD_KIND+2)==own);}b(4,1);SDL_Delay(60);OK(app.perform.count==2&&bt_active(app.pads)>0);b(4,0);OK(app.perform.count==1&&KEYS_SAME);{int k=PADS;L2;OK(PADS==k&&!app.play);lock_audio();bt_set(app.synth,PAD_TURN+2,p0[PAD_TURN+2]);unlock_audio();OK(KEYS_SAME);}
 {lock_audio();bt_perform_midi(&app.perform,app.synth,0x99,40,100);unlock_audio();SDL_Delay(60);OK(app.perform.count==2);lock_audio();bt_perform_midi(&app.perform,app.synth,0x89,40,0);unlock_audio();}
 tap(SDL_HAT_UP);OK(app.page==PAGE_SEQ);tap(SDL_HAT_DOWN);OK(app.page==PAGE_PAD&&app.cursor_pad==-1);
 press(10);OK(!P(ARP_HOLD));press(10);OK(P(ARP_HOLD)==1&&!app.perform.count);lock_audio();bt_perform_midi(&app.perform,app.synth,0x90,48,100);bt_perform_midi(&app.perform,app.synth,0x80,48,0);unlock_audio();SDL_Delay(60);OK(KEYS_SAME);
 press(7);OK(M.mode==BROWSING&&!M.pads);press(7);OK(!M.mode&&KEYS_SAME);
 /* A and B: always the preset of the keys, the one of the pads stays */
 #define KEYS app.synth->preset
 press(1);OK(KEYS==k0+1&&PADS==0&&!*app.message);press(0);press(0);OK(KEYS==k0-1&&PADS==0);b(1,1);SDL_Delay(1100);b(1,0);{int at=KEYS;OK(at>k0+2);SDL_Delay(300);OK(KEYS==at&&PADS==0);}b(6,1);press(1);b(6,0);OK(KEYS==32&&PADS==0);
 press(9);b(6,1);press(1);press(1);press(0);b(6,0);OK(app.play&&KEYS==33&&PADS==0&&app.controls.slide==0&&!app.perform.count);
 lock_audio();bt_preset(app.synth,k0);memcpy(app.synth->p,p0,sizeof p0);bt_perform_midi(&app.perform,app.synth,0x90,48,100);bt_perform_midi(&app.perform,app.synth,0x80,48,0);unlock_audio();SDL_Delay(80);OK(KEYS_SAME);press(9);OK(!app.play);press(9);OK(app.play);app.cursor_pad=-1;app.selected=0;
 hat(SDL_HAT_LEFT);OK(app.perform.count==2);hat(0);OK(app.perform.count==1);app.page=PAGE_PAD;app.selected=0;lock_audio();pads_take(-1);unlock_audio();
 /* list */
 press(7);OK(M.mode==BROWSING&&M.pads&&app.play&&bt_folder_first(M.folder)+M.item==k0);tap(SDL_HAT_DOWN);press(1);OK(PADS==k0+1&&KEYS_SAME&&M.mode);b(4,1);SDL_Delay(60);OK(bt_active(app.pads)>0&&KEYS_SAME);b(4,0);OK(app.perform.count==1);tap(SDL_HAT_DOWN);tap(SDL_HAT_DOWN);press(1);OK(PADS==k0+3);
 press(7);OK(!M.mode&&app.play&&PADS==k0+3);press(7);OK(bt_folder_first(M.folder)+M.item==k0+3);press(7);
 /* outside this mode the pads keep their sound, A and B belong to the keys again */
 press(9);OK(!app.play&&PADS==k0+3&&KEYS_SAME);app.page=PAGE_PAD;app.cursor_pad=-1;app.selected=4;GIU;OK(app.selected==6&&selected_param()==UI_PADS);DX;OK(selected_param()==UI_PADS_LEVEL);for(int i=0;i<3;i++)tap(SDL_HAT_LEFT);OK(app.controls.pads_level==-3&&fabsf(app.perform.pads_gain-.7079f)<.001f&&KEYS_SAME);
 save_settings();{BTControls c;BTSynth*z=calloc(1,sizeof*z);bt_init(z,48000);OK(bt_controls_load(&c,z,"settings.cfg")>=2&&c.pads_level==-3);free(z);}for(int i=0;i<3;i++)tap(SDL_HAT_RIGHT);OK(app.controls.pads_level==0&&app.perform.pads_gain==1);SX;tap(SDL_HAT_RIGHT);OK(PADS==k0+4);tap(SDL_HAT_LEFT);tap(SDL_HAT_LEFT);OK(PADS==k0+2&&KEYS_SAME);
 lock_audio();pads_take(0);unlock_audio();tap(SDL_HAT_LEFT);OK(PADS==-1);tap(SDL_HAT_LEFT);OK(PADS==-1);tap(SDL_HAT_RIGHT);OK(PADS==0);
 press(1);OK(app.synth->preset==k0+1&&PADS==0);SDL_Delay(60);OK(app.perform.count==0);
 /* a personal preset: copied, moved with the others, deleted */
 lock_audio();int mine=bt_bank_put(app.synth,-1);pads_take(mine);bt_preset(app.synth,3);unlock_audio();OK(mine>=BT_PRESETS&&PADS==mine&&bt_preset_count()==count+1);
 press(7);OK(M.mode&&!M.pads);lock_audio();manager_show(mine);unlock_audio();press(9);press(9);OK(PADS==-1&&bt_preset_count()==count&&app.synth->preset==3);press(7);OK(!M.mode);
 lock_audio();bt_preset(app.synth,q);bt_set(app.synth,ARP_HOLD,0);unlock_audio();app.page=PAGE_PAD;app.selected=0;press(9);OK(app.play);}
 /* leaving with a pad down */
 b(0,1);OK(app.perform.count==1);ax(4,-32768);press(9);OK(!app.play&&!app.perform.count&&!M.mode);SDL_Delay(80);OK(app.synth->touch[0]==0&&app.synth->touch[2]==0&&app.synth->stick[1]>.95f);ax(4,0);b(0,0);SDL_Delay(600);OK(app.synth->preset==q);press(1);OK(app.synth->preset==q+1&&!app.perform.count);
 app.page=0;tap(SDL_HAT_DOWN);OK(app.page==1);
 /* SELECT held: the preset as saved; not in a combination nor in the menu */
 {unlink("settings.cfg");float was[BT_PARAMS];memcpy(was,app.synth->p,sizeof was);int pr=app.synth->preset;lock_audio();bt_preset(app.synth,pr);unlock_audio();float c=app.synth->p[CUTOFF],d=c>.5f?.2f:.8f;
 #define MOD lock_audio();bt_set(app.synth,CUTOFF,d);bt_set(app.synth,PAD_ROOT,7/11.f);unlock_audio()
 MOD;b(6,1);SDL_Delay(300);OK(app.synth->p[CUTOFF]==d);SDL_Delay(600);OK(app.synth->p[CUTOFF]==c&&app.synth->preset==pr&&P(PAD_ROOT)==7&&strstr(app.message,"UNDONE"));printf("%s\n",app.message);
 MOD;SDL_Delay(900);OK(app.synth->p[CUTOFF]==d);b(6,0);OK(access("settings.cfg",0)!=0); /* once only */
 b(6,1);tap(SDL_HAT_UP);tap(SDL_HAT_DOWN);SDL_Delay(900);b(6,0);OK(app.synth->p[CUTOFF]==d&&P(TRANSPOSE)==24);
 press(7);OK(M.mode);b(6,1);SDL_Delay(900);OK(app.synth->p[CUTOFF]==d);b(6,0);
 press(7);OK(!M.mode);b(6,1);SDL_Delay(900);b(6,0);OK(app.synth->p[CUTOFF]==c);lock_audio();memcpy(app.synth->p,was,sizeof was);unlock_audio();}

 /* SEQ */
 #define F app.perform.phrase
 #define CC(c,v) do{lock_audio();bt_controls_midi(&app.controls,&app.perform,app.synth,0xb0,c,v);app.last_cc_ms=SDL_GetTicks();unlock_audio();SDL_Delay(150);}while(0)
 #define KEY(n,v) do{lock_audio();bt_controls_midi(&app.controls,&app.perform,app.synth,(v)?0x90:0x80,n,v);unlock_audio();SDL_Delay(60);}while(0)
 {lock_audio();bt_set(app.synth,TRANSPOSE,.5f);bt_set(app.synth,ARP_MODE,0);bt_set(app.synth,ARP_HOLD,0);bt_set(app.synth,ARP_BPM,.4f);unlock_audio();
 app.page=PAGE_ARP;app.selected=0;tap(SDL_HAT_DOWN);OK(app.page==PAGE_SEQ&&app.phrase==0&&bt_phrase_count()==2);OK(selected_param()==UI_PHRASE);
 tap(SDL_HAT_RIGHT);OK(app.phrase==1&&!strcmp(F.name,"ALPHA")&&P(ARP_BPM)==46&&F.steps==16&&F.root==60&&!phrase_modified());
 DX;tap(SDL_HAT_RIGHT);OK(P(SEQ_ON)==1);KEY(60,100);SDL_Delay(400);OK(bt_seq_playing(&app.perform)>=1&&bt_active(app.synth));KEY(60,0);SDL_Delay(100);OK(bt_seq_playing(&app.perform)<0);
 CC(119,127);CC(119,0);OK(P(SEQ_ON)==0);CC(115,127);CC(115,0);OK(P(ARP_MODE)>0);CC(119,127);OK(P(SEQ_ON)==1&&P(ARP_MODE)==0);
 app.page=0;CC(112,65);OK(app.phrase==2&&!strcmp(F.name,"TEST")&&P(ARP_BPM)==80);CC(112,65);OK(app.phrase==2);CC(29,63);OK(app.phrase==1);
 KEY(48,100);CC(112,65);OK(app.phrase==2&&P(ARP_BPM)==46&&strstr(app.message,"UNCHANGED"));KEY(48,0);
 /* parameters of the phrase */
 app.page=PAGE_SEQ;app.selected=7;OK(selected_param()==UI_STEPS);tap(SDL_HAT_LEFT);OK(F.steps==15&&phrase_modified());tap(SDL_HAT_RIGHT);OK(F.steps==16);app.selected=5;tap(SDL_HAT_RIGHT);OK(F.grid==4);tap(SDL_HAT_LEFT);app.selected=4;tap(SDL_HAT_RIGHT);OK(F.root==49);tap(SDL_HAT_LEFT);
 /* changing phrase, the edited one stays as a draft */
 CC(112,63);OK(app.phrase==1&&!phrase_modified());app.selected=0;tap(SDL_HAT_LEFT);OK(app.phrase==0&&phrase_modified()&&F.root==48&&!*F.name);
 /* writing: clear, play, rest, tie, correct */
 press(9);OK(app.perform.writing&&app.controls.learn==-1);L2;OK(!bt_phrase_empty(&F)&&strstr(app.message,"L2 AGAIN"));L2;OK(bt_phrase_empty(&F)&&app.perform.at==0);unlink("settings.cfg");
 KEY(60,90);KEY(60,0);KEY(63,90);KEY(67,90);KEY(67,0);KEY(63,0);OK(app.perform.at==2&&F.step[0].note[0]==60&&F.step[1].count==2);press(3);OK(app.perform.at==3&&F.step[1].length==2);int pr=app.synth->preset;press(1);OK(app.perform.at==4&&app.synth->preset==pr);
 KEY(70,90);KEY(70,0);press(0);OK(app.perform.at==4&&!F.step[4].count);b(0,1);SDL_Delay(900);b(0,0);OK(app.perform.at==3);SX;SX;OK(app.perform.at==1);tap(SDL_HAT_UP);OK(F.step[1].note[0]==64&&F.step[1].note[1]==68&&app.page==PAGE_SEQ);GIU;OK(F.step[1].note[0]==52);SU;tap(SDL_HAT_DOWN);OK(F.step[1].note[0]==63);
 tap(SDL_HAT_RIGHT);OK(F.step[1].length==3);tap(SDL_HAT_LEFT);tap(SDL_HAT_LEFT);OK(F.step[1].length==1);
 b(4,1);SDL_Delay(500);OK(bt_seq_playing(&app.perform)>=0);b(4,0);SDL_Delay(100);OK(bt_seq_playing(&app.perform)<0&&app.perform.writing&&!app.perform.count);
 /* accent, repeat, double, move, transpose */
 {BTPhrase keep=F;int at0=app.perform.at,tr=P(TRANSPOSE),tempo=P(ARP_BPM),hold=P(ARP_HOLD);app.perform.at=1;press(5);OK(F.step[1].velocity==127&&strstr(app.message,"STEP 2: ACCENT"));press(5);OK(F.step[1].velocity==100&&strstr(app.message,"NO ACCENT"));app.perform.at=2;press(10);OK(app.perform.at==3&&F.step[2].count==F.step[1].count&&F.step[2].note[0]==F.step[1].note[0]&&P(ARP_HOLD)==hold);
 int n=F.steps;ax(5,32767);ax(5,-32768);OK(F.steps==2*n&&!memcmp(F.step,F.step+n,(size_t)n*sizeof(BTStep))&&strstr(app.message,"DOUBLED"));
 b(6,1);int k=F.step[0].note[0];tap(SDL_HAT_UP);OK(F.step[0].note[0]==k+1&&F.step[n].note[0]==k+1);tap(SDL_HAT_DOWN);OK(F.step[0].note[0]==k);tap(SDL_HAT_RIGHT);OK(F.step[1].note[0]==k&&app.perform.at==4&&app.perform.writing);tap(SDL_HAT_LEFT);OK(F.step[0].note[0]==k&&app.perform.at==3);b(6,0);OK(!M.mode&&app.perform.writing&&P(TRANSPOSE)==tr&&P(ARP_BPM)==tempo&&!bt_phrase_empty(&F));
 KEY(72,90);KEY(72,0);SDL_Delay(200);OK(!*app.message);lock_audio();F=keep;app.perform.at=at0;app.perform.revision++;unlock_audio();}
 app.perform.at=5;SDL_Delay(400);press(9);OK(!app.perform.writing&&strstr(app.message,"SELECT"));HOLD_SELECT;OK(phrase_modified()&&strstr(app.message,"NEVER SAVED"));
 /* save with a name */
 press(6);OK(M.mode==TYPING&&M.naming==NAME_PHRASE&&!*M.text);press(6);OK(!M.mode&&phrase_modified());press(6);OK(M.mode==TYPING);press(9);OK(!M.mode&&phrase_modified());press(6);press(1);press(1);OK(!strcmp(M.text,"AA"));press(7);
 OK(!M.mode&&!phrase_modified()&&app.phrase==1&&!strcmp(F.name,"AA")&&bt_phrase_count()==3&&!access("PH/AA.mid",0));{BTPhrase r;OK(!bt_phrase_read(&r,"PH/AA.mid")&&!memcmp(r.step,F.step,sizeof r.step));}
 /* SELECT held: the phrase as it was saved; saving the phrase does not touch the presets */
 {BTPhrase r=F;int n=bt_preset_count(),bpm=P(ARP_BPM);lock_audio();bt_phrase_put(&F,9,70,90,1);app.perform.revision++;unlock_audio();OK(phrase_modified());HOLD_SELECT;OK(!phrase_modified()&&!memcmp(r.step,F.step,sizeof r.step)&&app.phrase==1&&!M.mode&&P(ARP_BPM)==bpm&&bt_preset_count()==n&&strstr(app.message,"UNDONE"));}
 app.selected=0;tap(SDL_HAT_LEFT);OK(app.phrase==0&&bt_phrase_empty(&F)&&!phrase_modified());
 /* two unsaved phrases: the first one goes to the folder */
 lock_audio();bt_phrase_put(&F,0,50,90,1);app.perform.revision++;unlock_audio();tap(SDL_HAT_RIGHT);lock_audio();bt_phrase_put(&F,8,51,90,1);app.perform.revision++;unlock_audio();tap(SDL_HAT_RIGHT);OK(!access("PH/DRAFT 1.mid",0)&&!strcmp(F.name,"ALPHA")&&app.draft.step[8].note[0]==51);
 lock_audio();bt_phrase_put(&F,15,77,90,1);app.perform.revision++;unlock_audio(); /* still unsaved on exit */
 /* ARP and SEQ with the keyboard free */
 press(9);press(7);OK(M.mode==BROWSING&&!app.perform.writing);press(7);tap(SDL_HAT_RIGHT);tap(SDL_HAT_UP);OK(app.page==PAGE_ARP&&!app.perform.writing);CC(119,127);CC(119,127);CC(115,127);OK(P(ARP_MODE)>0&&!P(SEQ_ON));CC(115,127);CC(74,99);SDL_Delay(300);
 app.page=PAGE_SETUP;app.selected=4;GIU;OK(selected_param()==UI_DISPLAY&&app.controls.display==1);tap(SDL_HAT_RIGHT);OK(app.controls.display==1);tap(SDL_HAT_LEFT);OK(app.controls.display==0);tap(SDL_HAT_RIGHT);OK(app.controls.display==1);SDL_Delay(600);app.page=0;app.selected=0;}
 /* delay from button to note while playing the pads */
 app.page=PAGE_PAD;press(9);Uint64 worst=0,sum=0;for(int i=0;i<60;i++){SDL_Delay(90+i%13);Uint64 t0=SDL_GetPerformanceCounter();SDL_JoystickSetVirtualButton(vj,1,1);while(!sounding[7])SDL_Delay(0);Uint64 d=SDL_GetPerformanceCounter()-t0;sum+=d;if(d>worst)worst=d;b(1,0);}
 printf("pad delay: mean %.1f ms, worst %.1f ms\n",sum/60*1000./SDL_GetPerformanceFrequency(),worst*1000./SDL_GetPerformanceFrequency());press(9);OK(!app.play);}
 press(8);return NULL;}
int main(void){pthread_t t;pthread_create(&t,NULL,driver,NULL);char*a[]={"x"};int r=app_main(1,a);pthread_join(t,NULL);{BTPhrase z;OK(!access("PH/DRAFT 2.mid",0)&&!bt_phrase_read(&z,"phrase-draft.mid")&&z.step[15].note[0]==77);}printf("exit %d, failed %d\n",r,fails);return r||fails;}
