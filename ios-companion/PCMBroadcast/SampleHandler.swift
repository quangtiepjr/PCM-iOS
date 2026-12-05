// ReplayKit broadcast upload extension: captures the whole iPhone screen
// (system broadcast started from Control Center or the app's picker),
// encodes it and serves it to easyMirror over the USB cable.
//
// Memory: upload extensions are limited to ~50 MB. Nothing is buffered here
// beyond the encoder; under back-pressure frames are dropped, never queued.
import CoreMedia
import Foundation
import ImageIO
import ReplayKit
import UIKit

final class SampleHandler: RPBroadcastSampleHandler {
    private let server = StreamServer()
    private let state = DispatchQueue(label: "pcm.state")
    private var encoder: VideoEncoder?          // guarded by `state`
    private var connected = false               // guarded by `state`
    private var statsTimer: DispatchSourceTimer?

    // MARK: - Broadcast lifecycle

    override func broadcastStarted(withSetupInfo setupInfo: [String: NSObject]?) {
        SharedSettings.broadcastActive = true
        SharedSettings.hostConnected = false
        SharedSettings.lastStatus = "Đang chờ easyMirror trên máy tính…"

        server.onConnected = { [weak self] in self?.hostConnected() }
        server.onDisconnected = { [weak self] in self?.hostDisconnected() }
        server.onMessage = { [weak self] m in self?.handle(m) }
        server.onNeedKeyframe = { [weak self] in self?.state.async { self?.encoder?.requestKeyframe() } }
        do {
            try server.start(port: SharedSettings.port)
        } catch {
            finishBroadcastWithError(NSError(domain: "PCM", code: 1,
                                             userInfo: [NSLocalizedDescriptionKey: "Không mở được cổng \(SharedSettings.port): \(error)"]))
        }
    }

    override func broadcastPaused() { SharedSettings.lastStatus = "Tạm dừng" }
    override func broadcastResumed() {
        SharedSettings.lastStatus = "Đang phát"
        state.async { self.encoder?.requestKeyframe() }
    }

    override func broadcastFinished() {
        server.send(pcmMessage(.bye))
        statsTimer?.cancel()
        state.sync {
            encoder?.invalidate()
            encoder = nil
            connected = false
        }
        server.stop()
        SharedSettings.broadcastActive = false
        SharedSettings.hostConnected = false
        SharedSettings.lastStatus = "Đã dừng phát"
    }

    override func processSampleBuffer(_ sampleBuffer: CMSampleBuffer, with sampleBufferType: RPSampleBufferType) {
        guard sampleBufferType == .video else { return }  // audio is not mirrored (yet)
        let enc: VideoEncoder? = state.sync { connected ? encoder : nil }
        guard let enc else { return }  // nobody watching: don't spend battery on encoding
        enc.encode(sampleBuffer, rotation: rotation(of: sampleBuffer))
    }

    // MARK: - Host session

    private func hostConnected() {
        let screen = UIScreen.main
        let px = screen.nativeBounds.size          // portrait pixels
        let pt = screen.bounds.size                // points, current orientation
        let hello = PCMPayload.hello(
            pixelW: Int(px.width), pixelH: Int(px.height),
            pointW: Int(min(pt.width, pt.height)), pointH: Int(max(pt.width, pt.height)),
            maxFps: screen.maximumFramesPerSecond,
            codecMask: 0b11,
            caps: PCM.capTextPaste | PCM.capLowLatencyRateControl | PCM.capDownscale,
            name: UIDevice.current.name,
            appVersion: Bundle.main.object(forInfoDictionaryKey: "CFBundleShortVersionString") as? String ?? "?",
            osVersion: UIDevice.current.systemVersion)
        server.send(pcmMessage(.hello, payload: hello))
        SharedSettings.hostConnected = true
        SharedSettings.lastStatus = "easyMirror đã kết nối"
        startStats()
    }

    private func hostDisconnected() {
        state.async {
            self.connected = false
            self.encoder?.invalidate()
            self.encoder = nil
        }
        statsTimer?.cancel()
        statsTimer = nil
        SharedSettings.hostConnected = false
        SharedSettings.lastStatus = "Mất kết nối với easyMirror, đang chờ…"
    }

    private func handle(_ m: PCMMessage) {
        guard let type = PCM.MsgType(rawValue: m.type) else { return }
        switch type {
        case .config:
            guard let cfg = StreamConfig.decode(m.payload) else { return }
            state.async {
                if let enc = self.encoder {
                    enc.update(config: cfg)
                } else {
                    let enc = VideoEncoder(config: cfg)
                    enc.onOutput = { [weak self] out in self?.send(out) }
                    self.encoder = enc
                }
                self.connected = true
            }
        case .ping:
            var r = ByteReader(m.payload)
            let hostSend = r.u64()
            server.send(pcmMessage(.pong, payload: PCMPayload.pong(hostSendUs: hostSend, deviceRecvUs: PCM.nowUs())))
        case .requestKeyframe:
            state.async { self.encoder?.requestKeyframe() }
        case .textPaste:
            let text = String(decoding: m.payload, as: UTF8.self)
            DispatchQueue.main.async {
                // Experimental: depends on the extension being allowed to write the pasteboard.
                UIPasteboard.general.string = text
                let ok = UIPasteboard.general.string == text
                self.server.send(pcmMessage(.textPasteAck, payload: Data([ok ? 1 : 0])))
            }
        case .bye:
            hostDisconnected()
        default:
            break
        }
    }

    private func send(_ out: VideoEncoder.Output) {
        if let ps = out.parameterSets {
            server.send(pcmMessage(.videoConfig, payload: PCMPayload.videoConfig(
                codec: out.codec, rotation: out.rotation, width: out.width, height: out.height, parameterSets: ps)))
        }
        server.sendVideo(pcmMessage(.videoFrame, flags: PCM.frameFlags(keyframe: out.keyframe, rotation: out.rotation),
                                    timestampUs: out.captureUs, payload: out.annexB),
                         keyframe: out.keyframe)
    }

    // MARK: - Helpers

    /// Clockwise quarter turns the PC must apply (ReplayKit keeps the panel's portrait layout).
    private func rotation(of sample: CMSampleBuffer) -> UInt8 {
        guard let n = CMGetAttachment(sample, key: RPVideoSampleOrientationKey as CFString, attachmentModeOut: nil) as? NSNumber,
              let o = CGImagePropertyOrientation(rawValue: n.uint32Value) else { return 0 }
        switch o {
        case .right, .rightMirrored: return 1
        case .down, .downMirrored: return 2
        case .left, .leftMirrored: return 3
        default: return 0
        }
    }

    private func startStats() {
        statsTimer?.cancel()
        let t = DispatchSource.makeTimerSource(queue: DispatchQueue.global(qos: .utility))
        t.schedule(deadline: .now() + 1, repeating: 1)
        t.setEventHandler { [weak self] in
            guard let self else { return }
            let enc: VideoEncoder? = self.state.sync { self.encoder }
            let payload = PCMPayload.stats(
                encoded: enc?.encodedFrames ?? 0, dropped: self.server.droppedFrames,
                avgEncodeUs: UInt32(enc?.avgEncodeUs ?? 0), queuedBytes: UInt32(self.server.queuedBytes),
                memoryKB: UInt32(Self.memoryFootprintKB()))
            self.server.send(pcmMessage(.stats, payload: payload))
        }
        t.resume()
        statsTimer = t
    }

    private static func memoryFootprintKB() -> UInt64 {
        var info = task_vm_info_data_t()
        var count = mach_msg_type_number_t(MemoryLayout<task_vm_info_data_t>.size / MemoryLayout<natural_t>.size)
        let kr = withUnsafeMutablePointer(to: &info) {
            $0.withMemoryRebound(to: integer_t.self, capacity: Int(count)) {
                task_info(mach_task_self_, task_flavor_t(TASK_VM_INFO), $0, &count)
            }
        }
        return kr == KERN_SUCCESS ? info.phys_footprint / 1024 : 0
    }
}
