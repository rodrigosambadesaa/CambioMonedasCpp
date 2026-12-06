#include "logger.h"

#include <ostream>
#include <stdexcept>

std::string logger_sanitize(const std::string &message)
{
    // Build a complete escaped record before touching the caller's stream.
    // Embedded NUL bytes are counted by std::string, not as C-string terminators.
    std::string sanitized;
    sanitized.reserve(message.size());
    for (unsigned char c : message)
    {
        if (c == '\n')
            sanitized += "\\n";
        else if (c == '\r')
            sanitized += "\\r";
        else if (c < 32 || c == 127)
            sanitized += '?';
        else
            sanitized += static_cast<char>(c);
    }
    return sanitized;
}

void logger_write(std::ostream *stream, const std::string &message)
{
    if (!stream)
        return;

    *stream << logger_sanitize(message) << '\n';
    stream->flush();
    if (!*stream)
        throw std::runtime_error("No se pudo escribir log");
}
