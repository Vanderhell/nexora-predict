/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#include "temporal_learners.h"
#include <limits.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

enum { TRAIN=1024, VALID=512, EVAL=2048, TOTAL=TRAIN+VALID+EVAL, SEEDS=20, BUDGETS=5, MODELS=13 };
enum { M_PE, M_LAST, M_MEAN, M_EWMA, M_TREND, M_SEASON, M_PERIODIC, M_AR2, M_MARKOV, M_DELTA_SEASONAL, M_PHASE, M_DIFF, M_CONTEXT };
static const unsigned budgets[BUDGETS]={64,128,200,512,1024};
static const uint32_t seeds[SEEDS]={1,7,17,23,41,73,101,211,997,65537,313,991,1237,4093,8191,16381,32749,65521,104729,999983};
static const char *names[MODELS]={"pe005","last","rolling_mean_tuned","ewma_tuned","linear_trend","seasonal_naive_tuned","compact_periodic_history","ar2_lms","markov_order2","difference_seasonal_naive_tuned","phase","difference","context"};
typedef struct { uint16_t cap,pos,count,reserved; } hist_header;
_Static_assert(sizeof(hist_header)==8,"baseline history header");
typedef struct { unsigned count,valid,exact,ve[2],vn[2],false_predictions; double abs[2],sq[2],cover_mae; unsigned learn,adapt; } score;
static uint32_t rng(uint32_t *s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
static int16_t clamp16(int32_t x){if(x>32767)x=32767;if(x< -32768)x=-32768;return (int16_t)x;}
static int32_t rounddiv(int64_t x,int64_t d){int64_t a=x<0?-x:x;int32_t q=(int32_t)(a/d+(a%d>=d/2));return x<0?-q:q;}
static void hist_init(void *mem,unsigned bytes){hist_header*h=(hist_header*)mem;memset(mem,0,bytes);h->cap=(uint16_t)((bytes-sizeof(*h))/sizeof(int16_t));if(h->cap>248u)h->cap=248u;}
static hist_header *hh(void *mem){return (hist_header*)mem;}
static int16_t *hv(void *mem){return (int16_t*)((unsigned char*)mem+sizeof(hist_header));}
static unsigned hcount(const void*mem){return ((const hist_header*)mem)->count;}
static int16_t mean(void*mem,unsigned w){hist_header*h=hh(mem);int16_t*v=hv(mem);int64_t s=0;unsigned n=h->count<w?h->count:w;if(!n)return 0;for(unsigned i=0;i<n;i++)s+=v[(h->pos+h->cap-1u-i)%h->cap];return clamp16(rounddiv(s,(int32_t)n));}
static void push(void*mem,int16_t x){hist_header*h=hh(mem);int16_t*v=hv(mem);v[h->pos]=x;h->pos=(uint16_t)((h->pos+1u)%h->cap);if(h->count<h->cap)h->count++;}
static int16_t lag(void*mem,unsigned p){hist_header*h=hh(mem);int16_t*v=hv(mem);return h->count>=p?v[(h->pos+h->cap-p)%h->cap]:0;}
static int same_period(void*mem,unsigned p,unsigned cycles){if(hcount(mem)<p*cycles)return 0;for(unsigned i=0;i<p*(cycles-1u);i++)if(lag(mem,i+1u)!=lag(mem,i+p+1u))return 0;return 1;}
static int16_t seasonal(void*mem){unsigned max=hcount(mem)/2u;if(max>120u)max=120u;for(unsigned p=2;p<=max;p++)if(same_period(mem,p,2u))return lag(mem,p);return hcount(mem)?lag(mem,1):0;}
static int16_t ewma_value(int64_t q){return clamp16(rounddiv(q,65536));}
typedef struct {int64_t level,slope;int16_t last;unsigned n;} linstate;
static void lin_update(linstate *s,int16_t x,unsigned alpha,unsigned beta){if(!s->n){s->level=(int64_t)x*65536;s->slope=0;s->last=x;s->n=1;return;}int64_t X=(int64_t)x*65536;int64_t e=X-s->level;s->slope+=rounddiv((int64_t)beta*(e-s->slope),256);s->level+=rounddiv((int64_t)alpha*e,256);s->last=x;s->n++;}
static int16_t lin_predict(const linstate*s){if(!s->n)return 0;return clamp16(rounddiv(s->level+s->slope,65536));}
typedef struct {int32_t w1,w2;int16_t x1,x2;unsigned n;} arstate;
static int16_t ar_predict(const arstate*s){int64_t q=(int64_t)s->w1*s->x1+(int64_t)s->w2*s->x2;return s->n<3?0:clamp16(rounddiv(q,256));}
static void ar_update(arstate*s,int16_t x,unsigned mu){if(s->n>=2){int32_t pred=ar_predict(s),e=(int32_t)x-pred;int64_t denom=(int64_t)s->x1*s->x1+(int64_t)s->x2*s->x2+1024;int32_t g1=rounddiv((int64_t)mu*e*s->x1,denom);int32_t g2=rounddiv((int64_t)mu*e*s->x2,denom);s->w1+=g1;s->w2+=g2;if(s->w1>512)s->w1=512;if(s->w1< -512)s->w1=-512;if(s->w2>512)s->w2=512;if(s->w2< -512)s->w2=-512;}s->x2=s->x1;s->x1=x;if(s->n<UINT_MAX)s->n++;}
typedef struct {uint16_t entries,hcap,pos,count;uint16_t reserved[2];} markov_header;
typedef struct {int16_t a,b,next;uint8_t count,conflict;} markov_row;
_Static_assert(sizeof(markov_header)==12,"markov header size");
_Static_assert(sizeof(markov_row)==8,"markov row size");
static int markov_init(void*mem,unsigned n){markov_header*h=(markov_header*)mem;size_t es=(n-sizeof(*h))/10u;if(es>30u)es=30u;size_t hs=(n-sizeof(*h)-es*sizeof(markov_row))/2u;if(hs>120u)hs=120u;if(es==0u||hs<2u)return 0;memset(mem,0,n);h->entries=(uint16_t)es;h->hcap=(uint16_t)hs;return 1;}
static int16_t markov_predict(const void*mem){const markov_header*h=(const markov_header*)mem;const markov_row*r=(const markov_row*)((const unsigned char*)mem+sizeof(*h));const int16_t*x=(const int16_t*)((const unsigned char*)r+h->entries*sizeof(*r));if(h->count<2u)return 0;unsigned a=(h->pos+h->hcap-2u)%h->hcap,b=(h->pos+h->hcap-1u)%h->hcap;for(unsigned i=0;i<h->entries;i++)if(r[i].count&&r[i].a==x[a]&&r[i].b==x[b])return (!r[i].conflict&&r[i].count>=2u)?r[i].next:x[b];return x[b];}
static void markov_observe(void*mem,int16_t v){markov_header*h=(markov_header*)mem;markov_row*r=(markov_row*)((unsigned char*)mem+sizeof(*h));int16_t*x=(int16_t*)((unsigned char*)r+h->entries*sizeof(*r));if(h->count>=2u){unsigned a=(h->pos+h->hcap-2u)%h->hcap,b=(h->pos+h->hcap-1u)%h->hcap,i;for(i=0;i<h->entries;i++)if(r[i].count&&r[i].a==x[a]&&r[i].b==x[b])break;if(i==h->entries)for(i=0;i<h->entries;i++)if(!r[i].count)break;if(i<h->entries){if(!r[i].count){r[i].a=x[a];r[i].b=x[b];r[i].next=v;r[i].count=1;}else if(r[i].next!=v){if(r[i].conflict){r[i].next=v;r[i].count=1;r[i].conflict=0;}else r[i].conflict=1;}else if(r[i].count<255u)r[i].count++;}}x[h->pos]=v;h->pos=(uint16_t)((h->pos+1u)%h->hcap);if(h->count<h->hcap)h->count++;}
typedef struct {uint16_t cap,pos,count,samples;int16_t last;uint16_t reserved;} delta_header;
_Static_assert(sizeof(delta_header)==12,"delta header size");
static int delta_init(void*mem,unsigned n){delta_header*h=(delta_header*)mem;if(n<sizeof(*h)+4u)return 0;memset(mem,0,n);h->cap=(uint16_t)((n-sizeof(*h))/sizeof(int32_t));if(h->cap>248u)h->cap=248u;return h->cap>=1u;}
static int32_t *delta_values(void*mem){return (int32_t*)((unsigned char*)mem+sizeof(delta_header));}
static int32_t delta_lag(void*mem,unsigned p){delta_header*h=(delta_header*)mem;int32_t*v=delta_values(mem);return h->count>=p?v[(h->pos+h->cap-p)%h->cap]:0;}
static int16_t delta_predict(void*mem,unsigned p){delta_header*h=(delta_header*)mem;if(h->samples<1u)return 0;int32_t d=p?delta_lag(mem,p):0;return clamp16((int32_t)h->last+d);}
static void delta_observe(void*mem,int16_t x){delta_header*h=(delta_header*)mem;int32_t*v=delta_values(mem);if(h->samples){v[h->pos]=(int32_t)x-(int32_t)h->last;h->pos=(uint16_t)((h->pos+1u)%h->cap);if(h->count<h->cap)h->count++;}h->last=x;if(h->samples<UINT16_MAX)h->samples++;}
static int16_t make_sample(unsigned sc,unsigned t,uint32_t *seed,unsigned phase,unsigned *missing){int32_t v=0;*missing=0;switch(sc){
case 0:v=37;break;
case 1:v=(int32_t)t/8-(int32_t)TOTAL/16;break;
case 2:((t+phase)&1u)?(v=700):(v=-700);break;
case 3:{unsigned p=5u+(phase%17u);unsigned z=(t+phase)%p;v=(int32_t)(z*1600u/p)-800;break;}
case 4:{unsigned p=3u+phase%9u;unsigned z=(t+phase)%p;v=(int32_t)(z*1000u/p)-500;break;}
case 5:v=(int32_t)((((t+phase)%7u)<3u?600:-500)+(((t+phase/2u)%11u)<5u?250:-200));break;
case 6:{unsigned shift=t<TRAIN?0u:t<TRAIN+VALID?3u:7u;v=(int32_t)(((t+phase+shift)%13u)<6u?800:-800);break;}
case 7:{unsigned p=t<TRAIN?5u+phase%7u:t<TRAIN+VALID?11u+phase%5u:19u+phase%7u;v=(int32_t)(((t+phase)%p)*1000u/p)-500;break;}
case 8:{static const int d[5]={-4,2,5,-1,-2};unsigned z=(t+phase)%5u;for(unsigned j=0;j<=z;j++)v+=d[j];break;}
case 9:{static const int16_t pattern[8]={-250,50,300,-100,400,-350,150,-50};v=pattern[(t+phase)%8u]+(int)(rng(seed)%31u)-15;break;}
case 10:v=(int32_t)t/8-100;if(t>=TRAIN+VALID/2u)v+=(int32_t)(t-(TRAIN+VALID/2u))/3;break;
case 11:v=t<TRAIN+VALID?0:(int32_t)(rng(seed)%2001u)-1000;break;
case 12:v=0;if(t>=TRAIN+VALID&&t%173u==0)v=6000;break;
case 13:v=(int32_t)(rng(seed)>>16)-32768;*missing=(rng(seed)%11u)==0u;break;
case 14:v=(int32_t)(rng(seed)>>16)-32768;break;
case 15:{unsigned block=((t+phase)/37u)%4u;static const int16_t q[4][5]={{-500,0,400,100,-200},{300,-100,500,-400,0},{100,500,-300,200,-500},{-200,400,0,-500,300}};v=q[block][(t+phase)%5u];break;}
case 16:{unsigned p=3u+phase%11u;unsigned z=(t+phase)%p;v=(int32_t)z*90-300;if((t+phase)%211u>=p*2u&&(t+phase)%211u<p*2u+9u)v=(int32_t)(rng(seed)%2001u)-1000;break;}
default:{unsigned p=3u+phase%28u;v=(int32_t)(((t+phase)%p)*2000u/p)-1000;break;}
}return clamp16(v);}
static void tune_linear_ar(unsigned sc,unsigned seed_value,unsigned phase,unsigned*best_alpha,unsigned*best_beta,unsigned*best_mu){
    const unsigned alphas[3]={64,128,192},betas[3]={32,64,128},mus[4]={8,16,32,64};
    double best=1.0e300;*best_alpha=64u;*best_beta=32u;
    for(unsigned ai=0;ai<3;ai++)for(unsigned bi=0;bi<3;bi++){
        uint32_t seed=seed_value;linstate s={0};double sum=0;unsigned n=0;
        for(unsigned t=0;t<TRAIN+VALID;t++){unsigned missing;int16_t x=make_sample(sc,t,&seed,phase,&missing);if(t>=TRAIN&&!missing){int e=(int)x-(int)lin_predict(&s);sum+=(double)e*e;n++;}if(!missing)lin_update(&s,x,alphas[ai],betas[bi]);}
        if(n&&sum/(double)n<best){best=sum/(double)n;*best_alpha=alphas[ai];*best_beta=betas[bi];}
    }
    best=1.0e300;*best_mu=32u;
    for(unsigned mi=0;mi<4;mi++){
        uint32_t seed=seed_value;arstate s={0};double sum=0;unsigned n=0;
        for(unsigned t=0;t<TRAIN+VALID;t++){unsigned missing;int16_t x=make_sample(sc,t,&seed,phase,&missing);if(t>=TRAIN&&!missing){int e=(int)x-(int)ar_predict(&s);sum+=(double)e*e;n++;}if(!missing)ar_update(&s,x,mus[mi]);}
        if(n&&sum/(double)n<best){best=sum/(double)n;*best_mu=mus[mi];}
    }
}
static void evaluate(score*s,int actual,int pred,int valid,unsigned phase){int e=actual-pred;if(e<0)e=-e;s->count++;if(valid){s->valid++;if(!e)s->exact++;s->cover_mae+=e;}if(phase<2u){s->vn[phase]++;if(valid){s->ve[phase]++;s->abs[phase]+=e;s->sq[phase]+=(double)e*e;}else{s->abs[phase]+=65535.0;s->sq[phase]+=65535.0*65535.0;}}}
static void run_one(unsigned sc,unsigned si,unsigned budget){
    uint32_t seed=seeds[si],phase=seeds[si]%37u;void*states[6]={0};void*histories[3]={0};size_t cand_bytes[3];int pe_ready=budget>=200u;pe_config cfg={1,64,8,32,2,4,100};pe_context pe;size_t pn=0,al=0;
    (void)pe_memory_requirements(&cfg,&pn,&al);if(pe_ready){states[0]=malloc(pn+al);if(!states[0]||sizeof(pe_context)+pn>budget||pe_init(&pe,states[0],pn,&cfg)!=PE_OK)exit(4);}
    unsigned tuned_alpha,tuned_beta,tuned_mu;tune_linear_ar(sc,seeds[si],phase,&tuned_alpha,&tuned_beta,&tuned_mu);
    for(unsigned i=1;i<4;i++){tl_kind kind=(tl_kind)(i-1u);cand_bytes[i-1u]=tl_state_bytes(budget,kind);states[i]=malloc(cand_bytes[i-1u]);if(!states[i]||!tl_init(states[i],cand_bytes[i-1u],kind))exit(5);}
    states[4]=malloc(budget);if(!states[4]||!markov_init(states[4],budget))exit(5);
    states[5]=malloc(budget);if(!states[5]||!delta_init(states[5],budget))exit(5);
    for(unsigned i=0;i<3;i++){histories[i]=malloc(budget);if(!histories[i]||budget<sizeof(hist_header)+2u)exit(5);hist_init(histories[i],budget);}
    /* Each history model owns exactly its budgeted region, header and samples included. */
    linstate lin={0};arstate ar={0};int64_t ewma[4]={0};const unsigned alphas[4]={16,64,128,192};
    score scores[MODELS]={0};unsigned mean_windows[4]={4,16,64,96};
    double val_me[4]={0},val_ew[4]={0},val_season[121]={0},val_delta[249]={0};unsigned val_season_n[121]={0},val_delta_n[249]={0};unsigned val_n=0;unsigned chosen_mean=4,chosen_ew=0,chosen_season=1,chosen_delta=1;
    {unsigned cap=hh(histories[1])->cap;for(unsigned w=0;w<4;w++)if(mean_windows[w]>cap)val_me[w]=1.0e100;}
    unsigned phase_change=(sc==6u||sc==7u)?TRAIN+VALID:TOTAL+1u;unsigned streak[MODELS]={0},adapt_streak[MODELS]={0};clock_t t0=clock();uint64_t operations=0;
    for(unsigned t=0;t<TOTAL;t++){
        if(t==TRAIN+VALID){unsigned best=0;for(unsigned w=1;w<4;w++)if(val_me[w]<val_me[best])best=w;chosen_mean=mean_windows[best];best=0;for(unsigned w=1;w<4;w++)if(val_ew[w]<val_ew[best])best=w;chosen_ew=best;best=0;for(unsigned p=2;p<=120u;p++)if(val_season_n[p]&&(!val_season_n[best]||val_season[p]<val_season[best]))best=p;chosen_season=best?best:1u;best=0;for(unsigned p=1;p<=248u;p++)if(val_delta_n[p]&&(!val_delta_n[best]||val_delta[p]<val_delta[best]))best=p;chosen_delta=best?best:1u;}
        unsigned missing;int16_t x=make_sample(sc,t,&seed,phase,&missing);unsigned section=t<TRAIN?0u:t<TRAIN+VALID?1u:2u;
        tl_prediction pp[3];for(unsigned j=0;j<3;j++)pp[j]=tl_predict(states[j+1],cand_bytes[j],(tl_kind)j);
        pe_result pr={0};pe_status ps=pe_ready?pe_predict(&pe,0,&pr):PE_NOT_READY;int pv=ps==PE_OK;
        int16_t pred[MODELS]={0};pred[M_PE]=pr.prediction;pred[M_LAST]=lag(histories[0],1);pred[M_MEAN]=mean(histories[1],chosen_mean);pred[M_EWMA]=ewma_value(ewma[chosen_ew]);pred[M_TREND]=lin_predict(&lin);pred[M_SEASON]=lag(histories[2],chosen_season);pred[M_PERIODIC]=seasonal(histories[2]);pred[M_AR2]=ar_predict(&ar);pred[M_MARKOV]=markov_predict(states[4]);pred[M_DELTA_SEASONAL]=delta_predict(states[5],chosen_delta);for(unsigned j=0;j<3;j++)pred[M_PHASE+j]=pp[j].value;
        if(section==1u&&!missing){for(unsigned w=0;w<4;w++){unsigned cap=hh(histories[1])->cap;unsigned width=mean_windows[w];if(width>cap)continue;int e=(int)x-(int)mean(histories[1],width);val_me[w]+=(double)e*e;}for(unsigned w=0;w<4;w++){int e=(int)x-ewma_value(ewma[w]);val_ew[w]+=(double)e*e;}for(unsigned p=2;p<=120u&&p<=hcount(histories[2]);p++){int e=(int)x-(int)lag(histories[2],p);val_season[p]+=(double)e*e;val_season_n[p]++;}for(unsigned p=1;p<=248u&&p<=((delta_header*)states[5])->count;p++){int e=(int)x-(int)delta_predict(states[5],p);val_delta[p]+=(double)e*e;val_delta_n[p]++;}val_n++;}
        if(!missing){
            for(unsigned m=0;m<MODELS;m++){
                unsigned valid=m==M_PE?(unsigned)pv:(m>=M_PHASE?(unsigned)pp[m-M_PHASE].valid:1u);
                if(t<TRAIN+VALID){if(valid&&pred[m]==x){if(streak[m]<5u)streak[m]++;}else streak[m]=0;if(streak[m]>=5u&&!scores[m].learn)scores[m].learn=t+1u;}
                if(t>=phase_change&&t<TOTAL){if(valid&&pred[m]==x){if(adapt_streak[m]<5u)adapt_streak[m]++;}else adapt_streak[m]=0;if(adapt_streak[m]>=5u&&!scores[m].adapt)scores[m].adapt=t-phase_change+1u;}
            }
        }
        if(section==2u&&!missing){unsigned cold=t<TRAIN+VALID+128u?0u:1u;evaluate(&scores[M_PE],x,pred[M_PE],pv,cold);for(unsigned m=1;m<MODELS;m++)evaluate(&scores[m],x,pred[m],m>=M_PHASE?pp[m-M_PHASE].valid:1,cold);for(unsigned m=M_PHASE;m<MODELS;m++)if(pp[m-M_PHASE].valid&&pp[m-M_PHASE].value!=x)scores[m].false_predictions++;}
        if(!missing){if(pe_ready&&pe_observe(&pe,0,x,&pr)!=PE_OK)exit(6);for(unsigned j=0;j<3;j++)push(histories[j],x);lin_update(&lin,x,tuned_alpha,tuned_beta);ar_update(&ar,x,tuned_mu);markov_observe(states[4],x);delta_observe(states[5],x);for(unsigned w=0;w<4;w++){int64_t X=(int64_t)x*65536;ewma[w]+=rounddiv((X-ewma[w])*(int64_t)alphas[w],256);}for(unsigned j=0;j<3;j++)if(!tl_observe(states[j+1],cand_bytes[j],(tl_kind)j,x))exit(7);}
        operations++;
    }
    clock_t elapsed=clock()-t0;double sec=(double)elapsed/(double)CLOCKS_PER_SEC;
    for(unsigned m=0;m<MODELS;m++){score*s=&scores[m];double denom=s->count?(double)s->count:1.0;double mae=(s->abs[0]+s->abs[1])/denom;double rmse=sqrt((s->sq[0]+s->sq[1])/denom);double cmae=s->vn[0]?s->abs[0]/s->vn[0]:0;double wmae=s->vn[1]?s->abs[1]/s->vn[1]:0;double cover=(double)s->valid/denom;double exact=(double)s->exact/denom;
        printf("%u,%u,%u,%s,%s,%zu,%u,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%.6f,%u,%u,%u,%u,%.9f\n",sc,seeds[si],budget,names[m],(m!=M_PE||pe_ready)?"PASS":"INFEASIBLE",m>=M_PHASE?cand_bytes[m-M_PHASE]:(m==M_PE?sizeof(pe_context)+pn:budget),s->valid,cover,exact,mae,rmse,cmae,wmae,s->valid?(double)s->exact/s->valid:0.0,s->count-s->valid,s->false_predictions,s->learn,s->adapt,sec/(double)operations);
    }
    (void)val_n;(void)operations;for(unsigned i=0;i<6;i++)free(states[i]);for(unsigned i=0;i<3;i++)free(histories[i]);
}
int main(void){puts("scenario,seed,budget,model,status,model_bytes,valid,coverage,exact_total,mae_penalized,rmse_penalized,cold_mae_penalized,warm_mae_penalized,exact_valid,unknown,false_predictions,learn_samples,adapt_delay,host_seconds_per_stream_sample");for(unsigned sc=0;sc<18;sc++)for(unsigned si=0;si<SEEDS;si++)for(unsigned bi=0;bi<BUDGETS;bi++)run_one(sc,si,budgets[bi]);return 0;}
