# Bảo mật và quyền riêng tư

## Nguyên tắc

1. **Không jailbreak, không sửa iOS.** easyMirror chỉ dùng lockdownd (như iTunes/Finder), ReplayKit, Bluetooth HID chuẩn và
   XCUITest. Không dùng libirecovery, không cài/gỡ ứng dụng, không khởi động lại hay khôi phục máy.
2. **Hình ảnh chỉ đi qua cáp.** easyMirror mở cổng trên **loopback** (127.0.0.1) của iPhone; chỉ usbmuxd trên máy tính
   đã được tin cậy mới tới được. Không mở cổng trên Wi-Fi hay di động, không gửi gì ra Internet.
3. **Người dùng kiểm soát.** iOS bắt buộc bạn tự bấm "Bắt đầu phát" và hiển thị chỉ báo ghi màn hình suốt phiên.
   Điều khiển bằng Bluetooth cần bạn tự ghép nối và tự bật AssistiveTouch.

## Dữ liệu thiết bị

| Dữ liệu | Đọc? | Lưu? |
| --- | --- | --- |
| Tên thiết bị, model, phiên bản iOS, độ phân giải, pin | Có (để hiển thị) | Không (chỉ trong bộ nhớ) |
| UDID | Có (để chọn thiết bị qua usbmuxd) | Không; hiển thị dạng rút gọn `xxxxxxxx…xxxx`, log cũng rút gọn |
| Số serial, IMEI, số điện thoại, Apple ID, vị trí, danh bạ… | **Không truy vấn** | — |
| Pair record (khóa ghép nối) | Do Apple Mobile Device Service quản lý | easyMirror không đọc, không sao chép, không lưu |
| Hình ảnh màn hình | Giải mã để hiển thị | Không, trừ khi bạn bấm Chụp (lưu vào Pictures\easyMirror) |

Tệp `settings.ini` chỉ chứa tùy chọn giao diện, luồng và điều khiển. Gói "Sao chép thông tin chẩn đoán" chỉ gồm phiên bản,
trạng thái dịch vụ, cấu hình luồng và log gần đây (UDID đã rút gọn).

## Ghép nối an toàn

* Ghép nối dùng cơ chế lockdown chuẩn của Apple: iPhone phải được mở khóa và người dùng chạm "Tin cậy".
* "Không tin cậy" được tôn trọng: easyMirror dừng thử lại tự động, chỉ hỏi lại khi bạn bấm nút Ghép nối.
* Bridge BLE dùng LE Secure Connections + bonding. Để xoá ghép nối: iPhone → Bluetooth → Quên thiết bị này.

## Thông báo khi bị giới hạn

Mọi giới hạn do chính sách của Apple được hiển thị trong giao diện thay vì thất bại âm thầm: thiếu dịch vụ Apple, chưa tin
cậy, chưa bắt đầu phát, nội dung DRM hiện màu đen, backend chỉ có một điểm chạm, WDA cần Developer Mode.
