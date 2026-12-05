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

1. **Cài đặt → Bluetooth** → chọn **easyMirror HID** → Ghép nối.
2. **Cài đặt → Trợ năng → Cảm ứng → AssistiveTouch** → Bật. Trong **Thiết bị trỏ**: đặt **Tốc độ theo dõi** cố định
   (khuyến nghị mức giữa), tắt **Hoạt ảnh con trỏ** nếu có.
3. easyMirror → **Bàn phím & chuột** → chọn **Bridge BLE HID**, cổng COM (board Espressif có dấu ★). Thay đổi được áp dụng và lưu ngay, không cần bấm nút.
   Trạng thái phải là "● Bridge COMx — iPhone đã kết nối Bluetooth".

### 2.2 Bluetooth của máy tính (thử nghiệm)

easyMirror tạo dịch vụ HID-over-GATT bằng API Windows (C++/WinRT). Yêu cầu adapter và driver hỗ trợ vai trò LE
peripheral. Chọn phương thức này → trên iPhone vào Cài đặt → Bluetooth và ghép nối với tên máy tính; Windows có thể
hỏi xác nhận mã. Nếu báo "Adapter Bluetooth không hỗ trợ vai trò LE peripheral" hoặc "Windows từ chối tạo dịch vụ
HID", dùng bridge ESP32-S3.

### 2.3 WebDriverAgent (Developer Mode)

1. iPhone: **Cài đặt → Quyền riêng tư & Bảo mật → Chế độ nhà phát triển** → Bật (máy khởi động lại).
2. Build và ký **WebDriverAgentRunner** (dự án Appium WebDriverAgent) với Apple ID của bạn, cài lên iPhone.
3. Khởi chạy WDA. Từ iOS 17, dịch vụ dành cho nhà phát triển cần tunnel; trên Windows có thể dùng `go-ios`
   (cần `wintun.dll`, chạy `ios tunnel start` với quyền quản trị, rồi `ios runwda …`) hoặc `pymobiledevice3`.
   Tham khảo tài liệu của công cụ bạn chọn — các lệnh này thay đổi theo phiên bản.
4. easyMirror → chọn **WebDriverAgent**, cổng 8100 (áp dụng ngay). easyMirror tự kết nối tới cổng 8100 của iPhone qua chính cáp USB
   (không cần tunnel cho bước này) và tắt `waitForIdleTimeout` để giảm trễ.

## 3. Con trỏ AssistiveTouch và hiệu chỉnh

iOS chỉ nhận chuyển động **tương đối** từ chuột Bluetooth. easyMirror biết vị trí con trỏ nhờ:

1. **Đưa về góc**: đẩy con trỏ vượt quá góc trên-trái; iOS giữ con trỏ ở (0,0).
2. **Tính đường đi**: từ vị trí ước lượng tới điểm bạn click, chia thành bước nhỏ đều nhau (mặc định ≤ 24 đơn vị) để
   nằm trong vùng tuyến tính của gia tốc con trỏ.
3. **Hệ số** "đơn vị HID / point" (mặc định 1,0) cho biết cần bao nhiêu đơn vị chuột để đi một point trên iPhone.

Hiệu chỉnh tự động: trang **Bàn phím & chuột** → **Hiệu chỉnh tự động…** → con trỏ về góc rồi đi một đoạn đã biết →
bạn click vào đúng chỗ con trỏ AssistiveTouch trên hình phản chiếu → easyMirror tính hệ số và lưu.

Nếu click bị lệch dần: đặt "Về góc sau mỗi N lần chạm" = 10–20. Đổi Tốc độ theo dõi trên iPhone thì phải hiệu chỉnh lại.

### Khi con trỏ chậm, trễ hoặc click lệch

Bluetooth chỉ chở được vài chục báo cáo chuột mỗi giây, ít hơn nhiều so với chuột của PC. easyMirror gộp chuyển động
khi đường truyền bận (chỉ gửi vị trí mới nhất), nên con trỏ trên iPhone không bị trễ dồn lại. Để dễ điều khiển:

1. Bật **Con trỏ iPhone đi theo chuột khi rê** (trang Bàn phím & chuột). Con trỏ luôn nằm sẵn dưới chuột nên click
   xảy ra ngay, không phải chờ con trỏ chạy từ chỗ cũ tới.
2. iPhone → AssistiveTouch: tắt **Luôn hiển thị menu** để nút tròn không chặn click; đặt **Tốc độ theo dõi** ở mức
   giữa và giữ cố định.
3. Chạy **Hiệu chỉnh tự động…** sau khi đổi Tốc độ theo dõi. Nếu vẫn lệch dần, đặt "Về góc sau mỗi N lần chạm" = 10.
4. Chỉ cuộn chuột khi con trỏ nằm trên hình iPhone. Ở Màn hình chính, cuộn chuột lật trang ứng dụng (hành vi của iOS).
5. Tắt **Key Mapping** khi không chơi game: phím đã gán (PageUp/PageDown, Backspace…) sẽ thành thao tác vuốt.

Log (`%LOCALAPPDATA%\easyMirror\logs\easymirror.log`) ghi tốc độ thật của đường Bluetooth, dòng `HID link: … reports/s`.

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

Phím tắt của easyMirror (không gửi sang iPhone): F11 hoặc Ctrl+Alt+F toàn màn hình • Ctrl+Alt+H Home • Ctrl+Alt+M khóa
chuột • Ctrl+Alt+K bật/tắt Key Mapping • Ctrl+Alt+G Gaming Mode • Ctrl+Alt+S chụp màn hình • Ctrl+Alt+T gửi văn bản •
Ctrl+Alt thoát khóa chuột.

### Gõ tiếng Việt

* **Cách 1 (khuyến nghị):** trên iPhone vào Cài đặt → Cài đặt chung → Bàn phím → **Bàn phím phần cứng**, thêm kiểu gõ
  Tiếng Việt (Telex/VNI). Tắt bộ gõ tiếng Việt trên Windows khi điều khiển iPhone để phím gốc được gửi đi.
* **Cách 2:** nút **Gửi văn bản** (Ctrl+Alt+T): easyMirror đặt văn bản vào bộ nhớ tạm của iPhone qua easyMirror rồi gửi ⌘V.
  Hỗ trợ mọi ký tự Unicode. Với WebDriverAgent, văn bản được gõ trực tiếp.

Lưu ý: iOS có thể bỏ phím Shift khi một phụ kiện vừa là chuột vừa là bàn phím. Khi cần gõ nhiều chữ hoa, chuyển bridge
sang chế độ "Chỉ bàn phím" (board tự khởi động lại và xuất hiện thành "easyMirror Keyboard"), hoặc dùng Gửi văn bản.

## 5. Key Mapping cho game (kiểu BlueStacks)

easyMirror có sẵn profile phím cho nhiều game, đặt phím theo thói quen của trình giả lập Android:

| Game | Phím chính |
| --- | --- |
| PUBG Mobile | WASD di chuyển, Shift khóa chạy, **F1 bật chế độ bắn** (khóa chuột + ngắm), chuột trái bắn, chuột phải scope, Space nhảy, C ngồi, Z nằm, R nạp đạn, Q/E nghiêng, Alt nhìn tự do, F nhặt/mở cửa, 1/2 súng, G lựu đạn, H hồi máu, Tab ba lô, M bản đồ |
| Free Fire | WASD, F1, chuột trái bắn, chuột phải scope, Space, C, Z, R, Q keo tường, H hồi máu, G lựu đạn, 1/2, F nhặt, Tab, M |
| Call of Duty Mobile | WASD, F1, chuột trái bắn, chuột phải ADS, Space, C ngồi/trượt, R, G lựu đạn, T chiến thuật, 1 đổi súng, E kỹ năng, M |
| Minecraft | WASD (sơ đồ Joystick), Space nhảy, Shift ngồi, F1 + chuột xoay góc nhìn, chuột trái đào, chuột phải đặt, 1–9 thanh đồ, E túi đồ, T chat, Esc |
| Roblox | WASD, Space, F1 + chuột camera, lăn chuột zoom (cần WebDriverAgent), Esc, / chat |
| Genshin Impact | WASD, F1 camera, chuột trái đánh, E kỹ năng, Q nộ, Space nhảy, Shift lướt, 1–4 đổi nhân vật, F nhặt, M, B, Esc |
| Liên Quân Mobile, Mobile Legends | WASD **hoặc giữ chuột phải** để chạy về phía con trỏ, Space đánh, **Q/E/R tung chiêu theo hướng chuột**, B về thành, H hồi máu, F bổ trợ, 1/2 mua đồ |
| Tốc Chiến (Wild Rift) | Chuột phải chạy (như LMHT PC) hoặc phím mũi tên, Q/W/E/R chiêu theo hướng chuột, Space đánh, D/F phép, B về thành |
| Brawl Stars | WASD, chuột trái bắn về phía con trỏ, E tuyệt chiêu theo hướng chuột, F gadget, Q hypercharge |
| Clash Royale (dọc) | 1–4 chọn bài rồi click vào sân |
| Subway Surfers, Temple Run 2 (dọc) | Mũi tên/WASD = vuốt, Space = chạm đúp (ván trượt / năng lực) |
| Among Us | WASD, E dùng, R báo cáo, Q giết, F phá hoại, Tab bản đồ |
| FC Mobile | Kiểu FIFA PC: mũi tên di chuyển, S chuyền, W chọc khe, D sút, A tạt, E chạy, Q đổi người |
| Geometry Dash | Space/↑/W giữ để nhảy |

Vị trí nút trong profile là **ước lượng theo giao diện gốc** của từng game trên iPhone tỉ lệ 19.5:9. Mỗi người có thể
đã chỉnh giao diện trong game, nên lần đầu hãy căn lại:

1. Mở game trên iPhone, easyMirror đang phát.
2. Trang **Key Mapping** → chọn profile của game → **Lấy khung hình**.
3. Kéo từng nút cho trùng nút thật trên ảnh. Joystick: kéo tâm; chỉnh **Bán kính** cho bằng vòng joystick của game.
   Kỹ năng MOBA: **Chọn vị trí nhân vật** (thường giữa màn hình).
4. **Kích hoạt**. Mọi chỉnh sửa được lưu tự động (không còn nút Lưu).
5. Khi chơi: thanh công cụ bật **Key Mapping** (Ctrl+Alt+K) và **Hiện phím** (Ctrl+Alt+O) để thấy chữ phím đè lên game.
   Game bắn súng: nhấn **F1** để vào/ra chế độ bắn (khóa chuột + ngắm), như BlueStacks. Ctrl+Alt luôn thoát khóa chuột.
   Khi chuột đang tự do, **giữ chuột phải và rê** để xoay camera; thả ra là con trỏ dùng tiếp cho menu.

**Khôi phục mẫu** chép lại các profile gốc nếu bạn sửa hỏng. **Mới / Nhân bản / Nhập / Xuất** để tạo profile cho game
khác và chia sẻ cho bạn bè (tệp `.json`). Trang **Phím tắt** liệt kê mọi phím tắt của easyMirror và phím của profile
đang dùng.

### Nhập cấu hình phím từ giả lập (BlueStacks, LDPlayer, QtScrcpy)

Đã có sẵn bộ phím quen tay trên giả lập? Bấm **Nhập…** ở trang Key Mapping (hoặc kéo thả tệp vào trang) rồi chơi luôn:

| Giả lập | Tệp | Lấy ở đâu |
| --- | --- | --- |
| BlueStacks 5 | `.cfg` | Trình điều khiển game → Xuất (Export), hoặc thường ở `C:\ProgramData\BlueStacks_nxt\Engine\UserData\InputMapper\UserFiles` |
| LDPlayer 9 | `.kmp` | Bàn phím ảo → Xuất, hoặc thường ở thư mục `vms\customizeConfigs` trong thư mục cài LDPlayer |
| QtScrcpy | `.json` | Thư mục `keymap` của QtScrcpy |

easyMirror tự nhận định dạng, hỏi chọn bộ phím nếu tệp BlueStacks có nhiều control scheme, tạo profile, **kích hoạt và
bật Key Mapping ngay**. Vị trí nút được đổi từ màn 16:9 của giả lập sang màn iPhone (19.5:9): nút gần mép trái/phải giữ
nguyên khoảng cách tới mép, như giao diện game thật; nếu còn lệch, **Lấy khung hình** rồi kéo cho khớp.

| Trên giả lập | Thành trên easyMirror |
| --- | --- |
| Tap, Repeated tap | Chạm, Chạm lặp |
| D-pad / joystick (WASD) | D-pad / Joystick |
| Aim, pan & shoot (F1, độ nhạy, tỉ lệ Y) | Ngắm & xoay camera với độ nhạy X/Y + nút bắn chuột trái ở chế độ bắn + Alt nhìn tự do + giữ chuột phải để xoay |
| MOBA skill / MOBA D-pad | Kỹ năng MOBA / Di chuyển theo chuột |
| Swipe, Free look, Zoom, Script (tap/wait) | Vuốt, Nhìn tự do, Zoom, Macro |
| LDPlayer: phím, joystick, kỹ năng chuột, vuốt, khóa chuột, macro ghi sẵn | Chạm/Chạm lặp, Joystick, Kỹ năng MOBA, Vuốt, phím chế độ bắn, Macro |

Thứ không chuyển được (nút tay cầm, tổ hợp như `Alt + E`, script phức tạp, chế độ "State") được liệt kê sau khi nhập.

### Chế độ bắn, chuột tự do và độ nhạy X/Y

Mỗi điều khiển có ô **Hoạt động khi**: *Luôn hoạt động*, *Chỉ ở chế độ bắn* (chuột bị khóa) hoặc *Chỉ ở chế độ con trỏ* (chuột tự do). Nhờ vậy
một nút chuột làm hai việc như BlueStacks: chuột trái = bắn khi khóa chuột, = bấm menu khi chuột tự do; chuột phải =
scope khi khóa chuột, = giữ để xoay camera khi chuột tự do. Nút có đánh dấu **Nhấn phím này thì thoát chế độ bắn** (Tab ba lô, M bản đồ, Esc) tự
mở khóa chuột để bạn dùng con trỏ.

Camera có **độ nhạy X (ngang)** và **độ nhạy Y (dọc)** riêng, và tùy chọn **Đảo trục Y**. Game bắn súng thường hợp với Y
thấp hơn X (vd. X 1.0, Y 0.7) để ghìm tâm dễ hơn khi bắn. Trang **Bàn phím & chuột** có thêm độ nhạy chung X/Y nhân với
độ nhạy của từng profile.

### Các kiểu điều khiển

| Kiểu | Giống BlueStacks | Hành vi |
| --- | --- | --- |
| Chạm | Tap spot | Giữ phím = giữ ngón tại điểm |
| Chạm lặp | Repeated tap | Giữ phím = chạm liên tục theo chu kỳ |
| Vuốt | Swipe | Nhấn phím = vuốt từ điểm đầu tới điểm cuối |
| D-pad / Joystick | D-pad | 4 phím đẩy một ngón quanh tâm trong bán kính |
| Ngắm & xoay camera | Aim, pan & shoot | Rê chuột kéo ngón quanh tâm; ra khỏi bán kính thì nhấc và đặt lại. Bật bằng phím chế độ bắn (F1) hoặc Khóa chuột |
| Nhìn tự do | Free look | Giữ phím (Alt) + rê chuột: nhìn quanh mà không đổi hướng chạy |
| Kỹ năng MOBA | Skill cast | Giữ phím: ngón đặt lên nút kỹ năng, kéo theo hướng con trỏ so với nhân vật (xa hơn = tầm xa hơn); nhả phím = tung chiêu |
| Di chuyển theo chuột | MOBA D-pad / move | Giữ phím (chuột phải): nhân vật chạy về phía con trỏ |
| Zoom | Zoom | Lăn chuột = chụm/mở 2 ngón (cần WebDriverAgent) |
| Macro | Macro | Nhấn phím = chạm lần lượt nhiều điểm (bấm **Ghi macro** rồi bấm các điểm trên ảnh) |

### Một ngón tay khi dùng Bluetooth

Bluetooth HID (bridge ESP32 hoặc Bluetooth của laptop) chỉ có **một** con trỏ, tức một ngón. easyMirror chia ngón như sau:

* Nút hành động (bắn, nhảy, kỹ năng, macro, nhìn tự do) **mượn ngón** của joystick/camera đang giữ: joystick nhấc lên,
  nút được bấm, rồi joystick tự giữ lại nếu bạn vẫn đang nhấn W/A/S/D.
* Joystick và camera không chạy cùng lúc: đang đi thì rê chuột không xoay camera (thanh trạng thái báo một lần).
* Zoom cần 2 ngón nên không chạy qua Bluetooth.

WebDriverAgent có nhiều ngón nhưng thực hiện cử chỉ sau khi thả phím, không hợp game hành động. Game cần đi + ngắm cùng
lúc (PUBG, Free Fire, CoD) chơi được ở mức "từng thao tác", không mượt như trình giả lập Android, vì giới hạn này đến
từ iOS chứ không phải easyMirror.

### Định dạng tệp profile

`%APPDATA%\easyMirror\keymaps\<tên>.json` (profile gốc nằm ở `profiles\` cạnh `easyMirror.exe`; tạo lại bằng
`tools/gen_profiles.py`):

```json
{
  "format": "pcm-keymap/1",
  "name": "MOBA mau",
  "app": "Tên game",
  "landscape": true,
  "lockKey": "F1",
  "mappings": [
    { "type": "joystick", "label": "Di chuyển", "up": "W", "down": "S", "left": "A", "right": "D",
      "x": 0.16, "y": 0.72, "radius": 0.12 },
    { "type": "moveto", "label": "Chạy theo chuột", "key": "Mouse2", "x": 0.16, "y": 0.72, "radius": 0.12,
      "ox": 0.5, "oy": 0.55 },
    { "type": "tap", "label": "Đánh", "key": "Space", "x": 0.88, "y": 0.80 },
    { "type": "skill", "label": "Chiêu 1", "key": "Q", "x": 0.74, "y": 0.86, "radius": 0.11, "ox": 0.5, "oy": 0.55 },
    { "type": "swipe", "label": "Lướt", "key": "E", "x": 0.5, "y": 0.8, "x2": 0.5, "y2": 0.3, "durationMs": 120 },
    { "type": "repeat", "label": "Nhặt", "key": "F", "x": 0.6, "y": 0.55, "intervalMs": 120 },
    { "type": "mouselook", "label": "Camera", "x": 0.66, "y": 0.42, "radius": 0.16, "sensitivity": 1.0 },
    { "type": "freelook", "label": "Nhìn tự do", "key": "LeftAlt", "x": 0.78, "y": 0.25, "radius": 0.12 },
    { "type": "zoom", "label": "Zoom", "key": "WheelUp", "key2": "WheelDown", "x": 0.5, "y": 0.5, "radius": 0.15 },
    { "type": "macro", "label": "Chạm đúp", "key": "X",
      "steps": [ { "x": 0.5, "y": 0.5, "holdMs": 30, "delayMs": 60 }, { "x": 0.5, "y": 0.5, "holdMs": 30, "delayMs": 0 } ] }
  ]
}
```

Toạ độ chuẩn hoá 0..1 theo hình đang hiển thị (đã xoay). `radius` tính theo chiều cao hình. `ox`/`oy` là vị trí nhân
vật (gốc của hướng ngắm). `lockKey` là phím bật chế độ bắn. Tên phím: `A`–`Z`, `0`–`9`, `Space`, `Enter`, `Tab`,
`Escape`, `LeftShift`, `LeftCtrl`, `LeftAlt`, `Up`/`Down`/`Left`/`Right`, `F1`–`F12`, `Mouse1`–`Mouse5`, `WheelUp`,
`WheelDown`… (danh sách đầy đủ trong `src/core/HidUsage.cpp`).
