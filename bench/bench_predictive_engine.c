/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
enum { BATCHES=200, BATCH=5000 };
static double now_seconds(void){struct timespec t;if(timespec_get(&t,TIME_UTC)!=TIME_UTC)return 0.0;return (double)t.tv_sec+(double)t.tv_nsec/1000000000.0;}
static int cmp(const void*a,const void*b){double x=*(const double*)a,y=*(const double*)b;return (x>y)-(x<y);}
static void summarize(const char*name,double*x){qsort(x,BATCHES,sizeof(double),cmp);printf("%s_seconds median=%.9g p95=%.9g p99=%.9g max=%.9g\n",name,x[BATCHES/2],x[(BATCHES*95)/100],x[(BATCHES*99)/100],x[BATCHES-1]);}
int main(void){pe_config c={1,64,8,32,2,4,100};pe_context ctx,restored;size_t n,a,snapshot_n,written;pe_result r;double obs[BATCHES],pred[BATCHES],exp[BATCHES],imp[BATCHES];volatile int sink=0;if(pe_memory_requirements(&c,&n,&a)!=PE_OK)return 2;void*m=malloc(n+a),*m2=malloc(n+a);if(!m||!m2||pe_init(&ctx,m,n,&c)!=PE_OK||pe_init(&restored,m2,n,&c)!=PE_OK)return 3;snapshot_n=pe_export_size(&ctx);unsigned char*buf=(unsigned char*)malloc(snapshot_n);if(!buf)return 4;for(unsigned b=0;b<BATCHES;b++){double t=now_seconds();for(unsigned i=0;i<BATCH;i++){if(pe_observe(&ctx,0,(int16_t)(i+b),&r)!=PE_OK)return 5;sink+=r.prediction;}obs[b]=(now_seconds()-t)/BATCH;t=now_seconds();for(unsigned i=0;i<BATCH;i++){if(pe_predict(&ctx,0,&r)!=PE_OK)return 6;sink+=r.prediction;}pred[b]=(now_seconds()-t)/BATCH;t=now_seconds();if(pe_export(&ctx,buf,snapshot_n,&written)!=PE_OK)return 7;exp[b]=now_seconds()-t;t=now_seconds();if(pe_import(&restored,m2,n,buf,snapshot_n)!=PE_OK)return 8;imp[b]=now_seconds()-t;}printf("arena_bytes=%zu snapshot_bytes=%zu samples_per_operation_batch=%d sink=%d\n",n,snapshot_n,BATCH,sink);summarize("observe",obs);summarize("predict",pred);summarize("export",exp);summarize("import",imp);free(buf);free(m);free(m2);return 0;}
