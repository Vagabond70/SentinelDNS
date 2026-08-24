# Development setup

Requirements: CMake 3.20+, a C++20 compiler, Ninja (for the preset), and Python 3. No package installation is required for the bootstrap.

Run the commands in the README. If Ninja is unavailable, use `cmake -S . -B build` and then `cmake --build build`; `ctest --test-dir build --output-on-failure` runs C++ tests. `scripts/validate_openapi.py` checks the local contract structure without third-party dependencies.

Use `config/example.yaml` as the documented shape only. Copy it to an ignored `config/local.yaml` for local experiments and never place credentials in it.
