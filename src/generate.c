#include "generate.h"

#include "audio/decoder.h"
#include "output/json.h"
#include "waveform/reducer.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <sys/stat.h>

static void set_error(char *error, size_t capacity, const char *message) {
	if (error != NULL && capacity > 0) {
		(void)snprintf(error, capacity, "%s", message);
	}
}

static bool output_point(void *context, const awg_waveform_point *point) {
	return awg_json_point(context, point->minimum, point->maximum);
}

static bool same_existing_file(const char *input, const char *output) {
	struct stat input_stat;
	struct stat output_stat;

	return stat(input, &input_stat) == 0 &&
	       stat(output, &output_stat) == 0 &&
	       input_stat.st_dev == output_stat.st_dev &&
	       input_stat.st_ino == output_stat.st_ino;
}

awg_generate_result awg_generate(const char *input, const char *output,
	uint32_t frames_per_point, char *error, size_t error_capacity) {
	awg_decoder *decoder = NULL;
	awg_reducer *reducer = NULL;
	awg_json_writer *writer = NULL;
	awg_audio_info audio_info;
	awg_json_metadata metadata;
	awg_generate_result status = AWG_GENERATE_OK;
	uint64_t point_count;
	char close_error[256] = {0};

	if (input == NULL || output == NULL || input[0] == '\0' ||
		output[0] == '\0' || same_existing_file(input, output)) {
		set_error(error, error_capacity,
			"input and output must be different nonempty paths");
		return AWG_GENERATE_USAGE_ERROR;
	}
	if (!awg_decoder_open(
		    input, &decoder, &audio_info, error, error_capacity)) {
		return AWG_GENERATE_INPUT_ERROR;
	}

	if (frames_per_point == 0) {
		frames_per_point = (audio_info.sample_rate + 49u) / 50u;
	}
	point_count = audio_info.reported_frames / frames_per_point +
		      (audio_info.reported_frames % frames_per_point != 0);
	if (point_count > AWG_WAVEFORM_MAX_POINTS) {
		set_error(error, error_capacity,
			"audio exceeds maximum waveform point count");
		status = AWG_GENERATE_INPUT_ERROR;
		goto cleanup;
	}
	metadata = (awg_json_metadata){
		.sample_rate = audio_info.sample_rate,
		.source_channels = audio_info.channels,
		.frames_per_point = frames_per_point,
		.source_frames = audio_info.reported_frames,
	};
	if (!awg_json_begin(
		    output, &metadata, &writer, error, error_capacity)) {
		status = AWG_GENERATE_OUTPUT_ERROR;
		goto cleanup;
	}
	if (awg_reducer_create(audio_info.channels, frames_per_point,
		    output_point, writer, &reducer) != AWG_REDUCE_OK) {
		set_error(error, error_capacity,
			"cannot create waveform reducer");
		status = AWG_GENERATE_INPUT_ERROR;
		goto cleanup;
	}
	for (;;) {
		const float *samples;
		size_t frames;
		awg_decode_result read_result = awg_decoder_next(
			decoder, &samples, &frames, error, error_capacity);
		if (read_result == AWG_DECODE_EOF) {
			break;
		}
		if (read_result == AWG_DECODE_ERROR) {
			status = AWG_GENERATE_INPUT_ERROR;
			goto cleanup;
		}
		awg_reduce_result reduce_result =
			awg_reducer_feed(reducer, samples, frames);
		if (reduce_result != AWG_REDUCE_OK) {
			status = reduce_result == AWG_REDUCE_SINK_ERROR
					 ? AWG_GENERATE_OUTPUT_ERROR
					 : AWG_GENERATE_INPUT_ERROR;
			set_error(error, error_capacity,
				status == AWG_GENERATE_OUTPUT_ERROR
					? "cannot write waveform JSON"
					: "invalid decoded audio samples");
			goto cleanup;
		}
	}
	awg_reduce_result reduce_result = awg_reducer_finish(reducer);
	if (reduce_result != AWG_REDUCE_OK) {
		status = reduce_result == AWG_REDUCE_SINK_ERROR
				 ? AWG_GENERATE_OUTPUT_ERROR
				 : AWG_GENERATE_INPUT_ERROR;
		set_error(error, error_capacity,
			status == AWG_GENERATE_OUTPUT_ERROR
				? "cannot finish waveform JSON"
				: "invalid decoded audio samples");
		goto cleanup;
	}

cleanup:
	awg_reducer_destroy(&reducer);
	if (!awg_decoder_close(&decoder, close_error, sizeof(close_error)) &&
		status == AWG_GENERATE_OK) {
		set_error(error, error_capacity, close_error);
		status = AWG_GENERATE_INPUT_ERROR;
	}
	if (status == AWG_GENERATE_OK &&
		!awg_json_commit(&writer, error, error_capacity)) {
		status = AWG_GENERATE_OUTPUT_ERROR;
	}
	awg_json_abort(&writer);
	return status;
}
