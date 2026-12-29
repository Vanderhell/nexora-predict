/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "temporal_learners.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

enum { BATCHES=1000, BATCH_SIZE=100 };
static uint64_t samples[BATCHES];
static uint64_t now_ns(void){struct timespec t;if(timespec_get(&t,TIME_UTC)!=TIME_UTC)return 0;return (uint64_t)t.tv_sec*1000000000u+(uint64_t)t.tv_nsec;}
static int compare_u64(const void*a,const void*b){uint64_t x=*(const uint64_t*)a,y=*(const uint64_t*)b;return (x>y)-(x<y);}
static void summarize(const uint64_t*v,uint64_t*out){uint64_t copy[BATCHES];for(unsigned i=0;i<BATCHES;i++)copy[i]=v[i];qsort(copy,BATCHES,sizeof(copy[0]),compare_u64);out[0]=copy[BATCHES/2u];out[1]=copy[(BATCHES*95u+99u)/100u-1u];out[2]=copy[(BATCHES*99u+99u)/100u-1u];out[3]=copy[BATCHES-1u];}
int main(void){const unsigned budgets[]={64,128,200,512,1024};volatile uint64_t sink=0;puts("kind,budget,reserved_bytes,calls,predict_batch_mean_p50_ns,predict_batch_mean_p95_ns,predict_batch_mean_p99_ns,predict_batch_mean_max_ns,observe_batch_mean_p50_ns,observe_batch_mean_p95_ns,observe_batch_mean_p99_ns,observe_batch_mean_max_ns");for(unsigned k=0;k<3;k++)for(unsigned b=0;b<5;b++){
    _Alignas(8) unsigned char state[1024];size_t n=tl_state_bytes(budgets[b],(tl_kind)k);if(n==0u||!tl_init(state,n,(tl_kind)k))return 2;
    for(unsigned i=0;i<2048;i++){int16_t x;if(k==TL_PHASE)x=(int16_t)((int)(i%8u)*100-350);else if(k==TL_DIFFERENCE)x=(int16_t)((int)(i%17u)*80-640);else x=(int16_t)(i%2u?700:-700);if(!tl_observe(state,n,(tl_kind)k,x))return 3;}
    for(unsigned i=0;i<BATCHES;i++){uint64_t a=now_ns(),local=0;for(unsigned j=0;j<BATCH_SIZE;j++){tl_prediction p=tl_predict(state,n,(tl_kind)k);local+=(uint16_t)p.value+(uint64_t)p.valid;}uint64_t z=now_ns();samples[i]=z>=a?(z-a)/BATCH_SIZE:0;sink+=local;}uint64_t pstats[4];summarize(samples,pstats);
    for(unsigned i=0;i<BATCHES;i++){uint64_t a=now_ns(),local=0;for(unsigned j=0;j<BATCH_SIZE;j++){int16_t x=(int16_t)((int)((i*BATCH_SIZE+j)%201u)-100);if(!tl_observe(state,n,(tl_kind)k,x))return 4;local+=(uint16_t)x;}uint64_t z=now_ns();samples[i]=z>=a?(z-a)/BATCH_SIZE:0;sink+=local;}uint64_t ustats[4];summarize(samples,ustats);
    printf("%u,%u,%zu,%u,%llu,%llu,%llu,%llu,%llu,%llu,%llu,%llu\n",k,budgets[b],n,(unsigned)(BATCHES*BATCH_SIZE),(unsigned long long)pstats[0],(unsigned long long)pstats[1],(unsigned long long)pstats[2],(unsigned long long)pstats[3],(unsigned long long)ustats[0],(unsigned long long)ustats[1],(unsigned long long)ustats[2],(unsigned long long)ustats[3]);
}
return sink==UINT64_MAX?5:0;}
