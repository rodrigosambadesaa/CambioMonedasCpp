#ifndef PROGVORAZ_COIN_RANGE_H
#define PROGVORAZ_COIN_RANGE_H

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>

/*
 * N = upper bound, =N = exact count, N-M = inclusive range.
 * CSV uses strict ASCII; interactive callers may ignore ASCII whitespace.
 * SIZE_MAX is reserved for an omitted bound, never an explicit count.
 * Outputs are published only after the entire input has been validated.
 */
static inline int coin_range_space(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f';
}

static inline int coin_range_parse_n(const char *text, size_t length, int allow_empty,
                                    int ignore_space, size_t *minimum, size_t *maximum)
{
    size_t first = 0, value = 0;
    int digits = 0, exact = 0, range = 0;
    if (!text || !minimum || !maximum || minimum == maximum)
        return 0;

    for (size_t i = 0; i < length; ++i)
    {
        unsigned char c = (unsigned char)text[i];
        if (ignore_space && coin_range_space(c))
            continue;
        if (c == '=' && !digits && !exact && !range)
        {
            exact = 1;
            continue;
        }
        if (c == '-' && digits && !exact && !range)
        {
            first = value;
            value = 0;
            digits = 0;
            range = 1;
            continue;
        }
        if (c < '0' || c > '9')
            return 0;
        size_t digit = (size_t)(c - '0');
        if (value > (SIZE_MAX - 1 - digit) / 10)
            return 0;
        value = value * 10 + digit;
        digits = 1;
    }

    if (!digits)
    {
        if (!allow_empty || exact || range)
            return 0;
        value = SIZE_MAX;
    }
    if (range && first > value)
        return 0;
    *minimum = exact ? value : first;
    *maximum = value;
    return 1;
}

static inline int coin_range_parse(const char *text, int allow_empty, int ignore_space,
                                  size_t *minimum, size_t *maximum)
{
    return text && coin_range_parse_n(text, strlen(text), allow_empty, ignore_space,
                                      minimum, maximum);
}

/* Read a bounded interactive line completely, even on invalid input.
 * 1 = valid line, 0 = EOF, -1 = overflow, embedded NUL or I/O error.
 */
static inline int coin_range_read_line(FILE *stream, char *buffer, size_t capacity)
{
    if (!stream || !buffer || capacity == 0)
        return -1;

    size_t length = 0;
    int ch, invalid = 0;
    while ((ch = fgetc(stream)) != EOF && ch != '\n')
    {
        if (ch == 0 || length == capacity - 1)
            invalid = 1;
        else
            buffer[length++] = (char)ch;
    }
    if (ferror(stream))
        invalid = 1;
    if (length && buffer[length - 1] == '\r')
        --length;
    buffer[length] = '\0';
    if (invalid)
        return -1;
    return ch != EOF || length != 0;
}

#endif
