# Galaxy S26 Ultra inference reference

[Model card and download instructions](../cards/s26-npu.md) · [Runtime file hashes](../s26-manifest.json)

These are the model-facing parts of the Swift 2.0.22 implementation. You can study the tensor transfers and build the worker independently. A host application must supply audio, voice activity decisions, process management, the device runtime and a caption display.

| Source | Responsibility |
| --- | --- |
| [swift_large_frontend.hpp](swift_large_frontend.hpp) | Transform signed mono PCM into the input features expected by the encoder |
| [swift_large.cpp](swift_large.cpp) | Load the QNN contexts, transfer cached attention tensors, decode tokens and return alignment data |
| [LargeWindows.java](LargeWindows.java) | Group 16 kHz audio frames into live windows with prior context and nonoverlapping caption ownership |
| [LargeAlignment.java](LargeAlignment.java) | Decode token text, estimate word positions and suppress overlap between adjacent captions |

## Rebuild the native worker

The reference build used Android NDK r28c on Windows and Qualcomm AI Runtime 2.51.0.260929. Obtain these separately. Set `ANDROID_NDK_HOME` to the NDK directory and `QNN_SDK_ROOT` to the directory containing `include/QNN` and `lib/aarch64-android`. Run in this directory with PowerShell.

```powershell
$compiler = Join-Path $env:ANDROID_NDK_HOME 'toolchains/llvm/prebuilt/windows-x86_64/bin/clang++.exe'
& $compiler --target=aarch64-linux-android29 -std=c++17 -O3 -ffp-contract=off -Wall -Wextra `
  -I "$env:QNN_SDK_ROOT/include/QNN" -L "$env:QNN_SDK_ROOT/lib/aarch64-android" `
  '-Wl,-z,max-page-size=16384' '-Wl,-z,relro,-z,now' -fstack-protector-strong `
  -D_FORTIFY_SOURCE=2 '-Wl,-s' swift_large.cpp -lQnnHtp -lQnnSystem -ldl `
  -static-libstdc++ -o libswift_large.so
Get-FileHash libswift_large.so -Algorithm SHA256
javac -encoding UTF-8 -d classes LargeAlignment.java LargeWindows.java
```

The release check produced SHA-256 `a2a98ea793c7810dc9436d466e261311a9aed61d3b8c6dddefddb8bba6fabf34`, matching the worker extracted from the Android 2.0.22 arm64 APK. Compiler or SDK differences can change the binary. Keep floating-point contraction off in the frontend.

## Host protocol

Despite its Android packaging name, `libswift_large.so` runs as a child process. Pass the verified model directory as its only argument. Swift makes the native libraries available through the library search path and exposes the DSP libraries through `ADSP_LIBRARY_PATH`. The runtime uses libQnnHtp, libQnnSystem, the v81 stub and skeleton, and the phone’s vendor RPC service.

1. Wait for the little-endian 32-bit ready value `0x3147524c`. Standard output carries binary responses. Keep diagnostic logging separate.
2. Send a little-endian 32-bit sample count followed by that many little-endian signed 16-bit mono samples at 16 kHz. Use 320 to 480,000 samples. A count of zero ends the stream. The optional performance request flags in bits 20 and 21 can both stay clear.
3. Read the 32-bit token count N, then N 32-bit token IDs. A valid response has 5 to 200 IDs. Read exactly `(N - 4) * 18000` alignment bytes before sending another window. Each row has six heads and 1,500 positions per head, with two bytes per value.
4. Initialize LargeAlignment from alignment.bin. For a single clip with no previous context, call `accept(0, 0, 0, sampleCount, ids, map)`. Check the result status before using the committed text. For live speech, keep sample positions in chronological order and reset state between recordings.

The complete app adds timeouts, memory and thermal checks, and bounded retries for incomplete or repeated phrases. A one-window experiment therefore will not reproduce the complete phone replay by itself.
