#include <stdio.h>
#include <string.h>

#include "version.h"

static void print_usage(FILE *stream) {
	fputs("Usage: awg --help | --version\n", stream);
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

	print_usage(stderr);
	fputs("awg: waveform generation is not implemented yet\n", stderr);
	return 2;
}
