<!-- SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 -->

# API reference — nexora-predict

Exact declarations below are reproduced from public headers; headers are canonical. Existing C symbols are retained.

## predictive_engine.h

`include/predictive_engine.h` is canonical.

```c
#ifndef PREDICTIVE_ENGINE_H
#define PREDICTIVE_ENGINE_H
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { uint32_t channel_count; uint16_t alpha,beta,gamma; uint16_t min_scale,threshold_multiplier; uint32_t max_trend; } pe_config;
/* Storage for the opaque handle; callers must not inspect or modify it. */
typedef union { void *_align; uint64_t _align64; unsigned char _opaque[128]; } pe_context;
typedef enum { PE_OK=0, PE_INVALID_ARGUMENT, PE_INVALID_CONFIG, PE_BAD_SIZE, PE_BAD_ALIGNMENT, PE_CHANNEL_RANGE, PE_NOT_READY, PE_CORRUPT_SNAPSHOT, PE_INCOMPATIBLE_SNAPSHOT, PE_OVERFLOW } pe_status;
typedef struct { int16_t prediction; int64_t prediction_q16,residual_q16,abs_residual_q16,threshold_q16,level_q16,trend_q16,scale_q16; uint64_t sample_count,anomaly_count; uint8_t anomaly; } pe_result;
typedef struct { uint64_t samples,anomalies,clamps; size_t configuration_bytes,arena_bytes; } pe_stats_result;
pe_status pe_memory_requirements(const pe_config*,size_t*,size_t*);
pe_status pe_init(pe_context*,void*,size_t,const pe_config*);
pe_status pe_observe(pe_context*,uint32_t,int16_t,pe_result*);
pe_status pe_predict(const pe_context*,uint32_t,pe_result*);
pe_status pe_reset_channel(pe_context*,uint32_t);
pe_status pe_reset_all(pe_context*);
pe_status pe_stats(const pe_context*,uint32_t,pe_stats_result*);
pe_status pe_stats_global(const pe_context*,pe_stats_result*);
size_t pe_export_size(const pe_context*);
pe_status pe_export(const pe_context*,void*,size_t,size_t*);
pe_status pe_import(pe_context*,void*,size_t,const void*,size_t);
const char *pe_status_string(pe_status);
#ifdef __cplusplus
}
#endif
#endif

```
