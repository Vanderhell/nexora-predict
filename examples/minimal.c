/* SPDX-License-Identifier: LicenseRef-NEXORA-Evaluation-1.0 */
#include "predictive_engine.h"
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>

int main(void) {
    pe_context context;
    union { uint64_t align; unsigned char bytes[4096]; } arena;
    const pe_config config = {1u, 64u, 8u, 32u, 2u, 4u, 100u};
    pe_result result;
    size_t need, alignment;
    if (pe_memory_requirements(&config, &need, &alignment) != PE_OK ||
        need > sizeof arena.bytes || (uintptr_t)arena.bytes % alignment != 0u) return 1;
    if (pe_init(&context, arena.bytes, sizeof arena.bytes, &config) != PE_OK) return 2;
    if (pe_observe(&context, 0u, 20, &result) != PE_OK ||
        pe_observe(&context, 0u, 22, &result) != PE_OK) return 3;
    printf("prediction_q16=%lld anomaly=%u\n",
           (long long)result.prediction_q16, (unsigned)result.anomaly);
    return 0;
}
