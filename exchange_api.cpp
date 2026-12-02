#include "exchange_api.h"
#include "bigint.h"
#include <fstream>
#include <map>
#include <stdexcept>
#include <memory>

#include <algorithm>
#include <cctype>
#include <regex>
#include <string>

#ifdef USE_LIBCURL
#include <curl/curl.h>
#endif

namespace {
bool iso(const std::string &code) {
    return code.size() == 3 && std::all_of(code.begin(), code.end(),
        [](unsigned char c) { return c >= 'A' && c <= 'Z'; });
}

#ifdef USE_LIBCURL
struct Reply { std::string body; };
size_t receive(char *data, size_t size, size_t count, void *context) {
    if (size != 0 && count > static_cast<size_t>(-1) / size) return 0;
    const size_t n = size * count;
    Reply *reply = static_cast<Reply *>(context);
    if (n > 16384 || reply->body.size() > 16384 - n) return 0;
    try { reply->body.append(data, n); }
    catch (...) { return 0; } // Never unwind through the libcurl C callback.
    return n;
}

std::optional<std::string> unique_value(const std::string &json,
                                        const std::string &key, bool number) {
    const std::regex key_pattern("\"" + key + "\"\\s*:");
    auto keys = std::sregex_iterator(json.begin(), json.end(), key_pattern);
    if (keys == std::sregex_iterator() || ++keys != std::sregex_iterator())
        return std::nullopt;
    const std::regex pattern(number ?
        "\"" + key + "\"\\s*:\\s*([0-9]+(?:\\.[0-9]+)?)\\s*[,}]" :
        "\"" + key + "\"\\s*:\\s*\"([^\"\\r\\n]+)\"\\s*[,}]");
    std::smatch match;
    if (!std::regex_search(json, match, pattern)) return std::nullopt;
    std::string value = match[1].str();
    return value;
}

std::optional<std::string> parse_rate(const std::string &json,
                                      const std::string &from,
                                      const std::string &to) {
    if (json.empty() || json.size() > 16384 ||
        json.find('{') == std::string::npos || json.find('}') == std::string::npos)
        return std::nullopt;
    if (unique_value(json, "base", false) != std::optional<std::string>(from) ||
        unique_value(json, "quote", false) != std::optional<std::string>(to))
        return std::nullopt;
    auto rate = unique_value(json, "rate", true);
    if (!rate || rate->size() > 100 ||
        std::all_of(rate->begin(), rate->end(), [](char c) { return c == '0' || c == '.'; }))
        return std::nullopt;
    return rate;
}
#endif
}

std::optional<std::string> fetch_reference_rate(const std::string &from_iso,
                                                const std::string &to_iso) {
    if (!iso(from_iso) || !iso(to_iso)) return std::nullopt;
    if (from_iso == to_iso) return std::string("1");
#ifdef USE_LIBCURL
    std::unique_ptr<CURL, decltype(&curl_easy_cleanup)> owner(curl_easy_init(), curl_easy_cleanup);
    if (!owner) return std::nullopt;
    CURL *handle = owner.get();
    Reply reply;
    const std::string url = "https://api.frankfurter.dev/v2/rate/" +
                            from_iso + "/" + to_iso;
    curl_easy_setopt(handle, CURLOPT_URL, url.c_str());
    curl_easy_setopt(handle, CURLOPT_WRITEFUNCTION, receive);
    curl_easy_setopt(handle, CURLOPT_WRITEDATA, &reply);
    curl_easy_setopt(handle, CURLOPT_TIMEOUT, 10L);
    curl_easy_setopt(handle, CURLOPT_FOLLOWLOCATION, 0L);
    curl_easy_setopt(handle, CURLOPT_USERAGENT, "ProgVorazCpp/1.0");
    CURLcode result = curl_easy_perform(handle);
    long status = 0;
    curl_easy_getinfo(handle, CURLINFO_RESPONSE_CODE, &status);
    return result == CURLE_OK && status == 200 ?
        parse_rate(reply.body, from_iso, to_iso) : std::nullopt;
#else
    return std::nullopt;
#endif
}

namespace {
bool numeric(const std::string &s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c){ return c >= '0' && c <= '9'; });
}
struct OwnedInt {
    BigInt value{nullptr};
    explicit OwnedInt(const std::string &text) {
        if (!bigint_init(&value, text.c_str())) throw std::runtime_error("BigInt invalido: " + text);
    }
    ~OwnedInt() { bigint_free(&value); }
    OwnedInt(const OwnedInt &) = delete;
    OwnedInt &operator=(const OwnedInt &) = delete;
};
}

std::string iso_code(const std::string &name) {
    const std::string &key = name;
    static const std::map<std::string,std::string> codes {
        {"euro","EUR"},{"dolar","USD"},{"yen","JPY"},
        {"libra","GBP"},{"franco_suizo","CHF"},{"dolar_canadiense","CAD"},
        {"dolar_australiano","AUD"},{"yuan_chino","CNY"},{"peso_mexicano","MXN"}
    };
    if (auto it=codes.find(key); it!=codes.end()) return it->second;
    if (key.size()==3 && std::all_of(key.begin(),key.end(),
         [](unsigned char c){return c >= 'a' && c <= 'z';})) {
        std::string result=key;
        std::transform(result.begin(),result.end(),result.begin(),[](unsigned char c){return static_cast<char>(std::toupper(c));});
        return result;
    }
    throw std::invalid_argument("Moneda ISO desconocida: " + name);
}




DecimalRate parse_decimal_rate(std::string digits) {
    std::string printable=digits;
    if (digits.empty() || digits.front()=='.' || digits.back()=='.')
        throw std::runtime_error("Tasa invalida");
    std::size_t dot=digits.find('.');
    std::size_t scale=(dot==std::string::npos) ? 0 : digits.size()-dot-1;
    if (scale > 120 || digits.size() > 120) throw std::runtime_error("Tasa demasiado precisa");
    if (dot!=std::string::npos) digits.erase(dot,1);
    if (!numeric(digits) || std::all_of(digits.begin(),digits.end(),[](char c){return c=='0';}))
        throw std::runtime_error("Tasa cero o invalida");
    return {digits, "1"+std::string(scale,'0'), printable};
}
DecimalRate read_stub_rate(const std::string &from, const std::string &to) {
    if (!iso(from) || !iso(to)) throw std::invalid_argument("Codigo ISO invalido");
    if (from==to) return {"1","1","1"};
    std::ifstream input("rates_stub.json", std::ios::binary);
    if (!input) throw std::runtime_error("No existe rates_stub.json");
    /* Bound memory BEFORE constructing the document, unlike an unbounded
       istreambuf_iterator read followed by checking the result's size. */
    char buffer[16385];
    input.read(buffer, sizeof(buffer));
    std::streamsize count = input.gcount();
    if (input.bad()) throw std::runtime_error("Error leyendo tasas");
    if (count > 16384) throw std::runtime_error("Archivo de tasas demasiado grande");
    std::string document(buffer, static_cast<std::size_t>(count));
    const std::regex keyPattern("\"" + from + "_" + to + "\"\\s*:");
    auto found = std::sregex_iterator(document.begin(), document.end(), keyPattern);
    if (found == std::sregex_iterator())
        throw std::runtime_error("No existe tasa para " + from + "_" + to);
    if (++found != std::sregex_iterator())
        throw std::runtime_error("Tasa duplicada para " + from + "_" + to);
    const std::regex pattern("\"" + from + "_" + to + "\"\\s*:\\s*([0-9]+(?:\\.[0-9]+)?)\\s*[,}]");
    std::smatch matches;
    if (!std::regex_search(document, matches, pattern))
        throw std::runtime_error("Tasa invalida para " + from + "_" + to);
    return parse_decimal_rate(matches[1].str());
}

std::string convert_cents(const std::string &amount, const DecimalRate &rate) {
    if (!numeric(amount)) throw std::invalid_argument("Importe invalido");
    OwnedInt value(amount), numerator(rate.numerator), denominator(rate.denominator);
    OwnedInt two("2"), one("1"), product("0"), quotient("0"), remainder("0"), doubled("0");
    if (!bigint_multiply(&value.value,&numerator.value,&product.value) ||
        !bigint_divmod(&product.value,&denominator.value,&quotient.value,&remainder.value) ||
        !bigint_multiply(&remainder.value,&two.value,&doubled.value))
        throw std::runtime_error("Error de aritmetica BigInt");
    if (bigint_compare(&doubled.value,&denominator.value)>=0) {
        BigInt rounded{nullptr};
        if (!bigint_add(&quotient.value,&one.value,&rounded))
            throw std::runtime_error("Error redondeando BigInt");
        bigint_free(&quotient.value);
        quotient.value=rounded;
    }
    return quotient.value.digits;
}

