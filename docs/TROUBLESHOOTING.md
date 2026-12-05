# Xử lý sự cố, log và báo lỗi

## Log và dữ liệu chẩn đoán

| Nội dung | Vị trí |
| --- | --- |
| Log (xoay vòng 5 × 5 MB) | `%LOCALAPPDATA%\easyMirror\logs\easymirror.log` — Cài đặt → **Mở thư mục log** |
| Log trong ứng dụng | Cài đặt → Nâng cao → khung log → **Tải lại log** |
| Log chi tiết | Cài đặt → bật **Ghi log chi tiết**, hoặc chạy `easyMirror.exe --verbose` |
| Crash dump | `%LOCALAPPDATA%\easyMirror\crash\*.dmp` (mở bằng Visual Studio/WinDbg với file .pdb cùng bản build) |
| Gói báo lỗi | Cài đặt → **Sao chép thông tin chẩn đoán** → dán vào issue |

Mỗi dòng log có module: `device`, `stream`, `decode`, `render`, `input`, `hid-bridge`, `win-ble`, `wda`, `perf`, `app`, `crash`.

## Sự cố thường gặp

| Hiện tượng | Kiểm tra | Cách xử lý |
| --- | --- | --- |
| "Thiếu thành phần Apple" | services.msc → Apple Mobile Device Service | Cài Apple Devices/iTunes; Startup = Automatic; Start; tắt phần mềm diệt virus chặn cổng 27015 |
| Không thấy iPhone | Windows có nhận "Apple iPhone" trong Device Manager không | Đổi cáp/cổng; mở khóa iPhone; cài lại Apple Devices |
| Kẹt "Chạm Tin cậy" | Hộp thoại trên iPhone | Mở khóa; nếu đã chọn "Không tin cậy": Cài đặt → Cài đặt chung → Chuyển hoặc đặt lại → Đặt lại → **Đặt lại Vị trí & Quyền riêng tư**, rồi cắm lại |
| "Đang chờ easyMirror" mãi | Thanh ghi màn hình trên iPhone có hiện không | Bắt đầu phát lại; kiểm tra cổng trùng nhau; log `stream` |
| Lỗi giải mã, khung vỡ | Trang Hiệu suất: "Lỗi giải mã" tăng | Tự xin keyframe; nếu kéo dài: tắt "Giải mã bằng GPU", cập nhật driver GPU, thử H.264 |
| Đen hoàn toàn khi xem phim | Ứng dụng có DRM | Giới hạn của iOS, không khắc phục được |
| Giật, độ trễ tăng | Bỏ khung (hàng đợi), CPU/GPU | Bật Tự điều chỉnh; giảm bitrate/độ phân giải; cổng USB khác (tránh hub) |
| "Không khởi tạo được Direct3D 11" | Driver GPU, Remote Desktop | Cập nhật driver; không chạy qua RDP cũ |
| Bridge "Không tìm thấy" | Device Manager → Ports (COM & LPT) | Cáp có dữ liệu; nạp lại firmware; chọn cổng thủ công |
| Bridge sẵn sàng nhưng không điều khiển | iPhone → Bluetooth: "easyMirror HID" đã kết nối? AssistiveTouch bật? | Quên thiết bị rồi ghép nối lại |
| Click bị lệch | Tốc độ theo dõi AssistiveTouch có đổi không | Hiệu chỉnh lại; đặt "Về góc sau mỗi N lần chạm" |
| Chữ hoa thành chữ thường | iOS bỏ Shift với phụ kiện vừa chuột vừa bàn phím | Bridge chế độ "Chỉ bàn phím", hoặc Gửi văn bản |
| WDA không kết nối | `http://<iphone>:8100/status` qua tunnel | WDA chưa chạy hoặc hết hạn chữ ký (Apple ID miễn phí: 7 ngày) |

## Công cụ dòng lệnh hữu ích

```powershell
idevice_id -l                    # liệt kê UDID qua usbmuxd (bộ công cụ libimobiledevice)
ideviceinfo -k ProductVersion    # đọc một giá trị lockdown
idevicepair validate             # kiểm tra ghép nối
iproxy 41720 41720               # chuyển cổng iPhone ra localhost, rồi:
pcm_probe 127.0.0.1 41720 5      # kiểm tra luồng easyMirror mà không cần mở easyMirror
```
