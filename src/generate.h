#ifndef AWG_GENERATE_H
#define AWG_GENERATE_H

#include <stddef.h>

typedef enum {
	AWG_GENERATE_OK,
	AWG_GENERATE_USAGE_ERROR,
	AWG_GENERATE_INPUT_ERROR,
	AWG_GENERATE_OUTPUT_ERROR,
} awg_generate_result;

awg_generate_result awg_generate(const char *input, const char *output,
	char *error, size_t error_capacity);

#endif
