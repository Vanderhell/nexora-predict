/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
/* Independent direct-form Q16.16 oracle used by campaign drivers. */
#include <stdint.h>
#include <limits.h>
typedef struct { int ready; int64_t l,t,s,p; uint64_t n,a; } ref_state;
static int64_t ref_round(int64_t x){uint64_t u=x<0?(uint64_t)(-(x+1))+1u:(uint64_t)x;int64_t q=(int64_t)(u/256u+(u%256u>=128u));return x<0?-q:q;}
static int64_t ref_clip(int64_t x,int64_t lo,int64_t hi){if(x<lo)return lo;if(x>hi)return hi;return x;}
void ref_step(ref_state*q,int16_t x,unsigned alpha,unsigned beta,unsigned gamma,unsigned minscale,unsigned mult,unsigned maxtrend,int64_t*out){const int64_t unit=65536;int64_t X=(int64_t)x*unit,P,R,A,L,T,S,th;int flag;if(!q->ready){q->ready=1;q->l=X;q->t=q->s=0;q->p=X;q->n=1;q->a=0;out[0]=X;out[1]=0;out[2]=0;out[3]=0;out[4]=X;out[5]=0;out[6]=0;out[7]=0;out[8]=1;out[9]=0;return;}P=ref_clip(q->l+q->t,(int64_t)INT16_MIN*unit,(int64_t)INT16_MAX*unit);R=X-P;A=R<0?-R:R;th=(int64_t)mult*(q->s>(int64_t)minscale*unit?q->s:(int64_t)minscale*unit);L=ref_clip(q->l+ref_round((int64_t)alpha*(X-q->l)),(int64_t)INT16_MIN*unit,(int64_t)INT16_MAX*unit);T=ref_clip(q->t+ref_round((int64_t)beta*((L-q->l)-q->t)),-(int64_t)maxtrend*unit,(int64_t)maxtrend*unit);S=ref_clip(q->s+ref_round((int64_t)gamma*(A-q->s)),0,65535LL*unit);flag=A>th;q->l=L;q->t=T;q->s=S;q->p=P;if(q->n!=UINT64_MAX)q->n++;if(flag&&q->a!=UINT64_MAX)q->a++;out[0]=P;out[1]=R;out[2]=A;out[3]=th;out[4]=L;out[5]=T;out[6]=S;out[7]=flag;out[8]=(int64_t)q->n;out[9]=(int64_t)q->a;}
