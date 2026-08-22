#pragma once
#include <string>
#include <optional>
#include <map>

struct HttpRequest {
    // start line
    std::string method, target, version;
    //headers
    std::map<std::string, std::string> headers;
    // body
    std::string body;
};

struct HttpRespone {
    // start line
    std::string version, code, message;
    //headers
    std::map<std::string, std::string> headers;
    // body
    std::string body;
};

HttpRequest parse_http_request(const std::string& raw_data);

HttpRespone make_http_respone(const std::optional<std::string>& result);

std::string serialize_http_respone(const HttpRespone& respone);