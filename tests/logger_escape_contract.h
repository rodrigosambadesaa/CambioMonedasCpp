#ifndef LOGGER_ESCAPE_CONTRACT_H
#define LOGGER_ESCAPE_CONTRACT_H

#include "logger_escape.h"
#include <string.h>

typedef struct
{
    char bytes[16];
    size_t length;
    size_t capacity;
} EscapeFixture;

static int escape_fixture_sink(void *context, const char *bytes, size_t length)
{
    EscapeFixture *fixture = (EscapeFixture *)context;
    if (length > fixture->capacity - fixture->length)
        return 0;
    memcpy(fixture->bytes + fixture->length, bytes, length);
    fixture->length += length;
    return 1;
}

static int escape_matches(const char *input, size_t size, const char *expected)
{
    EscapeFixture fixture = {{0}, 0, 16};
    return logger_escape_record(input, size, escape_fixture_sink, &fixture) &&
           fixture.length == strlen(expected) &&
           memcmp(fixture.bytes, expected, fixture.length) == 0;
}

static int logger_escape_contract(void)
{
    for (unsigned int value = 0; value < 32; ++value)
    {
        char byte = (char)value;
        const char *expected = value == 10 ? "\\n" : value == 13 ? "\\r" : "?";
        if (!escape_matches(&byte, 1, expected))
            return 0;
    }
    for (unsigned int value = 0x80; value <= 0x9f; ++value)
    {
        const char utf8[] = {(char)0xc2, (char)value};
        if (!escape_matches(utf8, sizeof(utf8), "?"))
            return 0;
    }
    if (!escape_matches("\x7f", 1, "?") ||
        !escape_matches("\xe2\x80\xa8\xe2\x80\xa9", 6, "??") ||
        !escape_matches("\xc3\xa9", 2, "\xc3\xa9") ||
        !escape_matches("\xe2\x80", 2, "\xe2\x80"))
        return 0;

    EscapeFixture failed = {{0}, 0, 1};
    return !logger_escape_record("\n", 1, escape_fixture_sink, &failed) &&
           failed.length == 0;
}

#endif
