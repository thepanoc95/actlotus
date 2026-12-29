#include <unistd.h>
#include <string.h>
#include <stdio.h>

char *optarg;
int optind = 1;
int opterr = 1;
int optopt;

int getopt(int argc, char *const argv[], const char *optstring)
{
	static const char *place = "";
	int c, opt;

	if (optind == 0) {
		optind = 1;
		place = "";
	}
	if (*place == '\0') {
		if (optind >= argc || argv[optind] == NULL ||
		    argv[optind][0] != '-' || argv[optind][1] == '\0')
			return -1;
		if (strcmp(argv[optind], "--") == 0) {
			optind++;
			return -1;
		}
		place = argv[optind] + 1;
	}
	c = (unsigned char)*place++;
	if (*place == '\0') {
		optind++;
		place = "";
		if (*argv[optind - 1] == '-' && *place == '\0') {
			/* single "-" is not an option; handled above */
		}
	}
	opt = c;
	{
		const char *p = strchr(optstring, opt);
		if (p == NULL || opt == ':') {
			optopt = opt;
			if (opterr)
				fprintf(stderr, "%s: illegal option -- %c\n",
				    argv[0] ? argv[0] : "program", opt);
			return '?';
		}
		if (p[1] == ':') {
			if (*place != '\0') {
				optarg = (char *)place;
				place = "";
				optind++;
			} else if (optind < argc) {
				optarg = argv[optind++];
			} else {
				optopt = opt;
				if (opterr)
					fprintf(stderr,
					    "%s: option requires an argument -- %c\n",
					    argv[0] ? argv[0] : "program", opt);
				optind++;
				return optstring[0] == ':' ? ':' : '?';
			}
		} else {
			optarg = NULL;
		}
	}
	return opt;
}
