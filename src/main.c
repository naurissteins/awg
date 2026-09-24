#include <locale.h>
#include <stdio.h>
#include <string.h>

#include "generate.h"
#include "version.h"

static void print_usage(FILE *stream) {
	fputs("Usage: awg INPUT OUTPUT.json\n"
	      "       awg --help\n"
	      "       awg --version\n",
		stream);
}

int main(int argc, char *argv[]) {
	if (argc == 2 && strcmp(argv[1], "--help") == 0) {
		print_usage(stdout);
		return 0;
	}

	if (argc == 2 && strcmp(argv[1], "--version") == 0) {
		printf("awg %s\n", AWG_VERSION);
		return 0;
	}

	if (argc == 3 && argv[1][0] != '-' && argv[2][0] != '-') {
		char error[256] = {0};
		awg_generate_result result;

		(void)setlocale(LC_NUMERIC, "C");
		result = awg_generate(argv[1], argv[2], error, sizeof(error));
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
