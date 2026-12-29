/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

enum { SAMPLES=4096, TRAIN=512, EVAL=SAMPLES-TRAIN, MODELS=8, SEEDS=10 };
enum { PE=0, LAST, EWMA, ZERO_TREND_AB, ROLL4, ROLL16, ROLL64, ROLL96 };
enum { RAM_BUDGET=200 };
typedef struct { int16_t values[4]; uint8_t used,pos; } roll4_state;
typedef struct { int16_t values[16]; uint8_t used,pos; } roll16_state;
typedef struct { int16_t values[64]; uint8_t used,pos; } roll64_state;
typedef struct { int16_t values[96]; uint8_t used,pos; } roll96_state;
typedef struct {
    int16_t last;
    int64_t ewma_q16;
    int64_t alpha_beta_q16;
    roll4_state r4;
    roll16_state r16;
    roll64_state r64;
    roll96_state r96;
} baseline_states;
typedef struct {
    unsigned count,exact,tp,fp,fn,normal,first_truth,latency,recovery;
    int errors[EVAL];
    long double abs_sum,square_sum,cold_abs,warm_abs;
} metrics;

static const uint32_t seeds[SEEDS]={1,7,17,23,41,73,101,211,997,65537};
static const int16_t sine_like[8]={0,100,141,100,0,-100,-141,-100};
static const int16_t changed_a[8]={-300,-200,-100,0,100,200,300,0};
static const int16_t changed_b[8]={0,300,-300,0,-100,200,-200,100};

static uint32_t rng(uint32_t *s){*s^=*s<<13;*s^=*s>>17;*s^=*s<<5;return *s;}
static int64_t div256_away(int64_t z){uint64_t a=z<0?(uint64_t)(-(z+1))+1u:(uint64_t)z;int64_t q=(int64_t)(a/256u+(a%256u>=128u));return z<0?-q:q;}
static int16_t q16_to_raw(int64_t x){uint64_t a=x<0?(uint64_t)(-(x+1))+1u:(uint64_t)x;int64_t q=(int64_t)(a/65536u+(a%65536u>=32768u));if(x<0)q=-q;if(q>32767)q=32767;if(q< -32768)q=-32768;return (int16_t)q;}
static int16_t mean_window(const int16_t *v,unsigned width,unsigned used,unsigned pos){int64_t sum=0;unsigned n=used<width?used:width;if(!n)return 0;for(unsigned k=0;k<n;k++)sum+=v[(pos+width-1-k)%width];if(sum<0)return (int16_t)-(((-sum)+(int64_t)n/2)/(int64_t)n);return (int16_t)((sum+(int64_t)n/2)/(int64_t)n);}
static void update_roll(int16_t *v,unsigned width,uint8_t *used,uint8_t *pos,int16_t x){v[*pos]=x;*pos=(uint8_t)((*pos+1u)%width);if(*used<width)++*used;}
static int16_t predict_baseline(const baseline_states *b,unsigned model){switch(model){case LAST:return b->last;case EWMA:return q16_to_raw(b->ewma_q16);case ZERO_TREND_AB:return q16_to_raw(b->alpha_beta_q16);case ROLL4:return mean_window(b->r4.values,4,b->r4.used,b->r4.pos);case ROLL16:return mean_window(b->r16.values,16,b->r16.used,b->r16.pos);case ROLL64:return mean_window(b->r64.values,64,b->r64.used,b->r64.pos);default:return mean_window(b->r96.values,96,b->r96.used,b->r96.pos);}}
static void update_baseline(baseline_states *b,unsigned model,int16_t x){int64_t X=(int64_t)x*65536;switch(model){case LAST:b->last=x;break;case EWMA:b->ewma_q16+=div256_away(64*(X-b->ewma_q16));break;case ZERO_TREND_AB:b->alpha_beta_q16+=div256_away(128*(X-b->alpha_beta_q16));break;case ROLL4:update_roll(b->r4.values,4,&b->r4.used,&b->r4.pos,x);break;case ROLL16:update_roll(b->r16.values,16,&b->r16.used,&b->r16.pos,x);break;case ROLL64:update_roll(b->r64.values,64,&b->r64.used,&b->r64.pos,x);break;default:update_roll(b->r96.values,96,&b->r96.used,&b->r96.pos,x);break;}}
static int cmp_int(const void *a,const void *b){int x=*(const int*)a,y=*(const int*)b;return (x>y)-(x<y);}
static long double sqrt_ld(long double x){if(x<=0)return 0;long double r=x>1?x:1;for(unsigned i=0;i<40;i++)r=(r+x/r)/2;return r;}
static unsigned model_ram(unsigned m,size_t pe_bytes){switch(m){case PE:return (unsigned)(sizeof(pe_context)+pe_bytes);case LAST:return sizeof(int16_t);case EWMA:return sizeof(int64_t);case ZERO_TREND_AB:return sizeof(int64_t);case ROLL4:return sizeof(roll4_state);case ROLL16:return sizeof(roll16_state);case ROLL64:return sizeof(roll64_state);default:return sizeof(roll96_state);}}
static const char *model_name(unsigned m){static const char *names[MODELS]={"pe005","last","ewma_a64","zero_trend_ab_a128","mean4","mean16","mean64","mean96"};return names[m];}
static unsigned seed_count(unsigned scenario){return scenario==6||scenario==11||scenario==12?SEEDS:1;}

static int16_t sample_for(unsigned scenario,unsigned i,uint32_t *seed,int *truth){int32_t v=0;*truth=0;switch(scenario){
case 0:v=10;break;
case 1:v=i<2048?0:500;break;
case 2:v=(int32_t)i/8-256;break;
case 3:v=(i&1u)?500:-500;break;
case 4:v=((i%100u)<50u?1:-1)*(int)(i%50u);break;
case 5:v=sine_like[i%8u];break;
case 6:{int z=0;for(unsigned k=0;k<6;k++)z+=(int)(rng(seed)%401u)-200;v=z/3;break;}
case 7:v=0;if(i>=2048&&i%333u==0){v=1200;*truth=1;}break;
case 8:v=(int32_t)i/20-100;if(i>=2048){v+=(int32_t)(i-2048)/4;*truth=1;}break;
case 9:v=i<2048?0:(int)(i%100u)-50;break;
case 10:v=(i&1u)?32767:-32768;break;
case 11:v=(int32_t)(rng(seed)>>16)-32768;break;
case 12:if(i<512)v=(int32_t)((i*73u+19u)%997u)-498;else v=(int32_t)(rng(seed)>>16)-32768;break;
default:v=(int32_t)((i<2048?changed_a[i%8u]:changed_b[i%8u])*2);break;
}if(v>32767)v=32767;if(v< -32768)v=-32768;return (int16_t)v;}

static void add_error(metrics *m,unsigned eval_index,int actual,int16_t predicted){int e=actual-(int)predicted;if(e<0)e=-e;m->errors[eval_index]=e;m->abs_sum+=e;m->square_sum+=(long double)e*e;if(e==0)++m->exact;if(eval_index<64)m->cold_abs+=e;else m->warm_abs+=e;++m->count;}

int main(void){
    puts("scenario,seed,model,ram_budget,model_ram,eval,exact,exact_pct,mae,rmse,cold_mae,warm_mae,median,p95,worst,detector_valid,tp,fp,fn,fp_per_10000,first_detection_latency,recovery_samples");
    for(unsigned scenario=0;scenario<14;scenario++)for(unsigned si=0;si<seed_count(scenario);si++){
        uint32_t seed=seeds[si];pe_config cfg={1,64,8,32,2,4,100};pe_context ctx;size_t arena,alignment;
        if(pe_memory_requirements(&cfg,&arena,&alignment)!=PE_OK||sizeof(pe_context)+arena>RAM_BUDGET)return 2;
        void *memory=malloc(arena+alignment);if(!memory||pe_init(&ctx,memory,arena,&cfg)!=PE_OK)return 3;
        baseline_states baselines={0};metrics m[MODELS]={0};
        for(unsigned i=0;i<SAMPLES;i++){
            int truth;int16_t x=sample_for(scenario,i,&seed,&truth);pe_result r;if(pe_observe(&ctx,0,x,&r)!=PE_OK)return 4;
            unsigned eval_index=i-TRAIN;
            if(i>=TRAIN){
                int16_t predictions[MODELS];predictions[PE]=r.prediction;
                for(unsigned model=LAST;model<MODELS;model++)predictions[model]=predict_baseline(&baselines,model);
                for(unsigned model=0;model<MODELS;model++)add_error(&m[model],eval_index,x,predictions[model]);
                if(!truth)++m[PE].normal;
                else if(!m[PE].first_truth)m[PE].first_truth=i;
                if(r.anomaly&&truth)++m[PE].tp;else if(r.anomaly)++m[PE].fp;else if(truth)++m[PE].fn;
                if(truth&&r.anomaly&&!m[PE].latency)m[PE].latency=i-m[PE].first_truth+1;
                if((scenario==1||scenario==13)&&i>=2048&&!m[PE].recovery&&abs((int)x-(int)predictions[PE])<=25)m[PE].recovery=i-2047;
                for(unsigned model=LAST;model<MODELS;model++)if((scenario==1||scenario==13)&&i>=2048&&!m[model].recovery&&abs((int)x-(int)predictions[model])<=25)m[model].recovery=i-2047;
            }
            for(unsigned model=LAST;model<MODELS;model++)update_baseline(&baselines,model,x);
        }
        for(unsigned model=0;model<MODELS;model++){
            metrics *q=&m[model];qsort(q->errors,q->count,sizeof(int),cmp_int);unsigned median=q->count/2,p95=(q->count*95u+99u)/100u-1u;
            unsigned ram=model_ram(model,arena);if(ram>RAM_BUDGET)return 5;
            long double fpr=model==PE&&q->normal?(long double)q->fp*10000/q->normal:0;
            printf("%u,%u,%s,%u,%u,%u,%u,%.5Lf,%.5Lf,%.5Lf,%.5Lf,%.5Lf,%d,%d,%d,%u,%u,%u,%u,%.5Lf,%u,%u\n",scenario,seeds[si],model_name(model),RAM_BUDGET,ram,q->count,q->exact,(long double)q->exact*100/q->count,q->abs_sum/q->count,sqrt_ld(q->square_sum/q->count),q->cold_abs/64,q->warm_abs/(q->count-64),q->errors[median],q->errors[p95],q->errors[q->count-1],model==PE,q->tp,q->fp,q->fn,fpr,q->latency,q->recovery);
        }
        free(memory);
    }
    return 0;
}
