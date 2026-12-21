# concurrency

## 개요

concurrency는 C++20 표준을 기반으로 개발한 동시성 라이브러리이며, [CX](https://github.com/cx-cpp/cx/blob/main/README.ko.md)에 속합니다. 고정 크기 스레드 풀과 스레드 간 채널을 지원합니다. 스레드 풀은 미리 만든 스레드들이 대기열의 작업을 가져와 실행하는 구조입니다.

현재 개발 초기 단계이며 API가 변경될 수 있습니다.

## 사용 예

```cpp
#include <cx/concurrency.hpp>
#include <cstdio>

namespace concurrency = cx::concurrency;

int main() {
    concurrency::Pool pool(4);
    auto result = pool.submit([] { return 6 * 7; });
    pool.post([] { std::puts("no result needed"); });
    std::printf("%d\n", result.get());
}
```

## 채널

`Channel<T>`는 크기가 정해진 스레드 간 큐입니다. 생산자와 소비자 모두 여러 스레드여도 됩니다.

```cpp
#include <cx/concurrency.hpp>
#include <cstdio>
#include <thread>

namespace concurrency = cx::concurrency;

int main() {
    concurrency::Channel<int> numbers(16);
    std::thread consumer([numbers] {
        while (auto number = numbers.pop()) std::printf("%d\n", *number);
    });
    for (int i = 0; i < 100; ++i) numbers.push(i);
    numbers.close();
    consumer.join();
}
```

## CMake

```cmake
find_package(cx REQUIRED COMPONENTS concurrency)
target_link_libraries(app PRIVATE cx::concurrency)
```

헤더는 `<cx/concurrency.hpp>`입니다.

## API

| 이름 | 설명 |
|---|---|
| `Pool(threads)` | 스레드 풀을 생성합니다. 0이거나 생략하면 이 프로세스가 쓸 수 있는 CPU 수(affinity와 cgroup 제한 반영)를 사용합니다. |
| `submit(작업)` | 작업을 등록하고 결과를 받을 `std::future`를 반환합니다. |
| `post(작업)` | 결과가 필요 없는 작업을 등록합니다. |
| `size()` | 작업 스레드 수를 반환합니다. |

| 이름 | 설명 |
|---|---|
| `Channel<T>(크기)` | 채널을 생성합니다. 크기가 0이면 `std::invalid_argument`를 던집니다. |
| `push(값)` | 값을 넣습니다. 가득 차면 기다립니다. 닫혔으면 `false`를 반환합니다. |
| `try_push(값)` | 기다리지 않습니다. 가득 찼거나 닫혔으면 `false`를 반환합니다. |
| `pop()` | 값을 꺼냅니다. 비어 있으면 기다립니다. 닫히고 남은 값이 없으면 `std::nullopt`를 반환합니다. |
| `try_pop()` | 기다리지 않습니다. 비어 있으면 `std::nullopt`를 반환합니다. |
| `close()` | 더 넣지 못하게 하고 기다리는 스레드를 모두 깨웁니다. |

net 코루틴에서 작업 결과를 기다리는 기능은 net의 [`net::offload`](https://github.com/cx-cpp/net/blob/main/docs/usage/04-http-server.md#블로킹-작업-넘기기-netoffload)가 지원합니다.

## 동작

- `Pool`의 복사본은 같은 작업 스레드를 공유합니다. 값으로 전달합니다.
- 작업은 등록한 순서대로 시작합니다. 완료 순서는 보장하지 않습니다.
- 마지막 복사본이 소멸하면 대기 중인 작업을 모두 실행한 뒤 스레드를 종료합니다.
- 마지막 복사본이 작업 안에서 소멸하면 해당 스레드를 분리(detach)합니다.
- `submit`으로 등록한 작업의 예외는 `std::future::get()`에서 다시 던집니다.
- `post`로 등록한 작업의 예외는 표준 오류에 출력하고 버립니다.

- `Channel`의 복사본은 같은 큐를 공유합니다. 값으로 전달합니다.
- `Channel`을 닫은 뒤에도 남은 값은 꺼낼 수 있습니다.
- `push`와 `try_push`가 `false`를 반환하면 전달한 값은 버려집니다. 이동한 값은 돌려받을 수 없습니다.
- `Channel`은 마지막 복사본이 사라져도 스스로 닫히지 않습니다. 소비자를 끝내려면 `close()`를 호출해야 합니다.

## 제한 사항

- `Pool` 대기열의 크기를 제한하지 않습니다.
- `Channel`은 시간 제한이 있는 대기와 net 코루틴에서의 `co_await`를 지원하지 않습니다.
- 작업 취소와 타임아웃을 지원하지 않습니다.
- 작업 안에서 같은 풀의 다른 작업을 기다리면 교착 상태가 발생할 수 있습니다.
- 분리한 스레드가 프로그램 종료 전에 끝나는 것을 보장하지 않습니다.

## 라이선스

[MIT](LICENSE)
