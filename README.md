# Install Other OS

Run a full Linux (Debian) inside an app on your **Xbox Series X|S in Developer Mode**.

The app uses [QEMU](https://www.qemu.org/) 10.0.0 to emulate a PC in software. No hypervisor is available to Xbox apps, so it is much slower than a real PC, but it is good enough for a light desktop (XFCE) and for small servers.

![platform](https://img.shields.io/badge/platform-Xbox%20Dev%20Mode%20(UWP)-107C10)

## What you need
- An Xbox Series X|S with **Developer Mode** turned on and the **Device Portal** enabled
- A PC or phone on the same network (to use the Device Portal in a web browser)
- A Debian ISO (for example the *netinst* image) to install from
- Optional: a USB keyboard. The Xbox pointer works as a mouse inside Linux.

## Download
No GitHub account needed: open the **[Releases page](../../releases/latest)** and download
- the `.msix` file, and
- the three x64 `.appx` dependency files.

## Install on the Xbox
1. On your PC open the Device Portal: `https://<your-xbox-ip>:11443`.
2. Open **My games & apps** (Apps manager) and use the **Add / Deploy** option.
3. Choose the `.msix` file, add the three x64 `.appx` files as dependencies, then start the install.
4. Installing a newer version over an older one keeps your virtual disk. Installing an older version over a newer one is not possible without uninstalling first, and uninstalling **deletes the virtual disk**.

## First start
1. Put the ISO file of a Linux into the app's folder: in the Device Portal go to *File explorer > LocalAppData > Microsoft.MicrosoftEdge.XboxVmHost_xkj04xcm6e7n4 > LocalState* and upload it. (Or copy one from a USB drive in step 3.)
2. Open **Install Other OS** on the Xbox. Turn **Network** on in **Settings** if you want internet inside Linux.
3. Press **Machine**, then **+ New machine**. Choose the disk size and the ISO file.
4. Press **Create and start the installer** and install the system on the disk. If the installer restarts at the end, the new system starts from the disk.
5. After the install, use **Start**.

## Menu
| Button | What it does |
| --- | --- |
| Machine | The list of your machines. Each one is a system of its own, with its own disk, saved state, memory, CPUs and screen. Choose one, make a new one, rename or delete it, or start it from an ISO file |
| Start | Boot the chosen machine (asks before throwing away a saved state) |
| Resume saved state | Continue exactly where you pressed the save hotkey |
| Show storage folder | Lists the files in the app's storage |
| Settings | CPU type, code cache, CPUs, virtual RAM, network, disk and screen size |

The defaults are the recommended settings. Change one setting at a time.

## Keys while Linux is running
Hold **Ctrl + Alt + Shift**, then press:
- **V** save the state of the virtual PC and return to the menu
- **S** take a screenshot (saved in LocalState\screenshots)
- **Q** stop safely: Linux saves its files and switches itself off. Press it again to stop at once.
- **K** start a frozen desktop again: Linux closes all programs and shows the login screen
- **E** take the ISO file out and restart, for installers that end with "remove the installation medium" (press it twice)
- **B** sound test: two tones straight to the Xbox, not through Linux
- **M** the other kind of mouse, until you press it again. Normally you do not need it: when a game hides the pointer, the mouse changes to games by itself (Linux gets how far it moved, so looking around does not end at the edge of the screen), and back when there is a pointer again. On the controller: press both sticks; then the left stick is W A S D, the right stick looks around and the triggers are the mouse buttons
- **D** show or hide the input counters

## Save state
Ctrl + Alt + Shift + V stops the virtual PC, saves its memory and devices to a file, and returns to the menu. **Resume saved state** loads it again, even after the app was closed. Each machine can have one saved state. It is used up when you resume it, because Linux changes the disk afterwards. It is only valid for the same app version and an unchanged disk file.

## GPU mode (experimental)
In **Settings**, press **Screen size** until it shows one of these:

| Option | What it uses |
| --- | --- |
| GPU | Virtual graphics card drawn by the Xbox GPU, using ANGLE 2.1.13 (2016) |
| GPU (new ANGLE) | The same, using a current ANGLE build (more graphics features, same speed) |
| **GPU direct (new ANGLE)** (default) | Like GPU (new ANGLE), but the picture goes straight from the GPU to the screen with no copy through memory, so less CPU work |

Measured on a Series X dev kit with Debian 13 + XFCE (glmark2, 800x600 window): about **8** without GPU mode, about **245-252** with it. With 4 CPUs, `glmark2 -b terrain -b refract -b shadow` scores about **180-195** in both GPU (new ANGLE) and GPU direct.

### OpenGL and Windows games
In the GPU modes Linux reports **OpenGL 3.0** by itself. There is nothing to set.

At every start the app also hands Linux a few settings for Steam and Proton, so there is nothing to type: `PROTON_USE_XALIA=0` and `GLIBC_TUNABLES=glibc.malloc.tcache_count=65535` (Steam does not close at "Install"). This works in systems with systemd 252 or newer, such as Linux Mint 22 and 27, Ubuntu 24.04 and Debian 12 and 13. They are in memory only (`/run/xbox-vm`). What you set yourself in `~/.profile` wins.

It also tells Linux not to share out the time of the processors by groups of programs (`DisableControllers=cpu`, systemd 256 or newer, so Mint 27 and Debian 13). Waking a program is about a quarter cheaper then, and a Windows game does that thousands of times per second.

Windows games with **Direct3D 9** hand their pictures straight to the graphics chip of the console, in Steam, in Lutris and in plain Wine, also without any setting. When Proton copies its own library for them, it gets a small one of the app, which loads the driver out of the app (`native/x3d`). This is much faster than the way through OpenGL. If a game looks wrong with it, turn off "Straight drawing for Windows games" in Settings: then Wine's own library draws with OpenGL, as before.

Games with Direct3D 8 and DirectDraw go through Wine and OpenGL. Direct3D 10 and 11 need Vulkan, which only the processor can draw here, so such games are slow, but they work. `PROTON_USE_WINED3D=1` is not needed any more, and Direct3D 11 does not work with it.

If a Windows game closes by itself, the log of the app has lines that begin with `game:`. They say which program it was, when it started and ended and with which code, which libraries it did not find, what picture it wanted and where the error was.

- **Did you add the two `MESA_..._OVERRIDE` lines from an older version of this page?** Take them out again, because old games with 256 colours are drawn wrong with them. Paste this line into a Terminal and restart Linux:
  ```
  sudo sed -i '/^MESA_GL/d' /etc/environment
  ```
- A program that refuses to start without OpenGL 3.3 can get it for itself: `MESA_GL_VERSION_OVERRIDE=3.3 MESA_GLSL_VERSION_OVERRIDE=330 program`
- Windows games with **DirectDraw or Direct3D up to version 9** (up to about 2010) work with Wine.
- To install Wine and Lutris in Debian, Ubuntu or Linux Mint, paste this into a Terminal (`wine64` and `wine32` are both needed):
  ```
  sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install lutris wine wine64 wine32:i386
  ```
- **DXVK must be off**, because the Xbox offers no Vulkan. In Lutris: right-click the game, **Configure**, tab **Runner options**, under **Graphics** switch **Enable DXVK** off, **Save**.
- The mouse changes to games by itself, see **M** above.

## Shared folder (copy files from your PC into Linux)
1. In Settings press **Shared folder** so it says **ON**.
2. In the Device Portal open **File explorer** > **LocalAppData** > **Microsoft.MicrosoftEdge.XboxVmHost_xkj04xcm6e7n4** > **LocalState** > **shared** and upload your files (1950 MB in total at most).
3. Start Linux. The folder is a read-only drive labelled `SHARED`. Mount it with:
   ```
   sudo mkdir -p /mnt/shared
   sudo mount -o ro LABEL=SHARED /mnt/shared
   ```
   (`LABEL` and `SHARED` are capitals.) Files added while Linux runs show up after the next start.

## PC access (SSH / FileZilla)
1. In Settings turn **Network** ON and **PC access** ON.
2. Inside Linux install an SSH server once: `sudo apt install openssh-server`
3. On your PC connect to the Xbox's IP address, port **2222**, with your Linux user name and password. In FileZilla: Host `sftp://<xbox-ip>`, Port `2222`.

## Good to know
- From 1.2.60 the network card always sits in the same slot, so Linux names it `ens16`. After updating, put `ens16` in `/etc/network/interfaces` once.
- CPU types `Haswell-noTSX` and `max` (Settings) run more programs (Wine, Lutris) but can be slower than `qemu64`.
- The virtual PC stops when the app leaves the foreground (Guide button, Home). Use save state first.
- QEMU can run once per app start; the app restarts itself when the virtual PC ends.
- GPU drawing (Virgl through ANGLE) is experimental, see **GPU mode** above. Without it there is no GPU acceleration. The emulated CPU stays slow, so only light or old 3D is realistic.
- If the app will not open after a GPU session, delete `qemu-out.txt`, `checks.log`, `crash.txt`, `running.flag` and `screen.cfg` in LocalState with the Device Portal file explorer (your virtual disk is not touched).
- The Linux network card can change name when virtual devices change (for example `ens3` becomes `ens4`). If the network stops working after changing settings, look at `ip a` and fix the name in `/etc/network/interfaces`.
- The Xbox gives an app 5 GB of memory for everything together, so four CPUs or very large RAM settings can still crash the app. When the 5 GB are nearly full, Linux gives some of its memory back for a while (Settings > **Memory safety valve**, ON by default). A game that loads a lot at once waits until there is room, and shortly after the last Windows game has ended its memory goes back.
- A disk file only takes the space that Linux has written to. `sudo fstrim -av` inside Linux gives the space of deleted files back to the Xbox. When the storage of the app is full, Linux pauses until you delete something in LocalState.

## Build it yourself
Fork the repository and run **Actions > Build Xbox UWP package > Run workflow**.
- *Include the QEMU DLL*: leave ticked for the first build (about 25 minutes).
- Untick it and give a `reuse_run` number from one of your own earlier runs for a quick app-only build.
- *Publish a Release*: tick it to publish the finished files on your Releases page.

The build downloads the unmodified QEMU v10.0.0 source from upstream, builds it with MSYS2, and turns it into a DLL using the files in `native/`. The workflow signs the package with a throw-away test certificate.

## Contact
Steam: [YoCanIGetUhhhh](https://steamcommunity.com/profiles/76561198072420605)

Progress posts: [Xbox VM running Linux](https://www.reddit.com/r/XboxRetailHomebrew/comments/1x1xrli/xbox_vm_running_linux/) and [Xbox VM update](https://www.reddit.com/r/XboxRetailHomebrew/comments/1x2pidd/xboxvmupdate/) on r/XboxRetailHomebrew.

## License and credits
This project is released under the **GNU General Public License v2** (see `LICENSE`), the same license as QEMU.
- [QEMU](https://www.qemu.org/) (GPL-2.0) and [libslirp](https://gitlab.freedesktop.org/slirp/libslirp) (BSD) provide the emulation and the user-mode network.
- The decoders of [FFmpeg](https://ffmpeg.org/) (LGPL-2.1 or later; H.264, VP9, JPEG) and [dav1d](https://code.videolan.org/videolan/dav1d) (BSD-2-Clause; AV1) decode videos for Linux in the GPU screen modes.
- Tux the penguin is the Linux mascot.
