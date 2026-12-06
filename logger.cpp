#include "logger.h"
#include "logger_escape.h"

#include <ostream>
#include <stdexcept>

static int logger_string_sink(void *context, const char *bytes, size_t length)
{
    static_cast<std::string *>(context)->append(bytes, length);
    return 1;
}

std::string logger_sanitize(const std::string &message)
{
    // Build a complete escaped record before touching the caller's stream.
    std::string sanitized;
    sanitized.reserve(message.size());
    logger_escape_record(message.data(), message.size(), logger_string_sink, &sanitized);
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
