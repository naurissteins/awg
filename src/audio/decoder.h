#ifndef AWG_AUDIO_DECODER_H
#define AWG_AUDIO_DECODER_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AWG_DECODE_BLOCK_FRAMES 4096u

typedef struct awg_decoder awg_decoder;

typedef struct {
	uint32_t sample_rate;
	uint32_t channels;
	uint64_t reported_frames;
} awg_audio_info;

typedef enum {
	AWG_DECODE_BLOCK,
	AWG_DECODE_EOF,
	AWG_DECODE_ERROR,
} awg_decode_result;

bool awg_decoder_open(const char *path, awg_decoder **out, awg_audio_info *info,
	char *error, size_t error_capacity);

/* samples belong to the decoder until the next read or close */
awg_decode_result awg_decoder_next(awg_decoder *decoder, const float **samples,
	size_t *frames, char *error, size_t error_capacity);

/* always releases the decoder, even if closing the file reports an error */
bool awg_decoder_close(
	awg_decoder **decoder, char *error, size_t error_capacity);

#endif
