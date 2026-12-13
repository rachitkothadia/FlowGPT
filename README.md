<div align="center">
  <h1>FlowGPT</h1>
  <p><strong>Speak where you would normally type.</strong></p>
  <p>A desktop dictation app for Mac, Windows, and Linux. Connect your ChatGPT account, press a shortcut, and speak into a message, document, or search box.</p>
  <p><a href="https://github.com/rachitkothadia/FlowGPT/releases/latest"><strong>Download FlowGPT</strong></a> · <a href="#start-dictating">How to use it</a> · <a href="#installation-help">Installation help</a></p>
  <img src="Docs/assets/overview.png" alt="FlowGPT's macOS home screen with dictation controls and sample transcript history" width="850">
</div>

## Get FlowGPT

All installers are on the [latest GitHub release](https://github.com/rachitkothadia/FlowGPT/releases/latest). Open **Assets** and choose the file for your computer.

| Your computer | Download | Open or install |
| :--- | :--- | :--- |
| Mac with Apple silicon · macOS 14+ | `arm64.dmg` | Open the disk image and drag FlowGPT to Applications. |
| Windows 11 · Intel or AMD 64-bit | `Windows-x64-Setup.exe` | Run the installer and open FlowGPT from Start. |
| Ubuntu, Debian, Linux Mint | `.deb` | Open with your package installer or use `sudo apt install ./<filename>.deb`. |
| Fedora | `.rpm` | Open with your package installer or use `sudo dnf install ./<filename>.rpm`. |
| Arch Linux | `.AppImage` | Mark the downloaded file executable and open it. |

Linux releases include x64 and ARM64. On most Intel and AMD PCs, choose **amd64** for DEB or **x86_64** for RPM and AppImage. [Linux installation and compatibility](Docs/LINUX.md)

## Start dictating

1. Open FlowGPT, select **Connect ChatGPT**, then sign in with your own account and close the connection window. Dictation uses your ChatGPT session and requires internet access.
2. Allow microphone access. On Mac, enable **Accessibility** and **Input Monitoring** when prompted so FlowGPT can use the shortcut and deliver text.
3. Click where you want to type. Press **Fn + Space** on Mac or **Ctrl + Alt + Space** on Windows and Linux. Speak, then press the same shortcut to finish.

FlowGPT delivers the text returned by ChatGPT. If it cannot safely insert into the active field, look for **Copied** or recover the transcript from **History**. On Linux, the desktop and its accessibility support determine which apps accept insertion.

<table>
  <tr>
    <td width="50%"><img src="Docs/assets/recording.png" alt="Actual macOS recording capsule with its audio waveform visible"></td>
    <td width="50%"><img src="Docs/assets/windows-overview.png" alt="Actual Windows FlowGPT window with connection, microphone, and dictation controls"></td>
  </tr>
  <tr><td><strong>Recording on Mac</strong></td><td><strong>FlowGPT on Windows</strong></td></tr>
</table>

## Installation help

- **Mac blocks the app.** The Apple silicon DMG uses an ad hoc signature and has no Apple notarization ticket. After attempting to open it, check **System Settings → Privacy & Security** for the app-specific **Open Anyway** option if you trust this download.
- **Windows shows an unknown publisher.** The release notes state the installer's signing status. Windows can show its publisher warning for an unsigned installer.
- **No microphone or no text.** Check the microphone permission and ChatGPT sign-in, then try dictating inside FlowGPT. If your text appears in **History**, copy it into the destination. [macOS permissions](Docs/PERMISSIONS.md) · [Windows setup](Docs/WINDOWS_SETUP.md)
- **Linux shortcut or tray missing.** Wayland uses the desktop's Global Shortcuts portal. Tray visibility depends on the desktop shell. You can start dictation from FlowGPT's window. [Linux desktop integration](Docs/LINUX.md#desktop-integration)

## Privacy

Your audio goes to ChatGPT through your connected session. FlowGPT stores transcript history on your device. The app's history is unencrypted. See [SECURITY.md](SECURITY.md) for private reporting.

## For contributors

[Contributing](CONTRIBUTING.md) · [Linux development and packaging](Docs/LINUX.md) · [macOS distribution](Docs/DISTRIBUTION.md) · [Windows build instructions](Docs/WINDOWS_SETUP.md#build-on-windows) · [MIT License](LICENSE)
