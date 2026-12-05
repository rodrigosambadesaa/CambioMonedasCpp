#include "json_io.h"

#include <algorithm>
#include <stdexcept>

// All monetary values are written as decimal strings (denominations) or
// arbitrary-precision integer tokens (stock), without passing through double.
namespace
{
// The text-file format permits leading zeroes, while JSON integer tokens do not.
bool digits_only(const std::string &value)
{
    return !value.empty() &&
           std::all_of(value.begin(), value.end(), [](char c) { return c >= '0' && c <= '9'; });
}

std::string canonical_decimal(const std::string &value)
{
    const auto first = value.find_first_not_of('0');
    return first == std::string::npos ? "0" : value.substr(first);
}

bool less_decimal(const std::string &left, const std::string &right)
{
    const auto a = canonical_decimal(left);
    const auto b = canonical_decimal(right);
    return a.size() == b.size() ? a < b : a.size() < b.size();
}

void json_string(std::ostream &out, const std::string &value)
{
    out << '"';
    for (unsigned char c : value)
    {
        switch (c)
        {
        case '"':
            out << "\\\"";
            break;
        case '\\':
            out << "\\\\";
            break;
        case '\n':
            out << "\\n";
            break;
        case '\r':
            out << "\\r";
            break;
        case '\t':
            out << "\\t";
            break;
        default:
            if (c < 0x20)
            {
                static constexpr char hex[] = "0123456789abcdef";
                out << "\\u00" << hex[c >> 4] << hex[c & 15];
            }
            else
            {
                out << static_cast<char>(c);
            }
        }
    }
    out << '"';
}
} // namespace

bool valid_currency_blocks(const std::string &name, const CurrencyBlocks &denominations,
                           const CurrencyBlocks &stocks)
{
    const auto d = denominations.find(name);
    const auto s = stocks.find(name);
    if (d == denominations.end() || s == stocks.end() || d->second.empty() ||
        d->second.size() != s->second.size())
        return false;

    const auto &values = d->second;
    const auto &available = s->second;
    for (std::size_t i = 0; i < values.size(); ++i)
    {
        if (!digits_only(values[i]) || !digits_only(available[i]) ||
            canonical_decimal(values[i]) == "0")
            return false;
        if (i != 0 && !less_decimal(values[i], values[i - 1]))
            return false;
    }
    return true;
}

void export_stock_json_cpp(std::ostream &out, const CurrencyBlocks &denominations,
                           const CurrencyBlocks &stocks,
                           const std::function<bool(const std::string &)> &valid_currency)
{
    out << "{\n  \"monedas\": [\n";
    bool first = true;
    for (const auto &[name, values] : denominations)
    {
        if (!valid_currency_blocks(name, denominations, stocks) || !valid_currency(name))
            continue;
        const auto &available = stocks.at(name);
        if (!first)
            out << ",\n";
        out << "    {\"nombre\":";
        json_string(out, name);
        out << ",\"denominaciones\":[";
        for (size_t i = 0; i < values.size(); ++i)
        {
            if (i)
                out << ',';
            json_string(out, canonical_decimal(values[i]));
        }
        out << "],\"stock\":[";
        for (size_t i = 0; i < available.size(); ++i)
            out << (i ? "," : "") << canonical_decimal(available[i]);
        out << "]}";
        first = false;
    }
    out << "\n  ]\n}\n";
    if (!out)
        throw std::runtime_error("No se pudo completar exportacion JSON");
}
