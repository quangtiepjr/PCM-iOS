## Có gì mới trong 0.11.0

* **Đổi tên thành easyMirror**, cả app Windows và app iPhone, dùng chung một biểu tượng. Cài đặt của bản PCM-iOS cũ được
  chép sang tự động. App iPhone có bundle ID mới: xóa app cũ (PCM Companion) rồi cài `easyMirror-unsigned.ipa`.
* **Nhập cấu hình phím từ BlueStacks (.cfg), LDPlayer (.kmp), QtScrcpy (.json)**, tự đổi vị trí nút sang màn iPhone,
  kích hoạt và chơi luôn. Có thể kéo thả tệp vào trang Key Mapping.
* **Độ nhạy camera X/Y riêng**, đảo trục Y, chế độ "chỉ khi khóa chuột" / "chỉ khi chuột tự do" cho từng nút, **giữ chuột
  phải để xoay camera** khi chuột tự do (bắt chuột thô, con trỏ không chạy ra ngoài cửa sổ), nút menu tự thoát chế độ bắn.
* Cài đặt, Bàn phím & chuột và Key Mapping **lưu ngay khi chỉnh**, bỏ nút Áp dụng/Lưu.
* Thanh công cụ Phản chiếu chỉ còn biểu tượng, rê chuột để xem chức năng và phím tắt.
* Trang **Phím tắt** mới, phân loại theo chức năng, kèm phím của profile game đang dùng. "Giới thiệu & Credits" chuyển
  xuống cuối thanh bên.
* Giao diện **Liquid Glass** (sáng và tối) trong Cài đặt → Giao diện.

## Tải về

| File | Dùng cho |
| --- | --- |
| `easyMirror-<phiên bản>-win64.exe` | Bộ cài Windows 10/11 x64 (tạo shortcut Start Menu và Desktop, có gỡ cài đặt). |
| `easyMirror-<phiên bản>-win64.zip` | Bản portable. Giải nén rồi chạy `bin\easyMirror.exe`, không cần cài. |
| `easyMirror-unsigned.ipa` | Ứng dụng đồng hành trên iPhone (bắt buộc để lấy hình). Chưa ký, phải ký bằng Apple ID của bạn khi cài. |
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

* Chỉ cắm cáp thì không lấy được hình và không điều khiển được iPhone chưa jailbreak. Hình đi qua easyMirror
  (ReplayKit, người dùng phải bấm "Bắt đầu phát"). Điều khiển đi qua bridge Bluetooth HID (AssistiveTouch) hoặc
  WebDriverAgent.
* Nội dung có DRM (phim trên app xem phim) hiện màn hình đen.
* Bluetooth HID chỉ có một con trỏ nên Key Mapping không chạy nhiều điểm chạm thật cùng lúc.

Windows SmartScreen có thể cảnh báo vì file chưa ký số. Chọn **More info → Run anyway** nếu bạn tin nguồn tải.
