# Wi-Fi management screenshots

Taken in the running `finnos` libvirt VM with the real Settings app. The
machine is a fake iMac (BCM4360 with no driver), the PCI tree and DMI come
from a private mount namespace, and `nmcli` is a fake on `PATH`. The helper is
a stub that prints the same note lines as `tools/finn-apple-wifi`, so the
window shows the real progress path without touching a package manager. The VM
locale is `de_DE.UTF-8`, so the German catalogue is shown.

| File | What it shows |
|---|---|
| `01-network-apple-row.png` | Full 1920×1080 frame: Network page with the Apple WLAN row and its one action. |
| `02-network-apple-row-window.png` | 800×540 crop of `01`. |
| `03-apple-wifi.png` | Full frame: Apple WLAN page, chip and driver, licence consent, one failing pre-flight check, disabled Install. |
| `04-apple-wifi-window.png` | 800×540 crop of `03`. |
| `05-install-progress.png` | Full frame: install running with the clock and three live helper lines; consent and checks step back while it runs. |
| `06-install-progress-window.png` | 800×540 crop of `05`. |
| `07-install-done.png` | Full frame: install finished, install card gone, one restart card left. |
| `08-install-done-window.png` | 800×540 crop of `07`. |
| `09-driver-in-use.png` | Full frame: `wl` bound, status text and the remove card. |
| `10-driver-in-use-window.png` | 800×540 crop of `09`. |
| `11-wifi-saved.png` | Full frame: Wi-Fi page with the networks list and saved networks (autoconnect switch, Forget). |
| `12-wifi-saved-window.png` | 800×540 crop of `11`. |

The driver states are simulated: `/sys/bus/pci/devices/.../driver` points to a
fake `bcma-pci-bridge` or `wl` directory, and the stub helper exits 0. No
package was installed and the VM was not restarted. See
[../network-settings-vm-test.md](../network-settings-vm-test.md) for the build
and test commands.
