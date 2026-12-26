<h1 align="center"><strong>Ticker</strong></h1>

Ticker is a single-threaded asynchronous runtime built on stackless coroutines from [`cmacs.h`](https://github.com/ArcanusNEO/cmacs). It provides a small event loop, coroutine-friendly I/O and timing primitives, and a TCP echo example. The bundled I/O backend targets Linux `io_uring`.

## Requirements

- GCC/Clang with GNU C extensions and a working C toolchain
- Standard build tools, plus `wget` for fetching external dependencies
- Linux with `io_uring` for the bundled backend

## Build

```sh
make bootstrap
make
```

`make bootstrap` prepares the dependencies, downloading them with `wget` when missing and building them from source where needed. You can also provide dependency files yourself to avoid network access. `make` then builds `./main`.

## Run

```sh
./main <ip> <port>
```

`<ip>` must be a numeric IPv4 or IPv6 address:

```sh
./main 127.0.0.1 7777
./main :: 80
```

The program is a simple TCP echo server and serves as a usage example of the runtime.

## Layout

| File | Purpose |
| --- | --- |
| `ticker.h` `ticker.c` | Event loop and coroutine scheduler |
| `syslib.h` `syslib.c` | Coroutine-friendly I/O and timing primitives |
| `corelib.h` `corelib.c` | Platform-independent core functions |
| `server.h` `server.c` `main.c` | TCP echo example |
| `Makefile` | Build rules and scripts |
| `.clang-format` | Formatting rules |

## Notes

- The event loop runs on a single thread and does not scale across CPU cores.
- See `LICENSE` for licensing terms.
