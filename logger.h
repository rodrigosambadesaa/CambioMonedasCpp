#ifndef LOGGER_H
#define LOGGER_H

#include <iosfwd>
#include <string>

// Optional per-request log. Do not retain or close a caller-owned stream.
void logger_write(std::ostream *stream, const std::string &message);

#endif
