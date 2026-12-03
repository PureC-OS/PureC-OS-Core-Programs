#include "include/hosted/getopt.h"
#include "include/hosted/stdio.h"
#include "include/hosted/string.h"

char *optarg;
int optind = 1;
int opterr = 1;
int optopt;
static int option_cursor;

static int option_error(const char *program, const char *message, int c)
{
    if (opterr)
        fprintf(stderr, "%s: %s -- '%c'\n", program, message, c);
    optopt = c;
    return '?';
}

int getopt(int argc, char *const argv[], const char *optstring)
{
    int quiet = optstring[0] == ':';
    if (quiet)
        optstring++;
    optarg = 0;
    if (optind >= argc || !argv[optind])
        return -1;
    const char *argument = argv[optind];
    if (!option_cursor)
    {
        if (argument[0] != '-' || !argument[1])
            return -1;
        if (argument[1] == '-' && !argument[2])
        {
            optind++;
            return -1;
        }
        option_cursor = 1;
    }
    int c = argument[option_cursor++];
    const char *found = strchr(optstring, c);
    int last = !argument[option_cursor];
    if (c == ':' || !found)
    {
        if (last)
        {
            optind++;
            option_cursor = 0;
        }
        if (quiet)
        {
            optopt = c;
            return '?';
        }
        return option_error(argv[0], "invalid option", c);
    }
    if (found[1] == ':')
    {
        if (!last)
        {
            optarg = (char *)&argument[option_cursor];
            optind++;
        }
        else if (found[2] == ':')
            optind++;
        else if (optind + 1 < argc)
        {
            optarg = argv[optind + 1];
            optind += 2;
        }
        else
        {
            optind++;
            option_cursor = 0;
            if (quiet)
            {
                optopt = c;
                return ':';
            }
            return option_error(argv[0], "option requires an argument", c);
        }
        option_cursor = 0;
    }
    else if (last)
    {
        optind++;
        option_cursor = 0;
    }
    return c;
}

static int long_option(int argc, char *const argv[], const char *optstring,
                       const struct option *longopts, int *longindex,
                       int only)
{
    const char *argument = argv[optind];
    if (argument[0] == '-' && argument[1] == '-' && argument[2])
        argument += 2;
    else if (only && argument[0] == '-' && argument[1])
        argument += 1;
    else
        return getopt(argc, argv, optstring);
    const char *equals = strchr(argument, '=');
    size_t length = equals ? (size_t)(equals - argument) : strlen(argument);
    int match = -1;
    for (int i = 0; longopts[i].name; i++)
    {
        if (strncmp(longopts[i].name, argument, length) == 0)
        {
            if (strlen(longopts[i].name) == length)
            {
                match = i;
                break;
            }
            if (match >= 0)
            {
                if (opterr)
                    fprintf(stderr, "%s: option '%s' is ambiguous\n", argv[0], argv[optind]);
                optind++;
                return '?';
            }
            match = i;
        }
    }
    if (match < 0)
    {
        if (only)
            return getopt(argc, argv, optstring);
        if (opterr)
            fprintf(stderr, "%s: unrecognized option '%s'\n", argv[0], argv[optind]);
        optind++;
        return '?';
    }
    optind++;
    optarg = 0;
    const struct option *chosen = &longopts[match];
    if (chosen->has_arg == no_argument && equals)
    {
        if (opterr)
            fprintf(stderr, "%s: option '--%s' doesn't allow an argument\n", argv[0], chosen->name);
        return '?';
    }
    if (chosen->has_arg != no_argument)
    {
        if (equals)
            optarg = (char *)equals + 1;
        else if (chosen->has_arg == required_argument)
        {
            if (optind >= argc)
            {
                if (opterr)
                    fprintf(stderr, "%s: option '--%s' requires an argument\n", argv[0], chosen->name);
                return optstring[0] == ':' ? ':' : '?';
            }
            optarg = argv[optind++];
        }
    }
    if (longindex)
        *longindex = match;
    if (chosen->flag)
    {
        *chosen->flag = chosen->val;
        return 0;
    }
    return chosen->val;
}

int getopt_long(int argc, char *const argv[], const char *optstring,
                const struct option *longopts, int *longindex)
{
    if (optind >= argc || !argv[optind])
        return -1;
    if (option_cursor)
        return getopt(argc, argv, optstring);
    return long_option(argc, argv, optstring, longopts, longindex, 0);
}

int getopt_long_only(int argc, char *const argv[], const char *optstring,
                     const struct option *longopts, int *longindex)
{
    if (optind >= argc || !argv[optind])
        return -1;
    if (option_cursor)
        return getopt(argc, argv, optstring);
    return long_option(argc, argv, optstring, longopts, longindex, 1);
}
