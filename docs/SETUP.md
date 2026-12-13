# Setting up a new Windows laptop

This guide starts from a Windows 10 or 11 laptop with nothing installed and ends with the dashboard open, the firmware built and flashed, and the tests passing. Pick the level you need; each level adds to the one before.

| Level | You can | Install |
|---|---|---|
| 0 | use the live dashboard, the simulator and the demo sessions | Chrome or Edge |
| 1 | run the dashboard from your own copy and use the Python tools | + Git, Python |
| 2 | build, flash and test the firmware | + VS Code, PlatformIO, a C++ compiler |
| 3 | run the headless dashboard check and the Wokwi simulator | + Node.js, Wokwi extension |

All commands are for **PowerShell** (Start menu > "Terminal" or "Windows PowerShell"). `winget` ships with Windows 10 (1809 and later) and Windows 11; if it is missing, install "App Installer" from the Microsoft Store.

## Level 0: just use it

1. Install a Chromium browser if you do not have one (Edge is already on Windows):
   ```powershell
   winget install -e --id Google.Chrome
   ```
2. Open https://arii-git.github.io/medi-patch/ in **Chrome or Edge**. Brave and Firefox block Web Bluetooth or Web Serial; Firefox and Safari can still run the simulator and review.
3. Press **Simulate**, or open a demo session from the README.

To connect to a real patch over Bluetooth the laptop needs Bluetooth 4.2 or later with Bluetooth switched on (Settings > Bluetooth & devices). Do not pair the patch in Windows settings; the dashboard connects to it directly. Over USB no driver is needed: the XIAO ESP32-C3 uses the ESP32-C3's built-in USB (VID 303A, PID 1001), which Windows 10 and 11 support out of the box. It shows up as a **USB Serial Device (COMx)** in Device Manager > Ports.

## Level 1: your own copy and the Python tools

```powershell
winget install -e --id Git.Git
winget install -e --id Python.Python.3.12
```

Close and reopen PowerShell so the new PATH is picked up, then check:

```powershell
git --version
python --version          # 3.12.x
```

If `python` opens the Microsoft Store instead, turn off the "App execution aliases" for python.exe and python3.exe (Settings > Apps > Advanced app settings > App execution aliases), then reopen PowerShell.

Get the code and the tool dependency (pyserial):

```powershell
cd $HOME\Documents
git clone https://github.com/Arii-git/medi-patch.git
cd medi-patch
python -m pip install -r tools\requirements.txt
```

Run the dashboard locally (Web Bluetooth and Web Serial need `localhost` or HTTPS):

```powershell
python -m http.server 8000
# open http://localhost:8000/dashboard/ in Chrome or Edge; Ctrl+C stops the server
```

Try the tools:

```powershell
python tools\gen_demo_data.py                                    # ends with PASS
python tools\decode_serial.py data\samples\serial_capture.bin    # ends with PASS
python tools\decode_serial.py COM3 --seconds 10 --ping           # live patch on COM3 (close the dashboard first)
```

## Level 2: firmware

### Install

```powershell
winget install -e --id Microsoft.VisualStudioCode
winget install -e --id BrechtSanders.WinLibs.POSIX.UCRT     # gcc/g++ for the host unit tests
```

Reopen PowerShell, then add the VS Code extensions this repo recommends (also listed in `.vscode/extensions.json`; VS Code offers them when you open the folder):

```powershell
code --install-extension platformio.platformio-ide
code --install-extension ms-vscode.cpptools
code --install-extension ms-python.python
```

Open the project: `code $HOME\Documents\medi-patch`. The first time, PlatformIO installs its core (a few minutes, watch the bottom-right corner) and, on the first build, downloads the ESP32 platform 6.13.0 and the pinned libraries (NimBLE-Arduino 2.6.0, Adafruit ADS1X15 2.6.2), about 1 GB in all.

`pio` is not on PATH by default on Windows. In each new terminal:

```powershell
$pio = "$env:USERPROFILE\.platformio\penv\Scripts\pio.exe"
& $pio --version
g++ --version              # needed only for the native unit tests
```

If `g++` is not found after installing WinLibs, add its `mingw64\bin` folder to PATH (search for `g++.exe` under `%LOCALAPPDATA%\Microsoft\WinGet\Packages`), or install MSYS2 and its `mingw-w64-ucrt-x86_64-gcc` package instead.

### Test, build and flash

```powershell
cd $HOME\Documents\medi-patch\firmware
& $pio test -e native                   # 11 wire-format + 21 detector tests
& $pio run -e xiao                      # build (ADS1115 or ADS1015, detected at boot)
& $pio device list                      # find the patch's COM port
& $pio run -e xiao -t upload --upload-port COM3
& $pio device monitor -p COM3 -b 921600 # Ctrl+C to leave; use -e xiao_debug for readable text
```

- Use a USB-C **data** cable; some cables only charge.
- If the upload cannot connect: hold **BOOT**, tap **RESET**, release **BOOT**, then upload again.
- Close the serial monitor and the dashboard's USB connection before uploading; only one program can hold the COM port.
- After the first USB flash of 1.1.0, later updates can go over the air: dashboard > **Update firmware** > `firmware\.pio\build\xiao\firmware.bin`.

Then follow [BRINGUP.md](BRINGUP.md) on the hardware.

## Level 3: dashboard check and simulation

```powershell
winget install -e --id OpenJS.NodeJS.LTS
```

Reopen PowerShell, then from the repo root:

```powershell
npm install --no-save playwright
node tools\dashboard_check.mjs --channel msedge     # uses the installed Edge; ends with PASS
```

For the Wokwi simulator: `code --install-extension wokwi.wokwi-vscode`, then F1 > **Wokwi: Request a new License** (free, needs a browser sign-in) and follow [WOKWI.md](WOKWI.md).

## If you will commit changes

```powershell
git config --global user.name  "Your Name"
git config --global user.email "you@example.com"
```

Sign in to GitHub the first time you push (Git for Windows opens a browser window through Git Credential Manager).

## Quick reference

| Item | Version or ID | Why |
|---|---|---|
| Chrome / Edge | current | dashboard, Web Bluetooth, Web Serial |
| Git | `Git.Git` | clone, commit, push |
| Python | 3.12 (`Python.Python.3.12`) | tools, local web server |
| pyserial | 3.5 or later | serial decoder |
| VS Code | `Microsoft.VisualStudioCode` | editor |
| PlatformIO IDE | `platformio.platformio-ide` | build, upload, monitor, tests |
| ESP32 platform | espressif32 6.13.0 (downloaded by PlatformIO) | toolchain for the XIAO ESP32-C3 |
| GCC (WinLibs) | `BrechtSanders.WinLibs.POSIX.UCRT` | `pio test -e native` on the PC |
| Node.js | LTS (`OpenJS.NodeJS.LTS`) | headless dashboard check |
| Playwright | npm package, not committed | headless dashboard check |
| Wokwi for VS Code | `wokwi.wokwi-vscode` | simulator |
| USB driver | none (built-in Windows CDC driver) | XIAO ESP32-C3 appears as USB Serial Device |
