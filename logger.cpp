#include "logger.h"

#include <ostream>
#include <stdexcept>

void logger_write(std::ostream *stream, const std::string &message)
{
    if (!stream)
        return;

    // Keep diagnostic rows on one physical line, even for malformed input.
    for (unsigned char c : message)
    {
        if (c == '\n')
            *stream << "\\n";
        else if (c == '\r')
            *stream << "\\r";
        else if (c < 32 || c == 127)
            *stream << '?';
        else
            *stream << static_cast<char>(c);
    }
    *stream << '\n';
    stream->flush();
    if (!*stream)
        throw std::runtime_error("No se pudo escribir log");
}
