#pragma once

#include <optional>
#include <string>

// Reference rates from Frankfurter v2 are not intraday market quotes.
// Returns nullopt when this build lacks libcurl or the remote reply is invalid.
std::optional<std::string> fetch_reference_rate(const std::string &from_iso,
                                                const std::string &to_iso);

// Pure provider parser, independent of libcurl/network availability.
std::optional<std::string> parse_reference_rate_json(const std::string &json,
                                                     const std::string &from_iso,
                                                     const std::string &to_iso);

// The CLI passes its already normalized currency name.
std::string iso_code(const std::string &name);
struct DecimalRate
{
    std::string numerator, denominator, printable;
};
// Scientific notation is permitted only for remote provider responses.
DecimalRate parse_decimal_rate(std::string digits, bool allow_exponent = false);
DecimalRate read_stub_rate(const std::string &from, const std::string &to);
std::string convert_cents(const std::string &amount, const DecimalRate &rate);
