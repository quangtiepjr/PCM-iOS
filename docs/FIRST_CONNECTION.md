# Kết nối iPhone lần đầu

Thời gian: khoảng 10 phút cho lần đầu, các lần sau chỉ cần cắm cáp và bấm "Bắt đầu phát" trên iPhone.

## Bước 1 — Cài thành phần Apple trên Windows

Cài **một** trong hai:

* **Apple Devices** từ Microsoft Store (khuyến nghị cho Windows 10/11), hoặc
* **iTunes cho Windows**.

Cả hai đều cài Apple Mobile Device Support (driver USB và dịch vụ usbmux). Mở PCM-iOS → **Tổng quan** → thẻ
"Thành phần Apple trên Windows" phải hiện ● "Thành phần Apple sẵn sàng". Nếu báo dịch vụ dừng: mở `services.msc`,
tìm **Apple Mobile Device Service**, đặt Startup type = Automatic, bấm Start.

## Bước 2 — Cắm cáp và tin cậy máy tính

1. Cắm iPhone bằng cáp USB-A↔Lightning, USB-C↔Lightning hoặc USB-C↔USB-C (iPhone 15 trở lên). Nên dùng cáp có dữ liệu,
   không dùng cáp chỉ sạc.
2. Mở khóa iPhone. Khi thấy **"Tin cậy máy tính này?"** chọn **Tin cậy** và nhập mật mã.
3. Trang **Thiết bị** của PCM-iOS hiện tên, model, phiên bản iOS, pin, trạng thái "Đã ghép nối".

Nếu bảng thiết bị trống: thử cổng USB khác, đổi cáp, rút/cắm lại khi iPhone đang mở khóa. Nút **Ghép nối / Tin cậy**
yêu cầu lại hộp thoại trên iPhone.

## Bước 3 — Cài PCM Companion trên iPhone

PCM Companion là ứng dụng bắt buộc để lấy hình (lý do: [COMPONENTS.md §3](COMPONENTS.md#3-vì-sao-không-có-đường-chỉ-cần-cáp)).
Cài theo [ios-companion/README.md](../ios-companion/README.md): build bằng Xcode trên Mac, hoặc ký file `.ipa` từ CI
bằng Apple ID của bạn.

## Bước 4 — Bắt đầu phát

1. Mở **PCM Companion** → chạm nút tròn → chọn **PCM Broadcast** → **Bắt đầu phát**.
   (Cách khác: Trung tâm điều khiển → nhấn giữ nút Ghi màn hình → PCM Broadcast.)
2. Trên PC: nếu bật "Tự phản chiếu khi cắm iPhone" (mặc định), PCM-iOS tự kết nối; hoặc bấm **Bắt đầu** ở trang
   **Phản chiếu**.
3. Dòng trạng thái đổi thành "Đang truyền H.264 …×…" và hình xuất hiện.

Thanh đỏ trạng thái trên iPhone cho biết màn hình đang được chia sẻ — đây là chỉ báo bảo mật của iOS, không tắt được.

## Bước 5 — Điều khiển (tùy chọn)

* Có bridge ESP32-S3: [INPUT_GUIDE.md §2](INPUT_GUIDE.md#2-chuẩn-bị-phần-cứng-điều-khiển).
* Không có phần cứng: thử "Bluetooth của máy tính (thử nghiệm)" ở trang **Bàn phím & chuột**, hoặc chỉ xem.

## Kiểm tra nhanh khi không lên hình

| Hiện tượng | Nguyên nhân thường gặp | Cách xử lý |
| --- | --- | --- |
| "Mở PCM Companion và bấm Bắt đầu phát" | Chưa bắt đầu broadcast | Làm Bước 4 |
| Kết nối được nhưng màn hình đen | Ứng dụng đang hiện có DRM (phim) | iOS chặn quay nội dung có bản quyền |
| Hình đứng yên | Màn hình iPhone không thay đổi | ReplayKit chỉ gửi khung khi có thay đổi — bình thường |
| Cổng bị từ chối dù đã phát | Cổng trên PC và iPhone khác nhau | Cài đặt → Nâng cao → cổng; PCM Companion → Nâng cao → cổng |

Thêm: [TROUBLESHOOTING.md](TROUBLESHOOTING.md).
