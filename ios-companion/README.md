# PCM Companion (iOS)

Ứng dụng đồng hành bắt buộc để PCM-iOS lấy được hình ảnh iPhone qua cáp USB.

## Vì sao cần ứng dụng này

iOS không cho máy tính Windows đọc màn hình iPhone (chưa jailbreak) chỉ bằng cáp. Cơ chế công khai mà Apple cung cấp là
**ReplayKit system broadcast**: người dùng chủ động bấm "Bắt đầu phát", iOS giao từng khung hình cho một
*Broadcast Upload Extension*. PCM Companion là extension đó:

1. Nhận khung hình từ ReplayKit (`processSampleBuffer`).
2. Mã hóa H.264/HEVC bằng phần cứng (VideoToolbox, real-time, không B-frame, low-latency rate control).
3. Mở cổng TCP `41720` **chỉ trên loopback** của iPhone.
4. PCM-iOS trên PC kết nối tới cổng đó qua `usbmuxd` (Apple Mobile Device Service) — đi trong cáp USB.

Không có dữ liệu nào đi qua Wi-Fi hay Internet.

## Build

Yêu cầu: Mac có Xcode 16 trở lên, [XcodeGen](https://github.com/yonaskolb/XcodeGen), Apple ID.

```bash
cd ios-companion
xcodegen generate
open PCMCompanion.xcodeproj
```

1. Đổi `com.example.pcmios` và `group.com.example.pcmios` thành định danh của bạn trong `project.yml`
   **và** `Shared/SharedSettings.swift`.
2. Chọn Team trong Signing & Capabilities cho cả hai target (App và PCMBroadcast).
3. Cắm iPhone (iOS 18 trở lên), bật Developer Mode khi Xcode yêu cầu, Run.

Không có Mac: dùng workflow `.github/workflows/ios-companion.yml` (runner macOS) để build bản `.ipa` chưa ký, rồi ký
bằng công cụ sideload với Apple ID của bạn. Tài khoản miễn phí cần ký lại sau mỗi 7 ngày.

## Giới hạn đã biết

| Giới hạn | Nguồn gốc |
| --- | --- |
| Phải bấm "Bắt đầu phát" mỗi lần | Chính sách bảo mật iOS, không có API tự khởi động |
| Nội dung có DRM (Netflix, Apple TV+…) hiện màu đen | iOS loại khỏi screen capture |
| Extension giới hạn khoảng 50 MB RAM | ReplayKit; giữ độ phân giải gốc hoặc giảm qua Cài đặt PC |
| Màn hình đứng yên thì không có khung mới | ReplayKit chỉ giao khung khi màn hình thay đổi |
| Dán văn bản (Unicode) qua bộ nhớ tạm là thử nghiệm | Tùy quyền ghi pasteboard của extension |
