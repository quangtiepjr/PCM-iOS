import ReplayKit
import SwiftUI

/// The system broadcast picker, pre-selecting the PCM Broadcast extension.
/// Starting a system broadcast always requires this explicit user action —
/// iOS offers no API to start screen capture silently.
struct BroadcastPicker: UIViewRepresentable {
    func makeUIView(context: Context) -> RPSystemBroadcastPickerView {
        let v = RPSystemBroadcastPickerView(frame: CGRect(x: 0, y: 0, width: 72, height: 72))
        v.preferredExtension = SharedSettings.extensionBundleID
        v.showsMicrophoneButton = false
        if let button = v.subviews.compactMap({ $0 as? UIButton }).first {
            button.imageView?.tintColor = .white
        }
        return v
    }

    func updateUIView(_ uiView: RPSystemBroadcastPickerView, context: Context) {}
}
