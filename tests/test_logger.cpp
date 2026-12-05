#include "logger.h"

#include <iostream>
#include <sstream>
#include <stdexcept>
#include <streambuf>

namespace
{
class FailingFlushBuffer : public std::stringbuf
{
    int sync() override
    {
        return -1;
    }
};
} // namespace

int main()
{
    std::ostringstream log;
    std::string untrusted = "first\r\nforged";
    untrusted.push_back('\0');
    untrusted += "\tend";
    logger_write(&log, "INFO: " + untrusted);
    logger_write(&log, "ERROR: value=42; plain");
    logger_write(&log, "INFO: ");
    if (log.str() != "INFO: first\\r\\nforged??end\nERROR: value=42; plain\nINFO: \n")
        return 1;

    if (logger_sanitize("ordinary") != "ordinary" ||
        logger_sanitize(std::string(1, '\x7f')) != "?" ||
        logger_sanitize("euro: \xc3\xa9") != "euro: \xc3\xa9")
        return 2;

    logger_write(nullptr, "disabled");

    FailingFlushBuffer buffer;
    std::ostream failing(&buffer);
    try
    {
        logger_write(&failing, "must report flush failure");
        return 3;
    }
    catch (const std::runtime_error &)
    {
        std::cout << "Diagnostic logger tests passed.\n";
    }
}
