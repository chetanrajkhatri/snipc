# Contributing to SnipC

Thank you for your interest in contributing to **SnipC**!

## Development Setup

### Prerequisites
- A C11-compatible compiler (`gcc`, `clang`, or MSVC `cl`)
- `make` (Linux/macOS) or `build.bat` (Windows)

### Build & Run
```bash
# Linux / macOS
make
./snipc 8080
```

```powershell
# Windows
.\build.bat
.\snipc.exe 8080
```

### Run Unit Tests
```bash
make test
```

## Coding Guidelines
- Target **C11** with strict warnings (`-std=c11 -Wall -Wextra -Wpedantic -O2`).
- Keep zero external dependencies (standard library + Winsock2 on Windows / POSIX sockets).
- Validate and sanitize all user-supplied inputs (`url`, `slug`, `Host`, timestamps, text fields).
- Add or update unit tests in `tests/test_snipc.c` for any bug fix or new helper.

## Pull Request Process
1. Create a feature or fix branch from `main` (e.g., `fix/short-description` or `feat/short-description`).
2. Keep commits focused with clear, descriptive messages.
3. Ensure `make` and `make test` pass cleanly.
4. Open a Pull Request describing the problem, your changes, and how you tested them.
