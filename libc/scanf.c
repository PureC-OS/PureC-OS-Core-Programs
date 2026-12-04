#include "include/hosted/stdio.h"
#include "include/hosted/stdlib.h"
#include "include/hosted/ctype.h"
#include "include/hosted/wchar.h"
#include "include/hosted/wctype.h"
#include <limits.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>

enum length { LEN_INT, LEN_CHAR, LEN_SHORT, LEN_LONG, LEN_LLONG, LEN_SIZE, LEN_LDOUBLE };

struct scan_source {
    const unsigned char *text;
    const wchar_t *wtext;
    FILE *stream;
    bool wide;
    bool has_ahead;
    int ahead;
    size_t ahead_bytes;
    size_t consumed;
};

struct scan_format {
    const unsigned char *text;
    const wchar_t *wtext;
};

struct scan_sink {
    char *narrow;
    wchar_t *wide;
    size_t count;
    mbstate_t state;
};

struct scan_buffer {
    char *data;
    size_t length;
    size_t capacity;
};

bool stdio_stream_unread(FILE *stream, size_t count);

static int format_at(const struct scan_format *format, size_t index) {
    if (format->wtext) return (int)format->wtext[index];
    return format->text[index];
}

static int stream_utf8(FILE *stream, size_t *bytes) {
    int first = fgetc(stream);
    *bytes = 1;
    if (first == EOF || first < 0x80) return first;
    size_t extra;
    int value;
    if (first >= 0xF0 && first <= 0xF7) { extra = 3; value = first & 0x07; }
    else if (first >= 0xE0) { extra = 2; value = first & 0x0F; }
    else if (first >= 0xC0) { extra = 1; value = first & 0x1F; }
    else return first;
    for (size_t i = 0; i < extra; i++) {
        int next = fgetc(stream);
        if (next == EOF) return first;
        if ((next & 0xC0) != 0x80) {
            ungetc(next, stream);
            return first;
        }
        value = (value << 6) | (next & 0x3F);
        (*bytes)++;
    }
    return value;
}

static int source_fetch(struct scan_source *source) {
    source->ahead_bytes = 1;
    if (source->text) return *source->text ? *source->text++ : EOF;
    if (source->wtext) return *source->wtext ? (int)*source->wtext++ : EOF;
    if (source->wide) return stream_utf8(source->stream, &source->ahead_bytes);
    return fgetc(source->stream);
}

static int source_peek(struct scan_source *source) {
    if (!source->has_ahead) {
        source->ahead = source_fetch(source);
        source->has_ahead = true;
    }
    return source->ahead;
}

static void source_take(struct scan_source *source) {
    source->has_ahead = false;
    source->consumed++;
}

static void source_finish(struct scan_source *source) {
    if (!source->stream || !source->has_ahead || source->ahead == EOF) return;
    if (source->ahead_bytes == 1) {
        ungetc(source->ahead, source->stream);
        return;
    }
    stdio_stream_unread(source->stream, source->ahead_bytes);
}

static bool unit_is_space(int c, bool wide) {
    if (c == EOF) return false;
    if (wide) return iswspace((wint_t)c) != 0;
    return isspace((unsigned char)c) != 0;
}

static void skip_space(struct scan_source *source) {
    while (unit_is_space(source_peek(source), source->wide)) source_take(source);
}

static int digit_value(int c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return 99;
}

static void store_integer(va_list *args, enum length length, bool is_signed,
                          unsigned long long value) {
    switch (length) {
    case LEN_CHAR:
        if (is_signed) *va_arg(*args, signed char *) = (signed char)value;
        else *va_arg(*args, unsigned char *) = (unsigned char)value;
        break;
    case LEN_SHORT:
        if (is_signed) *va_arg(*args, short *) = (short)value;
        else *va_arg(*args, unsigned short *) = (unsigned short)value;
        break;
    case LEN_LONG:
    case LEN_LLONG:
    case LEN_SIZE:
    case LEN_LDOUBLE:
        if (is_signed) *va_arg(*args, long long *) = (long long)value;
        else *va_arg(*args, unsigned long long *) = value;
        break;
    default:
        if (is_signed) *va_arg(*args, int *) = (int)value;
        else *va_arg(*args, unsigned int *) = (unsigned int)value;
        break;
    }
}

static void sink_put(struct scan_sink *sink, int c, bool wide_source) {
    if (sink->wide) {
        if (wide_source) {
            sink->wide[sink->count++] = (wchar_t)c;
            return;
        }
        char byte = (char)c;
        wchar_t out;
        size_t result = mbrtowc(&out, &byte, 1, &sink->state);
        if (result == (size_t)-2) return;
        if (result == (size_t)-1) {
            mbstate_t clean = {0, 0, 0};
            sink->state = clean;
            out = (wchar_t)(unsigned char)byte;
        }
        sink->wide[sink->count++] = out;
        return;
    }
    if (!sink->narrow) return;
    if (!wide_source) {
        sink->narrow[sink->count++] = (char)c;
        return;
    }
    size_t written = wcrtomb(sink->narrow + sink->count, (wchar_t)c, &sink->state);
    if (written == (size_t)-1) sink->narrow[sink->count++] = '?';
    else sink->count += written;
}

static void sink_terminate(struct scan_sink *sink) {
    if (sink->wide) sink->wide[sink->count] = L'\0';
    else if (sink->narrow) sink->narrow[sink->count] = '\0';
}

static bool buffer_push(struct scan_buffer *buffer, int c) {
    if (buffer->length + 1 >= buffer->capacity) {
        size_t capacity = buffer->capacity ? buffer->capacity * 2 : 32;
        char *grown = (char *)realloc(buffer->data, capacity);
        if (!grown) return false;
        buffer->data = grown;
        buffer->capacity = capacity;
    }
    buffer->data[buffer->length++] = (char)c;
    buffer->data[buffer->length] = '\0';
    return true;
}

static bool in_set(const struct scan_format *format, size_t start, size_t end, bool negate, int c) {
    bool found = false;
    for (size_t i = start; i < end; i++) {
        int low = format_at(format, i);
        if (i + 2 < end && format_at(format, i + 1) == '-') {
            int high = format_at(format, i + 2);
            if (c >= low && c <= high) found = true;
            i += 2;
        } else if (low == c) {
            found = true;
        }
    }
    return found != negate;
}

static int lower_ascii(int c) {
    return (c >= 'A' && c <= 'Z') ? c + ('a' - 'A') : c;
}

static bool take_word(struct scan_source *source, struct scan_buffer *buffer, const char *word,
                      size_t *used, size_t limit) {
    for (size_t i = 0; word[i]; i++) {
        if (*used >= limit || lower_ascii(source_peek(source)) != word[i]) return false;
        if (!buffer_push(buffer, source_peek(source))) return false;
        source_take(source);
        (*used)++;
    }
    return true;
}

static bool scan_float_text(struct scan_source *source, struct scan_buffer *buffer, size_t limit) {
    size_t used = 0;
    int c = source_peek(source);
    if (used < limit && (c == '+' || c == '-')) {
        if (!buffer_push(buffer, c)) return false;
        source_take(source);
        used++;
        c = source_peek(source);
    }
    if (lower_ascii(c) == 'i') {
        if (!take_word(source, buffer, "inf", &used, limit)) return false;
        if (used < limit && lower_ascii(source_peek(source)) == 'i')
            return take_word(source, buffer, "inity", &used, limit);
        return true;
    }
    if (lower_ascii(c) == 'n') {
        if (!take_word(source, buffer, "nan", &used, limit)) return false;
        if (used < limit && source_peek(source) == '(') {
            while (used < limit && source_peek(source) != EOF) {
                int d = source_peek(source);
                if (!buffer_push(buffer, d)) return false;
                source_take(source);
                used++;
                if (d == ')') return true;
                if (!(d == '(' || d == '_' || (d < 0x80 && isalnum(d)))) return false;
            }
            return false;
        }
        return true;
    }
    bool digits = false;
    while (used < limit && (c = source_peek(source)) >= '0' && c <= '9') {
        if (!buffer_push(buffer, c)) return false;
        source_take(source);
        used++;
        digits = true;
    }
    if (used < limit && source_peek(source) == '.') {
        if (!buffer_push(buffer, '.')) return false;
        source_take(source);
        used++;
        while (used < limit && (c = source_peek(source)) >= '0' && c <= '9') {
            if (!buffer_push(buffer, c)) return false;
            source_take(source);
            used++;
            digits = true;
        }
    }
    if (!digits) return false;
    c = source_peek(source);
    if (used < limit && (c == 'e' || c == 'E')) {
        if (!buffer_push(buffer, c)) return false;
        source_take(source);
        used++;
        c = source_peek(source);
        if (used < limit && (c == '+' || c == '-')) {
            if (!buffer_push(buffer, c)) return false;
            source_take(source);
            used++;
        }
        bool exponent_digits = false;
        while (used < limit && (c = source_peek(source)) >= '0' && c <= '9') {
            if (!buffer_push(buffer, c)) return false;
            source_take(source);
            used++;
            exponent_digits = true;
        }
        if (!exponent_digits) return false;
    }
    return true;
}

static bool scan_integer(struct scan_source *source, int base, size_t limit, bool is_signed,
                         unsigned long long *out) {
    size_t used = 0;
    bool negative = false;
    bool digits = false;
    bool overflow = false;
    unsigned long long value = 0;
    int c = source_peek(source);
    if (used < limit && (c == '+' || c == '-')) {
        negative = c == '-';
        source_take(source);
        used++;
        c = source_peek(source);
    }
    if ((base == 0 || base == 16) && used < limit && c == '0') {
        source_take(source);
        used++;
        digits = true;
        c = source_peek(source);
        if (used < limit && (c == 'x' || c == 'X')) {
            source_take(source);
            used++;
            base = 16;
            c = source_peek(source);
        } else if (base == 0) {
            base = 8;
        }
    }
    if (base == 0) base = 10;
    while (used < limit && c != EOF && digit_value(c) < base) {
        unsigned digit = (unsigned)digit_value(c);
        if (value > (ULLONG_MAX - digit) / (unsigned)base) overflow = true;
        else value = value * (unsigned)base + digit;
        source_take(source);
        used++;
        digits = true;
        c = source_peek(source);
    }
    if (!digits) return false;
    if (is_signed) {
        if (negative) {
            if (overflow || value > (unsigned long long)LLONG_MAX + 1ULL) value = (unsigned long long)LLONG_MIN;
            else value = 0ULL - value;
        } else if (overflow || value > (unsigned long long)LLONG_MAX) {
            value = (unsigned long long)LLONG_MAX;
        }
    } else {
        if (overflow) value = ULLONG_MAX;
        else if (negative) value = 0ULL - value;
    }
    *out = value;
    return true;
}

static int scan_core(struct scan_source *source, const struct scan_format *format, va_list args_in) {
    va_list args;
    va_copy(args, args_in);
    bool wide_format = format->wtext != 0;
    size_t fi = 0;
    int assigned = 0;
    int conversions = 0;

    for (;;) {
        int fc = format_at(format, fi);
        if (!fc) break;
        if (unit_is_space(fc, wide_format)) {
            skip_space(source);
            fi++;
            continue;
        }
        if (fc != '%' || format_at(format, fi + 1) == '%') {
            if (fc == '%') {
                fi++;
                skip_space(source);
            }
            int c = source_peek(source);
            if (c == EOF) goto input_failure;
            if (c != fc) goto done;
            source_take(source);
            fi++;
            continue;
        }
        fi++;

        bool suppress = false;
        if (format_at(format, fi) == '*') {
            suppress = true;
            fi++;
        }
        size_t width = 0;
        while (format_at(format, fi) >= '0' && format_at(format, fi) <= '9')
            width = width * 10 + (size_t)(format_at(format, fi++) - '0');
        enum length length = LEN_INT;
        int modifier = format_at(format, fi);
        if (modifier == 'h') {
            fi++;
            if (format_at(format, fi) == 'h') { fi++; length = LEN_CHAR; }
            else length = LEN_SHORT;
        } else if (modifier == 'l') {
            fi++;
            if (format_at(format, fi) == 'l') { fi++; length = LEN_LLONG; }
            else length = LEN_LONG;
        } else if (modifier == 'z' || modifier == 'j' || modifier == 't') {
            fi++;
            length = LEN_SIZE;
        } else if (modifier == 'L' || modifier == 'q') {
            fi++;
            length = LEN_LDOUBLE;
        }

        int conv = format_at(format, fi);
        if (!conv) goto done;
        fi++;
        if (conv == 'C') { conv = 'c'; length = LEN_LONG; }
        if (conv == 'S') { conv = 's'; length = LEN_LONG; }

        if (conv == 'n') {
            if (!suppress) store_integer(&args, length, true, (unsigned long long)source->consumed);
            continue;
        }
        if (conv != 'c' && conv != '[') skip_space(source);
        if (source_peek(source) == EOF) goto input_failure;
        size_t limit = width ? width : SIZE_MAX;

        if (conv == 'd' || conv == 'i' || conv == 'u' || conv == 'o' || conv == 'x'
            || conv == 'X' || conv == 'p') {
            int base = conv == 'o' ? 8 : (conv == 'x' || conv == 'X' || conv == 'p') ? 16
                     : conv == 'i' ? 0 : 10;
            bool is_signed = conv == 'd' || conv == 'i';
            unsigned long long value;
            if (!scan_integer(source, base, limit, is_signed, &value)) goto done;
            conversions++;
            if (!suppress) {
                if (conv == 'p') *va_arg(args, void **) = (void *)(uintptr_t)value;
                else store_integer(&args, length, is_signed, value);
                assigned++;
            }
        } else if (conv == 'f' || conv == 'F' || conv == 'e' || conv == 'E' || conv == 'g'
                   || conv == 'G' || conv == 'a' || conv == 'A') {
            struct scan_buffer buffer = {0, 0, 0};
            bool ok = scan_float_text(source, &buffer, limit);
            if (!ok || !buffer.data) {
                free(buffer.data);
                goto done;
            }
            conversions++;
            if (!suppress) {
                if (length == LEN_LONG) *va_arg(args, double *) = strtod(buffer.data, 0);
                else if (length == LEN_LDOUBLE) *va_arg(args, long double *) = strtold(buffer.data, 0);
                else *va_arg(args, float *) = strtof(buffer.data, 0);
                assigned++;
            }
            free(buffer.data);
        } else if (conv == 's' || conv == 'c' || conv == '[') {
            struct scan_sink sink = {0, 0, 0, {0, 0, 0}};
            if (!suppress) {
                if (length == LEN_LONG) sink.wide = va_arg(args, wchar_t *);
                else sink.narrow = va_arg(args, char *);
            }
            size_t used = 0;
            if (conv == 'c') {
                size_t count = width ? width : 1;
                while (used < count) {
                    int c = source_peek(source);
                    if (c == EOF) break;
                    sink_put(&sink, c, source->wide);
                    source_take(source);
                    used++;
                }
                if (used < count) goto input_failure;
            } else if (conv == 's') {
                for (;;) {
                    int c = source_peek(source);
                    if (c == EOF || used >= limit || unit_is_space(c, source->wide)) break;
                    sink_put(&sink, c, source->wide);
                    source_take(source);
                    used++;
                }
                if (!used) goto done;
                sink_terminate(&sink);
            } else {
                bool negate = false;
                if (format_at(format, fi) == '^') {
                    negate = true;
                    fi++;
                }
                size_t set_start = fi;
                if (format_at(format, fi) == ']') fi++;
                while (format_at(format, fi) && format_at(format, fi) != ']') fi++;
                size_t set_end = fi;
                if (format_at(format, fi) == ']') fi++;
                for (;;) {
                    int c = source_peek(source);
                    if (c == EOF || used >= limit || !in_set(format, set_start, set_end, negate, c)) break;
                    sink_put(&sink, c, source->wide);
                    source_take(source);
                    used++;
                }
                if (!used) goto done;
                sink_terminate(&sink);
            }
            conversions++;
            if (!suppress) assigned++;
        } else {
            goto done;
        }
    }
    goto done;

input_failure:
    if (conversions == 0) assigned = EOF;
done:
    va_end(args);
    source_finish(source);
    return assigned;
}

int vsscanf(const char *input, const char *format, va_list args) {
    struct scan_source source = {(const unsigned char *)input, 0, 0, false, false, 0, 0, 0};
    struct scan_format spec = {(const unsigned char *)format, 0};
    return scan_core(&source, &spec, args);
}

int sscanf(const char *input, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vsscanf(input, format, args);
    va_end(args);
    return result;
}

int vfscanf(FILE *stream, const char *format, va_list args) {
    struct scan_source source = {0, 0, stream, false, false, 0, 0, 0};
    struct scan_format spec = {(const unsigned char *)format, 0};
    return scan_core(&source, &spec, args);
}

int fscanf(FILE *stream, const char *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vfscanf(stream, format, args);
    va_end(args);
    return result;
}

int vscanf(const char *format, va_list args) {
    return vfscanf(stdin, format, args);
}

int scanf(const char *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vfscanf(stdin, format, args);
    va_end(args);
    return result;
}

int vswscanf(const wchar_t *input, const wchar_t *format, va_list args) {
    struct scan_source source = {0, input, 0, true, false, 0, 0, 0};
    struct scan_format spec = {0, format};
    return scan_core(&source, &spec, args);
}

int swscanf(const wchar_t *input, const wchar_t *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vswscanf(input, format, args);
    va_end(args);
    return result;
}

int vfwscanf(FILE *stream, const wchar_t *format, va_list args) {
    struct scan_source source = {0, 0, stream, true, false, 0, 0, 0};
    struct scan_format spec = {0, format};
    return scan_core(&source, &spec, args);
}

int fwscanf(FILE *stream, const wchar_t *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vfwscanf(stream, format, args);
    va_end(args);
    return result;
}

int vwscanf(const wchar_t *format, va_list args) {
    return vfwscanf(stdin, format, args);
}

int wscanf(const wchar_t *format, ...) {
    va_list args;
    va_start(args, format);
    int result = vfwscanf(stdin, format, args);
    va_end(args);
    return result;
}
