#ifndef CSV_FIELD_ESCAPE_H
#define CSV_FIELD_ESCAPE_H

#include <stddef.h>

/* Escape a length-delimited CSV field, doubling quotes and enclosing fields
 * containing commas, quotes, CR or LF. The sink owns all I/O errors. */
typedef int (*csv_field_sink)(void *context, const char *bytes, size_t length);

static inline int csv_escape_field(const char *field, size_t length,
                                   csv_field_sink emit, void *context)
{
    if (!field || !emit)
        return 0;

    size_t i = 0;
    for (; i < length; ++i)
        if (field[i] == ',' || field[i] == '"' || field[i] == '\r' || field[i] == '\n')
            break;

    if (i == length)
        return length == 0 || emit(context, field, length);

    if (!emit(context, "\"", 1))
        return 0;
    size_t start = 0;
    for (; i < length; ++i)
    {
        if (field[i] != '"')
            continue;
        if (!emit(context, field + start, i - start + 1) || !emit(context, "\"", 1))
            return 0;
        start = i + 1;
    }
    if (start < length && !emit(context, field + start, length - start))
        return 0;
    return emit(context, "\"", 1);
}

#endif
