#ifndef AWG_GENERATE_H
#define AWG_GENERATE_H

#include <stddef.h>
#include <stdint.h>

typedef enum {
	AWG_GENERATE_OK,
	AWG_GENERATE_USAGE_ERROR,
	AWG_GENERATE_INPUT_ERROR,
	AWG_GENERATE_OUTPUT_ERROR,
} awg_generate_result;

/* A zero span uses the sample-rate-based default. */
awg_generate_result awg_generate(const char *input, const char *output,
	uint32_t frames_per_point, char *error, size_t error_capacity);

#endif
