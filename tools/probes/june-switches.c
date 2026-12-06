/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include "scenes.h"
#include <stdio.h>
#include <math.h>
/* JUNE: a held note; each stepped value moved one step up and back, 10 times; the largest jump between samples in
 * the 3 ms after each move, against the largest in the note untouched */
static void C(int op,int t,int a,int b,int d,float v){ const fd_cmd k={(uint16_t)op,(uint8_t)t,0,0,-1,-1,-1,a,b,d,v}; fd_reply rp; fd_cmd_apply(&k,0,0,&rp);}
static void start(void){ int n=0; w_init(); w_new(); w_bpm(120); C(FC_TRACK_TYPE,0,TY_SYNTH,0,0,0); w_engine(0,EN_JUNE,0); while(n<4410) w_render(128),n+=128; C(FC_PAD,0,48,100,0,0); C(FC_PAD,0,55,100,0,0); n=0; while(n<22050) w_render(128),n+=128; }
int main(void){ const fd_dev *dv=dev_engine(EN_JUNE); int j,i,r; double base=0; float p1=0;
  start(); for(r=0;r<200;r++){ const float*o=w_render(128); for(i=0;i<128;i++){ double d=fabs(o[i]-p1); if(r&&d>base)base=d; p1=o[i]; } }
  printf("untouched: largest jump %.4f\n",base);
  for(j=0;j<dv->npar;j++){ const fd_param *p=&dv->par[j]; double mx=0; float v0; if(p->kind==K_CONT) continue;
    start(); v0=P.t[0].synth[p->id]; p1=0;
    for(r=0;r<20;r++){ const float*o; int b; float nv=(r&1)?v0:(v0>=1?v0-1:v0+1);
      for(b=0;b<40;b++){ o=w_render(128); for(i=0;i<128;i++){ double d=fabs(o[i]-p1); if(b==0&&r&&d>mx)mx=d; p1=o[i]; } if(b==38) C(FC_PARAM_SET,0,p->id,-2,(int)P.t[0].id_src,nv); } }
    printf("  %-22s %s jump %.4f (x%.1f)\n",p->name,mx>3*base?"CLICK":"     ",mx,mx/base); }
  return 0; }
