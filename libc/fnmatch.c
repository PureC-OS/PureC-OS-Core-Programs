#include "include/hosted/fnmatch.h"

static int lower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

static int match_here(const char *pattern, const char *text, int flags)
{
    for (; *pattern; pattern++, text++)
    {
        switch (*pattern)
        {
        case '*':
            while (pattern[1] == '*')
                pattern++;
            for (const char *t = text;; t++)
            {
                if (match_here(pattern + 1, t, flags) == 0)
                    return 0;
                if (!*t || ((flags & FNM_PATHNAME) && *t == '/'))
                    return FNM_NOMATCH;
            }
        case '?':
            if (!*text || ((flags & FNM_PATHNAME) && *text == '/'))
                return FNM_NOMATCH;
            break;
        case '[':
        {
            if (!*text)
                return FNM_NOMATCH;
            const char *p = pattern + 1;
            int negate = *p == '!' || *p == '^';
            if (negate)
                p++;
            int matched = 0;
            int first = 1;
            while (*p && (*p != ']' || first))
            {
                first = 0;
                if (p[1] == '-' && p[2] && p[2] != ']')
                {
                    if (*text >= p[0] && *text <= p[2])
                        matched = 1;
                    p += 3;
                }
                else
                {
                    if (*text == *p)
                        matched = 1;
                    p++;
                }
            }
            if (!*p || matched == negate)
                return FNM_NOMATCH;
            pattern = p;
            break;
        }
        case '\\':
            if (!(flags & FNM_NOESCAPE) && pattern[1])
                pattern++;
            /* fallthrough */
        default:
            if ((flags & FNM_CASEFOLD) ? lower(*pattern) != lower(*text)
                                       : *pattern != *text)
                return FNM_NOMATCH;
        }
    }
    return *text ? FNM_NOMATCH : 0;
}

int fnmatch(const char *pattern, const char *text, int flags)
{
    return match_here(pattern, text, flags);
}
