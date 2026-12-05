## Tải về

| File | Dùng cho |
| --- | --- |
| `PCM-iOS-<phiên bản>-win64.exe` | Bộ cài Windows 10/11 x64 (tạo shortcut Start Menu và Desktop, có gỡ cài đặt). |
| `PCM-iOS-<phiên bản>-win64.zip` | Bản portable. Giải nén rồi chạy `bin\PCM-iOS.exe`, không cần cài. |
| `PCMCompanion-unsigned.ipa` | Ứng dụng đồng hành trên iPhone (bắt buộc để lấy hình). Chưa ký, phải ký bằng Apple ID của bạn khi cài. |
| `hid-bridge-esp32s3.bin`, `hid-bridge-xiao_esp32s3.bin` | Firmware cho bridge ESP32-S3 (tùy chọn, để điều khiển iPhone bằng chuột/bàn phím). Nạp ở địa chỉ `0x0` bằng trình duyệt, xem [INPUT_GUIDE.md §2.1](https://github.com/quangtiepjr/PCM-iOS/blob/main/docs/INPUT_GUIDE.md). |

## Cần có

* Windows 10/11 64-bit, card đồ họa hỗ trợ Direct3D 11.
* **Apple Devices** (Microsoft Store) hoặc **iTunes** để có driver USB của Apple.
* iPhone iOS 18 trở lên, cáp có truyền dữ liệu.

## Bắt đầu

Làm theo [docs/FIRST_CONNECTION.md](https://github.com/quangtiepjr/PCM-iOS/blob/main/docs/FIRST_CONNECTION.md)
(khoảng 10 phút lần đầu). Hướng dẫn chuột/bàn phím và Key Mapping:
[docs/INPUT_GUIDE.md](https://github.com/quangtiepjr/PCM-iOS/blob/main/docs/INPUT_GUIDE.md).

## Giới hạn do chính sách của Apple

* Chỉ cắm cáp thì không lấy được hình và không điều khiển được iPhone chưa jailbreak. Hình đi qua PCM Companion
  (ReplayKit, người dùng phải bấm "Bắt đầu phát"). Điều khiển đi qua bridge Bluetooth HID (AssistiveTouch) hoặc
  WebDriverAgent.
* Nội dung có DRM (phim trên app xem phim) hiện màn hình đen.
* Bluetooth HID chỉ có một con trỏ nên Key Mapping không chạy nhiều điểm chạm thật cùng lúc.

Windows SmartScreen có thể cảnh báo vì file chưa ký số. Chọn **More info → Run anyway** nếu bạn tin nguồn tải.
