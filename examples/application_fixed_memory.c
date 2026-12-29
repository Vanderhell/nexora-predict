/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
/* Synthetic sensor ramp; filter output is a signal, not a failure diagnosis. */
#include "predictive_engine.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

int main(void) {
    pe_context context;
    union { uint64_t align; unsigned char bytes[8192]; } arena;
    const pe_config config = {2u, 64u, 8u, 32u, 2u, 4u, 100u};
    pe_result result;
    size_t need, alignment;
    if (pe_memory_requirements(&config, &need, &alignment) != PE_OK ||
        need > sizeof arena.bytes || (uintptr_t)arena.bytes % alignment != 0u) return 1;
    if (pe_init(&context, arena.bytes, sizeof arena.bytes, &config) != PE_OK) return 2;
    for (uint32_t i = 0; i < 40u; ++i) {
        int16_t sample = (int16_t)(100 + (int)i);
        if (pe_observe(&context, i % 2u, sample, &result) != PE_OK) return 3;
    }
    if (pe_predict(&context, 0u, &result) != PE_OK) return 4;
    printf("synthetic channel 0 prediction=%d anomaly=%u\n",
           (int)result.prediction, (unsigned)result.anomaly);
    return 0;
}
