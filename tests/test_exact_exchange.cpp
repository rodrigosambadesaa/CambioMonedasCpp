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
    for (const char *invalid :
         {"1e", "1e+", "1e201", "1e-201", "0e1", "-1", "1.", "01", ".1", "1e 2"})
    {
        bool rejected = false;
        try
        {
            (void)parse_decimal_rate(invalid, true);
        }
        catch (const std::runtime_error &)
        {
            rejected = true;
        }
        assert(rejected);
    }
    bool rejected = false;
    try
    {
        (void)parse_decimal_rate("1e2");
    }
    catch (const std::runtime_error &)
    {
        rejected = true;
    }
    assert(rejected);
    auto document = R"({"date":"2025-01-01","rate":1.09e+2,"quote":"USD","base":"EUR"})";
    auto parsed = parse_reference_rate_json(document, "EUR", "USD");
    assert(parsed && *parsed == "1.09e+2");
    for (const char *invalid :
         {R"({"base":"EUR","quote":"JPY","rate":1})", R"({"base":"USD","quote":"USD","rate":1})",
          R"({"base":"EUR","quote":"USD","rate":1,"rate":2})",
          R"({"base":"EUR","quote":"USD","rate":1,"x":2,"x":3})",
          R"({"base":"EUR","quote":"USD","rate":1}junk)",
          R"({"base":"EUR","quote":"USD","rate":"1"})",
          R"({"base":"EUR","quote":"USD","rate":1e201})",
          R"({"base":"EUR","quote":"USD","rate":0})", R"({"base":"EUR","quote":"USD","rate":-1})",
          R"({"base":"EUR","quote":"USD","rate":1,})",
          R"({"base":"EUR","quote":"USD","rate":1,"meta":{}})"})
        assert(!parse_reference_rate_json(invalid, "EUR", "USD"));
    assert(!parse_reference_rate_json(std::string(document) + '\0', "EUR", "USD"));
    assert(!parse_reference_rate_json(document, "eur", "USD"));
    for (const DecimalRate &invalid :
         {DecimalRate{"0", "1", "0"}, DecimalRate{"1", "0", "invalid"}})
    {
        bool bad = false;
        try
        {
            (void)convert_cents("100", invalid);
        }
        catch (const std::invalid_argument &)
        {
            bad = true;
        }
        assert(bad);
    }
}
