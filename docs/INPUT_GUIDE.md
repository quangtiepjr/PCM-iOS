# Điều khiển bằng bàn phím, chuột và Key Mapping

## 1. Chọn phương thức (trang "Bàn phím & chuột")

| Phương thức | Phù hợp | Không phù hợp |
| --- | --- | --- |
| **Bridge BLE HID** (khuyến nghị) | Dùng app, nhắn tin, duyệt web, game một ngón (thẻ bài, chiến thuật, nhịp điệu) | Game cần joystick và camera cùng lúc |
| **Bluetooth của máy tính** (thử nghiệm) | Như trên, khi chưa có board | Adapter không hỗ trợ LE peripheral; chưa kiểm chứng trên mọi máy |
| **WebDriverAgent** | Tự động hóa, đa chạm (thu phóng), gõ Unicode trực tiếp | Game hành động (cử chỉ chạy sau khi thả, trễ 150–400 ms) |
| **Chỉ xem** | Trình chiếu, quay màn hình | — |

## 2. Chuẩn bị phần cứng điều khiển

### 2.1 Bridge ESP32-S3 (khuyến nghị)

Phần cứng: bất kỳ board **ESP32-S3** có cổng USB native (ESP32-S3-DevKitC-1, Seeed XIAO ESP32S3, LilyGO
T-Dongle-S3…). Board cắm vào PC, iPhone kết nối với board bằng Bluetooth.

Nạp firmware **không cần cài gì** (Chrome hoặc Edge trên Windows):

1. Tải `hid-bridge-esp32s3.bin` (DevKitC và phần lớn board S3) hoặc `hid-bridge-xiao_esp32s3.bin` (Seeed XIAO) từ
   trang Release, hoặc Actions → "HID bridge firmware" → Artifacts.
2. Cắm board vào PC bằng cổng USB native (trên DevKitC là cổng ghi "USB", không phải "UART").
3. Mở https://espressif.github.io/esptool-js/ → **Connect** → chọn cổng của board. Nếu không kết nối được: giữ nút
   **BOOT**, cắm lại cáp rồi thả nút, thử lại.
4. Flash Address `0x0`, chọn file `.bin` vừa tải → **Program**. Xong thì rút ra cắm lại board.

Hoặc nạp từ mã nguồn:

```bash
pip install platformio
pio run -d firmware/hid-bridge -t upload            # DevKitC
pio run -d firmware/hid-bridge -e xiao_esp32s3 -t upload
```

Ghép nối trên iPhone:

1. **Cài đặt → Bluetooth** → chọn **PCM-iOS HID** → Ghép nối.
2. **Cài đặt → Trợ năng → Cảm ứng → AssistiveTouch** → Bật. Trong **Thiết bị trỏ**: đặt **Tốc độ theo dõi** cố định
   (khuyến nghị mức giữa), tắt **Hoạt ảnh con trỏ** nếu có.
3. PCM-iOS → **Bàn phím & chuột** → chọn **Bridge BLE HID**, cổng COM (board Espressif có dấu ★) → **Áp dụng**.
   Trạng thái phải là "● Bridge COMx — iPhone đã kết nối Bluetooth".

### 2.2 Bluetooth của máy tính (thử nghiệm)

PCM-iOS tạo dịch vụ HID-over-GATT bằng API Windows (C++/WinRT). Yêu cầu adapter và driver hỗ trợ vai trò LE
peripheral. Chọn phương thức này → trên iPhone vào Cài đặt → Bluetooth và ghép nối với tên máy tính; Windows có thể
hỏi xác nhận mã. Nếu báo "Adapter Bluetooth không hỗ trợ vai trò LE peripheral" hoặc "Windows từ chối tạo dịch vụ
HID", dùng bridge ESP32-S3.

### 2.3 WebDriverAgent (Developer Mode)

1. iPhone: **Cài đặt → Quyền riêng tư & Bảo mật → Chế độ nhà phát triển** → Bật (máy khởi động lại).
2. Build và ký **WebDriverAgentRunner** (dự án Appium WebDriverAgent) với Apple ID của bạn, cài lên iPhone.
3. Khởi chạy WDA. Từ iOS 17, dịch vụ dành cho nhà phát triển cần tunnel; trên Windows có thể dùng `go-ios`
   (cần `wintun.dll`, chạy `ios tunnel start` với quyền quản trị, rồi `ios runwda …`) hoặc `pymobiledevice3`.
   Tham khảo tài liệu của công cụ bạn chọn — các lệnh này thay đổi theo phiên bản.
4. PCM-iOS → chọn **WebDriverAgent**, cổng 8100 → Áp dụng. PCM-iOS tự kết nối tới cổng 8100 của iPhone qua chính cáp USB
   (không cần tunnel cho bước này) và tắt `waitForIdleTimeout` để giảm trễ.

## 3. Con trỏ AssistiveTouch và hiệu chỉnh

iOS chỉ nhận chuyển động **tương đối** từ chuột Bluetooth. PCM-iOS biết vị trí con trỏ nhờ:

1. **Đưa về góc**: đẩy con trỏ vượt quá góc trên-trái; iOS giữ con trỏ ở (0,0).
2. **Tính đường đi**: từ vị trí ước lượng tới điểm bạn click, chia thành bước nhỏ đều nhau (mặc định ≤ 24 đơn vị) để
   nằm trong vùng tuyến tính của gia tốc con trỏ.
3. **Hệ số** "đơn vị HID / point" (mặc định 1,0) cho biết cần bao nhiêu đơn vị chuột để đi một point trên iPhone.

Hiệu chỉnh tự động: trang **Bàn phím & chuột** → **Hiệu chỉnh tự động…** → con trỏ về góc rồi đi một đoạn đã biết →
bạn click vào đúng chỗ con trỏ AssistiveTouch trên hình phản chiếu → PCM-iOS tính hệ số và lưu.

Nếu click bị lệch dần: đặt "Về góc sau mỗi N lần chạm" = 10–20. Đổi Tốc độ theo dõi trên iPhone thì phải hiệu chỉnh lại.

### Khi con trỏ chậm, trễ hoặc click lệch

Bluetooth chỉ chở được vài chục báo cáo chuột mỗi giây, ít hơn nhiều so với chuột của PC. PCM-iOS gộp chuyển động
khi đường truyền bận (chỉ gửi vị trí mới nhất), nên con trỏ trên iPhone không bị trễ dồn lại. Để dễ điều khiển:

1. Bật **Con trỏ iPhone đi theo chuột khi rê** (trang Bàn phím & chuột). Con trỏ luôn nằm sẵn dưới chuột nên click
   xảy ra ngay, không phải chờ con trỏ chạy từ chỗ cũ tới.
2. iPhone → AssistiveTouch: tắt **Luôn hiển thị menu** để nút tròn không chặn click; đặt **Tốc độ theo dõi** ở mức
   giữa và giữ cố định.
3. Chạy **Hiệu chỉnh tự động…** sau khi đổi Tốc độ theo dõi. Nếu vẫn lệch dần, đặt "Về góc sau mỗi N lần chạm" = 10.
4. Chỉ cuộn chuột khi con trỏ nằm trên hình iPhone. Ở Màn hình chính, cuộn chuột lật trang ứng dụng (hành vi của iOS).
5. Tắt **Key Mapping** khi không chơi game: phím đã gán (PageUp/PageDown, Backspace…) sẽ thành thao tác vuốt.

Log (`%LOCALAPPDATA%\PCM-iOS\logs\pcm-ios.log`) ghi tốc độ thật của đường Bluetooth, dòng `HID link: … reports/s`.

## 4. Thao tác mặc định (không bật Key Mapping)

| PC | iPhone |
| --- | --- |
| Click trái | Chạm |
| Giữ trái + kéo | Vuốt, kéo thả |
| Click phải | Nhấn giữ (đổi được: Quay lại / Home / Không làm gì) |
| Click giữa | Màn hình chính |
| Nút Back của chuột | Quay lại (vuốt từ mép trái) |
| Cuộn chuột | Cuộn |
| Bàn phím | Bàn phím phần cứng của iPhone; Ctrl được đổi thành ⌘ (tắt được) |
| Ctrl+C / Ctrl+V / Ctrl+A / Ctrl+Z | ⌘C / ⌘V / ⌘A / ⌘Z |

Phím tắt của PCM-iOS (không gửi sang iPhone): F11 hoặc Ctrl+Alt+F toàn màn hình • Ctrl+Alt+H Home • Ctrl+Alt+M khóa
chuột • Ctrl+Alt+K bật/tắt Key Mapping • Ctrl+Alt+G Gaming Mode • Ctrl+Alt+S chụp màn hình • Ctrl+Alt+T gửi văn bản •
Ctrl+Alt thoát khóa chuột.

### Gõ tiếng Việt

* **Cách 1 (khuyến nghị):** trên iPhone vào Cài đặt → Cài đặt chung → Bàn phím → **Bàn phím phần cứng**, thêm kiểu gõ
  Tiếng Việt (Telex/VNI). Tắt bộ gõ tiếng Việt trên Windows khi điều khiển iPhone để phím gốc được gửi đi.
* **Cách 2:** nút **Gửi văn bản** (Ctrl+Alt+T): PCM-iOS đặt văn bản vào bộ nhớ tạm của iPhone qua PCM Companion rồi gửi ⌘V.
  Hỗ trợ mọi ký tự Unicode. Với WebDriverAgent, văn bản được gõ trực tiếp.

Lưu ý: iOS có thể bỏ phím Shift khi một phụ kiện vừa là chuột vừa là bàn phím. Khi cần gõ nhiều chữ hoa, chuyển bridge
sang chế độ "Chỉ bàn phím" (board tự khởi động lại và xuất hiện thành "PCM-iOS Keyboard"), hoặc dùng Gửi văn bản.

## 5. Key Mapping cho game

1. Mở game trên iPhone, PCM-iOS đang phát.
2. Trang **Key Mapping** → **Mới** → đặt tên → **Lấy khung hình hiện tại**.
3. Thêm điểm: nhấp đúp lên ảnh (chạm), hoặc **+ Joystick WASD**, **+ Camera chuột**. Kéo để đặt đúng vị trí.
4. Chọn điểm → chỉnh Kiểu, Phím (bấm nút rồi nhấn phím hoặc nút chuột), Bán kính, Độ nhạy… → **Lưu profile** →
   **Kích hoạt**.
5. Trang **Phản chiếu**: bật **Key Mapping**; với game bắn súng bật **Khóa chuột** (Ctrl+Alt để thoát) và **Gaming Mode**.

| Kiểu | Hành vi |
| --- | --- |
| Chạm | Giữ phím = giữ ngón tại điểm |
| Chạm lặp | Giữ phím = chạm liên tục theo chu kỳ |
| Vuốt | Nhấn phím = vuốt từ điểm đầu tới điểm kết thúc trong thời gian đặt |
| Joystick | 4 phím điều khiển một ngón quanh tâm trong bán kính |
| Camera chuột | Chuột (khi khóa) kéo ngón quanh tâm; ra khỏi bán kính thì nhấc và đặt lại |

**Giới hạn quan trọng:** Bluetooth HID chỉ có **một** con trỏ. Mỗi lúc chỉ một thao tác chạm được giữ. Nhấn thêm phím
khác trong khi đang giữ sẽ bị bỏ qua và PCM-iOS hiện cảnh báo. WebDriverAgent có nhiều ngón nhưng thực hiện cử chỉ sau
khi thả phím, không hợp game hành động.

### Định dạng tệp profile

`%APPDATA%\PCM-iOS\keymaps\<tên>.json`:

```json
{
  "format": "pcm-keymap/1",
  "name": "MOBA mau",
  "app": "Tên game",
  "landscape": true,
  "mappings": [
    { "type": "joystick", "label": "Di chuyển", "up": "W", "down": "S", "left": "A", "right": "D",
      "x": 0.16, "y": 0.72, "radius": 0.12 },
    { "type": "tap", "label": "Đánh", "key": "Space", "x": 0.88, "y": 0.80 },
    { "type": "swipe", "label": "Lướt", "key": "E", "x": 0.5, "y": 0.8, "x2": 0.5, "y2": 0.3, "durationMs": 120 },
    { "type": "repeat", "label": "Nhặt", "key": "F", "x": 0.6, "y": 0.55, "intervalMs": 120 },
    { "type": "mouselook", "label": "Camera", "x": 0.66, "y": 0.42, "radius": 0.16, "sensitivity": 1.0 }
  ]
}
```

Toạ độ chuẩn hoá 0..1 theo hình đang hiển thị (đã xoay). `radius` tính theo chiều cao hình. Tên phím: `A`–`Z`, `0`–`9`,
`Space`, `Enter`, `Tab`, `LeftShift`, `LeftCtrl`, `Up`/`Down`/`Left`/`Right`, `F1`–`F12`, `Mouse1`–`Mouse5`,
`WheelUp`, `WheelDown`… (danh sách đầy đủ trong `src/core/HidUsage.cpp`). Thư mục `profiles/` có 3 profile mẫu.
