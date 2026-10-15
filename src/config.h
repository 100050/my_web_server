#pragma once
#include <string_view>
#include <optional>

namespace config {
    constexpr std::string_view IP{"127.0.0.1"};
    constexpr int PORT{8080}; 
    constexpr int BACKLOG{1024}; /** listen에서 큐에 넣을 수 있는 최대 요청 수 */

    constexpr size_t THREAD_NUM{3};
    constexpr int TIMEOUT{5000}; /** connection이 끊길 때까지 시간 */
    constexpr std::optional<int> CACHE_MAX_AGE{3600};
    constexpr size_t EVENTS_SIZE{256};
    
    constexpr std::optional<std::string_view> NOTFOUND_PATH{}; /** 404인 경우 보낼 html 경로 */
    constexpr std::optional<std::string_view> STATIC_PATH{"/static/"}; /** 정적 파일 경로, 빈 문자열인 경우 정적 파일 처리 안함 */
}