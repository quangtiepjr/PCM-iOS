# Kiến trúc phần mềm

## 1. Tổng thể

```mermaid
flowchart LR
  subgraph iPhone
    RK[ReplayKit<br/>system broadcast] --> VT[VideoToolbox<br/>H.264/HEVC real-time]
    VT --> SRV[StreamServer<br/>TCP 41720 loopback]
    HIDIN[AssistiveTouch<br/>chuột/bàn phím BLE]
    WDA[WebDriverAgent<br/>XCUITest :8100]
  end
  subgraph USB[Cáp USB]
    MUX[usbmux]
  end
  subgraph PC[Windows — easyMirror.exe]
    DM[Device Detection<br/>+ iOS Communication] --- MUX
    SS[Video Streaming<br/>StreamSession] --- MUX
    SS --> Q[(FrameQueue)]
    Q --> DEC[Video Decoder<br/>FFmpeg D3D11VA]
    DEC --> R[Rendering<br/>D3D11 swap chain]
    R --> UI[User Interface<br/>Qt 6]
    UI --> IN[Keyboard & Mouse Input]
    IN --> KM[Key Mapping]
    KM --> CB[Control backends]
    PM[Performance Monitoring] -.-> SS & DEC & R & CB
  end
  SRV --- MUX
  CB -- serial USB --> BR[ESP32-S3 bridge] -- BLE HID --> HIDIN
  CB -- usbmux :8100 --> WDA
```

## 2. Mười module theo yêu cầu

| # | Module | Mã nguồn | Trách nhiệm chính |
| --- | --- | --- | --- |
| 1 | Device Detection | `src/app/device/DeviceManager.*` | Đăng ký sự kiện usbmuxd, quét đối soát mỗi 2 giây, phát hiện cắm/rút, kiểm tra dịch vụ Apple (`AppleSupport.*`) |
| 2 | iOS Communication | `src/app/device/*`, `src/app/transport/UsbmuxTransport.cpp` | Lockdown (đọc thông tin, ghép nối), mở kênh TCP tới cổng trên iPhone qua usbmux |
| 3 | Screen Capture | `ios-companion/PCMBroadcast/SampleHandler.swift`, `VideoEncoder.swift` | ReplayKit → VideoToolbox (real-time, không B-frame, low-latency RC), Annex-B, keyframe theo yêu cầu |
| 4 | Video Streaming | `src/core/PcmProtocol.*`, `src/app/stream/StreamSession.*`, `ios-companion/PCMBroadcast/StreamServer.swift` | Giao thức PCM, bắt tay, cấu hình luồng, ping/pong đồng bộ đồng hồ, tự kết nối lại, back-pressure hai đầu |
| 5 | Video Decoder | `src/app/decode/VideoDecoder.*`, `src/core/AnnexB.*`, `src/core/FrameQueue.h` | Giải mã D3D11VA dùng chung device với renderer, dự phòng phần mềm, đồng bộ lại khi lỗi |
| 6 | Rendering | `src/app/render/D3D11Renderer.*`, `VideoWidget.*` | Swap chain flip-model, waitable object, độ trễ 1 khung, xoay bằng toạ độ texture, letterbox, chụp ảnh, đầu đo độ trễ |
| 7 | Keyboard & Mouse Input | `src/app/render/VideoWidget.*`, `src/app/input/InputRouter.*`, `src/app/control/*` | Nhận sự kiện, raw input khi khóa chuột, quy đổi toạ độ, gửi qua backend |
| 8 | Key Mapping | `src/core/MappingEngine.*`, `src/core/KeyMap.h`, `src/app/mapping/KeyMapStore.*`, `ui/KeyMappingPage.cpp` | Profile theo game, chạm/lặp/vuốt/joystick/camera, giới hạn số điểm chạm theo backend |
| 9 | Performance Monitoring | `src/app/perf/PerfMonitor.*`, `src/core/Stats.h`, `src/core/ClockSync.h` | Thống kê 2 lần/giây, CPU/RAM, thang chất lượng tự động, đo chạm→hình |
| 10 | User Interface | `src/app/ui/*` | 7 khu vực, sáng/tối, khay hệ thống, thông báo, phím tắt |

## 3. Mô hình luồng

| Luồng | Việc làm | Giao tiếp |
| --- | --- | --- |
| GUI (Qt) | UI, InputRouter, MappingEngine, DeviceManager (phần đồng bộ), PerfMonitor | Signal/slot |
| Receiver (`StreamSession`) | Đọc usbmux, tách message, đẩy khung vào `FrameQueue`, ping, gửi cấu hình | `FrameQueue` (mutex + condvar), signal queued |
| Decoder (`DecodeWorker`) | Lấy khung, giải mã, chép texture GPU→GPU sang renderer | `D3D11Renderer::submit` dưới khóa thiết bị |
| Render (`D3D11Renderer`) | Chờ waitable object, vẽ khung mới nhất, Present | condvar, khóa thiết bị dùng chung với FFmpeg |
| Device pool (2 luồng) | Gọi lockdown (chậm, có thể chặn) | `QMetaObject::invokeMethod` về GUI |
| Bridge writer/reader | Ghi/đọc cổng COM overlapped | hàng đợi có giới hạn |
| WDA worker | HTTP tới WebDriverAgent | hàng đợi job có giới hạn |

Nguyên tắc: không luồng nào chờ luồng GUI; mọi hàng đợi đều có giới hạn và chính sách bỏ bớt, để độ trễ không thể
tăng dần theo thời gian.

## 4. Đường đi của một khung hình

1. ReplayKit giao `CMSampleBuffer` (IOSurface, NV12) cho extension cùng dấu thời gian host-time.
2. VideoToolbox mã hóa bất đồng bộ. Đầu ra AVCC được đổi sang Annex-B; mọi keyframe kèm SPS/PPS(/VPS).
3. `StreamServer` gửi `VideoFrame` với `timestampUs` = thời điểm chụp. Nếu đang nghẽn (> 3 MB chưa gửi), khung P bị bỏ
   và extension bỏ tiếp tới keyframe kế tiếp rồi tự yêu cầu keyframe.
4. `StreamSession` tách message, chuyển payload vào `EncodedFrame` (không sao chép thêm) và đẩy vào `FrameQueue`.
   Keyframe mới xoá các khung cũ đang chờ. Tràn hàng đợi thì xoá và chờ keyframe, đồng thời xin IDR.
5. `DecodeWorker` giải mã. Với D3D11VA, khung ra là slice của texture array trên GPU; renderer chép slice sang texture
   NV12 của mình (GPU→GPU).
6. Render thread chờ swap chain sẵn sàng, vẽ khung mới nhất (khung đến muộn hơn trong lúc chờ sẽ thay thế), Present.
7. Độ trễ = thời điểm Present (host) − (thời điểm chụp (device) − offset đồng hồ).

## 5. Đường đi của một thao tác

Ví dụ click chuột trái trên hình phản chiếu, backend bridge BLE HID:

1. `VideoWidget` đổi toạ độ widget → toạ độ chuẩn hoá trên hình đang hiển thị (đã tính xoay và letterbox).
2. `InputRouter` (không có Key Mapping) → `TouchCmd{Down, slot 0, p}`.
3. `HidBackendBase` hỏi `PointerTracker` đường đi: lần đầu đẩy con trỏ về góc trên-trái (iOS kẹp ở (0,0)), sau đó các bước
   tương đối nhỏ để nằm trong vùng tuyến tính của gia tốc con trỏ iOS; rồi gửi nút trái xuống.
4. `HidBridgeBackend` gom các frame và ghi một lần ra cổng COM (overlapped).
5. Firmware ESP32-S3 chuyển mỗi frame thành báo cáo HID và gửi qua BLE ở kỳ kết nối 11,25–15 ms.
6. iOS di chuyển con trỏ AssistiveTouch và coi nhấn nút là chạm.

## 6. Mở rộng

* Backend điều khiển mới: kế thừa `ControlBackend` (hoặc `HidBackendBase` nếu là phụ kiện HID), khai báo
  `Capabilities` trung thực; Key Mapping tự tôn trọng số điểm chạm.
* Codec mới: thêm vào `proto::Codec`, `VideoDecoder::open` và encoder phía iPhone; giao thức có `codecMask` để thương lượng.
* Âm thanh: ReplayKit cũng giao audio app/mic; giao thức còn chỗ cho message mới (bộ phân tích bỏ qua loại chưa biết).
