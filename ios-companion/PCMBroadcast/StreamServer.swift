// Single-client TCP server bound to the iPhone's loopback interface.
// The PC reaches it through usbmuxd over the USB cable; binding to loopback
// keeps the screen stream unreachable from Wi-Fi or cellular networks.
import Foundation
import Network

final class StreamServer {
    var onConnected: (() -> Void)?
    var onDisconnected: (() -> Void)?
    var onMessage: ((PCMMessage) -> Void)?
    var onNeedKeyframe: (() -> Void)?

    private let queue = DispatchQueue(label: "pcm.server", qos: .userInteractive)
    private var listener: NWListener?
    private var connection: NWConnection?
    private var parser = PCMParser()

    // Back-pressure (only touched on `queue`)
    private var inFlightBytes = 0
    private var dropUntilKeyframe = false
    private(set) var droppedFrames: UInt32 = 0
    private let maxInFlightBytes = 3 * 1024 * 1024

    func start(port: UInt16) throws {
        let params = NWParameters.tcp
        params.allowLocalEndpointReuse = true
        if let tcp = params.defaultProtocolStack.transportProtocol as? NWProtocolTCP.Options {
            tcp.noDelay = true
        }
        params.requiredLocalEndpoint = .hostPort(host: .ipv4(.loopback), port: NWEndpoint.Port(rawValue: port)!)
        let l = try NWListener(using: params)
        l.newConnectionHandler = { [weak self] conn in self?.accept(conn) }
        l.stateUpdateHandler = { state in
            if case let .failed(err) = state { SharedSettings.lastStatus = "Listener failed: \(err)" }
        }
        l.start(queue: queue)
        listener = l
    }

    func stop() {
        queue.sync {
            connection?.cancel()
            connection = nil
            listener?.cancel()
            listener = nil
        }
    }

    var queuedBytes: Int { queue.sync { inFlightBytes } }

    private func accept(_ conn: NWConnection) {
        // A new host connection replaces the old one (PC-side reconnect).
        connection?.cancel()
        connection = conn
        parser = PCMParser()
        inFlightBytes = 0
        dropUntilKeyframe = false
        conn.stateUpdateHandler = { [weak self, weak conn] state in
            guard let self, let conn, conn === self.connection else { return }
            switch state {
            case .ready:
                self.onConnected?()
                self.receive(on: conn)
            case .failed, .cancelled:
                self.connection = nil
                self.onDisconnected?()
            default:
                break
            }
        }
        conn.start(queue: queue)
    }

    private func receive(on conn: NWConnection) {
        conn.receive(minimumIncompleteLength: 1, maximumLength: 64 * 1024) { [weak self] data, _, isComplete, error in
            guard let self else { return }
            if let data, !data.isEmpty {
                self.parser.feed(data)
                while let m = self.parser.next() { self.onMessage?(m) }
                if self.parser.failed {
                    conn.cancel()
                    return
                }
            }
            if isComplete || error != nil {
                conn.cancel()
                return
            }
            self.receive(on: conn)
        }
    }

    /// Control messages are never dropped.
    func send(_ data: Data) {
        queue.async { [weak self] in self?.write(data) }
    }

    /// Video frames are dropped under back-pressure; after a drop every frame
    /// up to the next keyframe is discarded (they would reference missing data).
    func sendVideo(_ data: Data, keyframe: Bool) {
        queue.async { [weak self] in
            guard let self, self.connection != nil else { return }
            if keyframe { self.dropUntilKeyframe = false }
            if self.dropUntilKeyframe || (!keyframe && self.inFlightBytes > self.maxInFlightBytes) {
                self.droppedFrames &+= 1
                if !self.dropUntilKeyframe {
                    self.dropUntilKeyframe = true
                    self.onNeedKeyframe?()
                }
                return
            }
            self.write(data)
        }
    }

    private func write(_ data: Data) {
        guard let conn = connection else { return }
        inFlightBytes += data.count
        conn.send(content: data, completion: .contentProcessed { [weak self] _ in
            self?.inFlightBytes -= data.count
        })
    }
}
