# FlowGPT on Linux

FlowGPT's Linux edition uses Electron with a sandboxed Chromium window for ChatGPT. It reuses the Windows browser recorder commands and audio FIFO at build time. The local UI has a narrowly scoped IPC bridge, and the ChatGPT window has no Node.js or local app preload. It allows microphone access only for an active dictation on the top-level ChatGPT origin, after the user enables it. No API key is required.

## Install

Use the package matching your CPU architecture and desktop distribution. Linux builds target glibc x64 and ARM64.

| Distribution | Format | Install |
| --- | --- | --- |
| Ubuntu, Linux Mint, Debian | DEB | `sudo apt install ./FlowGPT-*-Linux-*.deb` |
| Fedora | RPM | `sudo dnf install ./FlowGPT-*-Linux-*.rpm` |
| Arch and other glibc distributions | AppImage | Make the file executable and open it. |

For AppImage, run `chmod +x FlowGPT-*-Linux-*.AppImage` and launch the specific file. If FUSE is unavailable, set `APPIMAGE_EXTRACT_AND_RUN=1` when opening the AppImage. Use a regular desktop user and leave Chromium's sandbox enabled. Distributions that restrict unprivileged user namespaces may need their supported AppArmor profile or sandbox setup. Older releases, musl systems, 32-bit systems, and desktops without a display server are outside the target.

Start FlowGPT, enable its microphone setting, and choose **Connect ChatGPT**. Sign in within the connection window. Close that window to keep the connection active. Start and stop with **Ctrl + Alt + Space** or the window's **Start dictation** button. FlowGPT saves the exact output to History and inserts it into supported focused editors. When it cannot safely identify the editor, FlowGPT copies the transcript for manual paste.

## Desktop integration

- **X11:** Electron registers a global accelerator. Choose another if the desktop already uses it.
- **Wayland:** Electron requests the Global Shortcuts portal. Availability and the accepted key combination depend on the compositor and portal backend. Without that portal, use the window or tray. You can also configure a desktop keyboard shortcut that runs `flowgpt --toggle` (or your AppImage with `--toggle`) while FlowGPT is running.
- **Tray and background:** Electron uses StatusNotifierItem with an X11 GTK tray fallback. A tray host is required for a visible icon. For example, GNOME may need an AppIndicator extension. Background operation is opt-in. Reopen from the application launcher if the shell hides the tray icon. Start at login writes a user XDG Autostart entry only after you opt in. Keep an autostarted AppImage at a stable path.
- **Microphone:** Chromium uses your normal Linux audio service and default input. Choose another default input using your desktop sound settings. The browser microphone is stopped when the session finishes or is cancelled. Connection loss, draft conflicts and timeouts preserve existing text.
- **Notifications:** Completion and errors request desktop notifications while FlowGPT's window is hidden. A desktop notification service must be running.
- **Delivery:** Live partial text appears inside FlowGPT where the ChatGPT composer exposes it. Final insertion uses AT-SPI on either display server when the active editor exposes writable text and the same field, caret, and contents are still present. Selected text and password fields are skipped. Browser or Electron editors that do not expose editable text fall back to the clipboard. Live cross-app insertion remains unsupported. No privileged keyboard injection is used. Some Wayland compositors require focus for clipboard ownership. If clipboard delivery fails, open History and click **Copy** with FlowGPT focused.
- Linux currently uses package updates or a replacement AppImage. It has no in-app updater.

## Uninstall

Quit FlowGPT and turn off **Start at login** first. Remove the DEB with `sudo apt purge flowgpt`, the RPM with `sudo dnf remove flowgpt`, or delete the AppImage. Package removal preserves your user profile and History. To remove them as well, delete these FlowGPT-specific paths for your account. Use the absolute XDG paths you configured, if any.

| Default path | Contents |
| --- | --- |
| `~/.config/flowgpt` | Settings |
| `~/.config/autostart/flowgpt.desktop` | Optional launch-at-login entry |
| `~/.local/share/flowgpt` | Dictation History and the separate persistent ChatGPT browser profile |
| `~/.local/state/flowgpt` | App logs and state |
| `~/.cache/flowgpt` | Cache |

## Platform inventory

| Area | macOS | Windows | Linux |
| --- | --- | --- | --- |
| Build and UI | Swift Package Manager, SwiftUI, AppKit windows and status item | MSBuild, C++/WinRT and WinUI 3, HWND and Shell_NotifyIcon | Node, Electron BrowserWindow, HTML/CSS, Electron Tray |
| ChatGPT | WKWebView and WKWebsiteDataStore, Swift bridge | WebView2 COM controller and persistent user data folder | Chromium persistent partition, generated transport adapter from Windows/Bridge |
| Sound | AVFoundation and Core Audio, permission checks through macOS | WASAPI and MMDevice | Chromium getUserMedia and Web Audio using the desktop audio service |
| Shortcut and insertion | CGEvent taps, Accessibility, NSPasteboard, TCC | RegisterHotKey, UI Automation, SendInput, Win32 clipboard | X11 globalShortcut or Wayland portal, AT-SPI editable text or Electron clipboard |
| Background | AppKit activation and SMAppService login item | WinUI window hide and HKCU Run; taskbar recreation handling | Tray close preference, Electron power monitor and XDG Autostart |
| Storage | Application Support/Flow, UserDefaults, WebKit profile, Caches, temp, legacy credentials | LocalAppData/FlowGPT, WebView2 profile, registry startup and temp | XDG config, data, state, and cache |
| Distribution | swift, codesign, iconutil, hdiutil, notarization tooling, Applications and open | Visual Studio, CMake/CTest, PowerShell, Inno Setup, Windows registry and installer | npm ci, electron-builder, DEB, RPM, AppImage |

The native implementations remain in `Sources/FlowApp` and `Windows`. `Sources/FlowCore` is the Swift policy layer, and `Shared` contains portable formatting code and fixtures. Linux consumes the existing browser scripts under `Windows/Bridge` without changing their Windows transport.

## Validation

The Linux workflow runs directly on Ubuntu 24.04 x64 and ARM64. It tests Linux policy, real Chromium startup, fixture microphone capture and decoding, transcript history and clipboard, AppImage execution, DEB/RPM install and uninstall, and native Wayland startup under Weston. RPM installation on Ubuntu checks the RPM payload and removal, not Fedora's dependency resolution. The browser fixture uses a synthetic microphone and a local ChatGPT page, so it cannot establish real ChatGPT account login or live provider availability.

The distro matrix exercises Debian, Fedora, and Arch userlands under Xvfb. Linux Mint, full desktop sessions on those distributions, and physical microphones require separate checks. Passing this CI fixture does not establish that every compositor supports the shortcut portal or that every desktop shows a tray icon.
