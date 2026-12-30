// Rowlet in the menu bar of the Mac: two small eyes next to battery and clock.
// It starts the helper (helper.mjs), shows what is going on, lets the person choose who works (Claude or Gemini), and asks the person before something is done on this Mac.
import AppKit
import ServiceManagement

let files = FileManager.default, home = files.homeDirectoryForCurrentUser
let dataFolder = home.appendingPathComponent("Library/Application Support/Rowlet"), logFile = home.appendingPathComponent("Library/Logs/Rowlet/session.log")
let sessionName = "LEXA SESSION - CREATED BY COMPUTER"

func read(_ name: String) -> String { ((try? String(contentsOf: dataFolder.appendingPathComponent(name), encoding: .utf8)) ?? "").trimmingCharacters(in: .whitespacesAndNewlines) }
func keep(_ name: String, _ text: String) {
    try? files.createDirectory(at: dataFolder, withIntermediateDirectories: true, attributes: [.posixPermissions: 0o700])
    try? (text + "\n").write(to: dataFolder.appendingPathComponent(name), atomically: true, encoding: .utf8)
}

// ---------------------------------------------------------------- the eyes, the same as on Rowlet's display
enum Look { case open, half, closed, left, right }
func eyes(_ look: Look) -> NSImage {
    let image = NSImage(size: NSSize(width: 26, height: 18), flipped: false) { _ in
        let high: CGFloat = look == .closed ? 2 : look == .half ? 5.5 : 10, aside: CGFloat = look == .left ? -2 : look == .right ? 2 : 0, round = min(3.6, high / 2)
        for x in [3.5, 14.5] as [CGFloat] {
            NSColor.black.setFill()
            NSBezierPath(roundedRect: NSRect(x: x + aside, y: 9 - high / 2, width: 8, height: high), xRadius: round, yRadius: round).fill()
            if high < 8 { continue }
            NSGraphicsContext.current?.compositingOperation = .clear           // the little light in the eye
            NSBezierPath(ovalIn: NSRect(x: x + aside * 1.5 + 4.2, y: 9 + high / 2 - 4, width: 2.4, height: 2.4)).fill()
            NSGraphicsContext.current?.compositingOperation = .sourceOver
        }
        return true
    }
    image.isTemplate = true
    image.accessibilityDescription = "Rowlet"
    return image
}

// ---------------------------------------------------------------- a small window with a question. Only a click on the second button is a yes. Without an answer it closes, and that is a no
final class Question: NSObject {
    private let panel: NSPanel, done: (Bool) -> Void
    private var timer: Timer?, left: Int, over = false
    private let clock = NSTextField(labelWithString: ""), yesButton: NSButton

    init(title: String, text: String, detail: String, no: String, yes: String, seconds: Int, done: @escaping (Bool) -> Void) {
        self.done = done
        left = seconds
        panel = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 460, height: 200), styleMask: [.titled, .nonactivatingPanel, .fullSizeContentView], backing: .buffered, defer: false)
        yesButton = NSButton(title: yes, target: nil, action: nil)
        super.init()
        let picture = NSImageView(image: NSApp.applicationIconImage), head = NSTextField(wrappingLabelWithString: title), words = NSTextField(wrappingLabelWithString: text)
        picture.translatesAutoresizingMaskIntoConstraints = false
        head.font = .boldSystemFont(ofSize: 15)
        words.font = .systemFont(ofSize: 13)
        clock.font = .systemFont(ofSize: 11)
        clock.textColor = .secondaryLabelColor
        for label in [head, words] { label.preferredMaxLayoutWidth = 350; label.isSelectable = false }
        var rows: [NSView] = [head, words]
        if !detail.isEmpty { rows.append(box(detail)) }
        let noButton = NSButton(title: no, target: self, action: #selector(refuse)), gap = NSView()
        yesButton.target = self
        yesButton.action = #selector(allow)
        yesButton.isEnabled = false                                            // for a moment, so that a click that was meant for something else does not count
        gap.setContentHuggingPriority(.init(1), for: .horizontal)
        let buttons = NSStackView(views: [clock, gap, noButton, yesButton])
        rows.append(buttons)
        let column = NSStackView(views: rows)
        column.orientation = .vertical
        column.alignment = .leading
        column.spacing = 10
        let all = NSStackView(views: [picture, column])
        all.alignment = .top
        all.spacing = 14
        all.edgeInsets = NSEdgeInsets(top: 22, left: 18, bottom: 16, right: 18)
        all.translatesAutoresizingMaskIntoConstraints = false
        let content = NSView()
        content.addSubview(all)
        panel.contentView = content
        NSLayoutConstraint.activate([all.topAnchor.constraint(equalTo: content.topAnchor), all.bottomAnchor.constraint(equalTo: content.bottomAnchor), all.leadingAnchor.constraint(equalTo: content.leadingAnchor), all.trailingAnchor.constraint(equalTo: content.trailingAnchor),
                                     picture.widthAnchor.constraint(equalToConstant: 48), picture.heightAnchor.constraint(equalToConstant: 48), column.widthAnchor.constraint(equalToConstant: 370), buttons.widthAnchor.constraint(equalTo: column.widthAnchor)])
        panel.titleVisibility = .hidden
        panel.titlebarAppearsTransparent = true
        panel.isMovableByWindowBackground = true
        panel.level = .floating
        panel.hidesOnDeactivate = false
        panel.isReleasedWhenClosed = false
        panel.collectionBehavior = [.canJoinAllSpaces, .fullScreenAuxiliary]
        panel.setContentSize(all.fittingSize)
    }

    private func box(_ detail: String) -> NSView {
        let text = NSTextView(frame: NSRect(x: 0, y: 0, width: 370, height: 60)), scroll = NSScrollView()
        text.string = detail
        text.isEditable = false
        text.font = .monospacedSystemFont(ofSize: 11.5, weight: .regular)
        text.textContainerInset = NSSize(width: 6, height: 6)
        text.isVerticallyResizable = true
        text.autoresizingMask = [.width]
        text.textContainer?.widthTracksTextView = true
        scroll.documentView = text
        scroll.hasVerticalScroller = true
        scroll.borderType = .lineBorder
        scroll.translatesAutoresizingMaskIntoConstraints = false
        let lines = detail.split(separator: "\n", omittingEmptySubsequences: false).reduce(0) { $0 + 1 + $1.count / 50 }
        scroll.widthAnchor.constraint(equalToConstant: 370).isActive = true
        scroll.heightAnchor.constraint(equalToConstant: CGFloat(min(200, 16 * lines + 14))).isActive = true
        return scroll
    }

    func show() {
        if let s = NSScreen.main?.visibleFrame { panel.setFrameTopLeftPoint(NSPoint(x: s.maxX - panel.frame.width - 14, y: s.maxY - 10)) }
        panel.orderFrontRegardless()                                           // in front, but it does not take the keyboard away
        tick()
        timer = Timer.scheduledTimer(withTimeInterval: 1, repeats: true) { [weak self] _ in self?.tick() }
        DispatchQueue.main.asyncAfter(deadline: .now() + 1) { [weak self] in self?.yesButton.isEnabled = true }
    }
    private func tick() {
        clock.stringValue = left > 600 ? "" : "Closes in \(left) s. Then it is a no."
        if left <= 0 { close(false) }
        left -= 1
    }
    @objc private func allow() { close(true) }
    @objc private func refuse() { close(false) }
    func close(_ yes: Bool) {
        if over { return }
        over = true
        timer?.invalidate()
        panel.orderOut(nil)
        done(yes)
    }
}

// ----------------------------------------------------------------
final class App: NSObject, NSApplicationDelegate, NSMenuDelegate {
    private let item = NSStatusBar.system.statusItem(withLength: NSStatusItem.variableLength)
    private var helper: Process?, pipe: FileHandle?, rest = Data(), leaving = false, tries = 0
    private var rowlet = "offline", claude = "sleeps", task = "", last = "", mode = "", modeOf = "claude", trouble = ""
    private var worker = "claude", works = "claude", there = ["claude"], rests: [String] = [], freeHand = false, agy = "", left = -1.0, extConnected = false, fastRestarts: [Date] = [], wantFastRestart = false      // worker: the chosen one. works: who really works now. freeHand: the person has allowed Gemini everything, in Google's own settings
    private var questions: [Int: Question] = [:], other: Question?, extPanel: NSPanel?, extStatusLabel: NSTextField?, clock: Timer?, step = 0, awake: NSObjectProtocol?
    private var checks: [(name: String, good: Bool, what: String)] = [], health: NSMenuItem?, heardAt = Date(), missed = 0, pulse: Timer?

    func applicationDidFinishLaunching(_ n: Notification) {
        if let me = Bundle.main.bundleIdentifier, NSRunningApplication.runningApplications(withBundleIdentifier: me).count > 1 { NSApp.terminate(nil); return }      // it runs already
        signal(SIGPIPE, SIG_IGN)
        awake = ProcessInfo.processInfo.beginActivity(options: .userInitiatedAllowingIdleSystemSleep, reason: "listens for Rowlet")      // the Mac may sleep, but the app is not slowed down
        let menu = NSMenu()
        menu.delegate = self
        menu.autoenablesItems = false
        item.menu = menu
        look()
        start()
        if read("first.txt").isEmpty { keep("first.txt", "started"); try? SMAppService.mainApp.register() }      // starts with the Mac, until it is switched off in the menu
        if read("youtube.txt").isEmpty { DispatchQueue.main.asyncAfter(deadline: .now() + 1.5) { self.askYouTube() } }
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(wokeUp), name: NSWorkspace.didWakeNotification, object: nil)
        NSWorkspace.shared.notificationCenter.addObserver(self, selector: #selector(frontChanged(_:)), name: NSWorkspace.didActivateApplicationNotification, object: nil)
        pulse = Timer.scheduledTimer(withTimeInterval: 30, repeats: true) { [weak self] _ in self?.feelPulse() }
        pulse?.tolerance = 5
    }
    /// The helper says "I am alive" every 20 seconds. If nothing comes, it is asked, and if it still says nothing, it is started again
    private func feelPulse() {
        guard let h = helper, Date().timeIntervalSince(heardAt) > 65 else { missed = 0; return }
        missed += 1
        if missed < 3 { tell(["do": "ping"]) } else if missed == 3 { h.terminate() } else { kill(h.processIdentifier, SIGKILL); missed = 0 }
    }
    func applicationWillTerminate(_ n: Notification) { leaving = true; tell(["do": "quit"]); usleep(200_000); helper?.terminate() }
    @objc private func wokeUp() { heardAt = Date(); missed = 0; tell(["do": "connect"]) }
    @objc private func frontChanged(_ n: Notification) {
        guard let a = n.userInfo?[NSWorkspace.applicationUserInfoKey] as? NSRunningApplication, let name = a.localizedName else { return }
        tell(["do": "front_app", "name": name])
    }

    // -------------------------------------------- the helper
    private func start() {
        let settings = (try? JSONSerialization.jsonObject(with: Data(read("config.json").utf8))) as? [String: Any]
        let savedNode = settings?["node"] as? String
        let nodeCandidates = ["/opt/homebrew/bin/node", "/usr/local/bin/node", savedNode].compactMap { $0 }
        guard let node = nodeCandidates.first(where: { files.isExecutableFile(atPath: $0) && !$0.contains("/Cellar/node/") }) ?? nodeCandidates.first(where: { files.isExecutableFile(atPath: $0) }), let code = Bundle.main.resourceURL?.appendingPathComponent("helper/helper.mjs") else { trouble = "Node.js was not found. Run install.command again"; look(); return }
        let p = Process(), input = Pipe(), output = Pipe()
        p.executableURL = URL(fileURLWithPath: node)
        p.arguments = [code.path]
        p.currentDirectoryURL = home
        p.environment = ProcessInfo.processInfo.environment.merging(["ROWLET_APP": Bundle.main.executablePath ?? ""]) { $1 }
        p.standardInput = input
        p.standardOutput = output
        p.standardError = FileHandle.nullDevice
        output.fileHandleForReading.readabilityHandler = { h in
            let d = h.availableData
            if d.isEmpty { h.readabilityHandler = nil } else { DispatchQueue.main.async { self.heard(d) } }
        }
        p.terminationHandler = { _ in DispatchQueue.main.async { self.ended() } }
        do { try p.run() } catch { trouble = "The helper does not start: \(error.localizedDescription)"; look(); return }
        helper = p
        heardAt = Date()
        pipe = input.fileHandleForWriting
        rest = Data()
        trouble = ""
        if let front = NSWorkspace.shared.frontmostApplication?.localizedName { tell(["do": "front_app", "name": front]) }
    }
    private func ended() {
        helper = nil
        pipe = nil
        rowlet = "offline"
        claude = "sleeps"
        extConnected = false
        updateExtStatus()
        questions.values.forEach { $0.close(false) }
        questions = [:]
        look()
        if leaving { return }
        let fast = wantFastRestart
        wantFastRestart = false
        tries += 1
        let delay = fast ? 0.5 : min(60, Double(tries) * 3)
        DispatchQueue.main.asyncAfter(deadline: .now() + delay) { if !self.leaving && self.helper == nil { self.start() } }
    }
    private func tell(_ o: [String: Any]) {
        guard let pipe, var d = try? JSONSerialization.data(withJSONObject: o) else { return }
        d.append(10)
        try? pipe.write(contentsOf: d)
    }
    private func heard(_ d: Data) {
        rest.append(d)
        while let i = rest.firstIndex(of: 10) {
            let line = rest.subdata(in: rest.startIndex..<i)
            rest = rest.subdata(in: (i + 1)..<rest.endIndex)
            if let m = (try? JSONSerialization.jsonObject(with: line)) as? [String: Any] { news(m) }
        }
    }
    private func news(_ m: [String: Any]) {
        heardAt = Date()
        if let c = m["check"] as? [[String: Any]] {
            checks = c.map { ($0["name"] as? String ?? "", $0["good"] as? Bool ?? false, $0["what"] as? String ?? "") }
            showChecks()
        }
        if let s = m["rowlet"] as? String {
            rowlet = s
            if s == "online" { tries = 0 }
        }
        if let e = m["ext"] as? Bool { extConnected = e; updateExtStatus() }
        if m["restart"] as? Bool == true {
            let cutoff = Date().addingTimeInterval(-60)
            fastRestarts = fastRestarts.filter { $0 > cutoff }
            if fastRestarts.count < 2 { fastRestarts.append(Date()); tries = 0; wantFastRestart = true }
        }
        if let s = m["mode"] as? String { mode = s; modeOf = m["mode_of"] as? String ?? "claude" }
        if let s = m["worker"] as? String {
            worker = s
            works = m["works"] as? String ?? s
            there = m["there"] as? [String] ?? [s]
            rests = m["rests"] as? [String] ?? []
            freeHand = m["free_hand"] as? Bool ?? false
            agy = m["agy"] as? String ?? ""
            left = m["left"] as? Double ?? -1
        }
        if let s = m["claude"] as? String {
            claude = s
            if s == "works" { task = m["task"] as? String ?? ""; if read("window.txt") != "no" { window(front: false) } }
            if let l = m["last"] as? String { last = l }
        }
        if let a = m["ask"] as? [String: Any], let id = a["id"] as? Int {
            let wish = a["wish"] as? String ?? "", q = Question(title: "Lexa asks you, boss", text: (wish.isEmpty ? "" : "You said: “\(wish)”\n\n") + "For this \(a["who"] as? String ?? "Claude") wants to \(a["what"] as? String ?? "do something"):", detail: a["detail"] as? String ?? "", no: "Don’t allow", yes: "Allow", seconds: 90) { yes in
                self.questions[id] = nil
                self.tell(["do": "answer", "id": id, "allow": yes])
            }
            questions[id] = q
            q.show()
        }
        look()
    }

    // -------------------------------------------- the eyes at the top of the screen
    private func look() {
        clock?.invalidate()
        guard let b = item.button else { return }
        let on = rowlet == "online"
        b.appearsDisabled = !on
        b.toolTip = on ? (claude == "works" ? "Rowlet: \(task)" : "Rowlet is connected") : "Rowlet is not connected"
        if !on { b.image = eyes(.closed); return }
        if claude == "works" {                                                 // it looks here and there while it works
            b.image = eyes([.left, .left, .open, .right, .right, .open][step % 6])
            step += 1
            clock = Timer.scheduledTimer(withTimeInterval: 0.35, repeats: false) { [weak self] _ in self?.look() }
            return
        }
        b.image = eyes(.open)
        clock = Timer.scheduledTimer(withTimeInterval: 9, repeats: false) { [weak self] _ in self?.blink([.half, .closed, .half]) }
        clock?.tolerance = 3
    }
    private func blink(_ looks: [Look]) {
        guard let l = looks.first else { return look() }
        item.button?.image = eyes(l)
        clock = Timer.scheduledTimer(withTimeInterval: 0.07, repeats: false) { [weak self] _ in self?.blink(Array(looks.dropFirst())) }
    }

    // -------------------------------------------- the menu
    func menuNeedsUpdate(_ menu: NSMenu) {
        func line(_ s: String) { let i = NSMenuItem(title: s.count > 70 ? s.prefix(69) + "…" : s, action: nil, keyEquivalent: ""); i.isEnabled = false; menu.addItem(i) }
        func button(_ s: String, _ a: Selector, on: Bool = true, tick: Bool = false, key: String = "") { let i = NSMenuItem(title: s, action: a, keyEquivalent: key); i.target = self; i.isEnabled = on; i.state = tick ? .on : .off; menu.addItem(i) }
        menu.removeAllItems()
        if !trouble.isEmpty { line(trouble) }
        line(rowlet == "online" ? "Rowlet is connected" : rowlet == "refused" ? "Rowlet does not know this Mac yet" : "Rowlet is not found in the network")
        if rowlet == "refused" { line("Say: “Lexa, connect my Mac”") }
        let h = NSMenuItem(title: "", action: nil, keyEquivalent: "")
        h.submenu = NSMenu()
        h.submenu?.autoenablesItems = false
        menu.addItem(h)
        health = h
        showChecks()
        tell(["do": "check"])
        menu.addItem(.separator())
        line(sessionName)
        line(claude == "works" ? "Works on: \(task)" : claude == "ready" ? "Ready for your next wish" : "Sleeps until your next wish")
        if !last.isEmpty { line("Last: \(last)") }
        if mode == "auto" && modeOf == "claude" && works == "claude" { line("Auto mode is on in your Claude Code settings") }
        menu.addItem(workers())
        button("Show What It Does…", #selector(showWindow))
        button("Stop", #selector(stop), on: claude == "works")
        button("Try It: Play Some Music", #selector(tryIt), on: claude != "works" && helper != nil)
        menu.addItem(.separator())
        button(extConnected ? "Rowlet Music Extension: Connected…" : "Set Up Rowlet Music Extension…", #selector(showExtSetup), tick: extConnected)
        button("YouTube Without Asking Me (Claude)", #selector(switchYouTube), tick: read("youtube.txt") == "yes")
        button("Open the Terminal Window With Every Wish", #selector(switchWindow), tick: read("window.txt") != "no")
        button("Start With the Mac", #selector(switchStart), tick: SMAppService.mainApp.status == .enabled)
        menu.addItem(.separator())
        button("Quit Rowlet", #selector(quit), key: "q")
    }
    /// Claude or Gemini: the tick is at the chosen one. If it has reached its limit, the other one works until it is free again
    private func workers() -> NSMenuItem {
        let names = ["claude": "Claude", "gemini": "Gemini"], list = NSMenu(), top = NSMenuItem(title: "Works With: \(names[works] ?? works)" + (works == worker ? "" : " (instead of \(names[worker] ?? worker))"), action: nil, keyEquivalent: "")
        func add(_ title: String, _ action: Selector?, _ what: String = "", tick: Bool = false) { let i = NSMenuItem(title: title, action: action, keyEquivalent: ""); i.target = self; i.representedObject = what; i.isEnabled = action != nil && helper != nil; i.state = tick ? .on : .off; list.addItem(i) }
        list.autoenablesItems = false
        for w in ["claude", "gemini"] { let has = there.contains(w); add((names[w] ?? w) + (has ? "" : " (not installed)"), has ? #selector(change(_:)) : nil, w, tick: w == worker) }
        list.addItem(.separator())
        for r in rests { add(r, nil) }
        add(there.count > 1 ? "If one reaches its limit, the other one takes over" : "With both of them, one takes over when the other reaches its limit", nil)
        if there.contains("gemini") {
            list.addItem(.separator())
            if left >= 0 { add("Gemini: \(Int((left * 100).rounded())) percent of its limit is left", nil) }
            add(freeHand ? "Gemini never asks you: this is your choice in Google’s app" : "Gemini asks you before every new step", nil)
            add("Change What Gemini May Do…", #selector(geminiSettings))
        }
        top.submenu = list
        return top
    }
    @objc private func change(_ i: NSMenuItem) { if let w = i.representedObject as? String, w != worker { tell(["do": "worker", "name": w]) } }
    /// Google's own screen for this. Only the person changes something there
    @objc private func geminiSettings() {
        let script = dataFolder.appendingPathComponent("What Gemini may do.command")
        let text = "#!/bin/sh\nclear; printf 'Here you choose what Gemini may do without asking you.\\n\\nOn the next screen type  /config  and press Enter. Look for \"Tool Permission\" and \"Agent Mode\".\\nWhen you are finished, type  /exit\\n\\nPress Enter to go on. '; read x\nexec '\(agy.replacingOccurrences(of: "'", with: ""))'\n"
        try? text.write(to: script, atomically: true, encoding: .utf8)
        try? files.setAttributes([.posixPermissions: 0o700], ofItemAtPath: script.path)
        let how = NSWorkspace.OpenConfiguration()
        how.activates = true
        NSWorkspace.shared.open([script], withApplicationAt: URL(fileURLWithPath: "/System/Applications/Utilities/Terminal.app"), configuration: how)
    }
    /// one line that says if everything works, and behind it every single part. The helper looks each time the menu opens
    private func showChecks() {
        guard let h = health, let list = h.submenu else { return }
        let bad = checks.filter { !$0.good }
        h.title = helper == nil ? "The Helper Does Not Run" : checks.isEmpty ? "Checks Everything…" : bad.isEmpty ? "Everything Works" : "Please Look: \(bad.map { $0.name }.joined(separator: ", "))"
        list.removeAllItems()
        for c in checks {
            let i = NSMenuItem(title: "\(c.name): \(c.what)", action: nil, keyEquivalent: ""), color: NSColor = c.good ? .systemGreen : .systemOrange
            i.image = NSImage(systemSymbolName: c.good ? "checkmark.circle.fill" : "exclamationmark.triangle.fill", accessibilityDescription: c.good ? "works" : "does not work")?.withSymbolConfiguration(.init(paletteColors: [color]))
            list.addItem(i)
        }
        if !checks.isEmpty { list.addItem(.separator()) }
        for (s, a) in [("Check Again", #selector(checkAll)), ("Start the Session Again", #selector(startAgain))] {
            let i = NSMenuItem(title: s, action: a, keyEquivalent: "")
            i.target = self
            i.isEnabled = helper != nil
            list.addItem(i)
        }
    }
    @objc private func checkAll() { tell(["do": "check"]) }
    @objc private func startAgain() { tell(["do": "anew"]) }
    @objc private func showWindow() { window(front: true) }
    @objc private func stop() { tell(["do": "stop"]) }
    @objc private func tryIt() { tell(["do": "task", "text": "play some music"]) }
    @objc private func switchWindow() { keep("window.txt", read("window.txt") == "no" ? "yes" : "no") }
    @objc private func showExtSetup() {
        if extPanel == nil {
            let p = NSPanel(contentRect: NSRect(x: 0, y: 0, width: 460, height: 220), styleMask: [.titled, .closable, .fullSizeContentView], backing: .buffered, defer: false)
            p.title = "Rowlet Music Extension"
            p.isReleasedWhenClosed = false
            p.level = .floating
            let head = NSTextField(wrappingLabelWithString: "One tab, instant play and pause")
            head.font = .boldSystemFont(ofSize: 15)
            let status = NSTextField(labelWithString: "")
            status.font = .systemFont(ofSize: 12, weight: .medium)
            extStatusLabel = status
            let body = NSTextField(wrappingLabelWithString: "Rowlet Music only touches youtube.com and music.youtube.com.\n\n1. Click “Open chrome://extensions” below (we also copy the address in case Chrome ignores it).\n2. Turn on Developer mode at the top right.\n3. Click Load unpacked, and pick the chrome folder shown in Finder.")
            body.font = .systemFont(ofSize: 13)
            body.preferredMaxLayoutWidth = 410
            let openBtn = NSButton(title: "Open chrome://extensions", target: self, action: #selector(openChromeExtensions))
            let folderBtn = NSButton(title: "Show chrome Folder", target: self, action: #selector(revealChromeFolder))
            let closeBtn = NSButton(title: "Done", target: self, action: #selector(closeExtSetup))
            let gap = NSView()
            gap.setContentHuggingPriority(.init(1), for: .horizontal)
            let row = NSStackView(views: [openBtn, folderBtn, gap, closeBtn])
            row.spacing = 8
            let col = NSStackView(views: [head, status, body, row])
            col.orientation = .vertical
            col.alignment = .leading
            col.spacing = 12
            col.edgeInsets = NSEdgeInsets(top: 20, left: 20, bottom: 18, right: 20)
            col.translatesAutoresizingMaskIntoConstraints = false
            let content = NSView()
            content.addSubview(col)
            p.contentView = content
            NSLayoutConstraint.activate([col.topAnchor.constraint(equalTo: content.topAnchor), col.bottomAnchor.constraint(equalTo: content.bottomAnchor), col.leadingAnchor.constraint(equalTo: content.leadingAnchor), col.trailingAnchor.constraint(equalTo: content.trailingAnchor), row.widthAnchor.constraint(equalTo: col.widthAnchor, constant: -40)])
            p.setContentSize(col.fittingSize)
            p.center()
            extPanel = p
        }
        updateExtStatus()
        revealChromeFolder()
        extPanel?.makeKeyAndOrderFront(nil)
        NSApp.activate(ignoringOtherApps: true)
    }
    private func updateExtStatus() {
        extStatusLabel?.stringValue = extConnected ? "Status: Connected" : "Status: Not connected yet"
        extStatusLabel?.textColor = extConnected ? .systemGreen : .secondaryLabelColor
    }
    @objc private func openChromeExtensions() {
        NSPasteboard.general.clearContents()
        NSPasteboard.general.setString("chrome://extensions", forType: .string)
        let proc = Process()
        proc.executableURL = URL(fileURLWithPath: "/usr/bin/open")
        proc.arguments = ["-a", "Google Chrome", "chrome://extensions"]
        try? proc.run()
    }
    @objc private func revealChromeFolder() {
        if let dir = Bundle.main.resourceURL?.appendingPathComponent("chrome"), files.fileExists(atPath: dir.path) {
            NSWorkspace.shared.activateFileViewerSelecting([dir])
        }
    }
    @objc private func closeExtSetup() { extPanel?.orderOut(nil) }
    @objc private func switchYouTube() { if read("youtube.txt") == "yes" { keep("youtube.txt", "no") } else { askYouTube() } }
    @objc private func switchStart() {
        do { if SMAppService.mainApp.status == .enabled { try SMAppService.mainApp.unregister() } else { try SMAppService.mainApp.register() } } catch { trouble = "Starting with the Mac: \(error.localizedDescription)" }
        if SMAppService.mainApp.status == .requiresApproval { SMAppService.openSystemSettingsLoginItems() }
    }
    @objc private func quit() { NSApp.terminate(nil) }

    private func askYouTube() {
        if other != nil { return }
        other = Question(title: "May Lexa use YouTube without asking each time?", text: "If you say “Lexa, play some music”, Claude opens youtube.com in your Chrome, searches there and plays.\n\nThis is only for Claude and only for youtube.com. For everything else on this Mac a window like this asks you first. You can switch it off in the menu at any time.", detail: "", no: "Not Now", yes: "Allow YouTube", seconds: 3600) { yes in
            keep("youtube.txt", yes ? "yes" : "no")
            self.other = nil
        }
        other?.show()
    }

    // -------------------------------------------- the Terminal window that shows what Claude does
    private func window(front: Bool) {
        let look = Process()
        look.executableURL = URL(fileURLWithPath: "/usr/bin/pgrep")
        look.arguments = ["-f", "tail -n 60 -F .*Rowlet/session.log"]
        look.standardOutput = FileHandle.nullDevice
        try? look.run()
        look.waitUntilExit()
        let terminal = URL(fileURLWithPath: "/System/Applications/Utilities/Terminal.app"), how = NSWorkspace.OpenConfiguration()
        how.activates = front
        if look.terminationStatus == 0 { if front { NSWorkspace.shared.openApplication(at: terminal, configuration: how) }; return }      // it is open already
        let script = dataFolder.appendingPathComponent("\(sessionName).command")
        let text = "#!/bin/sh\n# Shows what Lexa's session does. You can close this window at any time.\nprintf '\\033]0;%s\\007' '\(sessionName)'; clear\nprintf '\\033[1;30;46m  %s  \\033[0m\\n\\nLexa gives your wishes to this session of Claude or Gemini. You only watch here: nothing has to be typed.\\n\\n' '\(sessionName)'\nexec tail -n 60 -F \"$HOME/Library/Logs/Rowlet/session.log\"\n"
        try? text.write(to: script, atomically: true, encoding: .utf8)
        try? files.setAttributes([.posixPermissions: 0o700], ofItemAtPath: script.path)
        NSWorkspace.shared.open([script], withApplicationAt: terminal, configuration: how)
    }
}
