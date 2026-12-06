#ifndef LOGGER_H
#define LOGGER_H

#include <iosfwd>
#include <string>

// Escape line breaks and ASCII controls, preserving printable UTF-8 bytes.
std::string logger_sanitize(const std::string &message);

// Optional per-request log. Do not retain or close a caller-owned stream.
void logger_write(std::ostream *stream, const std::string &message);

#endif
