# tools/target

Command scripts to run **on the installed system** (the board or an emulated machine), not on the build host.
Each only reads and writes a report; none changes the system unless it says so. Copy the one you need to the
card's first partition (`C:` on the target) and run it there.

| Script | What it does | Why it was written |
|---|---|---|
| `devdiag.cmd` | Writes `C:\DEVDIAG-n.TXT`: the devices as Windows has them (class, driver, problem code), from `devcon.exe` of the setup files when it is there and from the registry otherwise. | A device with a yellow mark or no sound on a board, where nothing can be attached to look. |
| `rdpdiag.cmd` | Writes `C:\RDPDIAG-n.TXT`: what the display and Terminal Services have stored. Run once after a start and once when the fault shows. | The console coming back at 640 by 480 after a Remote Desktop session, which the emulator did not show. |
| `shutdown-timed.cmd` | Notes the time in `C:\shutdown-start.txt`, then shuts Windows down. | A shutdown that took minutes on hardware: the event logs alone do not say when it began. |
| `get-shutdown-logs.cmd` | After the restart that follows `shutdown-timed.cmd`: copies the start note and the event logs into `shutdown-logs` beside itself. | The second half of the same measurement. |

The files are CRLF text, as `cmd.exe` wants them.
