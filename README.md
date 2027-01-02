<h1 align="center"><strong>Ticker</strong></h1>

Ticker is a lightweight coroutine runtime for C inspired by the event-driven model of Node.js. Its event loop handles nonblocking I/O and timers, while stackless coroutines from [CMACS](https://github.com/ArcanusNEO/cmacs) provide sequential control flow for asynchronous operations.

## Requirements

- GCC or Clang with GNU C extensions
- Standard build tools, plus `wget` for fetching external dependencies
- Linux with `io_uring`, or a `kqueue` platform

## Build

```sh
make bootstrap
make
```

`make bootstrap` prepares the dependencies, downloading them with `wget` when missing and building them from source where needed. You can also provide dependency files yourself to avoid network access. `make` then builds `./main`.

## Run

```sh
./main <ip> <port>
# ./main 127.0.0.1 7777
# ./main :: 80
```

## Layout

| File | Purpose |
| --- | --- |
| `ticker.h` `ticker.c` | Event loop, coroutine scheduling and backend selection |
| `ticker/io_uring.inc` `ticker/kqueue.inc` | Platform-specific I/O backends |
| `ticker/srq.h` `ticker/timer.h` | Shared request dispatch and timer management |
| `corelib.h` `corelib.c` | Platform-independent core functions |
| `syslib.h` `syslib.c` | Coroutine-friendly I/O and timing primitives |
| `Makefile` | Build rules and scripts |
| `.clang-format` | Formatting rules |
| `main.c` `server.h` `server.c` | TCP echo example |

## Notes

- The event loop runs on a single thread and does not scale across CPU cores
- Support for concurrent reads or writes on the same descriptor is implementation-defined
- See `LICENSE` for licensing terms
