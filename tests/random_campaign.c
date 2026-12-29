/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
extern void ref_step(void*,int16_t,unsigned,unsigned,unsigned,unsigned,unsigned,unsigned,int64_t*);
typedef struct{int ready;int64_t l,t,s,p;uint64_t n,a;} ref_state;
static uint32_t rng(uint32_t*x){*x^=*x<<13;*x^=*x>>17;*x^=*x<<5;return *x;}
static int16_t raw_prediction(int64_t x){int64_t a=x<0?-x:x;int64_t q=a/65536+(a%65536>=32768);if(x<0)q=-q;if(q>32767)q=32767;if(q< -32768)q=-32768;return (int16_t)q;}
int main(void){unsigned seeds[]={1,7,17,23,41,73,101,211,997,65537};for(unsigned si=0;si<10;si++){pe_config c={4,191,77,33,2,4,257};pe_context ctx;size_t n,al;assert(pe_memory_requirements(&c,&n,&al)==PE_OK);void*m=malloc(n+al);assert(m&&pe_init(&ctx,m,n,&c)==PE_OK);ref_state refs[4]={{0}};uint32_t seed=seeds[si];for(unsigned k=0;k<100000;k++){unsigned ch=rng(&seed)%4;int16_t x=(int16_t)rng(&seed);pe_result r;int64_t o[10];assert(pe_observe(&ctx,ch,x,&r)==PE_OK);ref_step(&refs[ch],x,c.alpha,c.beta,c.gamma,c.min_scale,c.threshold_multiplier,c.max_trend,o);assert(r.prediction_q16==o[0]&&r.prediction==raw_prediction(o[0])&&r.residual_q16==o[1]&&r.abs_residual_q16==o[2]&&r.threshold_q16==o[3]&&r.level_q16==o[4]&&r.trend_q16==o[5]&&r.scale_q16==o[6]&&r.anomaly==(uint8_t)o[7]&&r.sample_count==(uint64_t)o[8]&&r.anomaly_count==(uint64_t)o[9]);if((k%13)==0){pe_result p;assert(pe_predict(&ctx,ch,&p)==PE_OK);assert(p.level_q16==refs[ch].l&&p.trend_q16==refs[ch].t&&p.scale_q16==refs[ch].s);assert(p.prediction==raw_prediction(refs[ch].l+refs[ch].t));}if(k&&k%997==0){assert(pe_reset_channel(&ctx,ch)==PE_OK);refs[ch]=(ref_state){0};}if(k&&k%10007==0){assert(pe_reset_all(&ctx)==PE_OK);for(unsigned j=0;j<4;j++)refs[j]=(ref_state){0};}}free(m);}return 0;}
