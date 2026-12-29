/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "temporal_learners.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t rng(uint32_t*s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
typedef struct {int16_t a,b,next;unsigned count,conflict;} ref_row;
typedef struct {int16_t x[248];unsigned cap,pos,count,entries;ref_row row[30];tl_kind kind;} ref_model;
static int16_t ref_at(const ref_model*r,unsigned back){return r->x[(r->pos+r->cap-1u-(back%r->cap))%r->cap];}
static void ref_init(ref_model*r,size_t n,tl_kind kind){memset(r,0,sizeof(*r));r->kind=kind;if(kind==TL_CONTEXT){r->entries=(unsigned)((n-16u)/10u);if(r->entries>30u)r->entries=30u;r->cap=(unsigned)((n-16u-(size_t)r->entries*8u)/2u);}else r->cap=(unsigned)((n-16u)/2u);if(r->cap>248u)r->cap=248u;}
static tl_prediction ref_predict(const ref_model*r){tl_prediction p={0,0,0,0};if(r->kind==TL_PHASE){unsigned limit=r->cap/3u;if(limit>32u)limit=32u;for(unsigned period=1;period<=limit;period++){if(r->count<3u*period)continue;unsigned j;for(j=0;j<2u*period;j++)if(ref_at(r,j)!=ref_at(r,j+period))break;if(j==2u*period){p.value=ref_at(r,period-1u);p.valid=1;p.evidence=(uint16_t)(r->count/period);p.confidence=p.evidence>=6u?255u:180u;break;}}}else if(r->kind==TL_DIFFERENCE){unsigned limit=r->cap/3u;if(limit>32u)limit=32u;int found=0;for(unsigned period=1;period<=limit&&!found;period++){if(r->count<3u*period+1u)continue;unsigned j;for(j=0;j<period;j++){int32_t d=(int32_t)ref_at(r,j)-(int32_t)ref_at(r,j+1u);if(d!=(int32_t)ref_at(r,j+period)-(int32_t)ref_at(r,j+period+1u)||d!=(int32_t)ref_at(r,j+2u*period)-(int32_t)ref_at(r,j+2u*period+1u))break;}if(j==period){int32_t y=(int32_t)ref_at(r,0)+(int32_t)ref_at(r,period-1u)-(int32_t)ref_at(r,period);if(y>INT16_MAX)y=INT16_MAX;if(y<INT16_MIN)y=INT16_MIN;p.value=(int16_t)y;p.valid=1;p.evidence=(uint16_t)(r->count/period);p.confidence=p.evidence>=6u?255u:180u;found=1;}}
        for(unsigned period=1;period<=limit&&!found;period++){if(r->count<3u*period+3u)continue;unsigned j;for(j=0;j<period;j++){int32_t e=(int32_t)ref_at(r,j)-2*(int32_t)ref_at(r,j+1u)+(int32_t)ref_at(r,j+2u);if(e!=(int32_t)ref_at(r,j+period)-2*(int32_t)ref_at(r,j+period+1u)+(int32_t)ref_at(r,j+period+2u)||e!=(int32_t)ref_at(r,j+2u*period)-2*(int32_t)ref_at(r,j+2u*period+1u)+(int32_t)ref_at(r,j+2u*period+2u))break;}if(j==period){int32_t d=(int32_t)ref_at(r,0)-(int32_t)ref_at(r,1);int32_t e=(int32_t)ref_at(r,period-1u)-2*(int32_t)ref_at(r,period)+(int32_t)ref_at(r,period+1u);int32_t y=(int32_t)ref_at(r,0)+d+e;if(y>INT16_MAX)y=INT16_MAX;if(y<INT16_MIN)y=INT16_MIN;p.value=(int16_t)y;p.valid=1;p.evidence=(uint16_t)(r->count/period);p.confidence=p.evidence>=6u?255u:160u;found=1;}}
    }else if(r->count>=2u){unsigned slot=(r->pos+r->cap-1u)%r->cap;int16_t a=r->x[(slot+r->cap-1u)%r->cap],b=r->x[slot];for(unsigned i=0;i<r->entries;i++)if(r->row[i].count&&r->row[i].a==a&&r->row[i].b==b){if(!r->row[i].conflict&&r->row[i].count>=2u){p.value=r->row[i].next;p.valid=1;p.evidence=(uint16_t)r->row[i].count;p.confidence=p.evidence>=4u?255u:(uint8_t)(p.evidence*64u);}break;}}
    return p;}
static void ref_observe(ref_model*r,int16_t v){if(r->kind==TL_CONTEXT&&r->count>=2u){unsigned a=(r->pos+r->cap-2u)%r->cap,b=(r->pos+r->cap-1u)%r->cap,slot=r->entries;for(unsigned i=0;i<r->entries;i++)if(r->row[i].count&&r->row[i].a==r->x[a]&&r->row[i].b==r->x[b]){slot=i;break;}if(slot==r->entries)for(unsigned i=0;i<r->entries;i++)if(!r->row[i].count){slot=i;break;}if(slot<r->entries){ref_row*q=&r->row[slot];if(!q->count){q->a=r->x[a];q->b=r->x[b];q->next=v;q->count=1;}else if(q->next!=v){if(q->conflict){q->next=v;q->count=1;q->conflict=0;}else q->conflict=1;}else if(q->count<255u)q->count++;}}r->x[r->pos]=v;r->pos=(r->pos+1u)%r->cap;if(r->count<r->cap)r->count++;}
static void assert_prediction_equal(tl_prediction a,tl_prediction b){assert(a.value==b.value&&a.valid==b.valid&&a.confidence==b.confidence&&a.evidence==b.evidence);}
int main(void){
    const size_t budgets[]={64,128,200,512,1024};
    for(unsigned k=0;k<3;k++)for(unsigned bi=0;bi<5;bi++){
        size_t n=budgets[bi];unsigned char *a=(unsigned char*)malloc(n),*b=(unsigned char*)malloc(n);assert(a&&b);ref_model reference;ref_init(&reference,tl_state_bytes(n,(tl_kind)k),(tl_kind)k);
        size_t state_bytes=tl_state_bytes(n,(tl_kind)k);assert(state_bytes>=28u&&state_bytes<=n);assert(tl_init(a,state_bytes,(tl_kind)k));assert(tl_init(b,state_bytes,(tl_kind)k));
        uint32_t seed=0x12345u+(uint32_t)k*23u+(uint32_t)bi;
        for(unsigned i=0;i<100000;i++){
            int16_t x;
            if(i%17u==0)x=INT16_MIN;else if(i%19u==0)x=INT16_MAX;else x=(int16_t)rng(&seed);
            tl_prediction pa=tl_predict(a,state_bytes,(tl_kind)k),pb=tl_predict(b,state_bytes,(tl_kind)k);assert_prediction_equal(pa,pb);assert_prediction_equal(pa,ref_predict(&reference));
            assert(pa.value==pb.value&&pa.valid==pb.valid&&pa.confidence==pb.confidence&&pa.evidence==pb.evidence);
            assert(tl_observe(a,state_bytes,(tl_kind)k,x));assert(tl_observe(b,state_bytes,(tl_kind)k,x));ref_observe(&reference,x);
            if(i%997u==0){tl_reset(b,state_bytes,(tl_kind)k);tl_reset(a,state_bytes,(tl_kind)k);ref_init(&reference,state_bytes,(tl_kind)k);}
        }
        tl_reset(a,state_bytes,(tl_kind)k);assert(tl_init(b,state_bytes,(tl_kind)k));
        for(unsigned i=0;i<128;i++){int16_t x=(int16_t)(i%4u<2u?100:-100);assert(tl_observe(a,state_bytes,(tl_kind)k,x));assert(tl_observe(b,state_bytes,(tl_kind)k,x));}
        tl_prediction pa=tl_predict(a,state_bytes,(tl_kind)k),pb=tl_predict(b,state_bytes,(tl_kind)k);assert(pa.valid==pb.valid&&pa.value==pb.value);
        free(a);free(b);
    }
    {_Alignas(8) unsigned char s[1024];unsigned char raw[1025],before[1024];memset(s,0xa5,sizeof s);memcpy(before,s,sizeof s);assert(!tl_init(s,15,TL_PHASE));assert(memcmp(s,before,sizeof s)==0);assert(!tl_init(s,64,(tl_kind)99));assert(memcmp(s,before,sizeof s)==0);assert(!tl_init(raw+1,64,TL_PHASE));assert(!tl_init(s,18,TL_CONTEXT));assert(memcmp(s,before,sizeof s)==0);assert(tl_state_bytes(63,TL_PHASE)==62);assert(tl_state_bytes(15,TL_PHASE)==0);assert(tl_state_bytes(18,TL_CONTEXT)==0);assert(tl_state_bytes(28,TL_CONTEXT)==28);assert(tl_state_bytes(1024,TL_PHASE)==512);assert(tl_state_bytes(1024,TL_CONTEXT)==752);assert(tl_alignment()>=1u);}
    {_Alignas(8) unsigned char s[200];assert(tl_init(s,sizeof s,TL_PHASE));for(unsigned i=0;i<90;i++)assert(tl_observe(s,sizeof s,TL_PHASE,(int16_t)(i&1u?100:-100)));tl_prediction p=tl_predict(s,sizeof s,TL_PHASE);assert(p.valid&&p.value==-100);}
    {_Alignas(8) unsigned char s[200];assert(tl_init(s,sizeof s,TL_DIFFERENCE));for(unsigned i=0;i<90;i++)assert(tl_observe(s,sizeof s,TL_DIFFERENCE,(int16_t)((int)(i%7u)*10)));tl_prediction p=tl_predict(s,sizeof s,TL_DIFFERENCE);assert(p.valid);}
    {_Alignas(8) unsigned char s[128];assert(tl_init(s,sizeof s,TL_DIFFERENCE));for(unsigned i=0;i<40;i++)assert(tl_observe(s,sizeof s,TL_DIFFERENCE,(int16_t)((int)i*(int)i)));for(unsigned i=40;i<100;i++){tl_prediction p=tl_predict(s,sizeof s,TL_DIFFERENCE);assert(p.valid&&p.value==(int16_t)((int)i*(int)i));assert(tl_observe(s,sizeof s,TL_DIFFERENCE,(int16_t)((int)i*(int)i)));}}
    {_Alignas(8) unsigned char s[128];assert(tl_init(s,sizeof s,TL_CONTEXT));for(unsigned i=0;i<80;i++)assert(tl_observe(s,sizeof s,TL_CONTEXT,(int16_t)(i&1u?7:3)));tl_prediction p=tl_predict(s,sizeof s,TL_CONTEXT);assert(p.valid&&p.value==3);}
    {_Alignas(8) unsigned char s[128];assert(tl_init(s,sizeof s,TL_CONTEXT));const int16_t q[]={1,2,3,1,2,4,1,2};for(unsigned i=0;i<sizeof q/sizeof q[0];i++)assert(tl_observe(s,sizeof s,TL_CONTEXT,q[i]));tl_prediction p=tl_predict(s,sizeof s,TL_CONTEXT);assert(!p.valid);}
    {_Alignas(8) unsigned char s[200],copy[200];assert(tl_init(s,sizeof s,TL_PHASE));for(unsigned i=0;i<90;i++)assert(tl_observe(s,sizeof s,TL_PHASE,(int16_t)(i&1u?100:-100)));memcpy(copy,s,sizeof s);(void)tl_predict(s,sizeof s,TL_PHASE);assert(memcmp(copy,s,sizeof s)==0);assert(!tl_observe(s,sizeof s,TL_DIFFERENCE,5));assert(memcmp(copy,s,sizeof s)==0);tl_reset(s,sizeof s,TL_DIFFERENCE);assert(memcmp(copy,s,sizeof s)==0);tl_reset(s,sizeof s,TL_PHASE);assert(tl_init(copy,sizeof copy,TL_PHASE));assert(memcmp(s,copy,sizeof s)==0);}
    {_Alignas(8) unsigned char s[64];assert(tl_init(s,sizeof s,TL_CONTEXT));for(unsigned i=0;i<1000;i++)assert(tl_observe(s,sizeof s,TL_CONTEXT,(int16_t)(i*7919u)));tl_prediction p=tl_predict(s,sizeof s,TL_CONTEXT);assert(!p.valid);}
    for(unsigned trial=0;trial<20;trial++)for(unsigned period=1;period<=8;period++){
        _Alignas(8) unsigned char s[64];int16_t motif[8];uint32_t z=trial*65537u+period*211u+1u;assert(tl_init(s,sizeof s,TL_PHASE));
        for(unsigned j=0;j<period;j++){motif[j]=(int16_t)((int)(rng(&z)%30001u)-15000);for(unsigned k=0;k<j;k++)if(motif[j]==motif[k])motif[j]=(int16_t)(motif[j]+1);}
        unsigned phase=rng(&z)%period;
        for(unsigned i=0;i<3000;i++){int16_t expected=motif[(i+phase)%period];tl_prediction p=tl_predict(s,sizeof s,TL_PHASE);if(p.valid)assert(p.value==expected);assert(tl_observe(s,sizeof s,TL_PHASE,expected));}
    }
    {_Alignas(8) unsigned char s[64];int16_t seq[256];const int16_t d[6]={3,-2,1,-4,2,0};int16_t value=0;assert(tl_init(s,sizeof s,TL_DIFFERENCE));for(unsigned i=0;i<256;i++){seq[i]=value;value=(int16_t)(value+d[i%6u]);}for(unsigned i=0;i<256;i++){tl_prediction p=tl_predict(s,sizeof s,TL_DIFFERENCE);if(p.valid&&p.value!=seq[i]){fprintf(stderr,"diff i=%u got=%d want=%d evidence=%u\n",i,p.value,seq[i],p.evidence);return 8;}assert(tl_observe(s,sizeof s,TL_DIFFERENCE,seq[i]));}}
    return 0;
}
