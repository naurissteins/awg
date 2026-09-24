#ifndef AWG_OUTPUT_JSON_H
#define AWG_OUTPUT_JSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct awg_json_writer awg_json_writer;

typedef struct {
	uint32_t sample_rate;
	uint32_t source_channels;
	uint32_t frames_per_point;
	uint64_t source_frames;
} awg_json_metadata;

bool awg_json_begin(const char *destination, const awg_json_metadata *metadata,
	awg_json_writer **out, char *error, size_t error_capacity);

/* A rejected point makes the writer unusable; abort it. */
bool awg_json_point(awg_json_writer *writer, float minimum, float maximum);

/* Commits only a complete document and always releases the writer. */
bool awg_json_commit(
	awg_json_writer **writer, char *error, size_t error_capacity);

/* Removes the temporary output and releases the writer. */
void awg_json_abort(awg_json_writer **writer);

#endif
