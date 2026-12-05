#include "csv_io.h"

#include <cassert>
#include <sstream>
#include <stdexcept>
#include <streambuf>

class RejectWrites : public std::streambuf
{
  protected:
    int_type overflow(int_type) override
    {
        return traits_type::eof();
    }
};

int main()
{
    std::ostringstream output;
    csv_row(output, {"plain", "a,b", "a\"b", "a\rb", "a\nb", ""});
    assert(output.str() == "plain,\"a,b\",\"a\"\"b\",\"a\rb\",\"a\nb\",\n");

    std::ostringstream failed;
    failed.setstate(std::ios::badbit);
    bool rejected = false;
    try
    {
        csv_row(failed, {"field"});
    }
    catch (const std::runtime_error &)
    {
        rejected = true;
    }
    assert(rejected);

    RejectWrites buffer;
    std::ostream broken(&buffer);
    rejected = false;
    try
    {
        csv_row(broken, {"field"});
    }
    catch (const std::runtime_error &)
    {
        rejected = true;
    }
    assert(rejected);
}
