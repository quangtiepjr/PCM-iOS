# Các thành phần phụ trợ và vai trò của từng thành phần

Tài liệu này trả lời yêu cầu "phân biệt rõ thành phần nào làm gì". Điểm mấu chốt: **cài libimobiledevice hay
Apple Mobile Device Support chỉ giúp nhận diện, đọc thông tin và ghép nối. Không thành phần nào trong số đó lấy được
màn hình hay gửi được thao tác chạm.**

## 1. Bảng phân vai

| Chức năng | Thành phần | Chạy ở đâu | Ghi chú |
| --- | --- | --- | --- |
| Driver USB cho iPhone | Apple Mobile Device USB Driver | Windows | Đi kèm "Apple Devices" (Microsoft Store) hoặc iTunes |
| Ghép kênh USB (usbmux) | Apple Mobile Device Service (`AppleMobileDeviceService.exe`, cổng TCP 127.0.0.1:27015) | Windows | Đóng vai `usbmuxd`; lưu pair record tại `%ProgramData%\Apple\Lockdown` |
| **Nhận diện iPhone** | `libusbmuxd` + `libimobiledevice` (`idevice_event_subscribe`, `idevice_get_device_list_extended`) | easyMirror | Module `device/DeviceManager` |
| **Đọc thông tin thiết bị** | `libimobiledevice` (lockdownd: `lockdownd_get_value`) + `libplist` | easyMirror | Tên, model, iOS, màn hình, pin |
| **Ghép nối và xác thực** | lockdownd (`lockdownd_pair`, `lockdownd_validate_pair`) + OpenSSL (TLS phiên lockdown) | easyMirror ↔ iPhone | Người dùng chạm "Tin cậy" trên iPhone |
| **Lấy luồng màn hình** | **easyMirror** (ReplayKit Broadcast Upload Extension + VideoToolbox) | iPhone | Phải do người dùng bắt đầu phát |
| Vận chuyển luồng hình | `idevice_connect` → usbmuxd → cổng 41720 loopback trên iPhone | Cáp USB | Không đi qua Wi-Fi |
| **Giải mã video** | FFmpeg `libavcodec` + D3D11VA (DXVA trên Direct3D 11); dự phòng giải mã phần mềm | easyMirror | Module `decode/VideoDecoder` |
| Hiển thị | Direct3D 11 + DXGI flip-model swap chain, shader YUV→RGB | easyMirror | Module `render/D3D11Renderer` |
| **Gửi lệnh điều khiển** | (a) Bridge BLE HID ESP32-S3 + AssistiveTouch; (b) Bluetooth của PC (thử nghiệm); (c) WebDriverAgent/XCUITest | iPhone nhận như phụ kiện HID, hoặc qua Developer Mode | Module `control/*` |
| Ghi log | spdlog | easyMirror | `%LOCALAPPDATA%\easyMirror\logs` |

## 2. Danh mục yêu cầu và quyết định sử dụng

### Apple Device Support

| Thành phần | Có dùng? | Lý do |
| --- | --- | --- |
| Apple Mobile Device Support | **Bắt buộc** | Cung cấp driver và dịch vụ usbmux trên Windows. libimobiledevice trên Windows dựa vào nó. |
| Apple Mobile Device USB Driver | **Bắt buộc** | Một phần của gói trên. |
| Apple Devices / Apple Mobile Device Services | **Bắt buộc (một trong hai: Apple Devices hoặc iTunes)** | Cách cài chính thức các thành phần trên. easyMirror kiểm tra dịch vụ khi khởi động. |
| Apple Application Support | Không cần | Chỉ phục vụ iTunes. |
| Apple Mobile Device Ethernet Support | Không cần | Dành cho chia sẻ mạng qua cáp, easyMirror không dùng. |

### iOS Communication Libraries

| Thành phần | Có dùng? | Lý do |
| --- | --- | --- |
| libimobiledevice | **Có** (thư viện) | Lockdown, ghép nối, kết nối cổng trên thiết bị. |
| libusbmuxd | **Có** (thư viện) | Nói chuyện với usbmuxd. |
| usbmuxd (daemon mã nguồn mở) | Không trên Windows | Vai trò này do Apple Mobile Device Service đảm nhiệm. |
| libplist | **Có** | Giá trị lockdown là Property List. |
| libirecovery | Không | Chỉ dùng cho chế độ Recovery/DFU. easyMirror không can thiệp hệ thống iOS. |
| ideviceinfo, idevice_id, idevicepair | Không phân phối | easyMirror gọi trực tiếp API tương ứng. Các công cụ này vẫn hữu ích để chẩn đoán (xem TROUBLESHOOTING). |
| ideviceinstaller | Không | Không cài/gỡ ứng dụng trên iPhone. |

### Screen Mirroring & Video Processing

| Thành phần | Có dùng? | Lý do |
| --- | --- | --- |
| FFmpeg | **Có** | Giải mã H.264/HEVC. Bản LGPL shared. |
| VideoToolbox | **Có, trên iPhone** | Mã hóa phần cứng trong easyMirror. Không tồn tại trên Windows. |
| D3D11 Video Decoder / DXVA2 | **Có (D3D11VA)** | Giải mã GPU qua FFmpeg hwaccel. DXVA2 (D3D9) không cần vì đích là Windows 10/11. |
| Windows Media Foundation | Không | FFmpeg + D3D11VA cho độ trễ thấp hơn và kiểm soát hàng đợi tốt hơn. |

## 3. Vì sao không có đường "chỉ cần cáp"

**Hình ảnh.** Trên macOS, QuickTime bật một cấu hình USB ẩn của iPhone để nhận luồng màn hình. Một dự án mã nguồn mở
đã tái hiện giao thức này và chạy được trên macOS/Linux, nhưng tác giả ghi rõ đã từ bỏ hỗ trợ Windows. Trên Windows,
cấu hình USB đó bị driver của Apple chiếm, muốn dùng phải thay driver và làm hỏng chính kết nối usbmux. Ngoài ra dịch
vụ chụp màn hình dành cho nhà phát triển chỉ cho ảnh tĩnh tốc độ rất thấp và từ iOS 17 cần tunnel riêng. ReplayKit là
API công khai, ổn định qua các phiên bản iOS và cho hình mượt.

**Điều khiển.** iOS không có API cho phép máy tính hay ứng dụng giả lập thao tác chạm. Kênh hợp lệ là:

1. **Phụ kiện HID**: iOS hỗ trợ chuột/bàn phím Bluetooth, và AssistiveTouch biến chuột thành con trỏ chạm được.
2. **XCUITest/WebDriverAgent**: framework kiểm thử UI của Apple, cần Developer Mode và một ứng dụng test do bạn ký.

Mỗi kênh có giới hạn riêng, được nêu rõ trong giao diện và trong [INPUT_GUIDE.md](INPUT_GUIDE.md):

| Backend | Điểm chạm đồng thời | Độ trễ điều khiển (ước tính) | Yêu cầu |
| --- | --- | --- | --- |
| Bridge BLE HID (ESP32-S3) | 1 con trỏ | khoảng 15–30 ms | Board ESP32-S3, ghép nối Bluetooth, bật AssistiveTouch |
| Bluetooth của PC (thử nghiệm) | 1 con trỏ | khoảng 15–35 ms | Adapter hỗ trợ LE peripheral, chưa kiểm chứng rộng |
| WebDriverAgent | nhiều ngón | khoảng 150–400 ms, cử chỉ chạy sau khi thả | Developer Mode, WDA đã ký và đang chạy |

Hệ quả cho Key Mapping game: trên iPhone chưa jailbreak **không có kênh nào vừa đa chạm vừa thời gian thực**.
Joystick và camera cùng lúc chỉ chạy song song khi backend có nhiều điểm chạm, mà WebDriverAgent lại không đủ nhanh để
chơi game hành động. easyMirror cảnh báo điều này khi bạn kích hoạt profile.

## 4. Thành phần trong dự án này

| Thành phần | Ngôn ngữ | Vai trò |
| --- | --- | --- |
| `easyMirror.exe` | C++20, Qt 6 | Ứng dụng chính trên Windows |
| easyMirror + easyMirror | Swift | Lấy và mã hóa màn hình trên iPhone |
| `firmware/hid-bridge` | C++ (Arduino, NimBLE) | Biến ESP32-S3 thành chuột/bàn phím Bluetooth do PC điều khiển |
| `tools/fake_device.py` | Python | Giả lập easyMirror để phát triển không cần iPhone |
| `tools/pcm_probe` | C++ | Kiểm tra giao thức từ dòng lệnh |
