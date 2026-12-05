#include "exchange_api.h"
#include "bigint.h"
#include <fstream>
#include <map>
#include <stdexcept>
#include <memory>

#include <algorithm>
#include <cctype>
#include <utility>
#include <string>

#ifdef USE_LIBCURL
#include <curl/curl.h>
#endif

namespace
{
bool iso(const std::string &code)
{
    return code.size() == 3 && std::all_of(code.begin(), code.end(),
                                           [](unsigned char c) { return c >= 'A' && c <= 'Z'; });
}

// The rate formats are intentionally flat JSON objects. Parse the entire
// document, rather than searching for a key inside arbitrary text. A malformed
// document, nested object, duplicate key or trailing byte invalidates the reply.
struct Field
{
    std::string text;
    bool quoted;
};

class FlatRateParser
{
    const std::string &input;
    std::size_t position = 0;

    static bool digit(char c)
    {
        return c >= '0' && c <= '9';
    }

    void whitespace()
    {
        while (position < input.size())
        {
            const char c = input[position];
            if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
                break;
            ++position;
        }
    }

    bool take(char c)
    {
        whitespace();
        if (position == input.size() || input[position] != c)
            return false;
        ++position;
        return true;
    }

    [[noreturn]] static void invalid()
    {
        throw std::runtime_error("Tasa invalida: documento JSON incorrecto");
    }

    void expect(char c)
    {
        if (!take(c))
            invalid();
    }

    std::string string_value()
    {
        expect('"');
        std::string result;
        while (position < input.size())
        {
            const unsigned char c = input[position++];
            if (c == '"')
                return result;
            // Rate keys, dates and ISO currency codes use plain ASCII. Escaped
            // or non-ASCII strings are outside this deliberately narrow format.
            if (c < 32 || c >= 127 || c == '\\')
                invalid();
            result.push_back(static_cast<char>(c));
        }
        invalid();
    }

    std::string number_value()
    {
        whitespace();
        const std::size_t begin = position;
        if (position < input.size() && input[position] == '-')
            ++position;
        if (position == input.size() || !digit(input[position]))
            invalid();
        if (input[position] == '0')
        {
            ++position;
        }
        else
        {
            while (position < input.size() && digit(input[position]))
                ++position;
        }
        if (position < input.size() && input[position] == '.')
        {
            ++position;
            const auto fractional_begin = position;
            while (position < input.size() && digit(input[position]))
                ++position;
            if (position == fractional_begin)
                invalid();
        }
        if (position < input.size() && (input[position] == 'e' || input[position] == 'E'))
        {
            ++position;
            if (position < input.size() && (input[position] == '+' || input[position] == '-'))
                ++position;
            const auto exponent_begin = position;
            while (position < input.size() && digit(input[position]))
                ++position;
            if (position == exponent_begin)
                invalid();
        }
        return input.substr(begin, position - begin);
    }

    Field value()
    {
        whitespace();
        if (position < input.size() && input[position] == '"')
            return {string_value(), true};
        return {number_value(), false};
    }

  public:
    explicit FlatRateParser(const std::string &document) : input(document)
    {
    }

    std::map<std::string, Field> parse()
    {
        std::map<std::string, Field> fields;
        expect('{');
        if (!take('}'))
        {
            do
            {
                const auto key = string_value();
                expect(':');
                auto field = value();
                if (!fields.emplace(key, std::move(field)).second)
                    throw std::runtime_error("Tasa duplicada: " + key);
                if (take('}'))
                    break;
                expect(',');
            } while (true);
        }
        whitespace();
        if (position != input.size())
            invalid();
        return fields;
    }
};

std::map<std::string, Field> parse_flat_object(const std::string &document)
{
    if (document.empty() || document.size() > 16384)
        throw std::runtime_error("Tasa invalida: longitud JSON incorrecta");
    return FlatRateParser(document).parse();
}

#ifdef USE_LIBCURL
struct Reply
{
    std::string body;
};
size_t receive(char *data, size_t size, size_t count, void *context)
{
    if (size != 0 && count > static_cast<size_t>(-1) / size)
        return 0;
    const size_t n = size * count;
    Reply *reply = static_cast<Reply *>(context);
    if (n > 16384 || reply->body.size() > 16384 - n)
        return 0;
    try
    {
        reply->body.append(data, n);
    }
    catch (...)
    {
        return 0;
    } // Never unwind through the libcurl C callback.
    return n;
}

#endif
} // namespace

std::optional<std::string> parse_reference_rate_json(const std::string &json,
                                                     const std::string &from, const std::string &to)
{
    if (!iso(from) || !iso(to))
        return std::nullopt;
    try
    {
        const auto fields = parse_flat_object(json);
        const auto base = fields.find("base"), quote = fields.find("quote"),
                   rate = fields.find("rate");
        if (base == fields.end() || quote == fields.end() || rate == fields.end() ||
            !base->second.quoted || !quote->second.quoted || rate->second.quoted ||
            base->second.text != from || quote->second.text != to)
            return std::nullopt;
        (void)parse_decimal_rate(rate->second.text, true);
        return rate->second.text;
    }
    catch (const std::exception &)
    {
        return std::nullopt;
    }
}

std::optional<std::string> fetch_reference_rate(const std::string &from_iso,
                                                const std::string &to_iso)
{
    if (!iso(from_iso) || !iso(to_iso))
        return std::nullopt;
    if (from_iso == to_iso)
        return std::string("1");
#ifdef USE_LIBCURL
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> owner(curl_easy_init(), curl_easy_cleanup);
    if (!owner)
        return std::nullopt;
    CURL *handle = owner.get();
    Reply reply;
    const std::string url = "https://api.frankfurter.dev/v2/rate/" + from_iso + "/" + to_iso;
    curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &reply);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(handle, CURLOPT_USERAGENT, "ProgVorazCpp/1.0");
    CURLcode result = curl_easy_perform(handle);
    long status = 0;
    curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    return result == CURLE_OK && status == 200
               ? parse_reference_rate_json(reply.body, from_iso, to_iso)
               : std::nullopt;
#else
    return std::nullopt;
#endif
}

namespace
{
bool numeric(const std::string &s)
{
    return !s.empty() &&
           std::all_of(s.begin(), s.end(), [](unsigned char c) { return c >= '0' && c <= '9'; });
}
struct OwnedInt
{
    BigInt value{nullptr};
    explicit OwnedInt(const std::string &text)
    {
        if (!bigint_init(&value, text.c_str()))
            throw std::runtime_error("BigInt invalido: " + text);
    }
    ~OwnedInt()
    {
        bigint_free(&value);
    }
    OwnedInt(const OwnedInt &) = delete;
    OwnedInt &operator=(const OwnedInt &) = delete;
};
} // namespace

std::string iso_code(const std::string &name)
{
    const std::string &key = name;
    static const std::map<std::string, std::string> codes{{"euro", "EUR"},
                                                          {"dolar", "USD"},
                                                          {"yen", "JPY"},
                                                          {"libra", "GBP"},
                                                          {"franco_suizo", "CHF"},
                                                          {"dolar_canadiense", "CAD"},
                                                          {"dolar_australiano", "AUD"},
                                                          {"yuan_chino", "CNY"},
                                                          {"peso_mexicano", "MXN"}};
    if (auto it = codes.find(key); it != codes.end())
        return it->second;
    if (key.size() == 3 &&
        std::all_of(key.begin(), key.end(), [](unsigned char c) { return c >= 'a' && c <= 'z'; }))
    {
        std::string result = key;
        std::transform(result.begin(), result.end(), result.begin(),
                       [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
        return result;
    }
    throw std::invalid_argument("Moneda ISO desconocida: " + name);
}

DecimalRate parse_decimal_rate(std::string text, bool allow_exponent)
{
    if (text.empty() || text.size() > (allow_exponent ? 128u : 120u))
        throw std::runtime_error("Tasa invalida o demasiado precisa");

    // Preserve the literal separately from its exact rational representation.
    std::size_t position = 0;
    std::string digits;
    auto digit = [](char ch) { return ch >= '0' && ch <= '9'; };
    while (position < text.size() && digit(text[position]))
        digits.push_back(text[position++]);
    if (digits.empty() || (digits.size() > 1 && digits.front() == '0'))
        throw std::runtime_error("Tasa invalida");

    int fractional = 0;
    if (position < text.size() && text[position] == '.')
    {
        ++position;
        while (position < text.size() && digit(text[position]))
        {
            digits.push_back(text[position++]);
            ++fractional;
        }
        if (fractional == 0)
            throw std::runtime_error("Tasa invalida");
    }

    int exponent = 0;
    if (allow_exponent && position < text.size() &&
        (text[position] == 'e' || text[position] == 'E'))
    {
        ++position;
        bool negative = false;
        if (position < text.size() && (text[position] == '+' || text[position] == '-'))
            negative = text[position++] == '-';
        const auto begin = position;
        while (position < text.size() && digit(text[position]))
        {
            exponent = exponent * 10 + (text[position++] - '0');
            // Bound before the next iteration, including hostile long exponents.
            if (exponent > 200)
                throw std::runtime_error("Tasa invalida: exponente excesivo");
        }
        if (position == begin)
            throw std::runtime_error("Tasa invalida: exponente ausente");
        if (negative)
            exponent = -exponent;
    }

    int scale = fractional - exponent;
    if (position != text.size() || digits.size() > 120 || scale < -200 || scale > 200 ||
        std::all_of(digits.begin(), digits.end(), [](char ch) { return ch == '0'; }))
        throw std::runtime_error("Tasa invalida: cero o formato incorrecto");

    if (scale < 0)
    {
        digits.append(static_cast<std::size_t>(-scale), '0');
        scale = 0;
    }
    return {digits, "1" + std::string(static_cast<std::size_t>(scale), '0'), text};
}

DecimalRate read_stub_rate(const std::string &from, const std::string &to)
{
    if (!iso(from) || !iso(to))
        throw std::invalid_argument("Codigo ISO invalido");
    if (from == to)
        return {"1", "1", "1"};
    std::ifstream input("rates_stub.json", std::ios::binary);
    if (!input)
        throw std::runtime_error("No existe rates_stub.json");
    /* Bound memory BEFORE constructing the document, unlike an unbounded
       istreambuf_iterator read followed by checking the result's size. */
    char buffer[16385];
    input.read(buffer, sizeof(buffer));
    std::streamsize count = input.gcount();
    if (input.bad())
        throw std::runtime_error("Error leyendo tasas");
    if (count > 16384)
        throw std::runtime_error("Archivo de tasas demasiado grande");
    std::string document(buffer, static_cast<std::size_t>(count));
    const auto fields = parse_flat_object(document);
    const auto key = from + "_" + to;
    const auto found = fields.find(key);
    if (found == fields.end())
        throw std::runtime_error("No existe tasa para " + key);
    if (found->second.quoted)
        throw std::runtime_error("Tasa invalida para " + key);
    return parse_decimal_rate(found->second.text);
}

std::string convert_cents(const std::string &amount, const DecimalRate &rate)
{
    if (!numeric(amount))
        throw std::invalid_argument("Importe invalido");
    OwnedInt value(amount), numerator(rate.numerator), denominator(rate.denominator);
    if (bigint_is_zero(&numerator.value) || bigint_is_zero(&denominator.value))
        throw std::invalid_argument("Tasa racional no positiva");
    OwnedInt two("2"), one("1"), product("0"), quotient("0"), remainder("0"), doubled("0");
    if (!bigint_multiply(&value.value, &numerator.value, &product.value) ||
        !bigint_divmod(&product.value, &denominator.value, &quotient.value, &remainder.value) ||
        !bigint_multiply(&remainder.value, &two.value, &doubled.value))
        throw std::runtime_error("Error de aritmetica BigInt");
    if (bigint_compare(&doubled.value, &denominator.value) >= 0)
    {
        BigInt rounded{nullptr};
        if (!bigint_add(&quotient.value, &one.value, &rounded))
            throw std::runtime_error("Error redondeando BigInt");
        bigint_free(&quotient.value);
        quotient.value = rounded;
    }
    return quotient.value.digits;
}
