#pragma once
#include <functional>
#include <string>

// HTTP transport is independent of the batch and stock implementations.
using HttpBatchHandler = std::function<std::string(const std::string &)>;
using HttpStockHandler = std::function<std::string()>;

int serve_local_http(int port, const HttpBatchHandler &batch,
                     const HttpStockHandler &stock);
