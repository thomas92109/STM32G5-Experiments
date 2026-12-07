"""Find the CDC ACM ports of the NUCLEO-G564RE firmware and tell them apart.

Requires PySerial (pip install pyserial). Usage:

    python tools/usb_ports.py [--vid 1209] [--pid 0001] [--serial <24 hex digits>]

Prints one JSON object per port: COM device, VID, PID, USB serial number (MCU UID),
USB interface number and role ("debug" = interface 0, "data" = interface 2, fixed by
app/Src/usb_device.c). Exit code 0 if both roles were found for every listed device.

Interface number: PySerial 3.5 on Windows does not report the interface name and its
`location` (`...:x.<n>`) is missing for some ports, so on Windows the interface number is
read from the device's registry key (HKLM\\SYSTEM\\CurrentControlSet\\Enum\\USB\\
VID_vvvv&PID_pppp&MI_nn\\<instance>\\Device Parameters\\PortName). On other systems the
`location` suffix is used. See docs/usb-device-identity.md.
"""
import argparse
import json
import re
import sys

from serial.tools import list_ports

ROLES = {0: 'debug', 2: 'data'}


def windows_port_interfaces(vid, pid):
    """Map COM port name -> USB interface number from the Windows device registry."""
    import winreg  # Windows only

    result = {}
    base = r'SYSTEM\CurrentControlSet\Enum\USB'
    with winreg.OpenKey(winreg.HKEY_LOCAL_MACHINE, base) as usb:
        index = 0
        while True:
            try:
                name = winreg.EnumKey(usb, index)
            except OSError:
                break
            index += 1
            m = re.fullmatch(rf'VID_{vid:04X}&PID_{pid:04X}&MI_(\d\d)', name, re.I)
            if not m:
                continue
            with winreg.OpenKey(usb, name) as dev:
                j = 0
                while True:
                    try:
                        inst = winreg.EnumKey(dev, j)
                    except OSError:
                        break
                    j += 1
                    try:
                        with winreg.OpenKey(dev, inst + r'\Device Parameters') as params:
                            port, _ = winreg.QueryValueEx(params, 'PortName')
                            result.setdefault(port, int(m.group(1)))
                    except OSError:
                        pass
    return result


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--vid', default='1209', help='USB vendor ID, hex (default 1209)')
    ap.add_argument('--pid', default='0001', help='USB product ID, hex (default 0001)')
    ap.add_argument('--serial', default=None, help='only this USB serial number')
    args = ap.parse_args()
    vid, pid = int(args.vid, 16), int(args.pid, 16)

    ports = [p for p in list_ports.comports() if p.vid == vid and p.pid == pid
             and (args.serial is None or p.serial_number == args.serial)]
    win_map = windows_port_interfaces(vid, pid) if sys.platform == 'win32' else {}

    found = {}
    for p in sorted(ports, key=lambda x: x.device):
        itf = win_map.get(p.device)
        if itf is None and p.location and ':' in p.location:
            itf = int(p.location.rsplit('.', 1)[-1])
        role = ROLES.get(itf, 'unknown')
        found.setdefault(p.serial_number, set()).add(role)
        print(json.dumps({'device': p.device, 'vid': f'{p.vid:04X}', 'pid': f'{p.pid:04X}',
                          'serial': p.serial_number, 'interface': itf, 'role': role,
                          'interface_name': p.interface}))
    ok = bool(found) and all({'debug', 'data'} <= roles for roles in found.values())
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
