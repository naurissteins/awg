#include "waveform/reducer.h"

#include <math.h>
#include <stdint.h>
#include <stdlib.h>

#define AWG_MAX_CHANNELS 32u
#define AWG_MAX_SAFE_FRAMES UINT64_C(9007199254740991)

struct awg_reducer {
	uint32_t source_channels;
	uint32_t frames_per_point;
	uint32_t frames_in_point;
	uint64_t frames_seen;
	float minimum;
	float maximum;
	awg_point_sink sink;
	void *context;
	bool finished;
	bool failed;
};

static awg_reduce_result emit_point(awg_reducer *reducer) {
	awg_waveform_point point = {
		.first_frame = reducer->frames_seen - reducer->frames_in_point,
		.frame_count = reducer->frames_in_point,
		.minimum = reducer->minimum,
		.maximum = reducer->maximum,
	};
	if (!reducer->sink(reducer->context, &point)) {
		reducer->failed = true;
		return AWG_REDUCE_SINK_ERROR;
	}
	reducer->frames_in_point = 0;
	return AWG_REDUCE_OK;
}

awg_reduce_result awg_reducer_create(uint32_t source_channels,
	uint32_t frames_per_point, awg_point_sink sink, void *context,
	awg_reducer **out) {
	awg_reducer *reducer;

	if (out == NULL) {
		return AWG_REDUCE_INVALID_ARGUMENT;
	}
	*out = NULL;
	if (source_channels == 0 || source_channels > AWG_MAX_CHANNELS ||
		frames_per_point == 0 || sink == NULL) {
		return AWG_REDUCE_INVALID_ARGUMENT;
	}
	reducer = calloc(1, sizeof(*reducer));
	if (reducer == NULL) {
		return AWG_REDUCE_OUT_OF_MEMORY;
	}
	reducer->source_channels = source_channels;
	reducer->frames_per_point = frames_per_point;
	reducer->sink = sink;
	reducer->context = context;
	*out = reducer;
	return AWG_REDUCE_OK;
}

awg_reduce_result awg_reducer_feed(
	awg_reducer *reducer, const float *samples, size_t frames) {
	uint64_t total_frames;
	uint64_t total_points;

	if (reducer == NULL) {
		return AWG_REDUCE_INVALID_ARGUMENT;
	}
	if (reducer->finished || reducer->failed) {
		return AWG_REDUCE_INVALID_STATE;
	}
	if (frames == 0) {
		return AWG_REDUCE_OK;
	}
	if (samples == NULL || frames > SIZE_MAX / reducer->source_channels) {
		reducer->failed = true;
		return AWG_REDUCE_INVALID_ARGUMENT;
	}
	if (frames > AWG_MAX_SAFE_FRAMES - reducer->frames_seen) {
		reducer->failed = true;
		return AWG_REDUCE_LIMIT;
	}
	total_frames = reducer->frames_seen + frames;
	total_points = total_frames / reducer->frames_per_point +
		       (total_frames % reducer->frames_per_point != 0);
	if (total_points > AWG_WAVEFORM_MAX_POINTS) {
		reducer->failed = true;
		return AWG_REDUCE_LIMIT;
	}

	for (size_t frame = 0; frame < frames; ++frame) {
		double sum = 0.0;
		float mixed;

		for (uint32_t channel = 0; channel < reducer->source_channels;
			++channel) {
			float sample =
				samples[frame * reducer->source_channels +
					channel];
			if (!isfinite(sample)) {
				reducer->failed = true;
				return AWG_REDUCE_NONFINITE_SAMPLE;
			}
			if (sample < -1.0f) {
				sample = -1.0f;
			} else if (sample > 1.0f) {
				sample = 1.0f;
			}
			sum += sample;
		}
		mixed = (float)(sum / reducer->source_channels);
		if (mixed == 0.0f) {
			mixed = 0.0f;
		}
		if (reducer->frames_in_point == 0) {
			reducer->minimum = mixed;
			reducer->maximum = mixed;
		} else {
			if (mixed < reducer->minimum) {
				reducer->minimum = mixed;
			}
			if (mixed > reducer->maximum) {
				reducer->maximum = mixed;
			}
		}
		reducer->frames_in_point++;
		reducer->frames_seen++;
		if (reducer->frames_in_point == reducer->frames_per_point) {
			awg_reduce_result result = emit_point(reducer);
			if (result != AWG_REDUCE_OK) {
				return result;
			}
		}
	}
	return AWG_REDUCE_OK;
}

awg_reduce_result awg_reducer_finish(awg_reducer *reducer) {
	awg_reduce_result result;

	if (reducer == NULL) {
		return AWG_REDUCE_INVALID_ARGUMENT;
	}
	if (reducer->failed) {
		return AWG_REDUCE_INVALID_STATE;
	}
	if (reducer->finished) {
		return AWG_REDUCE_OK;
	}
	if (reducer->frames_seen == 0) {
		reducer->failed = true;
		return AWG_REDUCE_EMPTY_INPUT;
	}
	if (reducer->frames_in_point > 0) {
		result = emit_point(reducer);
		if (result != AWG_REDUCE_OK) {
			return result;
		}
	}
	reducer->finished = true;
	return AWG_REDUCE_OK;
}

void awg_reducer_destroy(awg_reducer **reducer) {
	if (reducer != NULL) {
		free(*reducer);
		*reducer = NULL;
	}
}
