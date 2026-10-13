#include <fstream>
#include <filesystem>
#include "http.h"
#include "config.h"

HttpRequest parse_http_request(const std::string& raw_data) {
    size_t offset = 0, offset2;
    HttpRequest request;

    // start line
    offset2 = raw_data.find(" ", offset);
    request.method = raw_data.substr(offset, offset2 - offset);
    offset = offset2 + 1;

    offset2 = raw_data.find(" ", offset);
    request.target = raw_data.substr(offset, offset2 - offset);
    offset = offset2 + 1;
    
    offset2 = raw_data.find("\r\n", offset);
    request.version = raw_data.substr(offset, offset2 - offset);
    offset = offset2 + 2;
    
    // headers
    while (raw_data.substr(offset, 2) != "\r\n") {
        std::string key, value;
        
        offset2 = raw_data.find(": ", offset);
        key = raw_data.substr(offset, offset2 - offset);
        offset = offset2 + 2;

        offset2 = raw_data.find("\r\n", offset);
        key = raw_data.substr(offset, offset2 - offset);
        offset = offset2 + 2;

        request.headers[key] = value;
    }

    offset += 2;

    // body
    request.body = raw_data.substr(offset);

    return request;
}

HttpRespone make_http_respone(const std::optional<std::string>& result) {
    HttpRespone respone;

    if (result) {
        respone.version = "HTTP/1.1";
        respone.code = "200";
        respone.message = "OK";
    
        respone.headers["Content-Type"] = "text/html; charset=utf-8";
        respone.headers["Content-Length"] = std::to_string(result->length());
        respone.headers["Connection"] = "keep-alive";
        respone.headers["Keep-Alive"] = "timeout=" + std::to_string(config::TIMEOUT/1000);
        
        respone.body = *result;
    }
    else {
        std::string notFound{"404 Not Found"}, content_type{"text/plain; charset=utf-8"};
        if (config::NOTFOUND_PATH) {
            namespace fs = std::filesystem;

            fs::path current_dir = fs::current_path();

            fs::path target = current_dir / *config::NOTFOUND_PATH;

            uintmax_t size = fs::file_size(fs::path(target));

            std::ifstream file{target};
            notFound.resize(size);

            // 3. 파일 전체 내용을 메모리 주소에 직접 읽어오기
            file.read(&notFound[0], size);
            
            file.close();

            content_type = "text/html; charset=utf-8";
        }

        respone.version = "HTTP/1.1";
        respone.code = "404";
        respone.message = "Not Found";

        respone.headers["Content-Type"] = content_type;
        respone.headers["Content-Length"] = std::to_string(notFound.length());
        respone.headers["Connection"] = "keep-alive";
        respone.headers["Keep-Alive"] = "timeout=" + std::to_string(config::TIMEOUT/1000);
        
        respone.body = notFound;    
    }

    return respone;
}

std::string serialize_http_respone(const HttpRespone& respone) {
    std::string raw_data;

    raw_data = respone.version + " " + respone.code + " " + respone.message + "\r\n";
    for (const auto& header : respone.headers) {
        raw_data += header.first + ": " + header.second + "\r\n";
    }
    raw_data += "\r\n" + respone.body;

    return raw_data;
}