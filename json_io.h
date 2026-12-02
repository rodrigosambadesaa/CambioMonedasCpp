#pragma once
#include <functional>
#include <map>
#include <ostream>
#include <string>
#include <vector>

using CurrencyBlocks = std::map<std::string, std::vector<std::string>>;

// Validate positivity, lengths and numeric descending order on a single snapshot.
bool valid_currency_blocks(const std::string &name,
                           const CurrencyBlocks &denominations,
                           const CurrencyBlocks &stocks);

void export_stock_json_cpp(std::ostream &out, const CurrencyBlocks &denominations,
                           const CurrencyBlocks &stocks,
                           const std::function<bool(const std::string &)> &valid_currency);
