// PCM wire protocol v1 — Swift side. Must stay byte-compatible with
// src/core/PcmProtocol.h (see docs/PROTOCOL.md). All integers big-endian.
import CoreMedia
import Foundation

enum PCM {
    static let magic: UInt32 = 0x5043_4D31  // "PCM1"
    static let version: UInt8 = 1
    static let headerSize = 20
    static let maxPayload = 16 * 1024 * 1024
    static let defaultPort: UInt16 = 41720

    enum MsgType: UInt8 {
        case hello = 0x01, config = 0x02, videoConfig = 0x03, videoFrame = 0x04
        case ping = 0x05, pong = 0x06, requestKeyframe = 0x07, stats = 0x08
        case textPaste = 0x09, textPasteAck = 0x0A, bye = 0x0F
    }

    enum Codec: UInt8 { case h264 = 1, hevc = 2 }

    static let flagKeyframe: UInt16 = 0x0001
    static func frameFlags(keyframe: Bool, rotation: UInt8) -> UInt16 {
        (keyframe ? flagKeyframe : 0) | ((UInt16(rotation) & 0x3) << 8)
    }

    static let capTextPaste: UInt32 = 1 << 0
    static let capLowLatencyRateControl: UInt32 = 1 << 1
    static let capDownscale: UInt32 = 1 << 2

    static let cfgLowLatency: UInt8 = 1 << 0
    static let cfgGaming: UInt8 = 1 << 1

    /// Monotonic device clock in microseconds (host time, same base as ReplayKit PTS).
    static func nowUs() -> UInt64 {
        let t = CMClockGetTime(CMClockGetHostTimeClock())
        return UInt64(max(0, CMTimeGetSeconds(t)) * 1_000_000)
    }
}

struct ByteWriter {
    private(set) var data = Data()

    mutating func u8(_ v: UInt8) { data.append(v) }
    mutating func u16(_ v: UInt16) { withUnsafeBytes(of: v.bigEndian) { data.append(contentsOf: $0) } }
    mutating func u32(_ v: UInt32) { withUnsafeBytes(of: v.bigEndian) { data.append(contentsOf: $0) } }
    mutating func u64(_ v: UInt64) { withUnsafeBytes(of: v.bigEndian) { data.append(contentsOf: $0) } }
    mutating func bytes(_ d: Data) { data.append(d) }
    mutating func str16(_ s: String) {
        var b = Data(s.utf8)
        if b.count > 0xFFFF { b = b.prefix(0xFFFF) }
        u16(UInt16(b.count))
        data.append(b)
    }
}

struct ByteReader {
    private let data: Data
    private var pos: Int
    private(set) var ok = true

    init(_ d: Data) {
        data = d
        pos = d.startIndex
    }

    private mutating func take(_ n: Int) -> Data? {
        guard ok, data.endIndex - pos >= n else {
            ok = false
            return nil
        }
        defer { pos += n }
        return data.subdata(in: pos..<(pos + n))
    }

    private mutating func bigEndian(_ n: Int) -> UInt64 {
        guard let d = take(n) else { return 0 }
        var v: UInt64 = 0
        for b in d { v = (v << 8) | UInt64(b) }
        return v
    }

    mutating func u8() -> UInt8 { UInt8(truncatingIfNeeded: bigEndian(1)) }
    mutating func u16() -> UInt16 { UInt16(truncatingIfNeeded: bigEndian(2)) }
    mutating func u32() -> UInt32 { UInt32(truncatingIfNeeded: bigEndian(4)) }
    mutating func u64() -> UInt64 { bigEndian(8) }
    mutating func rest() -> Data { take(data.endIndex - pos) ?? Data() }
}

func pcmMessage(_ type: PCM.MsgType, flags: UInt16 = 0, timestampUs: UInt64 = PCM.nowUs(), payload: Data = Data()) -> Data {
    var w = ByteWriter()
    w.u32(PCM.magic)
    w.u8(PCM.version)
    w.u8(type.rawValue)
    w.u16(flags)
    w.u32(UInt32(payload.count))
    w.u64(timestampUs)
    w.bytes(payload)
    return w.data
}

struct PCMMessage {
    let type: UInt8
    let flags: UInt16
    let timestampUs: UInt64
    let payload: Data
}

/// Incremental parser for messages coming from the PC.
struct PCMParser {
    private var buffer = Data()
    private(set) var failed = false

    mutating func feed(_ d: Data) { buffer.append(d) }

    mutating func next() -> PCMMessage? {
        guard !failed, buffer.count >= PCM.headerSize else { return nil }
        var r = ByteReader(buffer.prefix(PCM.headerSize))
        let magic = r.u32(), version = r.u8(), type = r.u8(), flags = r.u16(), length = Int(r.u32()), ts = r.u64()
        guard magic == PCM.magic, version == PCM.version, length <= PCM.maxPayload else {
            failed = true
            return nil
        }
        guard buffer.count >= PCM.headerSize + length else { return nil }
        let start = buffer.startIndex + PCM.headerSize
        let payload = buffer.subdata(in: start..<(start + length))
        buffer = Data(buffer.suffix(from: start + length))
        return PCMMessage(type: type, flags: flags, timestampUs: ts, payload: payload)
    }
}

struct StreamConfig: Equatable {
    var codec: PCM.Codec = .h264
    var flags: UInt8 = PCM.cfgLowLatency
    var fps: Int = 60
    var bitrate: Int = 8_000_000
    var maxLongSide: Int = 0
    var keyframeIntervalMs: Int = 2000

    var lowLatency: Bool { flags & PCM.cfgLowLatency != 0 }
    var gaming: Bool { flags & PCM.cfgGaming != 0 }

    static func decode(_ d: Data) -> StreamConfig? {
        var r = ByteReader(d)
        let codec = PCM.Codec(rawValue: r.u8())
        var c = StreamConfig()
        c.flags = r.u8()
        c.fps = Int(r.u16())
        c.bitrate = Int(r.u32())
        c.maxLongSide = Int(r.u16())
        c.keyframeIntervalMs = Int(r.u32())
        guard r.ok, let codec else { return nil }
        c.codec = codec
        c.fps = min(max(c.fps, 10), 120)
        c.bitrate = min(max(c.bitrate, 500_000), 80_000_000)
        return c
    }
}

enum PCMPayload {
    static func hello(pixelW: Int, pixelH: Int, pointW: Int, pointH: Int, maxFps: Int, codecMask: UInt16,
                      caps: UInt32, name: String, appVersion: String, osVersion: String) -> Data {
        var w = ByteWriter()
        w.u16(UInt16(PCM.version))
        w.u32(UInt32(pixelW))
        w.u32(UInt32(pixelH))
        w.u32(UInt32(pointW))
        w.u32(UInt32(pointH))
        w.u16(UInt16(maxFps))
        w.u16(codecMask)
        w.u32(caps)
        w.str16(name)
        w.str16(appVersion)
        w.str16(osVersion)
        return w.data
    }

    static func videoConfig(codec: PCM.Codec, rotation: UInt8, width: Int, height: Int, parameterSets: Data) -> Data {
        var w = ByteWriter()
        w.u8(codec.rawValue)
        w.u8(rotation & 3)
        w.u16(0)
        w.u32(UInt32(width))
        w.u32(UInt32(height))
        w.bytes(parameterSets)
        return w.data
    }

    static func pong(hostSendUs: UInt64, deviceRecvUs: UInt64) -> Data {
        var w = ByteWriter()
        w.u64(hostSendUs)
        w.u64(deviceRecvUs)
        w.u64(PCM.nowUs())
        return w.data
    }

    static func stats(encoded: UInt32, dropped: UInt32, avgEncodeUs: UInt32, queuedBytes: UInt32, memoryKB: UInt32) -> Data {
        var w = ByteWriter()
        w.u32(encoded)
        w.u32(dropped)
        w.u32(avgEncodeUs)
        w.u32(queuedBytes)
        w.u32(memoryKB)
        return w.data
    }
}
