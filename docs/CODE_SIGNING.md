# Code signing policy

**Now:** the Windows programs of the releases (`vx.exe`, `vxpm.exe`, `vxengine.exe`, the installer and the uninstaller) are signed with our own
certificate, `Vexa Developer` (`packaging/signing/windows.cer`), with SHA-256 and a time stamp. It proves that a file comes from this repository and was
not changed; Windows does not trust it by itself, so SmartScreen may ask and Smart App Control blocks the programs. The APK is signed with the release key whose
certificate is written down in `packaging/signing/android.sha256`.

**Planned:** an application to the SignPath Foundation. When it is accepted: *free code signing provided by [SignPath.io](https://signpath.io),
certificate by [SignPath Foundation](https://signpath.org)*.

**Roles.** Committers and reviewers: the members of this repository. Approver of releases: the owner, [Konradek3055](https://github.com/Konradek3055).

**How a release is made.** Only by GitHub Actions (`.github/workflows/release.yml`), from the sources in this repository. Keys are secrets of the
repository; they are used in the signing step alone and never printed. A build whose signatures cannot be verified is not published.

**Privacy.** The programs do not send any information about the user to other systems. VX Engine asks GitHub at most every six hours, when it starts, whether there is a newer version (*Settings → General → Check for updates on startup* switches it off); it installs one only after the user has agreed, and only when its SHA-256 and its signature are right. Items of the library come from Poly Haven when they are used or downloaded. The package manager `vxpm` connects to the servers of the packages (GitHub, PyPI)
only when the user asks it to install, search or update something. The window *Plugins* of VX Engine loads its catalogue and plugins from GitHub only when the user presses *Online catalogue* or *Download*. A program written in VX can use the network only when the person who runs it allows that.

**Games made with VX Engine** are not signed by us: the exporter removes our signature from the player, and an Android game is signed with a key of its own author.
