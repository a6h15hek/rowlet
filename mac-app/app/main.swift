import AppKit

if CommandLine.arguments.count > 1, CommandLine.arguments[1] == "--speaker" { speaker(Array(CommandLine.arguments.dropFirst(2))) }      // called by the helper, see Speaker.swift
let app = NSApplication.shared, delegate = App()
app.setActivationPolicy(.accessory)                                            // only in the menu bar, not in the Dock
app.delegate = delegate
app.run()
