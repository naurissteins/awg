#include <errno.h>
#include <inttypes.h>
#include <locale.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "generate.h"
#include "version.h"

static void print_usage(FILE *stream) {
	fputs("Usage: awg [--frames-per-point N] INPUT OUTPUT.json\n"
	      "       awg --help\n"
	      "       awg --version\n"
	      "\n"
	      "N is a positive source-frame count per point (default: "
	      "ceil(sample rate / 50)).\n",
		stream);
}

static bool parse_frames_per_point(
	const char *text, uint32_t *frames_per_point) {
	char *end;
	uintmax_t value;

	if (text[0] < '0' || text[0] > '9') {
		return false;
	}
	errno = 0;
	value = strtoumax(text, &end, 10);
	if (errno == ERANGE || *end != '\0' || value == 0 ||
		value > UINT32_MAX) {
		return false;
	}
	*frames_per_point = (uint32_t)value;
	return true;
}

int main(int argc, char *argv[]) {
	uint32_t frames_per_point = 0;
	int input_arg = 1;

	if (argc == 2 && strcmp(argv[1], "--help") == 0) {
		print_usage(stdout);
		return 0;
	}

	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		printf("awg %s\n", AWG_VERSION);
		return 0;
	}

	if (argc == 5 && strcmp(argv[1], "--frames-per-point") == 0) {
		if (!parse_frames_per_point(argv[2], &frames_per_point)) {
			fputs("awg: --frames-per-point requires an integer "
			      "from 1 to "
			      "4294967295\n",
				stderr);
			return 2;
		}
		input_arg = 3;
	}

	if (argc == input_arg + 2 && argv[input_arg][0] != '-' &&
		argv[input_arg + 1][0] != '-') {
		char error[256] = {0};
		awg_generate_result result;

		(void)setlocale(LC_NUMERIC, "C");
		result = awg_generate(argv[input_arg], argv[input_arg + 1],
			frames_per_point, error, sizeof(error));
		if (result == AWG_GENERATE_OK) {
			return 0;
		}
		fprintf(stderr, "awg: %s\n", error);
		if (result == AWG_GENERATE_USAGE_ERROR) {
			return 2;
		}
		return result == AWG_GENERATE_OUTPUT_ERROR ? 4 : 3;
	}

	print_usage(stderr);
	return 2;
}
