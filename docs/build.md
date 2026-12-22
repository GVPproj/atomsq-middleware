# Build the app and DMG

On a Mac, install current Apple Command Line Tools (`xcode-select --install`) or Xcode for Git, C++20, Swift and the macOS SDK. You'll also need CMake 3.20 or newer and Ninja. With Homebrew, run `brew install cmake ninja`.

From a fresh clone, run these commands in the repository root. The tests don't need a controller or a DAW.

```sh
cmake -S . -B build-release -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DSQ_BUILD_APP=ON -DCMAKE_OSX_DEPLOYMENT_TARGET=13.0 \
  '-DCMAKE_OSX_ARCHITECTURES=arm64;x86_64'
cmake --build build-release
ctest --test-dir build-release --output-on-failure
cmake --build build-release --target sq-dmg
```

This builds `build-release/app/ATOM SQ Middleware.app` and `build-release/ATOM SQ Middleware.dmg` for Apple silicon and Intel. [Play your first chord](testing.md#play-on-macos) or see the [CLI and portable build guide](cli.md).
