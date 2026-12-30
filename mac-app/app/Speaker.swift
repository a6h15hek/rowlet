// Where the sound comes out: connects this Mac with a paired Bluetooth speaker and sends the sound there, or brings it back to the Mac.
// The helper calls it as:  Rowlet --speaker list [on] | now | theatre [name] [--at 25] | mac [name]      The answer is one line of JSON. "on": Bluetooth is switched on if it is off
import CoreAudio
import CoreBluetooth
import Foundation
import IOBluetooth

private func answer(_ o: [String: Any], _ code: Int32 = 0) -> Never {
    if let d = try? JSONSerialization.data(withJSONObject: o, options: [.sortedKeys]) { FileHandle.standardOutput.write(d); FileHandle.standardOutput.write(Data([10])) }
    exit(code)
}
private func wait(_ seconds: Double, until good: () -> Bool = { false }) { let end = Date().addingTimeInterval(seconds); while !good() && Date() < end { RunLoop.current.run(until: Date().addingTimeInterval(0.1)) } }

// ---------------------------------------------------------------- the outputs for sound that macOS knows
struct Output { let id: AudioObjectID, name: String, bluetooth: Bool, own: Bool }
private func address(_ what: AudioObjectPropertySelector, _ scope: AudioObjectPropertyScope = kAudioObjectPropertyScopeGlobal) -> AudioObjectPropertyAddress { AudioObjectPropertyAddress(mSelector: what, mScope: scope, mElement: kAudioObjectPropertyElementMain) }
private func number(_ id: AudioObjectID, _ what: AudioObjectPropertySelector) -> UInt32 { var a = address(what), v: UInt32 = 0, n = UInt32(MemoryLayout<UInt32>.size); AudioObjectGetPropertyData(id, &a, 0, nil, &n, &v); return v }
func outputs() -> [Output] {
    var a = address(kAudioHardwarePropertyDevices), n: UInt32 = 0
    guard AudioObjectGetPropertyDataSize(AudioObjectID(kAudioObjectSystemObject), &a, 0, nil, &n) == noErr, n > 0 else { return [] }
    var ids = [AudioObjectID](repeating: 0, count: Int(n) / MemoryLayout<AudioObjectID>.size)
    guard AudioObjectGetPropertyData(AudioObjectID(kAudioObjectSystemObject), &a, 0, nil, &n, &ids) == noErr else { return [] }
    return ids.compactMap { id in
        var s = address(kAudioDevicePropertyStreams, kAudioObjectPropertyScopeOutput), m: UInt32 = 0
        guard AudioObjectGetPropertyDataSize(id, &s, 0, nil, &m) == noErr, m > 0 else { return nil }      // it has no output
        var q = address(kAudioObjectPropertyName), size = UInt32(MemoryLayout<Unmanaged<CFString>?>.size), text: Unmanaged<CFString>?
        guard AudioObjectGetPropertyData(id, &q, 0, nil, &size, &text) == noErr, let name = text?.takeRetainedValue() as String? else { return nil }
        let way = number(id, kAudioDevicePropertyTransportType)
        return Output(id: id, name: name, bluetooth: way == kAudioDeviceTransportTypeBluetooth || way == kAudioDeviceTransportTypeBluetoothLE, own: way == kAudioDeviceTransportTypeBuiltIn)
    }
}
func current() -> AudioObjectID { number(AudioObjectID(kAudioObjectSystemObject), kAudioHardwarePropertyDefaultOutputDevice) }
func choose(_ o: Output) -> Bool {
    var a = address(kAudioHardwarePropertyDefaultOutputDevice), id = o.id
    return AudioObjectSetPropertyData(AudioObjectID(kAudioObjectSystemObject), &a, 0, nil, UInt32(MemoryLayout<AudioObjectID>.size), &id) == noErr
}

func set_volume(_ id: AudioObjectID, _ part: Float32) {                         // before the sound goes there, so that nobody gets a fright
    var v = max(0, min(1, part))
    for (what, element) in [(0x766D7663, kAudioObjectPropertyElementMain), (kAudioDevicePropertyVolumeScalar, kAudioObjectPropertyElementMain), (kAudioDevicePropertyVolumeScalar, 1), (kAudioDevicePropertyVolumeScalar, 2)] as [(AudioObjectPropertySelector, AudioObjectPropertyElement)] {      // the first one is what the slider of macOS uses
        var a = AudioObjectPropertyAddress(mSelector: what, mScope: kAudioObjectPropertyScopeOutput, mElement: element)
        if AudioObjectHasProperty(id, &a), AudioObjectSetPropertyData(id, &a, 0, nil, UInt32(MemoryLayout<Float32>.size), &v) == noErr, element == kAudioObjectPropertyElementMain { return }
    }
}

// ---------------------------------------------------------------- Bluetooth
private final class Door: NSObject, CBCentralManagerDelegate {                  // asks the person once for the permission, and tells if Bluetooth is on
    var state = CBManagerState.unknown
    private var manager: CBCentralManager?
    override init() { super.init(); manager = CBCentralManager(delegate: self, queue: nil, options: [CBCentralManagerOptionShowPowerAlertKey: false]) }
    func centralManagerDidUpdateState(_ m: CBCentralManager) { state = m.state }
}
private func power_on() {                                                      // macOS has no public way for this. The well-known tool blueutil does it like this too
    guard let lib = dlopen("/System/Library/Frameworks/IOBluetooth.framework/IOBluetooth", RTLD_NOW), let f = dlsym(lib, "IOBluetoothPreferenceSetControllerPowerState") else { return }
    unsafeBitCast(f, to: (@convention(c) (Int32) -> Void).self)(1)
}
private func open(_ on: Bool) {
    let door = Door()
    wait(60) { CBManager.authorization != .notDetermined && door.state != .unknown }
    if CBManager.authorization != .allowedAlways { answer(["ok": false, "why": "Bluetooth is not allowed for Rowlet. Switch it on in System Settings > Privacy & Security > Bluetooth"], 2) }
    if door.state == .poweredOff && on { power_on(); wait(9) { door.state == .poweredOn }; wait(1) }      // only when somebody asks for the home theatre
    if door.state == .poweredOff { answer(["ok": false, "why": "Bluetooth is switched off on this Mac"], 2) }
}
private func speakers() -> [IOBluetoothDevice] { (IOBluetoothDevice.pairedDevices() as? [IOBluetoothDevice] ?? []).filter { $0.deviceClassMajor == BluetoothDeviceClassMajor(kBluetoothDeviceClassMajorAudio) || $0.isHandsFreeDevice || ($0.name ?? "").range(of: "boat|aavante|sound ?bar|speaker", options: [.regularExpression, .caseInsensitive]) != nil } }
private func points(_ d: IOBluetoothDevice) -> Int {                           // how much it looks like the home theatre, and not like headphones
    let n = (d.name ?? "").lowercased(), minor = Int(d.deviceClassMinor); var p = 0
    if n.range(of: "aavante|sound ?bar|theat|\\bbar\\b", options: .regularExpression) != nil { p += 10 }
    if n.contains("boat") { p += 3 }
    if n.range(of: "rockerz|airdopes|earphone|headphone|buds|nirvana|headset|watch", options: .regularExpression) != nil { p -= 20 }
    if [kBluetoothDeviceClassMinorAudioLoudspeaker, kBluetoothDeviceClassMinorAudioHiFi, kBluetoothDeviceClassMinorAudioPortable].contains(minor) { p += 4 }
    if minor == kBluetoothDeviceClassMinorAudioHeadphones { p -= 4 }
    return p
}

func speaker(_ words: [String]) -> Never {
    var rest = Array(words.dropFirst()), at: Float32?
    if let i = rest.firstIndex(of: "--at"), i + 1 < rest.count { at = Float32(rest[i + 1]).map { $0 / 100 }; rest.removeSubrange(i...(i + 1)) }
    let wish = words.first ?? "list", name = rest.joined(separator: " ").lowercased()
    if wish == "mac" {
        let all = outputs()                                                    // the one that was used before the home theatre, or the loudspeakers of the Mac
        guard let o = all.first(where: { !name.isEmpty && !$0.bluetooth && $0.name.lowercased() == name }) ?? all.first(where: { $0.own }) else { answer(["ok": false, "why": "this Mac has no loudspeaker of its own"], 1) }
        answer(["ok": choose(o), "name": o.name])
    }
    if wish == "now" { let id = current(), o = outputs().first { $0.id == id }; answer(["ok": o != nil, "name": o?.name ?? "", "bluetooth": o?.bluetooth ?? false]) }      // needs no permission
    open(wish == "theatre" || name == "on")
    let all = speakers()
    if wish == "list" { let now = current(); answer(["ok": true, "paired": all.map { ["name": $0.name ?? "?", "connected": $0.isConnected(), "points": points($0)] as [String: Any] }, "outputs": outputs().map { ["name": $0.name, "bluetooth": $0.bluetooth, "now": $0.id == now] as [String: Any] }]) }
    guard let d = name.isEmpty ? all.filter({ points($0) > 0 }).max(by: { points($0) < points($1) }) : all.first(where: { ($0.name ?? "").lowercased() == name }) else { answer(["ok": false, "why": "no paired home theatre was found", "paired": all.map { $0.name ?? "?" }], 1) }
    let title = d.name ?? "?"
    func output() -> Output? { outputs().first { $0.bluetooth && $0.name == title } ?? outputs().first { $0.bluetooth && ($0.name.contains(title) || title.contains($0.name)) } }
    for round in 0..<2 {
        if !d.isConnected() { let r = d.openConnection(nil, withPageTimeout: BluetoothHCIPageTimeout(8000), authenticationRequired: false); if r != kIOReturnSuccess { answer(["ok": false, "why": "it does not answer", "name": title, "code": Int(r)], 1) } }
        wait(round == 0 ? 7 : 9) { output() != nil }
        if let o = output() {
            wait(0.4)
            if let at { set_volume(o.id, at) }
            let good = choose(o)
            wait(0.3)
            answer(["ok": good && current() == o.id, "name": title])
        }
        d.closeConnection()                                                    // connected, but without sound: once more from the beginning
        wait(1.5)
    }
    answer(["ok": false, "why": "it is connected, but macOS shows no output for sound", "name": title], 1)
}
