#pragma once
#include <string>
#include <optional>
#include "http.h"

std::optional<std::string> handle_request(const HttpRequest& http_request);