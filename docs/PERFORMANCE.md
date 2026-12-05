# Hiệu năng và độ trễ

## 1. Ngân sách độ trễ (mục tiêu thiết kế, phải đo trên máy thật)

| Chặng | Ước lượng | Cơ chế giảm trễ trong easyMirror |
| --- | --- | --- |
| Chụp (ReplayKit giao khung) | 0–17 ms | Không thể điều khiển; chỉ xử lý khi có PC kết nối |
| Mã hóa VideoToolbox | 3–10 ms | Real-time, không B-frame, `MaxFrameDelayCount = 0`, low-latency rate control (H.264), ưu tiên tốc độ |
| USB (usbmux) | ~1–3 ms | TCP_NODELAY, đọc khối 512 KB, không copy dư |
| Chờ trong hàng đợi | ~0 ms | Keyframe xoá khung cũ, tràn → bỏ và xin IDR, tối đa 2 khung ở Gaming Mode |
| Giải mã D3D11VA | 2–6 ms | `AV_CODEC_FLAG_LOW_DELAY`, 1 luồng (frame threading thêm trễ), không GPU→CPU |
| Render + hiển thị | 0–17 ms | Flip-model, waitable object, `MaxFrameLatency = 1`, Present không chờ VSync; Gaming Mode cho phép tearing |
| **Tổng hình ảnh** | **~30–70 ms** | |
| Điều khiển BLE HID | ~12–30 ms | Kỳ kết nối 11,25–15 ms, gom ghi cổng COM, luồng ghi ưu tiên cao |

## 2. Những gì đã tối ưu

* **Đa luồng tách biệt:** nhận / giải mã / render / input / ghi bridge / WDA, không luồng nào chờ luồng GUI.
* **Không sao chép CPU↔GPU:** FFmpeg dùng chính `ID3D11Device` của renderer; khung giải mã được chép GPU→GPU vào
  texture hiển thị; YUV→RGB trong pixel shader; xoay bằng toạ độ texture.
* **Không đệm thừa:** mọi hàng đợi đều có giới hạn và chính sách bỏ khung; ở iPhone cũng vậy (back-pressure 3 MB).
* **Khung mới nhất thắng:** nếu khung mới đến trong lúc render thread chờ swap chain, khung mới được vẽ thay.
* **Thang chất lượng tự động:** 4 mức (bitrate ×0,7 → ×0,5 + 1600 px → ×0,4 + 1280 px + 30 FPS) khi p95 giải mã vượt
  90% ngân sách khung, mất khung, hoặc độ trễ > 160 ms trong 1,5 s; tăng lại sau 10 s ổn định.
* **Gaming Mode:** hàng đợi 2 khung, tearing, `timeBeginPeriod(1)`, tiến trình ưu tiên Above Normal, bộ mã hóa ở chế độ ưu
  tiên tốc độ.
* **Bridge:** cổng COM overlapped (đọc không chặn ghi), gom frame trong một lần ghi, firmware xin kỳ kết nối ngắn nhất mà
  hướng dẫn phụ kiện của Apple cho phép với HID.

## 3. Cách đo

### 3.1 Độ trễ hình (liên tục)

Trang **Hiệu suất → Độ trễ hình (chụp → hiển thị)**. Mỗi khung mang thời điểm chụp theo đồng hồ iPhone; ping/pong mỗi
giây ước lượng độ lệch đồng hồ kiểu NTP (chọn mẫu RTT nhỏ nhất). Giá trị = lúc `Present()` trả về trên PC − lúc chụp quy
đổi. Chưa gồm độ trễ quét của màn hình PC (thêm ~½ chu kỳ làm tươi).

### 3.2 Chạm → hình (đầu-cuối thực tế)

1. iPhone: easyMirror → **Mở màn hình đo độ trễ** (đen; chuyển trắng ngay khi bị chạm).
2. PC: backend điều khiển sẵn sàng, đang phát → **Hiệu suất → Bắt đầu đo**.
3. easyMirror chạm vào giữa màn hình qua backend và theo dõi độ sáng khối 8×8 điểm ảnh tại đúng vị trí trên các khung giải
   mã. Kết quả: trung vị, nhỏ nhất, lớn nhất của 10 mẫu (bỏ mẫu khởi động), cùng phần ước tính do điều khiển + iOS.

Con số này gồm: đường điều khiển (PC → bridge → BLE → iOS), thời gian iOS vẽ lại, chụp, mã hóa, USB, giải mã. Không gồm
Present và màn hình PC.

### 3.3 Đo độc lập bằng camera

Quay chậm 240 FPS cả iPhone và màn hình PC trong cùng khung hình, đếm số khung giữa lúc iPhone đổi và PC đổi. Dùng để
kiểm chứng 3.1 và 3.2.

## 4. Gợi ý cấu hình

| Mục tiêu | Codec | FPS | Bitrate | Độ phân giải | Khác |
| --- | --- | --- | --- | --- | --- |
| Chơi game | H.264 | 60 | 10–16 Mb/s | 1600 px | Gaming Mode, Key Mapping, khóa chuột |
| Trình chiếu/ghi hình | HEVC | 60 | 16–24 Mb/s | Gốc | Tắt độ trễ thấp nếu muốn mượt theo VSync |
| Máy yếu / iGPU cũ | H.264 | 30 | 6 Mb/s | 1280 px | Bật tự điều chỉnh chất lượng |

120 FPS chỉ có ý nghĩa khi iPhone có ProMotion và ReplayKit thực sự giao đủ 120 khung; trang Hiệu suất cho biết số khung
nhận thực tế.
