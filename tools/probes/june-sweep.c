/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
#include "scenes.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
/* JUNE: one note held; each smooth value swept 0.2 -> 0.8 over 0.5 s, a step a block. The largest jump between
 * samples (and the largest change of slope), against the same note with nothing turned. Then: 8 keys in turn on 6 voices. */
static void C(int op,int t,int a,int b,int d,float v){ const fd_cmd k={(uint16_t)op,(uint8_t)t,0,0,-1,-1,-1,a,b,d,v}; fd_reply rp; fd_cmd_apply(&k,0,0,&rp);}
static void start(void){ int n=0; w_init(); w_new(); w_bpm(120); C(FC_TRACK_TYPE,0,TY_SYNTH,0,0,0); w_engine(0,EN_JUNE,0); while(n<4410) w_render(128),n+=128; }
static void run(int id, int blocks, int bs, double *jump, double *bend){ int b,i; float p1=0,p2=0; *jump=*bend=0;
  for(b=0;b<blocks;b++){ const float *o; if(id>=0) C(FC_PARAM_SET,0,id,-2,(int)P.t[0].id_src,0.2f+0.6f*b/blocks); o=w_render(bs);
    for(i=0;i<bs;i++){ double j=fabs(o[i]-p1), k=fabs(o[i]-2*p1+p2); if(b>2){ if(j>*jump)*jump=j; if(k>*bend)*bend=k; } p2=p1; p1=o[i]; } } }
int main(void){ const fd_dev *dv=dev_engine(EN_JUNE); int j; double j0,b0,jj,bb;
  start(); C(FC_PAD,0,48,100,0,0); { int n=0; while(n<22050) w_render(128),n+=128; } run(-1,170,128,&j0,&b0);
  printf("nothing turned: largest jump %.4f, largest bend %.4f\n",j0,b0);
  for(j=0;j<dv->npar;j++){ const fd_param *p=&dv->par[j]; int bs; if(p->kind!=K_CONT) continue;
    for(bs=128;bs>=32;bs/=4){ start(); C(FC_PARAM_SET,0,p->id,-2,(int)P.t[0].id_src,0.2f); C(FC_PAD,0,48,100,0,0); { int n=0; while(n<22050) w_render(128),n+=128; }
      run(p->id,170*128/bs,bs,&jj,&bb);
      if(bb>3*b0||jj>2*j0) printf("  %-22s block %3d: jump %.4f (x%.1f)  bend %.4f (x%.1f)\n",p->name,bs,jj,jj/j0,bb,bb/b0); } }
  /* voice stealing: 8 keys, one each 60 ms, all held */
  { int k,i; double mx=0; float p1=0; start(); for(k=0;k<8;k++){ int n=0; C(FC_PAD,0,48+k*3,100,0,0); while(n<2646){ const float*o=w_render(126); for(i=0;i<126;i++){ double d=fabs(o[i]-p1); if(d>mx)mx=d; p1=o[i]; } n+=126; } printf("key %d down: largest jump so far %.4f\n",k+1,mx); } }
  return 0; }
