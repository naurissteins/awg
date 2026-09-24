// NOLINTNEXTLINE(bugprone-reserved-identifier): POSIX feature-test macro.
#define _POSIX_C_SOURCE 200809L

#include "output/json.h"

#include "waveform/reducer.h"

#include <inttypes.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define AWG_MAX_SAFE_FRAMES UINT64_C(9007199254740991)
#ifndef AWG_JSON_MAX_BYTES
#define AWG_JSON_MAX_BYTES (UINT64_C(64) * 1024 * 1024)
#endif

struct awg_json_writer {
	FILE *stream;
	char *destination;
	char *temporary;
	bool temporary_created;
	uint64_t expected_points;
	uint64_t written_points;
	uint64_t written_bytes;
	bool failed;
};

static void set_error(char *error, size_t capacity, const char *message) {
	if (error != NULL && capacity > 0) {
		(void)snprintf(error, capacity, "%s", message);
	}
}

static bool record_write(awg_json_writer *writer, int count) {
	if (count < 0 ||
		(uint64_t)count > AWG_JSON_MAX_BYTES - writer->written_bytes) {
		writer->failed = true;
		return false;
	}
	writer->written_bytes += (uint64_t)count;
	return true;
}

void awg_json_abort(awg_json_writer **writer) {
	awg_json_writer *owned;

	if (writer == NULL || *writer == NULL) {
		return;
	}
	owned = *writer;
	*writer = NULL;
	if (owned->stream != NULL) {
		(void)fclose(owned->stream);
	}
	if (owned->temporary_created) {
		(void)unlink(owned->temporary);
	}
	free(owned->temporary);
	free(owned->destination);
	free(owned);
}

bool awg_json_begin(const char *destination, const awg_json_metadata *metadata,
	awg_json_writer **out, char *error, size_t error_capacity) {
	static const char suffix[] = ".tmp.XXXXXX";
	awg_json_writer *writer;
	size_t length;
	int descriptor;
	int count;
	double duration;
	uint64_t expected_points;

	if (out == NULL || destination == NULL || destination[0] == '\0' ||
		metadata == NULL || metadata->sample_rate == 0 ||
		metadata->source_channels == 0 ||
		metadata->frames_per_point == 0 ||
		metadata->source_frames == 0 ||
		metadata->source_frames > AWG_MAX_SAFE_FRAMES) {
		set_error(
			error, error_capacity, "invalid JSON output arguments");
		return false;
	}
	*out = NULL;
	expected_points =
		metadata->source_frames / metadata->frames_per_point +
		(metadata->source_frames % metadata->frames_per_point != 0);
	if (expected_points > AWG_WAVEFORM_MAX_POINTS) {
		set_error(error, error_capacity, "too many waveform points");
		return false;
	}
	length = strlen(destination);
	if (length > SIZE_MAX - sizeof(suffix)) {
		set_error(error, error_capacity, "output path is too long");
		return false;
	}
	writer = calloc(1, sizeof(*writer));
	if (writer == NULL) {
		set_error(error, error_capacity, "out of memory");
		return false;
	}
	writer->destination = strdup(destination);
	writer->temporary = malloc(length + sizeof(suffix));
	if (writer->destination == NULL || writer->temporary == NULL) {
		set_error(error, error_capacity, "out of memory");
		awg_json_abort(&writer);
		return false;
	}
	memcpy(writer->temporary, destination, length);
	memcpy(writer->temporary + length, suffix, sizeof(suffix));
	descriptor = mkstemp(writer->temporary);
	if (descriptor < 0) {
		set_error(error, error_capacity, "cannot create output file");
		awg_json_abort(&writer);
		return false;
	}
	writer->temporary_created = true;
	writer->stream = fdopen(descriptor, "w");
	if (writer->stream == NULL) {
		(void)close(descriptor);
		set_error(error, error_capacity, "cannot open output stream");
		awg_json_abort(&writer);
		return false;
	}
	writer->expected_points = expected_points;
	duration = (double)metadata->source_frames / metadata->sample_rate;
	count = fprintf(writer->stream,
		"{\"version\":1,\"sample_rate\":%" PRIu32
		",\"source_channels\":%" PRIu32
		",\"channels\":1,\"source_frames\":%" PRIu64
		",\"frames_per_point\":%" PRIu32
		",\"duration\":%.17g,\"points\":[",
		metadata->sample_rate, metadata->source_channels,
		metadata->source_frames, metadata->frames_per_point, duration);
	if (!record_write(writer, count)) {
		set_error(error, error_capacity, "cannot write JSON header");
		awg_json_abort(&writer);
		return false;
	}
	*out = writer;
	return true;
}

bool awg_json_point(awg_json_writer *writer, float minimum, float maximum) {
	int count;

	if (writer == NULL || writer->stream == NULL || writer->failed) {
		return false;
	}
	if (writer->written_points >= writer->expected_points ||
		!isfinite(minimum) || !isfinite(maximum) || minimum < -1.0f ||
		maximum > 1.0f || minimum > maximum) {
		writer->failed = true;
		return false;
	}
	count = fprintf(writer->stream, "%s[%.9g,%.9g]",
		writer->written_points == 0 ? "" : ",", minimum, maximum);
	if (!record_write(writer, count)) {
		return false;
	}
	writer->written_points++;
	return true;
}

bool awg_json_commit(
	awg_json_writer **writer, char *error, size_t error_capacity) {
	awg_json_writer *owned;
	int close_status;
	int count;

	if (writer == NULL || *writer == NULL) {
		set_error(error, error_capacity, "invalid JSON writer");
		return false;
	}
	owned = *writer;
	if (owned->failed || owned->written_points != owned->expected_points) {
		set_error(error, error_capacity, "incomplete JSON output");
		awg_json_abort(writer);
		return false;
	}
	count = fprintf(owned->stream, "]}\n");
	if (!record_write(owned, count)) {
		set_error(error, error_capacity, "cannot finish JSON output");
		awg_json_abort(writer);
		return false;
	}
	close_status = fclose(owned->stream);
	owned->stream = NULL;
	if (close_status != 0) {
		set_error(error, error_capacity, "cannot finish output file");
		awg_json_abort(writer);
		return false;
	}
	if (rename(owned->temporary, owned->destination) != 0) {
		set_error(error, error_capacity, "cannot replace output file");
		awg_json_abort(writer);
		return false;
	}
	owned->temporary_created = false;
	free(owned->temporary);
	owned->temporary = NULL;
	awg_json_abort(writer);
	return true;
}
