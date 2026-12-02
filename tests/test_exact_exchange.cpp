#include "exchange_api.h"
#include <cassert>
#include <stdexcept>
#include <string>

int main()
{
    auto rate = parse_decimal_rate("1." + std::string(39, '0') + "1");
    auto amount = "1" + std::string(40, '0');
    assert(convert_cents(amount, rate) == "1" + std::string(39, '0') + "1");
    assert(convert_cents("200", parse_decimal_rate("1.25e-2", true)) == "3");
    assert(convert_cents("1", parse_decimal_rate("5e-1", true)) == "1");
    assert(convert_cents("1", parse_decimal_rate("1e2", true)) == "100");
    for (const char *invalid : {"1e", "1e+", "1e201", "1e-201", "0e1", "-1", "1."})
    {
        bool rejected = false;
        try { (void)parse_decimal_rate(invalid, true); }
        catch (const std::runtime_error &) { rejected = true; }
        assert(rejected);
    }
    bool rejected = false;
    try { (void)parse_decimal_rate("1e2"); }
    catch (const std::runtime_error &) { rejected = true; }
    assert(rejected);
}
