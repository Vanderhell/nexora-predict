/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#ifndef PE_TEMPORAL_LEARNERS_H
#define PE_TEMPORAL_LEARNERS_H
#include <stddef.h>
#include <stdint.h>

typedef enum { TL_PHASE=0, TL_DIFFERENCE=1, TL_CONTEXT=2 } tl_kind;
typedef struct { int16_t value; uint8_t valid; uint8_t confidence; uint16_t evidence; } tl_prediction;

/* Complete model (metadata and history included) lives in this caller memory. */
size_t tl_state_bytes(size_t budget, tl_kind kind);
size_t tl_alignment(void);
int tl_init(void *state, size_t state_bytes, tl_kind kind);
void tl_reset(void *state, size_t state_bytes, tl_kind kind);
tl_prediction tl_predict(const void *state, size_t state_bytes, tl_kind kind);
int tl_observe(void *state, size_t state_bytes, tl_kind kind, int16_t sample);

#endif
