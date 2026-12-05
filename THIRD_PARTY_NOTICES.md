# Thành phần bên thứ ba

Mã nguồn easyMirror phát hành theo giấy phép MIT. Các thành phần dưới đây giữ giấy phép riêng. Bản phân phối Windows
liên kết **động** (DLL) với mọi thư viện LGPL, nên người dùng có thể thay DLL bằng bản tự build.

| Thành phần | Dùng cho | Giấy phép | Mã nguồn |
| --- | --- | --- | --- |
| Qt 6 (Core, Gui, Widgets, Network) | Giao diện | LGPL-3.0 | https://code.qt.io |
| FFmpeg (libavcodec, libavutil) | Giải mã H.264/HEVC, D3D11VA | LGPL-2.1+ (bản build không bật thành phần GPL) | https://ffmpeg.org |
| libimobiledevice | Giao tiếp lockdownd, kết nối cổng thiết bị | LGPL-2.1 | https://libimobiledevice.org |
| libusbmuxd | Kết nối tới usbmuxd | LGPL-2.1 | https://github.com/libimobiledevice/libusbmuxd |
| libplist | Đọc Property List của Apple | LGPL-2.1 | https://github.com/libimobiledevice/libplist |
| libimobiledevice-glue | Tiện ích nội bộ của libimobiledevice | LGPL-2.1 | https://github.com/libimobiledevice/libimobiledevice-glue |
| OpenSSL | TLS cho phiên lockdown (phụ thuộc của libimobiledevice) | Apache-2.0 | https://openssl.org |
| spdlog / fmt | Ghi log | MIT | https://github.com/gabime/spdlog |
| NimBLE-Arduino (firmware) | BLE HID trên ESP32-S3 | Apache-2.0 | https://github.com/h2zero/NimBLE-Arduino |

## Thành phần của Apple — không phân phối kèm

**Apple Mobile Device Support / Apple Mobile Device Service** (đi kèm ứng dụng "Apple Devices" trên Microsoft Store
hoặc iTunes cho Windows) cung cấp driver USB và dịch vụ `usbmuxd` trên Windows. Giấy phép của Apple không cho phép
đóng gói lại thành phần này, nên bộ cài easyMirror **không** chứa nó. Người dùng tự cài từ Apple/Microsoft Store.
easyMirror chỉ kiểm tra sự có mặt của dịch vụ và hướng dẫn cài đặt.

## Nghĩa vụ khi phân phối lại bản build

1. Giữ nguyên tệp này và `LICENSE` trong gói.
2. Với Qt và FFmpeg (LGPL): ghi rõ phiên bản, cung cấp đường dẫn mã nguồn tương ứng, không ngăn người dùng thay DLL.
3. Không dùng bản FFmpeg có `--enable-gpl` hoặc `--enable-nonfree` nếu muốn giữ toàn bộ gói ở mức tương thích LGPL.
