
# 기술 스택
C++

# 프로젝트 설명
C++ 웹서버

static 파일을 전달하는 웹서버다. http/1.1 프로토콜을 사용한다.

# 아키텍쳐

```mermaid
flowchart TD
    Client["클라이언트"]

    subgraph Main["메인 스레드 · SessionManager"]
        Listen["리스닝 소켓"]
        Accept["accept4"]
        Ring["이벤트 리스너"]
        Dispatch["읽기 이벤트<br/>작업을 스레드 풀에 등록"]
        Complete["완료 큐에서 워커 결과 확인"]
        Rearm["소켓 감시 등록<br/>연결 만료 시각 갱신"]
        Close["세션 제거"]
    end

    subgraph Pool["스레드 풀"]
        Worker["HTTP 요청 읽기"]
        Handle["응답 생성"]
        Queue["완료 큐에 추가<br/>eventfd로 메인 스레드 깨우기"]
    end

    Client -->|"TCP 연결"| Listen
    Listen -->|"새 연결 이벤트"| Ring
    Ring -->|"리스닝 소켓 이벤트"| Accept
    Accept -->|"클라이언트 소켓 등록"| Ring
    Client -->|"HTTP 요청"| Ring
    Ring -->|"읽기 이벤트"| Dispatch
    Dispatch --> Worker
    Worker -->|"요청 수신"| Handle
    Handle -->|"HTTP 응답"| Client
    Handle --> Queue
    Worker -->|"EOF 또는 수신 실패"| Queue
    Queue -->|"eventfd 쓰기"| Ring
    Ring -->|"eventfd 이벤트"| Complete
    Complete -->|"연결 유지"| Rearm --> Ring
    Complete -->|"수신 실패"| Close
```


# 프로젝트 실행 방법
1. git clone https://github.com/100050/my_web_server.git 
2. ./init.sh
3. config.h 설정
4. make
5. sudo ./main > /dev/null


# 문제 해결 및 성능 개선

## 언더플로우 발생 해결
요청을 받는 과정속에서 아래와 같은 방식으로 처리를 했다.

```c++
std::string request;
char buffer[4096] = {0};
ssize_t n = 0;
ssize_t offset = 0;

while (request.find("\r\n\r\n", offset) == std::string::npos) {
    n = read(new_socket, buffer, 4096);
    if (n < 0) std::cerr << "read 실패" << std::endl;
    
    offset = std::max(0ul, request.size() - 4);
    request.append(buffer, n);
}
```

그랬더니 request.size() - 4의 결과가 음수가 될 때 타입이 unsigned로 되면서 언더플로우가 발생해 너무 큰 수가 offset에 들어가서 request.find에서 에러가 났다. 
```c++
std::max(0l, static_cast<ssize_t>(request.size()) - 3);
```
위와 같이 처리해주었다.

## 소켓을 다시 이벤트 리스너에 등록
이벤트 리스너에서 소켓을 감시하다가 요청이 들어왔을 때 이벤트 리스너에서 제거를 한다. 그리고 요청을 다 처리한 뒤에 해당 소켓을 이벤트 리스너에 등록을 해주어야 했다. 그러한 소켓을 completions에 저장해놓고 wake_fd를 사용해 메인 쓰레드에 요청을 보낸다. 그러면 메인 쓰레드에서 해당 요청을 받아 다시 이벤트 리스너에 등록을 해준다.
여기서 completions이 배열이다 보니 모든 구간에 lock을 설정하면 쓰레드 처리가 늦어져 한정된 쓰레드를 오래 잡게 되어 있었다. 근데 배열 자체를 tmp에 저장하고 tmp에서 for문을 수행하면 O(1)의 시간만 소비한다.

```c++
{
    std::lock_guard lock{mtx};
    tmp.swap(completions);
}
```