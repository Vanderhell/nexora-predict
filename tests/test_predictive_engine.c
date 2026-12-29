/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t crc32_test(const unsigned char*p,size_t n){uint32_t c=~0u;for(size_t i=0;i<n;i++){c^=p[i];for(unsigned k=0;k<8;k++)c=(c>>1)^((0u-(c&1u))&0xedb88320u);}return ~c;}
static void put32_test(unsigned char*p,uint32_t x){p[0]=(unsigned char)x;p[1]=(unsigned char)(x>>8);p[2]=(unsigned char)(x>>16);p[3]=(unsigned char)(x>>24);}

int main(void){
 pe_config c={2,128,32,64,1,3,100}; pe_context a,b; size_t n,al,w; pe_result r; pe_stats_result st;
 assert(pe_memory_requirements(&c,&n,&al)==PE_OK); void *m=malloc(n+al),*m2=malloc(n+al);assert(m&&m2);
 assert(pe_init(&a,m,n,&c)==PE_OK); assert(pe_predict(&a,0,&r)==PE_NOT_READY);assert(pe_observe(&a,0,INT16_MIN,&r)==PE_OK&&r.sample_count==1);assert(r.prediction==INT16_MIN);
 assert(pe_observe(&a,0,INT16_MAX,&r)==PE_OK); assert(r.residual_q16==4294901760LL);assert(r.anomaly);
 assert(pe_predict(&a,0,&r)==PE_OK);assert(pe_observe(&a,1,42,&r)==PE_OK);assert(pe_stats(&a,0,&st)==PE_OK&&st.samples==2);assert(pe_stats_global(&a,&st)==PE_OK&&st.samples==3);
 n=pe_export_size(&a);unsigned char *buf=malloc(n);assert(buf);assert(pe_export(&a,buf,n,&w)==PE_OK&&w==n);
 size_t need;assert(pe_memory_requirements(&c,&need,&al)==PE_OK);pe_status imp=pe_import(&b,m2,need,buf,n);if(imp!=PE_OK){fprintf(stderr,"import=%d n=%zu need=%zu\n",(int)imp,n,need);return 2;}unsigned char *b2=malloc(n);assert(pe_export(&b,b2,n,&w)==PE_OK&&memcmp(buf,b2,n)==0);
 assert(pe_export(&b,&b,n,&w)==PE_INVALID_ARGUMENT);assert(pe_export(&b,b2,n,(size_t*)b2)==PE_INVALID_ARGUMENT);assert(pe_import(&b,buf,need,buf,n)==PE_INVALID_ARGUMENT);
 for(size_t i=0;i<n;i++){assert(pe_import(&b,m2,need,buf,i)!=PE_OK);}
 buf[n-1]^=1;assert(pe_import(&b,m2,need,buf,n)==PE_CORRUPT_SNAPSHOT);buf[n-1]^=1;
 assert(pe_export(&b,b2,n,&w)==PE_OK&&memcmp(buf,b2,n)==0);
 {unsigned char*bad=malloc(n);assert(bad);memcpy(bad,buf,n);put32_test(bad+4,2);put32_test(bad+n-4,crc32_test(bad,n-4));assert(pe_import(&b,m2,need,bad,n)==PE_INCOMPATIBLE_SNAPSHOT);memcpy(bad,buf,n);put32_test(bad+12,257u);put32_test(bad+n-4,crc32_test(bad,n-4));assert(pe_import(&b,m2,need,bad,n)==PE_INCOMPATIBLE_SNAPSHOT);memcpy(bad,buf,n);for(unsigned j=0;j<8;j++)bad[33+j]=0x7f;put32_test(bad+n-4,crc32_test(bad,n-4));assert(pe_import(&b,m2,need,bad,n)==PE_CORRUPT_SNAPSHOT);assert(pe_export(&b,b2,n,&w)==PE_OK&&memcmp(buf,b2,n)==0);free(bad);}
 assert(pe_reset_channel(&a,0)==PE_OK);assert(pe_predict(&a,0,&r)==PE_NOT_READY);assert(pe_reset_all(&a)==PE_OK);
 { pe_config edge={1,0,0,0,1,1,1};pe_context e;size_t en,ea;assert(pe_memory_requirements(&edge,&en,&ea)==PE_OK);void*em=malloc(en+ea);assert(em&&pe_init(&e,em,en,&edge)==PE_OK);assert(pe_observe(&e,0,0,&r)==PE_OK);assert(pe_observe(&e,0,1,&r)==PE_OK);assert(r.abs_residual_q16==r.threshold_q16&&!r.anomaly);assert(pe_observe(&e,0,2,&r)==PE_OK&&r.anomaly);free(em); }
 { pe_config many={32,256,256,256,32767,32,65535};pe_context e;size_t en,ea;assert(pe_memory_requirements(&many,&en,&ea)==PE_OK);void*em=malloc(en+ea);assert(em&&pe_init(&e,em,en,&many)==PE_OK);for(uint32_t i=0;i<32;i++){assert(pe_observe(&e,i,INT16_MIN,&r)==PE_OK);assert(pe_observe(&e,i,INT16_MAX,&r)==PE_OK);}assert(pe_observe(&e,32,0,&r)==PE_CHANNEL_RANGE);assert(pe_reset_all(&e)==PE_OK);free(em); }
 { unsigned coeff[]={0,1,128,255,256};for(size_t j=0;j<5;j++){pe_config mcfg={1,(uint16_t)coeff[j],(uint16_t)coeff[4-j],(uint16_t)coeff[j],0,32,65535};pe_context e;size_t en,ea;assert(pe_memory_requirements(&mcfg,&en,&ea)==PE_OK);void*em=malloc(en+ea);assert(em&&pe_init(&e,em,en,&mcfg)==PE_OK);assert(pe_observe(&e,0,INT16_MAX,&r)==PE_OK);assert(pe_observe(&e,0,INT16_MIN,&r)==PE_OK);assert(pe_predict(&e,0,&r)==PE_OK);free(em);} }
 { pe_config bad=c;bad.alpha=257;size_t q,z;assert(pe_memory_requirements(&bad,&q,&z)==PE_INVALID_CONFIG);assert(pe_init(&a,m,n,&bad)==PE_INVALID_CONFIG);assert(pe_predict(&a,0,&r)==PE_INVALID_ARGUMENT); }
 { pe_context e;size_t required,alignment;assert(pe_memory_requirements(&c,&required,&alignment)==PE_OK);void*mis=malloc(required+alignment+1);assert(mis);assert(pe_init(&e,(unsigned char*)mis+1,required,&c)==PE_BAD_ALIGNMENT);assert(pe_predict(&e,0,&r)==PE_INVALID_ARGUMENT);assert(pe_init(&e,m,required-1,&c)==PE_BAD_SIZE);assert(pe_observe(&e,0,0,&r)==PE_INVALID_ARGUMENT);free(mis); }
 assert(pe_memory_requirements(NULL,&n,&al)==PE_INVALID_CONFIG);assert(pe_reset_channel(&a,0)==PE_INVALID_ARGUMENT);assert(pe_export(NULL,m,n,&w)==PE_INVALID_ARGUMENT);
 free(buf);free(b2);free(m);free(m2);return 0;
}
