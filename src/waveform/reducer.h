#ifndef AWG_WAVEFORM_REDUCER_H
#define AWG_WAVEFORM_REDUCER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AWG_WAVEFORM_MAX_POINTS UINT64_C(2000000)

typedef struct awg_reducer awg_reducer;

typedef struct {
	uint64_t first_frame;
	uint32_t frame_count;
	float minimum;
	float maximum;
} awg_waveform_point;

/* point is valid only during the callback. Return false to stop processing
 */
typedef bool (*awg_point_sink)(void *context, const awg_waveform_point *point);

typedef enum {
	AWG_REDUCE_OK,
	AWG_REDUCE_INVALID_ARGUMENT,
	AWG_REDUCE_OUT_OF_MEMORY,
	AWG_REDUCE_NONFINITE_SAMPLE,
	AWG_REDUCE_LIMIT,
	AWG_REDUCE_SINK_ERROR,
	AWG_REDUCE_EMPTY_INPUT,
	AWG_REDUCE_INVALID_STATE,
} awg_reduce_result;

awg_reduce_result awg_reducer_create(uint32_t source_channels,
	uint32_t frames_per_point, awg_point_sink sink, void *context,
	awg_reducer **out);

/* interleaved samples belong to the caller and are never retained.
   Discard previously emitted points if feed or finish returns an error */
awg_reduce_result awg_reducer_feed(
	awg_reducer *reducer, const float *samples, size_t frames);

/* idempotent after success; emits the last partial point exactly once */
awg_reduce_result awg_reducer_finish(awg_reducer *reducer);

void awg_reducer_destroy(awg_reducer **reducer);

#endif
