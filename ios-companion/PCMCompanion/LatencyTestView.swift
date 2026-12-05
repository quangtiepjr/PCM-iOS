import SwiftUI
import UIKit

/// Black screen that turns white the instant it is touched (UIKit touch
/// callbacks, no gesture-recogniser delay). easyMirror taps the centre and times
/// how long the white frame takes to arrive back on the PC.
struct LatencyTestView: View {
    @Environment(\.dismiss) private var dismiss

    var body: some View {
        ZStack(alignment: .topLeading) {
            FlashSurface().ignoresSafeArea()
            Button("Đóng") { dismiss() }
                .padding(.horizontal, 14).padding(.vertical, 8)
                .background(.ultraThinMaterial, in: Capsule())
                .padding()
        }
        .statusBarHidden(true)
        .persistentSystemOverlays(.hidden)
        .onAppear { UIApplication.shared.isIdleTimerDisabled = true }
        .onDisappear { UIApplication.shared.isIdleTimerDisabled = false }
    }
}

private struct FlashSurface: UIViewRepresentable {
    final class Surface: UIView {
        override init(frame: CGRect) {
            super.init(frame: frame)
            backgroundColor = .black
            isMultipleTouchEnabled = true
        }
        required init?(coder: NSCoder) { fatalError("init(coder:) has not been implemented") }

        override func touchesBegan(_ touches: Set<UITouch>, with event: UIEvent?) { backgroundColor = .white }
        override func touchesEnded(_ touches: Set<UITouch>, with event: UIEvent?) { backgroundColor = .black }
        override func touchesCancelled(_ touches: Set<UITouch>, with event: UIEvent?) { backgroundColor = .black }
    }

    func makeUIView(context: Context) -> Surface { Surface() }
    func updateUIView(_ uiView: Surface, context: Context) {}
}
