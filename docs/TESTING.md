# Kiểm thử và tiêu chí nghiệm thu

## 1. Kiểm thử tự động (đã có)

| Bộ test | Phạm vi | Chạy ở |
| --- | --- | --- |
| `pcm_core_tests` (25 test) | Giao thức (khung, phân mảnh, payload, lỗi), Annex-B H.264/HEVC, hàng đợi khung, đồng bộ đồng hồ, mã phím Windows→HID, giao thức bridge, con trỏ AssistiveTouch, bàn phím 6KRO, toàn bộ kiểu Key Mapping | Linux (GCC + ASan/UBSan, Clang `-Werror`), Windows (MSVC) |
| Tương thích firmware | Report map của firmware trùng byte với PC; bộ giải mã firmware nhận frame của PC và ngược lại | như trên |
| Liên thông giao thức | `fake_device.py` (vai iPhone) ↔ `pcm_probe` (vai PC) với luồng H.264 thật; `ffprobe` giải mã lại toàn bộ khung đã nhận | CI Linux |

## 2. Kiểm thử trên thiết bị thật (cần thực hiện)

Ghi kết quả vào bảng; mỗi mục ghi model iPhone, phiên bản iOS, cáp, máy tính, GPU.

| # | Kịch bản | Cách làm | Đạt khi |
| --- | --- | --- | --- |
| T1 | Nhận diện | Cắm/rút 10 lần, cả Lightning và USB-C | Trang Thiết bị cập nhật ≤ 2 s mỗi lần |
| T2 | Ghép nối | iPhone chưa tin cậy; thử cả "Không tin cậy" | Trạng thái đúng từng bước; chọn lại được |
| T3 | Thông tin | So sánh với Cài đặt → Giới thiệu | Tên, model, iOS, pin khớp |
| T4 | Phản chiếu | Bắt đầu phát, 30 và 60 FPS, H.264 và HEVC | Hình liên tục, đúng tỉ lệ |
| T5 | Xoay | Mở app hỗ trợ ngang (Ảnh, YouTube) | Tự xoay đúng; nút Xoay bù được nếu một kiểu máy báo hướng ngược |
| T6 | Kết nối lại | Rút cáp 5 s rồi cắm lại; dừng/bắt đầu phát | Tự phát lại không cần thao tác trên PC |
| T7 | Ổn định | Phát liên tục 2 giờ, ghi log | Không crash, RAM không tăng dần, độ trễ không tăng dần |
| T8 | Hiệu năng | Đọc trang Hiệu suất; đo chạm→hình | Ghi FPS, độ trễ trung bình/p95, CPU, RAM |
| T9 | Chuột | Chạm, kéo, cuộn, chuột phải ở 20 vị trí | Lệch < 10 point sau hiệu chỉnh |
| T10 | Bàn phím | Gõ trong Ghi chú, Ctrl+C/V, phím mũi tên | Đúng ký tự; Shift hoạt động (chế độ Chỉ bàn phím nếu cần) |
| T11 | Key Mapping | Profile MOBA mẫu trong một game | Phím kích hoạt đúng điểm; cảnh báo khi vượt số điểm chạm |
| T12 | Đóng gói | Cài từ bộ cài trên máy sạch có Apple Devices; chạy bản portable | Chạy được, không thiếu DLL |

## 3. Đối chiếu tiêu chí nghiệm thu

| Tiêu chí | Đáp ứng bằng | Trạng thái |
| --- | --- | --- |
| PC nhận diện iPhone qua cáp | `DeviceManager` (usbmuxd events + quét) | Đã cài đặt, cần T1 |
| Đọc thông tin thiết bị | lockdownd | Đã cài đặt, cần T3 |
| Hiển thị màn hình thời gian thực | PCM Companion + StreamSession + D3D11VA + D3D11 | Đã cài đặt; đường giao thức/giải mã đã kiểm bằng giả lập; cần T4 |
| Ổn định trong thời gian dài | Hàng đợi có giới hạn, tự kết nối lại, back-pressure hai đầu, log xoay vòng | Cần T7 |
| Chuột và bàn phím cho thao tác iOS hỗ trợ | Bridge BLE HID / Bluetooth PC / WDA | Đã cài đặt, cần T9–T10 |
| Key Mapping nếu có phương thức chạm khả thi | MappingEngine + trình chỉnh + profile JSON | Đã cài đặt (giới hạn 1 con trỏ với HID), cần T11 |
| Độ trễ đo đạc và tối ưu thực tế | Đo liên tục + đo chạm→hình + tự điều chỉnh | Công cụ đo đã có; số liệu cần T8 |
| Chạy độc lập bằng bộ cài hoặc portable | CPack ZIP + NSIS, CI | Cần T12 |
