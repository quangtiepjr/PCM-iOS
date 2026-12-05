import SwiftUI

struct ContentView: View {
    @State private var active = SharedSettings.broadcastActive
    @State private var hostConnected = SharedSettings.hostConnected
    @State private var status = SharedSettings.lastStatus
    @State private var port = String(SharedSettings.port)
    @State private var showLatency = false
    private let timer = Timer.publish(every: 1, on: .main, in: .common).autoconnect()

    var body: some View {
        NavigationStack {
            List {
                Section {
                    HStack(spacing: 16) {
                        ZStack {
                            Circle().fill(active ? Color.green : Color.accentColor).frame(width: 72, height: 72)
                            BroadcastPicker().frame(width: 72, height: 72)
                        }
                        VStack(alignment: .leading, spacing: 4) {
                            Text(active ? "Đang phát màn hình" : "Chưa phát").font(.headline)
                            Text(active ? (hostConnected ? "PCM-iOS trên máy tính đã kết nối" : "Chờ PCM-iOS kết nối qua cáp USB")
                                        : "Chạm nút tròn → chọn PCM Broadcast → Bắt đầu phát")
                                .font(.subheadline).foregroundStyle(.secondary)
                            if !status.isEmpty { Text(status).font(.caption).foregroundStyle(.secondary) }
                        }
                    }
                    .padding(.vertical, 6)
                }

                Section("Kết nối") {
                    Label("Cắm iPhone vào máy tính bằng cáp, chọn Tin cậy khi được hỏi.", systemImage: "cable.connector")
                    Label("Hình ảnh đi qua cáp USB (usbmuxd), không qua Wi-Fi hay Internet.", systemImage: "lock.shield")
                    Label("Bạn cũng có thể bắt đầu từ Trung tâm điều khiển: giữ nút Ghi màn hình → PCM Broadcast.",
                          systemImage: "record.circle")
                }

                Section {
                    Label("Bật AssistiveTouch: Cài đặt → Trợ năng → Cảm ứng → AssistiveTouch.", systemImage: "hand.point.up.left")
                    Label("Ghép nối bridge Bluetooth \"PCM-iOS HID\" trong Cài đặt → Bluetooth.", systemImage: "dot.radiowaves.left.and.right")
                    Label("Gõ tiếng Việt: thêm bàn phím Tiếng Việt (Telex) cho bàn phím phần cứng, hoặc dùng nút Gửi văn bản trên PC.",
                          systemImage: "keyboard")
                } header: {
                    Text("Điều khiển bằng chuột và bàn phím")
                } footer: {
                    Text("iOS không cho ứng dụng giả lập thao tác chạm. PCM-iOS điều khiển bằng chuột/bàn phím Bluetooth "
                         + "(AssistiveTouch) hoặc WebDriverAgent khi bật Developer Mode.")
                }

                Section("Đo độ trễ") {
                    Button("Mở màn hình đo độ trễ") { showLatency = true }
                    Text("Bật phát màn hình, mở màn hình này rồi bấm \"Bắt đầu đo\" trong trang Hiệu suất của PCM-iOS.")
                        .font(.footnote).foregroundStyle(.secondary)
                }

                Section("Nâng cao") {
                    HStack {
                        Text("Cổng")
                        TextField("41720", text: $port)
                            .keyboardType(.numberPad)
                            .multilineTextAlignment(.trailing)
                            .onSubmit(savePort)
                    }
                    Text("Phải trùng với Cài đặt → Nâng cao → Cổng PCM Companion trên PC. Có hiệu lực ở lần phát sau.")
                        .font(.footnote).foregroundStyle(.secondary)
                }

                Section {
                    Text("PCM Companion không thu thập hay gửi dữ liệu ra Internet. Luồng hình chỉ mở trên giao diện "
                         + "loopback của iPhone và chỉ máy tính nối cáp mới truy cập được.")
                        .font(.footnote).foregroundStyle(.secondary)
                }
            }
            .navigationTitle("PCM Companion")
            .fullScreenCover(isPresented: $showLatency) { LatencyTestView() }
            .onReceive(timer) { _ in refresh() }
            .onDisappear(perform: savePort)
        }
    }

    private func refresh() {
        active = SharedSettings.broadcastActive
        hostConnected = SharedSettings.hostConnected
        status = SharedSettings.lastStatus
    }

    private func savePort() {
        if let p = UInt16(port), p >= 1024 { SharedSettings.port = p } else { port = String(SharedSettings.port) }
    }
}
