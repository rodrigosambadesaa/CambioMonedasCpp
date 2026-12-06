#ifndef LOGGER_ESCAPE_H
#define LOGGER_ESCAPE_H

#include <stddef.h>

/* Emit escaped UTF-8 records without treating embedded NUL as a terminator.
 * Preserve printable bytes; C0, DEL, Unicode C1 and line/paragraph separators
 * cannot introduce extra records. The sink retains its own I/O semantics. */
typedef int (*logger_escape_sink)(void *context, const char *bytes, size_t length);

static inline int logger_escape_record(const char *message, size_t length,
                                      logger_escape_sink emit, void *context)
{
    for (size_t i = 0; i < length; ++i)
    {
        unsigned char c = (unsigned char)message[i];
        const char *piece = message + i;
        size_t count = 1;

        if (c == '\n')
        {
            piece = "\\n";
            count = 2;
        }
        else if (c == '\r')
        {
            piece = "\\r";
            count = 2;
        }
        else if (c < 32 || c == 127)
        {
            piece = "?";
        }
        else if (c == 0xc2 && length - i >= 2 &&
                 (unsigned char)message[i + 1] >= 0x80 &&
                 (unsigned char)message[i + 1] <= 0x9f)
        {
            piece = "?";
            ++i;
        }
        else if (c == 0xe2 && length - i >= 3 &&
                 (unsigned char)message[i + 1] == 0x80 &&
                 ((unsigned char)message[i + 2] == 0xa8 ||
                  (unsigned char)message[i + 2] == 0xa9))
        {
            piece = "?";
            i += 2;
        }
        if (!emit(context, piece, count))
            return 0;
    }
    return 1;
}

#endif
