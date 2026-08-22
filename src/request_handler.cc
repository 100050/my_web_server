#include <iostream>
#include <filesystem>
#include <fstream>
#include "request_handler.h"
#include "config.h"

namespace fs = std::filesystem;

std::optional<std::string> serve_static_file(const HttpRequest& request) {
    fs::path current_dir = fs::current_path();

    fs::path target = current_dir / fs::path(request.target).relative_path().lexically_normal();
    
    std::cout << "path: " << target << std::endl;
    
    if (!fs::exists(target) || !fs::is_regular_file(target)) {
        if (config::NOTFOUND_PATH) {
            uintmax_t size = fs::file_size(target);

            std::ifstream file{target};
            std::string result;
            result.resize(size);

            // 3. 파일 전체 내용을 메모리 주소에 직접 읽어오기
            file.read(&result[0], size);

            file.close();

            return result;
        }
        else return std::nullopt;
    }

    uintmax_t size = fs::file_size(target);

    std::ifstream file{target};
    std::string result;
    result.resize(size);

    // 3. 파일 전체 내용을 메모리 주소에 직접 읽어오기
    file.read(&result[0], size);

    file.close();
    
    return result;
}

// WAS 서버 있는 경우 구현 x
std::optional<std::string> forward_to_was(const HttpRequest& request) {
    return std::nullopt;
}

std::optional<std::string> handle_request(const HttpRequest& request) {
    if (request.method == "GET" && ( 
        !config::STATIC_PATH ||
        request.target.substr(0, config::STATIC_PATH->length()) == *config::STATIC_PATH))
            return serve_static_file(request);

    return forward_to_was(request);
}