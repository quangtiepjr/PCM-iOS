# easyMirror — iPhone trên màn hình PC

Phản chiếu màn hình iPhone (iOS 18 trở lên, gồm iOS 26) lên máy tính Windows 10/11 qua **cáp USB** và điều khiển bằng
chuột, bàn phím, Key Mapping. Viết bằng C++20, Qt 6, Direct3D 11, FFmpeg và libimobiledevice.

> **Điều quan trọng nhất cần biết trước:** iOS không cho máy tính đọc màn hình hay gửi thao tác chạm tới iPhone chưa
> jailbreak chỉ qua cáp USB. easyMirror vì vậy dùng **các kênh hợp lệ mà Apple cung cấp**:
> * Hình ảnh: ứng dụng đồng hành **easyMirror** dùng ReplayKit (người dùng bấm "Bắt đầu phát"), mã hóa phần cứng
>   rồi gửi qua cáp nhờ `usbmuxd`.
> * Điều khiển: iPhone nhận PC như **chuột/bàn phím Bluetooth** (AssistiveTouch) qua một bridge ESP32-S3 giá rẻ, hoặc
>   qua **WebDriverAgent** khi bật Developer Mode.
>
> Chi tiết và lý do: [docs/COMPONENTS.md](docs/COMPONENTS.md).

## Tính năng

| Nhóm | Có gì |
| --- | --- |
| Kết nối | Tự phát hiện iPhone khi cắm cáp (Lightning, USB-C), yêu cầu "Tin cậy", đọc tên, model, iOS, độ phân giải, pin, trạng thái sạc. Quản lý nhiều máy, một máy chính. Tự kết nối lại khi rút/cắm. |
| Phản chiếu | H.264 hoặc HEVC, độ phân giải gốc hoặc giới hạn cạnh dài, 30/60 FPS (120 nếu iPhone và ReplayKit cấp đủ), bitrate tùy chỉnh, tự xoay dọc/ngang, toàn màn hình, giải mã GPU D3D11VA không sao chép qua CPU. |
| Theo dõi | FPS nhận/giải mã/hiển thị, bitrate, độ trễ chụp→hiển thị (đồng bộ đồng hồ qua cáp), thời gian giải mã/render, RTT, CPU, RAM, công cụ đo độ trễ chạm→hình thật. |
| Điều khiển | Click = chạm, kéo = vuốt, cuộn chuột, chuột phải (giữ/quay lại/Home), bàn phím đầy đủ, Ctrl→⌘, gửi văn bản Unicode (tiếng Việt, emoji), phím tắt hệ thống. |
| Key Mapping | Kiểu trình giả lập (BlueStacks): chạm, chạm lặp, vuốt, D-pad, ngắm & xoay camera (F1 chế độ bắn), nhìn tự do (Alt), kỹ năng MOBA theo hướng chuột, chạy theo chuột phải, zoom, macro. Chữ phím hiện đè lên game. Profile sẵn cho PUBG Mobile, Free Fire, CoD Mobile, Minecraft, Roblox, Genshin, Liên Quân, Mobile Legends, Tốc Chiến, Brawl Stars, Clash Royale, Subway Surfers, Temple Run 2, Among Us, FC Mobile, Geometry Dash. Độ nhạy camera X/Y riêng, giữ chuột phải để xoay, chế độ bắn/chế độ con trỏ cho từng nút. **Nhập cấu hình phím từ BlueStacks (.cfg), LDPlayer (.kmp), QtScrcpy** rồi chơi luôn. Trình chỉnh trực quan, tự lưu, nhập/xuất JSON. |
| Hiệu năng | Đa luồng tách biệt (nhận, giải mã, render, input), hàng đợi tối đa 2–4 khung có chính sách bỏ khung theo keyframe, swap chain flip-model độ trễ 1 khung, Gaming Mode (tearing, timer 1 ms, ưu tiên tiến trình), MMCSS và tắt EcoQoS để không bị Windows hãm khi chạy nền, tự hạ/tăng chất lượng. |
| Giao diện | Sáng, tối, theo Windows và **Liquid Glass** (sáng/tối). Cài đặt áp dụng ngay khi chỉnh. Thanh công cụ dạng biểu tượng, trang Phím tắt phân loại theo chức năng. |
| Gỡ lỗi | Log xoay vòng, xem log trong app, sao chép thông tin chẩn đoán, minidump khi crash, theo dõi UI bị treo (ghi call stack vào log), nguồn phát giả lập không cần iPhone. |

## Cấu trúc thư mục

```
easyMirror/
├── CMakeLists.txt, CMakePresets.json, vcpkg.json
├── src/
│   ├── core/            Lõi C++ không phụ thuộc nền tảng (giao thức, Annex-B, hàng đợi khung,
│   │                    đồng bộ đồng hồ, HID, con trỏ AssistiveTouch, Key Mapping) — có unit test
│   └── app/             Ứng dụng Windows
│       ├── device/      Nhận diện, đọc thông tin, ghép nối (libimobiledevice)
│       ├── transport/   Kênh usbmux tới cổng trên iPhone, TCP cho nguồn giả lập
│       ├── stream/      Luồng nhận giao thức PCM, tự kết nối lại
│       ├── decode/      FFmpeg + D3D11VA, dự phòng giải mã phần mềm
│       ├── render/      Direct3D 11, YUV→RGB bằng shader, widget nhận chuột/bàn phím
│       ├── input/       Định tuyến input, Key Mapping runtime
│       ├── control/     Backend điều khiển: bridge BLE HID, Bluetooth của PC, WebDriverAgent
│       ├── mapping/     Lưu/nạp profile Key Mapping (JSON), nhập cấu hình BlueStacks/LDPlayer/QtScrcpy
│       ├── perf/        Theo dõi hiệu năng, tự điều chỉnh chất lượng
│       └── ui/          Giao diện Qt (8 khu vực + Credits), sáng/tối/Liquid Glass
├── ios-companion/       Ứng dụng easyMirror (Swift, ReplayKit, VideoToolbox)
├── firmware/hid-bridge/ Firmware bridge BLE HID cho ESP32-S3 (PlatformIO, NimBLE)
├── profiles/            Profile Key Mapping mẫu
├── tools/               fake_device.py (giả lập iPhone), pcm_probe (kiểm tra giao thức)
├── tests/               Unit test lõi, test tương thích firmware
├── scripts/build.ps1    Build một lệnh trên Windows
├── .github/workflows/   CI: exe + gói portable + bộ cài, app iOS, firmware
└── docs/                Tài liệu
```

## Bắt đầu nhanh

1. **Build** (hoặc tải bản build từ GitHub Actions): xem [docs/BUILD.md](docs/BUILD.md).
2. **Kết nối iPhone lần đầu**: [docs/FIRST_CONNECTION.md](docs/FIRST_CONNECTION.md).
3. **Bàn phím, chuột, Key Mapping**: [docs/INPUT_GUIDE.md](docs/INPUT_GUIDE.md).

## Tài liệu

| Tệp | Nội dung |
| --- | --- |
| [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) | Kiến trúc 10 module, luồng xử lý, mô hình đa luồng |
| [docs/COMPONENTS.md](docs/COMPONENTS.md) | Thành phần nào nhận diện, đọc thông tin, ghép nối, lấy hình, giải mã, điều khiển |
| [docs/PROTOCOL.md](docs/PROTOCOL.md) | Đặc tả giao thức PCM giữa PC và iPhone |
| [docs/BUILD.md](docs/BUILD.md) | Cài môi trường, build bằng Visual Studio/CMake, đóng gói |
| [docs/FIRST_CONNECTION.md](docs/FIRST_CONNECTION.md) | Kết nối iPhone lần đầu |
| [docs/INPUT_GUIDE.md](docs/INPUT_GUIDE.md) | Điều khiển bằng chuột, bàn phím, Key Mapping, WebDriverAgent |
| [docs/PERFORMANCE.md](docs/PERFORMANCE.md) | Tối ưu độ trễ, cách đo, Gaming Mode |
| [docs/SECURITY.md](docs/SECURITY.md) | Quyền riêng tư và bảo mật |
| [docs/TESTING.md](docs/TESTING.md) | Kiểm thử và đối chiếu tiêu chí nghiệm thu |
| [docs/TROUBLESHOOTING.md](docs/TROUBLESHOOTING.md) | Xử lý sự cố, log, báo lỗi |

## Credits

* **Tác giả:** quangtiepjr — [github.com/quangtiepjr](https://github.com/quangtiepjr)
* **Phát triển cùng Claude AI** (Anthropic) — [claude.ai](https://claude.ai). Claude cùng thiết kế kiến trúc, viết mã
  nguồn, firmware, ứng dụng easyMirror, hệ thống build và tài liệu.

> “Nếu không có Claude AI, tôi đã không thể hoàn thành dự án này.” — quangtiepjr

Trong ứng dụng: trang **Giới thiệu & Credits** ở thanh bên.

## Giấy phép

Mã nguồn: MIT. Thành phần bên thứ ba: [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md). easyMirror không liên kết với
Apple hay Samsung. Apple Mobile Device Support không được đóng gói kèm (giấy phép của Apple), người dùng tự cài.
