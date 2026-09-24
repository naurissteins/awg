#include "audio/decoder.h"

#include <sndfile.h>

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define AWG_MAX_CHANNELS 32
#define AWG_MAX_SAMPLE_RATE 768000
#define AWG_MAX_SAFE_FRAMES UINT64_C(9007199254740991)

struct awg_decoder {
	SNDFILE *file;
	float *buffer;
	uint64_t reported_frames;
	uint64_t decoded_frames;
};

static void set_error(char *error, size_t capacity, const char *message) {
	if (error != NULL && capacity > 0) {
		(void)snprintf(error, capacity, "%s", message);
	}
}

bool awg_decoder_open(const char *path, awg_decoder **out, awg_audio_info *info,
	char *error, size_t error_capacity) {
	SF_INFO sf_info = {0};
	SNDFILE *file;
	awg_decoder *decoder;
	size_t channels;

	if (out == NULL || info == NULL || path == NULL || path[0] == '\0') {
		set_error(error, error_capacity, "invalid decoder arguments");
		return false;
	}
	*out = NULL;
	*info = (awg_audio_info){0};

	file = sf_open(path, SFM_READ, &sf_info);
	if (file == NULL) {
		set_error(error, error_capacity, sf_strerror(NULL));
		return false;
	}

	if ((sf_info.format & SF_FORMAT_TYPEMASK) != SF_FORMAT_WAV ||
		(sf_info.format & SF_FORMAT_SUBMASK) != SF_FORMAT_PCM_16) {
		set_error(error, error_capacity,
			"unsupported audio: expected 16-bit PCM WAV");
		goto fail;
	}
	if (sf_info.samplerate <= 0 ||
		sf_info.samplerate > AWG_MAX_SAMPLE_RATE ||
		sf_info.channels <= 0 || sf_info.channels > AWG_MAX_CHANNELS ||
		sf_info.frames <= 0 ||
		(uint64_t)sf_info.frames > AWG_MAX_SAFE_FRAMES) {
		set_error(error, error_capacity, "invalid audio dimensions");
		goto fail;
	}

	channels = (size_t)sf_info.channels;
	if (channels > SIZE_MAX / AWG_DECODE_BLOCK_FRAMES / sizeof(float)) {
		set_error(
			error, error_capacity, "decoder buffer size overflow");
		goto fail;
	}
	decoder = calloc(1, sizeof(*decoder));
	if (decoder == NULL) {
		set_error(error, error_capacity, "out of memory");
		goto fail;
	}
	decoder->buffer = malloc(
		AWG_DECODE_BLOCK_FRAMES * channels * sizeof(*decoder->buffer));
	if (decoder->buffer == NULL) {
		free(decoder);
		set_error(error, error_capacity, "out of memory");
		goto fail;
	}
	decoder->file = file;
	decoder->reported_frames = (uint64_t)sf_info.frames;
	*info = (awg_audio_info){
		.sample_rate = (uint32_t)sf_info.samplerate,
		.channels = (uint32_t)sf_info.channels,
		.reported_frames = decoder->reported_frames,
	};
	*out = decoder;
	return true;

fail:
	(void)sf_close(file);
	return false;
}

awg_decode_result awg_decoder_next(awg_decoder *decoder, const float **samples,
	size_t *frames, char *error, size_t error_capacity) {
	sf_count_t count;
	int sf_status;

	if (samples != NULL) {
		*samples = NULL;
	}
	if (frames != NULL) {
		*frames = 0;
	}
	if (decoder == NULL || samples == NULL || frames == NULL) {
		set_error(error, error_capacity, "invalid decoder arguments");
		return AWG_DECODE_ERROR;
	}

	count = sf_readf_float(
		decoder->file, decoder->buffer, AWG_DECODE_BLOCK_FRAMES);
	sf_status = sf_error(decoder->file);
	if (sf_status != SF_ERR_NO_ERROR) {
		set_error(error, error_capacity, sf_strerror(decoder->file));
		return AWG_DECODE_ERROR;
	}
	if (count < 0 || count > AWG_DECODE_BLOCK_FRAMES ||
		(uint64_t)count >
			decoder->reported_frames - decoder->decoded_frames) {
		set_error(error, error_capacity, "invalid decoder read count");
		return AWG_DECODE_ERROR;
	}
	if (count == 0) {
		if (decoder->decoded_frames != decoder->reported_frames) {
			set_error(
				error, error_capacity, "truncated audio input");
			return AWG_DECODE_ERROR;
		}
		return AWG_DECODE_EOF;
	}

	decoder->decoded_frames += (uint64_t)count;
	*samples = decoder->buffer;
	*frames = (size_t)count;
	return AWG_DECODE_BLOCK;
}

bool awg_decoder_close(
	awg_decoder **decoder, char *error, size_t error_capacity) {
	int status;
	awg_decoder *owned;

	if (decoder == NULL || *decoder == NULL) {
		return true;
	}
	owned = *decoder;
	*decoder = NULL;
	status = sf_close(owned->file);
	free(owned->buffer);
	free(owned);
	if (status != SF_ERR_NO_ERROR) {
		set_error(error, error_capacity, sf_error_number(status));
		return false;
	}
	return true;
}
