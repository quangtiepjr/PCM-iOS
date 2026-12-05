// Settings shared between the app and the broadcast extension through an
// App Group. Change `appGroup` together with the entitlements in project.yml.
import Foundation

enum SharedSettings {
    static let appGroup = "group.com.example.pcmios"
    /// Bundle ID of the embedded broadcast extension, read from the installed
    /// app. Sideloading tools re-sign with new bundle IDs, so a hard-coded ID
    /// would stop the picker from pre-selecting PCM Broadcast.
    static var extensionBundleID: String {
        if let plugins = Bundle.main.builtInPlugInsURL,
           let items = try? FileManager.default.contentsOfDirectory(at: plugins, includingPropertiesForKeys: nil),
           let appex = items.first(where: { $0.pathExtension == "appex" }),
           let id = Bundle(url: appex)?.bundleIdentifier {
            return id
        }
        return (Bundle.main.bundleIdentifier ?? "com.example.pcmios.PCMCompanion") + ".PCMBroadcast"
    }

    private static var defaults: UserDefaults { UserDefaults(suiteName: appGroup) ?? .standard }

    static var port: UInt16 {
        get {
            let v = defaults.integer(forKey: "port")
            return v > 0 && v < 65536 ? UInt16(v) : PCM.defaultPort
        }
        set { defaults.set(Int(newValue), forKey: "port") }
    }

    /// Written by the extension so the app can show live status.
    static var broadcastActive: Bool {
        get { defaults.bool(forKey: "broadcastActive") }
        set { defaults.set(newValue, forKey: "broadcastActive") }
    }

    static var hostConnected: Bool {
        get { defaults.bool(forKey: "hostConnected") }
        set { defaults.set(newValue, forKey: "hostConnected") }
    }

    static var lastStatus: String {
        get { defaults.string(forKey: "lastStatus") ?? "" }
        set { defaults.set(newValue, forKey: "lastStatus") }
    }
}
