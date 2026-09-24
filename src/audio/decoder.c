// NOLINTNEXTLINE(bugprone-reserved-identifier): POSIX feature-test macro.
#define _POSIX_C_SOURCE 200809L

#include "audio/decoder.h"

#include <sndfile.h>

#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#define AWG_MAX_CHANNELS 32
#define AWG_MAX_SAMPLE_RATE 768000
#define AWG_MAX_SAFE_FRAMES UINT64_C(9007199254740991)
#define AWG_MAX_RIFF_CHUNKS 4096u

struct awg_decoder {
	SNDFILE *file;
	int descriptor;
	float *buffer;
	uint64_t reported_frames;
	uint64_t decoded_frames;
};

static void set_error(char *error, size_t capacity, const char *message) {
	if (error != NULL && capacity > 0) {
		(void)snprintf(error, capacity, "%s", message);
	}
}

static uint32_t read_u32_le(const unsigned char *bytes) {
	return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8) |
	       ((uint32_t)bytes[2] << 16) | ((uint32_t)bytes[3] << 24);
}

static bool read_at(
	int descriptor, uint64_t offset, unsigned char *bytes, size_t length) {
	size_t done = 0;

	while (done < length) {
		ssize_t count = pread(descriptor, bytes + done, length - done,
			(off_t)(offset + done));
		if (count < 0 && errno == EINTR) {
			continue;
		}
		if (count <= 0) {
			return false;
		}
		done += (size_t)count;
	}
	return true;
}

/* Check declared RIFF/chunk lengths before libsndfile can shorten frame count.
 */
static bool validate_riff(int descriptor, uint64_t file_size,
	uint64_t *data_bytes, char *error, size_t error_capacity) {
	unsigned char header[12];
	uint64_t riff_end;
	uint64_t position;
	uint32_t chunks = 0;
	bool found_data = false;

	if (file_size < sizeof(header) ||
		!read_at(descriptor, 0, header, sizeof(header))) {
		set_error(error, error_capacity, "invalid RIFF WAV header");
		return false;
	}
	if (memcmp(header, "RIFF", 4) != 0 ||
		memcmp(header + 8, "WAVE", 4) != 0) {
		set_error(error, error_capacity,
			"unsupported audio: expected RIFF 16-bit PCM WAV");
		return false;
	}
	riff_end = 8u + read_u32_le(header + 4);
	if (riff_end < sizeof(header) || riff_end > file_size) {
		set_error(error, error_capacity, "truncated WAV container");
		return false;
	}

	position = sizeof(header);
	while (position < riff_end) {
		unsigned char chunk[8];
		uint32_t chunk_size;
		uint64_t data_start;
		uint64_t padded_end;

		if (++chunks > AWG_MAX_RIFF_CHUNKS || riff_end - position < 8 ||
			!read_at(descriptor, position, chunk, sizeof(chunk))) {
			set_error(error, error_capacity,
				"invalid WAV chunk header");
			return false;
		}
		chunk_size = read_u32_le(chunk + 4);
		data_start = position + sizeof(chunk);
		if (chunk_size > riff_end - data_start ||
			(chunk_size & 1u) >
				riff_end - data_start - chunk_size) {
			set_error(error, error_capacity, "truncated WAV chunk");
			return false;
		}
		padded_end = data_start + chunk_size + (chunk_size & 1u);
		if (memcmp(chunk, "data", 4) == 0) {
			if (found_data) {
				set_error(error, error_capacity,
					"multiple WAV data chunks are "
					"unsupported");
				return false;
			}
			found_data = true;
			*data_bytes = chunk_size;
		}
		position = padded_end;
	}
	if (!found_data) {
		set_error(error, error_capacity, "missing WAV data chunk");
		return false;
	}
	return true;
}

bool awg_decoder_open(const char *path, awg_decoder **out, awg_audio_info *info,
	char *error, size_t error_capacity) {
	SF_INFO sf_info = {0};
	SNDFILE *file;
	awg_decoder *decoder;
	struct stat file_stat;
	uint64_t data_bytes = 0;
	size_t channels;
	int descriptor;

	if (out == NULL || info == NULL || path == NULL || path[0] == '\0') {
		set_error(error, error_capacity, "invalid decoder arguments");
		return false;
	}
	*out = NULL;
	*info = (awg_audio_info){0};
	if (error != NULL && error_capacity > 0) {
		error[0] = '\0';
	}

	descriptor = open(path, O_RDONLY | O_NONBLOCK);
	if (descriptor < 0) {
		set_error(error, error_capacity, strerror(errno));
		return false;
	}
	if (fstat(descriptor, &file_stat) != 0 || !S_ISREG(file_stat.st_mode) ||
		file_stat.st_size < 0 ||
		!validate_riff(descriptor, (uint64_t)file_stat.st_size,
			&data_bytes, error, error_capacity)) {
		if (error != NULL && error_capacity > 0 && error[0] == '\0') {
			set_error(error, error_capacity,
				"input is not a readable regular WAV file");
		}
		(void)close(descriptor);
		return false;
	}

	file = sf_open_fd(descriptor, SFM_READ, &sf_info, 0);
	if (file == NULL) {
		set_error(error, error_capacity, sf_strerror(NULL));
		(void)close(descriptor);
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
	if (data_bytes % (channels * sizeof(int16_t)) != 0 ||
		data_bytes / (channels * sizeof(int16_t)) !=
			(uint64_t)sf_info.frames) {
		set_error(error, error_capacity,
			"WAV data length disagrees with decoded frame count");
		goto fail;
	}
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
	decoder->descriptor = descriptor;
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
	(void)close(descriptor);
	return false;
}

awg_decode_result awg_decoder_next(awg_decoder *decoder, const float **samples,
	size_t *frames, char *error, size_t error_capacity) {
	sf_count_t count;
	sf_count_t request;
	int sf_status;
	uint64_t remaining;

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

	remaining = decoder->reported_frames - decoder->decoded_frames;
	request = (sf_count_t)(remaining < AWG_DECODE_BLOCK_FRAMES
				       ? remaining
				       : AWG_DECODE_BLOCK_FRAMES);
	if (request == 0) {
		request = 1;
	}
	count = sf_readf_float(decoder->file, decoder->buffer, request);
	sf_status = sf_error(decoder->file);
	if (sf_status != SF_ERR_NO_ERROR) {
		set_error(error, error_capacity, sf_strerror(decoder->file));
		return AWG_DECODE_ERROR;
	}
	if (count < 0 || count > request ||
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
	int close_status;
	awg_decoder *owned;

	if (decoder == NULL || *decoder == NULL) {
		return true;
	}
	owned = *decoder;
	*decoder = NULL;
	status = sf_close(owned->file);
	close_status = close(owned->descriptor);
	free(owned->buffer);
	free(owned);
	if (status != SF_ERR_NO_ERROR) {
		set_error(error, error_capacity, sf_error_number(status));
		return false;
	}
	if (close_status != 0) {
		set_error(error, error_capacity, "cannot close audio input");
		return false;
	}
	return true;
}
