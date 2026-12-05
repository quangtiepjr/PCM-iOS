# Giao thức PCM v1

Kênh: TCP. easyMirror lắng nghe cổng **41720** trên **loopback** của iPhone; easyMirror kết nối qua usbmuxd
(`idevice_connect`). Mã nguồn tham chiếu: `src/core/PcmProtocol.*` (C++) và `ios-companion/Shared/PCMProtocol.swift`.
Tính tương thích được kiểm tra tự động bằng `tools/fake_device.py` + `tools/pcm_probe`.

## Khung message

Mọi số nguyên là big-endian.

| Byte | Trường | Kiểu | Ghi chú |
| --- | --- | --- | --- |
| 0–3 | magic | u32 | `0x50434D31` ("PCM1") |
| 4 | version | u8 | `1` |
| 5 | type | u8 | xem bảng dưới |
| 6–7 | flags | u16 | theo loại message |
| 8–11 | length | u32 | độ dài payload, tối đa 16 MiB |
| 12–19 | timestampUs | u64 | µs; với `VideoFrame` là thời điểm chụp theo đồng hồ iPhone |

Sai magic, sai version hoặc length quá lớn → đóng kết nối, easyMirror kết nối lại.

## Loại message

| type | Tên | Hướng | Payload |
| --- | --- | --- | --- |
| 0x01 | Hello | iPhone → PC | u16 protocolVersion, u32 screenWidthPx, u32 screenHeightPx, u32 pointWidth, u32 pointHeight, u16 maxFps, u16 codecMask (bit0 H.264, bit1 HEVC), u32 capabilities, str16 deviceName, str16 appVersion, str16 osVersion |
| 0x02 | Config | PC → iPhone | u8 codec (1 H.264, 2 HEVC), u8 flags (bit0 low-latency, bit1 gaming), u16 fps, u32 bitrate (bit/s), u16 maxLongSide (0 = gốc), u32 keyframeIntervalMs |
| 0x03 | VideoConfig | iPhone → PC | u8 codec, u8 rotation, u16 reserved, u32 width, u32 height, Annex-B parameter sets |
| 0x04 | VideoFrame | iPhone → PC | một access unit Annex-B. flags: bit0 keyframe, bit8–9 rotation |
| 0x05 | Ping | PC → iPhone | u64 hostSendUs |
| 0x06 | Pong | iPhone → PC | u64 hostSendUs, u64 deviceRecvUs, u64 deviceSendUs |
| 0x07 | RequestKeyframe | PC → iPhone | rỗng |
| 0x08 | Stats | iPhone → PC | u32 encodedFrames, u32 droppedFrames, u32 avgEncodeUs, u32 queuedBytes, u32 memoryKB |
| 0x09 | TextPaste | PC → iPhone | văn bản UTF-8 → `UIPasteboard` (thử nghiệm) |
| 0x0A | TextPasteAck | iPhone → PC | u8 ok |
| 0x0F | Bye | hai chiều | rỗng |

`str16` = u16 độ dài + byte UTF-8. capabilities: bit0 TextPaste, bit1 low-latency rate control, bit2 downscale.

`rotation` = số lần quay 90° theo chiều kim đồng hồ mà PC phải áp dụng để hình đứng đúng. ReplayKit giữ khung theo
hướng dọc của tấm nền và báo hướng qua `RPVideoSampleOrientationKey`; PC xoay bằng toạ độ texture nên không mất chi phí.

## Trình tự

```
PC                                   iPhone (easyMirror)
 | ---- TCP connect (usbmux) ------>  |
 | <------------- Hello ------------- |
 | -------------- Config ----------->  |  tạo/cấu hình VTCompressionSession
 | <---------- VideoConfig ---------- |  khi có keyframe đầu tiên / đổi tham số
 | <---------- VideoFrame* ---------- |
 | -------------- Ping ------------->  |  mỗi giây
 | <------------- Pong -------------- |
 | -------- RequestKeyframe -------->  |  khi decoder lỗi / hàng đợi tràn
 | -------------- Config ----------->  |  bất kỳ lúc nào (tự điều chỉnh chất lượng)
```

## Đồng bộ đồng hồ

Với mỗi Pong: `rtt = (t3 − t0) − (t2 − t1)`, `offset = ((t1 − t0) + (t2 − t3)) / 2` (kiểu NTP). PC giữ 16 mẫu gần nhất và
dùng mẫu có RTT nhỏ nhất. Thời điểm chụp quy về đồng hồ PC = `timestampUs − offset`.

## Back-pressure

* iPhone: nếu hơn 3 MB đang chờ gửi, khung P bị bỏ; sau khi bỏ, mọi khung tới keyframe kế tiếp đều bị bỏ và encoder bị
  buộc tạo keyframe.
* PC: `FrameQueue` tối đa 2 (Gaming) hoặc 4 khung; keyframe xoá phần cũ; tràn → xoá và chờ keyframe.
