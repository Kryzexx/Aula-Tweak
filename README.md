# AULA Tweak

AULA Tweak is a lightweight native Windows utility for switching profiles on supported AULA Hall-effect keyboards using global keyboard shortcuts.

## Features

- Assign a global shortcut to each of four keyboard profiles.
- Supports modifier shortcuts (for example, `Ctrl + Alt + 1`) and two-key chords (for example, `F + J`).
- Configure shortcuts in the app and save them locally.
- Optional notification-area icon and Windows startup setting.
- Shows connection and profile-switch status in the app.

## Requirements

- Windows 10 or Windows 11 (64-bit recommended).
- A supported AULA keyboard connected by USB.
- Close AULA HUB while switching profiles if the device does not respond.
- For building from source: MinGW-w64 GCC with the Windows headers and import libraries.

Device support depends on the keyboard's HID implementation. The application currently looks for the configured vendor ID (default `0x1CA2`); not every AULA model is guaranteed to be compatible.

## Build from source

Open PowerShell in the directory containing `aula_tweak.c` and run this command once:

```powershell
gcc aula_tweak.c -o AULA-Tweak.exe -O2 -mwindows -municode -lsetupapi -lhid -ldwmapi -lshell32 -luser32 -lgdi32 -ladvapi32
```

This builds a Windows GUI executable. If GCC reports a missing library, verify that your MinGW-w64 distribution includes the corresponding Windows import library.

## Usage

1. Connect the keyboard by USB.
2. Run `AULA-Tweak.exe`.
3. Assign a shortcut to each profile in the app.
4. Use the assigned shortcut to request a profile switch.
5. Use Settings to configure startup and notification-area behavior.

Profile switching may fail if the keyboard is disconnected, the model is unsupported, or another utility (such as AULA HUB) is holding the device.

## Configuration and data

The app stores its shortcut and device settings in a local `aula.ini` file beside the executable. The Windows startup option uses the current user's Windows startup registry settings.

## Limitations

- The app does not read the keyboard's currently active profile at launch.
- A successful shortcut registration does not guarantee that the keyboard accepted a profile-switch request.
- Windows controls where notification-area icons appear; the app cannot force its icon into the hidden-icons overflow area.
- Two-key chords use a low-level keyboard hook. If Windows or another security tool prevents that hook from being installed, two-key chords will be unavailable.

## Troubleshooting

- **Keyboard not detected:** reconnect it directly by USB and check whether your model uses the supported HID interface.
- **Profile switch gets no reply:** close AULA HUB and retry.
- **Shortcut does not work:** check for conflicts with other applications and try a different combination.
- **Two-key chord does not work:** check whether the app reports that the global keyboard hook is unavailable.

## Issues

If you find any issues, feel free to use "Issues" Tab.

## License

This project is licensed under the MIT License. See [LICENSE](LICENSE).

## Credits

Made by **Kryzexx**.