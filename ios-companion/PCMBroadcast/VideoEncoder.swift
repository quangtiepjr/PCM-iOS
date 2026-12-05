// Hardware H.264/HEVC encoder (VideoToolbox) tuned for interactive latency:
// real-time mode, no frame reordering (no B-frames), low-latency rate control
// for H.264, Annex-B output with in-band parameter sets on every keyframe.
import CoreMedia
import CoreVideo
import Foundation
import VideoToolbox

final class VideoEncoder {
    struct Output {
        let codec: PCM.Codec
        let annexB: Data
        let keyframe: Bool
        let captureUs: UInt64
        let rotation: UInt8
        let width: Int
        let height: Int
        let parameterSets: Data?  // set when they changed (send a VideoConfig)
        let encodeUs: UInt64
    }

    var onOutput: ((Output) -> Void)?

    private var config: StreamConfig
    private var session: VTCompressionSession?
    private var width = 0, height = 0
    private var lastParameterSets = Data()
    private var forceKeyframe = true
    private var transfer: VTPixelTransferSession?
    private var pool: CVPixelBufferPool?
    private var poolSize = (0, 0)
    private let lock = NSLock()        // session / config state (encode thread)
    private let outLock = NSLock()     // output state (VideoToolbox thread)
    private var encoded: UInt32 = 0
    private var avgEncode: Double = 0

    var encodedFrames: UInt32 { outLock.lock(); defer { outLock.unlock() }; return encoded }
    var avgEncodeUs: Double { outLock.lock(); defer { outLock.unlock() }; return avgEncode }

    init(config: StreamConfig) { self.config = config }

    deinit { invalidate() }

    func update(config newConfig: StreamConfig) {
        lock.lock()
        defer { lock.unlock() }
        guard newConfig != config else { return }
        config = newConfig
        invalidateLocked()  // recreated with the new settings on the next frame
    }

    func requestKeyframe() {
        lock.lock()
        forceKeyframe = true
        lock.unlock()
    }

    func invalidate() {
        lock.lock()
        invalidateLocked()
        lock.unlock()
    }

    private func invalidateLocked() {
        if let s = session {
            VTCompressionSessionCompleteFrames(s, untilPresentationTimeStamp: .invalid)
            VTCompressionSessionInvalidate(s)
        }
        session = nil
        outLock.lock()
        lastParameterSets = Data()
        outLock.unlock()
        forceKeyframe = true
    }

    // MARK: - Encoding

    func encode(_ sample: CMSampleBuffer, rotation: UInt8) {
        guard let src = CMSampleBufferGetImageBuffer(sample) else { return }
        lock.lock()
        defer { lock.unlock() }

        var pixelBuffer = src
        let (w, h) = targetSize(CVPixelBufferGetWidth(src), CVPixelBufferGetHeight(src))
        if w != CVPixelBufferGetWidth(src) || h != CVPixelBufferGetHeight(src) {
            guard let scaled = scale(src, to: (w, h)) else { return }
            pixelBuffer = scaled
        }
        if session == nil || w != width || h != height {
            invalidateLocked()
            guard createSession(width: w, height: h) else { return }
        }
        guard let session else { return }

        let pts = CMSampleBufferGetPresentationTimeStamp(sample)
        var captureUs = UInt64(max(0, CMTimeGetSeconds(pts)) * 1_000_000)
        let now = PCM.nowUs()
        // ReplayKit stamps frames with host time; fall back if that ever changes.
        if captureUs == 0 || captureUs > now || now - captureUs > 5_000_000 { captureUs = now }

        var props: [CFString: Any]? = nil
        if forceKeyframe {
            props = [kVTEncodeFrameOptionKey_ForceKeyFrame: true]
            forceKeyframe = false
        }
        let started = PCM.nowUs()
        let size = (w, h)
        let status = VTCompressionSessionEncodeFrame(
            session, imageBuffer: pixelBuffer, presentationTimeStamp: pts, duration: .invalid,
            frameProperties: props.map { $0 as CFDictionary }, infoFlagsOut: nil
        ) { [weak self] status, _, sbuf in
            guard let self, status == noErr, let sbuf else { return }
            self.handle(sbuf, captureUs: captureUs, rotation: rotation, started: started, size: size)
        }
        if status != noErr {
            SharedSettings.lastStatus = "Encode error \(status)"
            invalidateLocked()
        }
    }

    private func targetSize(_ w: Int, _ h: Int) -> (Int, Int) {
        let maxSide = config.maxLongSide
        guard maxSide > 0, max(w, h) > maxSide else { return (w, h) }
        let s = Double(maxSide) / Double(max(w, h))
        // Even dimensions keep 4:2:0 chroma aligned.
        return (Int(Double(w) * s) & ~1, Int(Double(h) * s) & ~1)
    }

    private func scale(_ src: CVPixelBuffer, to size: (Int, Int)) -> CVPixelBuffer? {
        if transfer == nil {
            var t: VTPixelTransferSession?
            VTPixelTransferSessionCreate(allocator: nil, pixelTransferSessionOut: &t)
            transfer = t
        }
        if pool == nil || poolSize != size {
            let attrs: [CFString: Any] = [
                kCVPixelBufferPixelFormatTypeKey: CVPixelBufferGetPixelFormatType(src),
                kCVPixelBufferWidthKey: size.0,
                kCVPixelBufferHeightKey: size.1,
                kCVPixelBufferIOSurfacePropertiesKey: [:] as [String: Any],
            ]
            var p: CVPixelBufferPool?
            CVPixelBufferPoolCreate(nil, [kCVPixelBufferPoolMinimumBufferCountKey: 3] as CFDictionary,
                                    attrs as CFDictionary, &p)
            pool = p
            poolSize = size
        }
        guard let transfer, let pool else { return nil }
        var out: CVPixelBuffer?
        guard CVPixelBufferPoolCreatePixelBuffer(nil, pool, &out) == kCVReturnSuccess, let out else { return nil }
        return VTPixelTransferSessionTransferImage(transfer, from: src, to: out) == noErr ? out : nil
    }

    private func set(_ s: VTCompressionSession, _ key: CFString, _ value: Any) {
        let st = VTSessionSetProperty(s, key: key, value: value as CFTypeRef)
        if st != noErr { NSLog("PCM: property %@ rejected (%d)", key as String, st) }
    }

    private func createSession(width w: Int, height h: Int) -> Bool {
        var spec: [CFString: Any] = [:]
        if config.codec == .h264 && config.lowLatency {
            spec[kVTVideoEncoderSpecification_EnableLowLatencyRateControl] = true
        }
        var s: VTCompressionSession?
        let st = VTCompressionSessionCreate(
            allocator: nil, width: Int32(w), height: Int32(h),
            codecType: config.codec == .hevc ? kCMVideoCodecType_HEVC : kCMVideoCodecType_H264,
            encoderSpecification: spec as CFDictionary, imageBufferAttributes: nil, compressedDataAllocator: nil,
            outputCallback: nil, refcon: nil, compressionSessionOut: &s)
        guard st == noErr, let s else {
            SharedSettings.lastStatus = "VTCompressionSessionCreate failed \(st)"
            return false
        }
        set(s, kVTCompressionPropertyKey_RealTime, true)
        set(s, kVTCompressionPropertyKey_AllowFrameReordering, false)
        set(s, kVTCompressionPropertyKey_ProfileLevel,
            config.codec == .hevc ? kVTProfileLevel_HEVC_Main_AutoLevel : kVTProfileLevel_H264_High_AutoLevel)
        if config.codec == .h264 { set(s, kVTCompressionPropertyKey_H264EntropyMode, kVTH264EntropyMode_CABAC) }
        set(s, kVTCompressionPropertyKey_AverageBitRate, config.bitrate)
        // Cap bursts at 1.5x the average per second so a scene change cannot flood USB.
        set(s, kVTCompressionPropertyKey_DataRateLimits, [config.bitrate * 3 / 16, 1] as CFArray)
        set(s, kVTCompressionPropertyKey_ExpectedFrameRate, config.fps)
        let keySeconds = max(0.25, Double(config.keyframeIntervalMs) / 1000)
        set(s, kVTCompressionPropertyKey_MaxKeyFrameIntervalDuration, keySeconds)
        set(s, kVTCompressionPropertyKey_MaxKeyFrameInterval, Int(Double(config.fps) * keySeconds))
        set(s, kVTCompressionPropertyKey_MaxFrameDelayCount, 0)
        if config.lowLatency { set(s, kVTCompressionPropertyKey_PrioritizeEncodingSpeedOverQuality, true) }
        set(s, kVTCompressionPropertyKey_ColorPrimaries, kCVImageBufferColorPrimaries_ITU_R_709_2)
        set(s, kVTCompressionPropertyKey_TransferFunction, kCVImageBufferTransferFunction_ITU_R_709_2)
        set(s, kVTCompressionPropertyKey_YCbCrMatrix, kCVImageBufferYCbCrMatrix_ITU_R_709_2)
        VTCompressionSessionPrepareToEncodeFrames(s)
        session = s
        width = w
        height = h
        forceKeyframe = true
        return true
    }

    // MARK: - Output (VideoToolbox thread)

    private func handle(_ sbuf: CMSampleBuffer, captureUs: UInt64, rotation: UInt8, started: UInt64,
                        size: (Int, Int)) {
        guard CMSampleBufferDataIsReady(sbuf), let block = CMSampleBufferGetDataBuffer(sbuf),
              let fmt = CMSampleBufferGetFormatDescription(sbuf) else { return }

        let attachments = CMSampleBufferGetSampleAttachmentsArray(sbuf, createIfNecessary: false) as? [[CFString: Any]]
        let notSync = attachments?.first?[kCMSampleAttachmentKey_NotSync] as? Bool ?? false
        let keyframe = !notSync

        let hevc = CMFormatDescriptionGetMediaSubType(fmt) == kCMVideoCodecType_HEVC
        let (params, nalLength) = parameterSets(fmt, hevc: hevc)

        let total = CMBlockBufferGetDataLength(block)
        var avcc = Data(count: total)
        let copied = avcc.withUnsafeMutableBytes { raw -> OSStatus in
            CMBlockBufferCopyDataBytes(block, atOffset: 0, dataLength: total, destination: raw.baseAddress!)
        }
        guard copied == kCMBlockBufferNoErr else { return }

        // AVCC/HVCC (length-prefixed) -> Annex-B (start codes).
        var annexB = Data(capacity: total + params.count + 64)
        if keyframe { annexB.append(params) }
        let startCode: [UInt8] = [0, 0, 0, 1]
        avcc.withUnsafeBytes { (p: UnsafeRawBufferPointer) in
            var off = 0
            while off + nalLength <= total {
                var len = 0
                for i in 0..<nalLength { len = (len << 8) | Int(p[off + i]) }
                off += nalLength
                guard len > 0, off + len <= total else { break }
                annexB.append(contentsOf: startCode)
                annexB.append(p.baseAddress!.advanced(by: off).assumingMemoryBound(to: UInt8.self), count: len)
                off += len
            }
        }

        var changed: Data? = nil
        let encodeUs = PCM.nowUs() &- started
        outLock.lock()
        if keyframe && params != lastParameterSets {
            lastParameterSets = params
            changed = params
        }
        encoded &+= 1
        avgEncode = avgEncode * 0.95 + Double(encodeUs) * 0.05
        outLock.unlock()
        onOutput?(Output(codec: hevc ? .hevc : .h264, annexB: annexB, keyframe: keyframe, captureUs: captureUs, rotation: rotation,
                         width: size.0, height: size.1, parameterSets: changed, encodeUs: encodeUs))
    }

    private func parameterSets(_ fmt: CMFormatDescription, hevc: Bool) -> (Data, Int) {
        var out = Data()
        var count = 0
        var nalLen: Int32 = 4
        var index = 0
        while true {
            var ptr: UnsafePointer<UInt8>?
            var size = 0
            let st: OSStatus
            if hevc {
                st = CMVideoFormatDescriptionGetHEVCParameterSetAtIndex(
                    fmt, parameterSetIndex: index, parameterSetPointerOut: &ptr, parameterSetSizeOut: &size,
                    parameterSetCountOut: &count, nalUnitHeaderLengthOut: &nalLen)
            } else {
                st = CMVideoFormatDescriptionGetH264ParameterSetAtIndex(
                    fmt, parameterSetIndex: index, parameterSetPointerOut: &ptr, parameterSetSizeOut: &size,
                    parameterSetCountOut: &count, nalUnitHeaderLengthOut: &nalLen)
            }
            guard st == noErr, let ptr else { break }
            out.append(contentsOf: [0, 0, 0, 1])
            out.append(ptr, count: size)
            index += 1
            if index >= count { break }
        }
        return (out, Int(nalLen))
    }
}
