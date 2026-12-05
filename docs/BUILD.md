# Cài môi trường và build

## 1. Thành phần cần cài (Windows 10/11 x64)

| Công cụ | Phiên bản | Ghi chú |
| --- | --- | --- |
| Visual Studio 2022 | 17.8+ | Workload "Desktop development with C++", có Windows 11 SDK (10.0.22621+) — cần cho C++/WinRT |
| CMake | 3.21+ | Đi kèm VS hoặc cài riêng |
| Ninja | 1.11+ | Đi kèm VS ("C++ CMake tools") |
| Qt | 6.5+ (khuyến nghị 6.8 LTS), bản **MSVC 2022 64-bit** | Qt Online Installer; chỉ cần Qt Base |
| vcpkg | bản mới | `git clone https://github.com/microsoft/vcpkg && .\vcpkg\bootstrap-vcpkg.bat` |
| FFmpeg | 8.x trở lên, bản **LGPL shared** có D3D11VA | `scripts/build.ps1` tự tải bản BtbN; hoặc dùng feature `vcpkg-ffmpeg` |
| NSIS | 3.x | Chỉ khi muốn tạo bộ cài `.exe` |

Thư viện do vcpkg cài theo `vcpkg.json`: libimobiledevice, libusbmuxd, libplist, libimobiledevice-glue, OpenSSL, spdlog.

Để **chạy** easyMirror cần thêm: ứng dụng **Apple Devices** (Microsoft Store) hoặc **iTunes** để có Apple Mobile Device
Support. Không cần để build.

## 2. Build một lệnh

Mở **Developer PowerShell for VS 2022** tại thư mục dự án:

```powershell
powershell -ExecutionPolicy Bypass -File scripts\build.ps1 -QtDir C:\Qt\6.8.1\msvc2022_64
```

Kết quả:

```
build\release\src\app\easyMirror.exe
build\release\easyMirror-<phiên bản>-win64.zip    ← gói portable (giải nén là chạy)
build\release\easyMirror-<phiên bản>-win64.exe    ← bộ cài NSIS (nếu có makensis)
```

## 3. Build thủ công bằng CMake

```powershell
$env:VCPKG_ROOT = "C:\src\vcpkg"
$env:QTDIR      = "C:\Qt\6.8.1\msvc2022_64"
$env:FFMPEG_ROOT = "C:\libs\ffmpeg-n8.1-latest-win64-lgpl-shared-8.1"

cmake --preset windows-release      # vcpkg tự cài dependency ở bước này
cmake --build --preset windows-release
ctest --preset windows-release
cd build\release; cpack -G "ZIP;NSIS"
```

Muốn FFmpeg do vcpkg build (lâu hơn, D3D11VA phụ thuộc cấu hình port):
`cmake --preset windows-release -DVCPKG_MANIFEST_FEATURES=vcpkg-ffmpeg`. Nếu bản FFmpeg không có D3D11VA, easyMirror
tự chuyển sang giải mã phần mềm và trang Hiệu suất hiển thị "FFmpeg software".

## 4. Build bằng Visual Studio

* Cách 1: **File → Open → Folder…** chọn thư mục dự án. VS đọc `CMakePresets.json`, chọn preset `windows-release`.
  Đặt biến môi trường `VCPKG_ROOT`, `QTDIR`, `FFMPEG_ROOT` trước khi mở VS (hoặc trong `CMakeUserPresets.json`).
* Cách 2: tạo solution: `cmake --preset vs2022` rồi mở `build\vs2022\easyMirror.sln`, đặt `easyMirror` làm Startup Project.

Tùy chọn CMake:

| Tùy chọn | Mặc định | Ý nghĩa |
| --- | --- | --- |
| `PCM_BUILD_APP` | ON trên Windows | Build ứng dụng (tắt để chỉ build lõi + test trên mọi OS) |
| `PCM_BUILD_TESTS` | ON | Unit test lõi |
| `PCM_ENABLE_WINRT_BLE` | ON | Backend Bluetooth của PC (C++/WinRT) |
| `PCM_WARNINGS_AS_ERRORS` | OFF | Coi cảnh báo là lỗi |
| `PCM_FFMPEG_ROOT` | — | Thư mục FFmpeg dựng sẵn |

## 5. Lõi và công cụ trên Linux/macOS

```bash
cmake --preset core-only && cmake --build --preset core-only && ctest --preset core
# kiểm tra giao thức với iPhone giả lập:
ffmpeg -f lavfi -i testsrc2=size=1170x2532:rate=60 -t 5 -c:v libx264 -tune zerolatency -bf 0 -g 120 -pix_fmt yuv420p t.h264
python3 tools/fake_device.py t.h264 --once &
./build/core/pcm_probe 127.0.0.1 41720 3 dump.h264 && ffprobe dump.h264
```

## 6. Chạy easyMirror với nguồn giả lập (không cần iPhone)

```powershell
python tools\fake_device.py t.h264 --width 1170 --height 2532
build\release\src\app\easyMirror.exe --fake-device 127.0.0.1:41720
```

## 7. CI (GitHub Actions)

| Workflow | Kết quả |
| --- | --- |
| `windows.yml` | Unit test (Linux, ASan/UBSan), kiểm tra giao thức end-to-end, `easyMirror.exe`, gói portable ZIP, bộ cài NSIS; gắn vào Release khi push tag `v*` |
| `ios-companion.yml` | Build easyMirror trên macOS, xuất `.ipa` chưa ký |
| `firmware.yml` | Build firmware bridge ESP32-S3 (`firmware.bin`) |

## 8. Ứng dụng iOS và firmware

* easyMirror: [ios-companion/README.md](../ios-companion/README.md).
* Bridge BLE HID: [INPUT_GUIDE.md §2](INPUT_GUIDE.md#2-chuẩn-bị-phần-cứng-điều-khiển).

## 9. Bố cục gói cài đặt

```
easyMirror\
  bin\easyMirror.exe, Qt6*.dll, platforms\, styles\, avcodec-61.dll, avutil-59.dll,
      imobiledevice*.dll, plist*.dll, usbmuxd*.dll, libssl*.dll, libcrypto*.dll, profiles\
  docs\, README.md, LICENSE, THIRD_PARTY_NOTICES.md
```

Dữ liệu người dùng: cài đặt và profile ở `%APPDATA%\easyMirror`, log ở `%LOCALAPPDATA%\easyMirror\logs`, crash dump ở
`%LOCALAPPDATA%\easyMirror\crash`, ảnh chụp ở `Pictures\easyMirror`.
