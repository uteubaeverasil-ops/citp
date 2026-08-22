# citp

A lightweight, dependency-free ANSI C utility for converting JPEG images to PDF. Designed for Linux environments.

## Features

- **Zero Dependencies:** Written in pure ANSI C without heavy external libraries.
- **Fast & Lightweight:** Consumes minimal memory and compiles in a fraction of a second.
- **CLI Friendly:** Easily integrates into scripts and Unix pipelines.

## Getting Started

### Prerequisites

You need a standard C compiler (like `gcc`) and `make` (optional).

### Building from Source

Clone the repository and compile the utility natively using `gcc`:

```bash
git clone [https://github.com/uteubaeverasil.ops/citp.git](https://github.com/uteubaeverasil.ops/citp.git)
cd citp
gcc -O2 citp-arm64.c -o citp
```

Or you can download the binary from github for arm64 * will be released soon for x86_64!*
