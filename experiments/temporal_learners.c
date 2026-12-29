/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "temporal_learners.h"
#include <limits.h>
#include <stdint.h>
#include <string.h>

#define TL_MAGIC 0x544c3031u
#define HEADER_BYTES 16u
#define MAX_SAMPLES 248u
#define MAX_ENTRIES 30u

typedef struct { uint32_t magic; uint16_t capacity; uint8_t kind, count, pos, entry_capacity, reserved[6]; } tl_head;
_Static_assert(sizeof(tl_head)==16,"temporal header layout");
typedef struct { int16_t a,b,next; uint8_t count,conflict; } transition;
_Static_assert(sizeof(transition)==8,"transition layout");

size_t tl_state_bytes(size_t budget,tl_kind k) {
    size_t entries=0u,cap=0u;
    if(k<TL_PHASE||k>TL_CONTEXT)return 0u;
    if(k==TL_CONTEXT){if(budget<HEADER_BYTES)return 0u;entries=(budget-HEADER_BYTES)/10u;if(entries>MAX_ENTRIES)entries=MAX_ENTRIES;if(entries==0u)return 0u;cap=(budget-HEADER_BYTES-entries*sizeof(transition))/sizeof(int16_t);}
    else {if(budget<HEADER_BYTES)return 0u;cap=(budget-HEADER_BYTES)/sizeof(int16_t);}
    if(cap>MAX_SAMPLES)cap=MAX_SAMPLES;
    if(cap<2u)return 0u;
    if(k==TL_CONTEXT)return HEADER_BYTES+entries*sizeof(transition)+cap*sizeof(int16_t);
    return HEADER_BYTES+cap*sizeof(int16_t);
}
size_t tl_alignment(void){return _Alignof(tl_head);}
static int aligned(const void*p){return p&&((uintptr_t)p%_Alignof(tl_head))==0u;}
static int valid(const void *p,size_t n,tl_kind k) {
    if(!aligned(p))return 0;
    const tl_head *h=(const tl_head*)p;
    if(n<HEADER_BYTES||h->magic!=TL_MAGIC||h->kind!=(uint8_t)k||h->capacity<2u||h->capacity>MAX_SAMPLES||h->pos>=h->capacity)return 0;
    if(k==TL_CONTEXT){if(h->entry_capacity==0u||h->entry_capacity>MAX_ENTRIES)return 0;if(HEADER_BYTES+(size_t)h->entry_capacity*sizeof(transition)+(size_t)h->capacity*sizeof(int16_t)>n)return 0;}
    else if(h->entry_capacity!=0u||HEADER_BYTES+(size_t)h->capacity*sizeof(int16_t)>n)return 0;
    return 1;
}
int tl_init(void *p,size_t n,tl_kind k) {
    tl_head *h;size_t cap,entries=0;
    if(!aligned(p)||n<HEADER_BYTES+2u||k<TL_PHASE||k>TL_CONTEXT)return 0;
    if(k==TL_CONTEXT){
        entries=(n-HEADER_BYTES)/10u;if(entries>MAX_ENTRIES)entries=MAX_ENTRIES;
        if(entries==0u)return 0;
        cap=(n-HEADER_BYTES-entries*sizeof(transition))/sizeof(int16_t);if(cap>MAX_SAMPLES)cap=MAX_SAMPLES;
    } else {cap=(n-HEADER_BYTES)/sizeof(int16_t);if(cap>MAX_SAMPLES)cap=MAX_SAMPLES;}
    if(cap<2u)return 0;
    memset(p,0,n);h=(tl_head*)p;h->magic=TL_MAGIC;h->kind=(uint8_t)k;h->entry_capacity=(uint8_t)entries;
    h->capacity=(uint16_t)cap;
    return 1;
}
void tl_reset(void*p,size_t n,tl_kind k){if(valid(p,n,k)){size_t bytes=n;memset(p,0,bytes);(void)tl_init(p,n,k);}}
static int16_t at(const int16_t *x,unsigned cap,unsigned pos,unsigned back){return x[(pos+cap-1u-(back%cap))%cap];}
static unsigned history_match(const int16_t*x,unsigned cap,unsigned pos,unsigned count,unsigned period,unsigned copies){
    if(period==0u||count<period*copies)return 0;
    for(unsigned j=0;j<period*(copies-1u);j++)if(at(x,cap,pos,j)!=at(x,cap,pos,j+period))return 0;
    return 1;
}
static tl_prediction unknown(void){tl_prediction p={0,0,0,0};return p;}
tl_prediction tl_predict(const void*p,size_t n,tl_kind k){
    tl_prediction out=unknown();const tl_head*h;const int16_t*x;unsigned cap,count,pos;
    if(!valid(p,n,k))return out;
    h=(const tl_head*)p;cap=h->capacity;count=h->count;pos=h->pos;
    if(k==TL_CONTEXT){
        unsigned entries=h->entry_capacity;const transition*t=(const transition*)((const unsigned char*)p+HEADER_BYTES);int16_t prev,prev2;int best=0;
        if(count<2u)return out;
        x=(const int16_t*)((const unsigned char*)p+HEADER_BYTES+entries*sizeof(transition));prev=at(x,cap,pos,0);prev2=at(x,cap,pos,1);
        for(unsigned i=0;i<entries;i++)if(t[i].count&&t[i].a==prev2&&t[i].b==prev){if(t[i].conflict||t[i].count<2u)return out;out.value=t[i].next;out.valid=1;out.evidence=t[i].count;best=1;break;}
        if(best)out.confidence=out.evidence>=4u?255u:(uint8_t)(out.evidence*64u);
        return out;
    }
    x=(const int16_t*)((const unsigned char*)p+HEADER_BYTES);
    if(k==TL_PHASE){
        unsigned max=cap/3u;if(max>32u)max=32u;
        for(unsigned period=1;period<=max;period++)if(history_match(x,cap,pos,count,period,3u)){
            out.value=at(x,cap,pos,period-1u);out.valid=1;out.evidence=(uint16_t)(count/period);out.confidence=out.evidence>=6u?255u:180u;return out;
        }
    }else{
        unsigned max=cap/3u;if(max>32u)max=32u;
        /* Repeating first differences predict ramps, sawtooth and alternating traces. */
        for(unsigned period=1;period<=max;period++){
            if(count<3u*period+1u)continue;
            int match=1;
            for(unsigned j=0;j<period;j++){
                int32_t d1=(int32_t)at(x,cap,pos,j)-(int32_t)at(x,cap,pos,j+1u);
                int32_t d2=(int32_t)at(x,cap,pos,j+period)-(int32_t)at(x,cap,pos,j+period+1u);
                int32_t d3=(int32_t)at(x,cap,pos,j+2u*period)-(int32_t)at(x,cap,pos,j+2u*period+1u);
                if(d1!=d2||d1!=d3){match=0;break;}
            }
            if(match){int32_t d=(int32_t)at(x,cap,pos,period-1u)-(int32_t)at(x,cap,pos,period);int32_t y=(int32_t)at(x,cap,pos,0)+d;
                if(y>INT16_MAX)y=INT16_MAX;
                if(y<INT16_MIN)y=INT16_MIN;
                out.value=(int16_t)y;out.valid=1;out.evidence=(uint16_t)(count/period);out.confidence=out.evidence>=6u?255u:180u;return out;}
        }
        /* If first differences evolve, learn a repeating second-difference motif. */
        for(unsigned period=1;period<=max;period++){
            if(count<3u*period+3u)continue;
            int match=1;
            for(unsigned j=0;j<period;j++){
                int32_t e1=(int32_t)at(x,cap,pos,j)-2*(int32_t)at(x,cap,pos,j+1u)+(int32_t)at(x,cap,pos,j+2u);
                int32_t e2=(int32_t)at(x,cap,pos,j+period)-2*(int32_t)at(x,cap,pos,j+period+1u)+(int32_t)at(x,cap,pos,j+period+2u);
                int32_t e3=(int32_t)at(x,cap,pos,j+2u*period)-2*(int32_t)at(x,cap,pos,j+2u*period+1u)+(int32_t)at(x,cap,pos,j+2u*period+2u);
                if(e1!=e2||e1!=e3){match=0;break;}
            }
            if(match){int32_t d=(int32_t)at(x,cap,pos,0)-(int32_t)at(x,cap,pos,1);int32_t e=(int32_t)at(x,cap,pos,period-1u)-2*(int32_t)at(x,cap,pos,period)+(int32_t)at(x,cap,pos,period+1u);int32_t y=(int32_t)at(x,cap,pos,0)+d+e;
                if(y>INT16_MAX)y=INT16_MAX;
                if(y<INT16_MIN)y=INT16_MIN;
                out.value=(int16_t)y;out.valid=1;out.evidence=(uint16_t)(count/period);out.confidence=out.evidence>=6u?255u:160u;return out;}
        }
    }
    return out;
}
int tl_observe(void*p,size_t n,tl_kind k,int16_t sample){
    tl_head*h;int16_t*x;unsigned cap,pos,count;
    if(!valid(p,n,k))return 0;
    h=(tl_head*)p;cap=h->capacity;pos=h->pos;count=h->count;
    if(k==TL_CONTEXT&&count>=2u){unsigned entries=h->entry_capacity;transition*t=(transition*)((unsigned char*)p+HEADER_BYTES);int16_t prev,prev2;unsigned slot=entries;
        x=(int16_t*)((unsigned char*)p+HEADER_BYTES+entries*sizeof(transition));prev=at(x,cap,pos,0);prev2=at(x,cap,pos,1);
        for(unsigned i=0;i<entries;i++)if(t[i].count&&t[i].a==prev2&&t[i].b==prev){slot=i;break;}
        if(slot==entries)for(unsigned i=0;i<entries;i++)if(!t[i].count){slot=i;break;}
        if(slot<entries){if(!t[slot].count){t[slot].a=prev2;t[slot].b=prev;t[slot].next=sample;t[slot].count=1;}else if(t[slot].next!=sample){if(!t[slot].conflict)t[slot].conflict=1;else{t[slot].next=sample;t[slot].count=1;t[slot].conflict=0;}}else if(t[slot].count<255u)t[slot].count++;}
    }
    if(k!=TL_CONTEXT)x=(int16_t*)((unsigned char*)p+HEADER_BYTES);else x=(int16_t*)((unsigned char*)p+HEADER_BYTES+(size_t)h->entry_capacity*sizeof(transition));
    x[pos%cap]=sample;h->pos=(uint8_t)((pos+1u)%cap);if(h->count<255u)h->count++;return 1;
}
