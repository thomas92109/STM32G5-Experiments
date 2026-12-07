"""Find the CDC ACM ports of the NUCLEO-G564RE firmware and tell them apart.

Requires PySerial (pip install pyserial); everything else is the Python standard library.
Usage:

    python tools/usb_ports.py [--vid 1209] [--pid 0001] [--serial <24 hex digits>]

Prints one JSON object per port: COM device, VID, PID, USB serial number (MCU UID),
USB interface number, role ("debug" = interface 0, "data" = interface 2, fixed by
app/Src/usb_device.c), the USB manufacturer and product strings of the parent device and
the interface string. "strings" names where the strings came from. Exit code 0 if both
roles were found for every listed device.

Windows: PySerial 3.5 reports neither the USB strings nor the interface name or number
reliably, so this tool asks Windows directly (docs/usb-device-identity.md section 4):
  - interface number: the function's registry key
    (HKLM\\SYSTEM\\CurrentControlSet\\Enum\\USB\\VID_vvvv&PID_pppp&MI_nn\\<instance>\\
    Device Parameters\\PortName);
  - manufacturer / product: the device descriptor and its string descriptors, read from
    the parent USB device through its hub (IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION,
    as USBView does). The device is not reset or reconfigured. strings = "usb".
    If that fails, product = the bus-reported description of the parent device and
    manufacturer = null; strings = "pnp";
  - interface string: the bus-reported description of the function
    (DEVPKEY_Device_BusReportedDeviceDesc).
Linux: PySerial reads manufacturer, product and interface from sysfs
(/sys/bus/usb/devices/...); the interface number comes from `location` (...:1.<n>).
strings = "pyserial". Other systems: the same PySerial fields, where available.
"""
import argparse
import json
import re
import sys

from serial.tools import list_ports

ROLES = {0: 'debug', 2: 'data'}


# ---------------------------------------------------------------------------------------
# Windows
# ---------------------------------------------------------------------------------------

def windows_port_functions(vid, pid):
    """Map COM port name -> (USB interface number, function device instance ID)."""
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
                    except OSError:
                        continue
                    # A port name can belong to a non-present (old) instance too; the
                    # present one is chosen later by windows_usb_info().
                    result.setdefault(port, []).append((int(m.group(1)), rf'USB\{name}\{inst}'))
    return result


class _Win:
    """Minimal ctypes bindings: cfgmgr32 (device tree) and kernel32 (hub IOCTL)."""

    CR_SUCCESS = 0
    CM_DRP_ADDRESS = 0x1D               # USB port number on the parent hub
    DEVPROP_TYPE_STRING = 0x12
    IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION = 0x220410
    GUID_DEVINTERFACE_USB_HUB = '{f18a0e88-c30c-11d0-8815-00a0c906bed8}'
    DEVPKEY_BUS_REPORTED_DESC = ('{540b947e-8b40-45bc-a8a2-6a0b894cbda2}', 4)
    LANG_EN_US = 0x0409

    def __init__(self):
        import ctypes
        from ctypes import wintypes

        self.ct = ctypes
        self.wt = wintypes

        class GUID(ctypes.Structure):
            _fields_ = [('Data1', wintypes.DWORD), ('Data2', wintypes.WORD),
                        ('Data3', wintypes.WORD), ('Data4', ctypes.c_ubyte * 8)]

        class DEVPROPKEY(ctypes.Structure):
            _fields_ = [('fmtid', GUID), ('pid', wintypes.ULONG)]

        self.GUID, self.DEVPROPKEY = GUID, DEVPROPKEY
        self.cfg = ctypes.WinDLL('cfgmgr32')
        self.k32 = ctypes.WinDLL('kernel32', use_last_error=True)
        self.k32.CreateFileW.restype = wintypes.HANDLE
        self.k32.CreateFileW.argtypes = [wintypes.LPCWSTR, wintypes.DWORD, wintypes.DWORD,
                                         wintypes.LPVOID, wintypes.DWORD, wintypes.DWORD,
                                         wintypes.HANDLE]
        self.k32.DeviceIoControl.argtypes = [wintypes.HANDLE, wintypes.DWORD, wintypes.LPVOID,
                                             wintypes.DWORD, wintypes.LPVOID, wintypes.DWORD,
                                             ctypes.POINTER(wintypes.DWORD), wintypes.LPVOID]
        self.k32.CloseHandle.argtypes = [wintypes.HANDLE]

    def guid(self, text):
        import uuid
        u = uuid.UUID(text)
        g = self.GUID()
        g.Data1, g.Data2, g.Data3 = u.fields[0], u.fields[1], u.fields[2]
        for i, b in enumerate(u.bytes[8:]):
            g.Data4[i] = b
        return g

    def locate(self, instance_id):
        """Devnode of a present device instance, or None."""
        node = self.wt.DWORD()
        ok = self.cfg.CM_Locate_DevNodeW(self.ct.byref(node), self.ct.c_wchar_p(instance_id), 0)
        return node.value if ok == self.CR_SUCCESS else None

    def parent(self, node):
        out = self.wt.DWORD()
        ok = self.cfg.CM_Get_Parent(self.ct.byref(out), self.wt.DWORD(node), 0)
        return out.value if ok == self.CR_SUCCESS else None

    def device_id(self, node):
        buf = self.ct.create_unicode_buffer(512)
        ok = self.cfg.CM_Get_Device_IDW(self.wt.DWORD(node), buf, len(buf), 0)
        return buf.value if ok == self.CR_SUCCESS else None

    def port_number(self, node):
        value = self.wt.DWORD()
        size = self.wt.ULONG(self.ct.sizeof(value))
        ok = self.cfg.CM_Get_DevNode_Registry_PropertyW(
            self.wt.DWORD(node), self.CM_DRP_ADDRESS, None, self.ct.byref(value),
            self.ct.byref(size), 0)
        return value.value if ok == self.CR_SUCCESS else None

    def bus_reported_description(self, node):
        key = self.DEVPROPKEY(self.guid(self.DEVPKEY_BUS_REPORTED_DESC[0]),
                              self.DEVPKEY_BUS_REPORTED_DESC[1])
        ptype = self.wt.ULONG()
        buf = self.ct.create_string_buffer(512)
        size = self.wt.ULONG(len(buf))
        ok = self.cfg.CM_Get_DevNode_PropertyW(self.wt.DWORD(node), self.ct.byref(key),
                                               self.ct.byref(ptype), buf, self.ct.byref(size), 0)
        if ok != self.CR_SUCCESS or ptype.value != self.DEVPROP_TYPE_STRING:
            return None
        return buf.raw[:size.value].decode('utf-16-le').rstrip('\0') or None

    def hub_interface_path(self, hub_instance_id):
        """Device interface path of a hub (GUID_DEVINTERFACE_USB_HUB), or None."""
        g = self.guid(self.GUID_DEVINTERFACE_USB_HUB)
        size = self.wt.ULONG()
        if self.cfg.CM_Get_Device_Interface_List_SizeW(
                self.ct.byref(size), self.ct.byref(g), self.ct.c_wchar_p(hub_instance_id), 0) \
                != self.CR_SUCCESS or size.value <= 1:
            return None
        buf = self.ct.create_unicode_buffer(size.value)
        if self.cfg.CM_Get_Device_Interface_ListW(
                self.ct.byref(g), self.ct.c_wchar_p(hub_instance_id), buf, size.value, 0) \
                != self.CR_SUCCESS:
            return None
        return buf.value or None  # first entry of the MULTI_SZ list

    def get_descriptor(self, hub, port, desc_type, index, lang=0, length=255):
        """GET_DESCRIPTOR to the device on `port` of an open hub handle; bytes or None."""
        import struct

        # USB_DESCRIPTOR_REQUEST (usbioctl.h, packed): ULONG ConnectionIndex,
        # setup packet {bmRequest, bRequest, wValue, wIndex, wLength}, data[].
        header = struct.pack('<IBBHHH', port, 0x80, 6, (desc_type << 8) | index, lang, length)
        buf = self.ct.create_string_buffer(header, len(header) + length)
        returned = self.wt.DWORD()
        if not self.k32.DeviceIoControl(hub, self.IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION,
                                        buf, len(buf), buf, len(buf), self.ct.byref(returned),
                                        None):
            return None
        data = buf.raw[len(header):returned.value]
        if len(data) < 2 or data[1] != desc_type:
            return None
        return data[:data[0]]

    def usb_strings(self, hub_instance_id, port):
        """(manufacturer, product) read from the device descriptor; None where unavailable."""
        path = self.hub_interface_path(hub_instance_id)
        if path is None:
            return None
        generic_write, file_share_write, open_existing = 0x40000000, 0x2, 3
        hub = self.k32.CreateFileW(path, generic_write, file_share_write, None, open_existing, 0, None)
        if hub in (None, self.wt.HANDLE(-1).value):
            return None
        try:
            device = self.get_descriptor(hub, port, 1, 0, length=18)
            if device is None or len(device) < 18:
                return None

            def string(index):
                if index == 0:
                    return None
                d = self.get_descriptor(hub, port, 3, index, self.LANG_EN_US)
                return d[2:].decode('utf-16-le') if d is not None else None

            # Device descriptor: iManufacturer at offset 14, iProduct at offset 15.
            return string(device[14]), string(device[15])
        finally:
            self.k32.CloseHandle(hub)


def windows_usb_info(win, functions):
    """Interface number, interface string, manufacturer, product and string source for one
    COM port, from the present function among `functions` [(itf, instance ID), ...]."""
    for itf, instance in functions:
        node = win.locate(instance)
        if node is None:
            continue  # non-present instance that once had this port name
        info = {'interface': itf, 'interface_name': win.bus_reported_description(node),
                'manufacturer': None, 'product': None, 'strings': None}
        device = win.parent(node)  # composite device (usbccgp): carries VID, PID, serial
        if device is None:
            return info
        hub = win.parent(device)
        port = win.port_number(device)
        hub_id = win.device_id(hub) if hub is not None else None
        strings = win.usb_strings(hub_id, port) if hub_id and port else None
        if strings is not None:
            info['manufacturer'], info['product'] = strings
            info['strings'] = 'usb'
        else:
            info['product'] = win.bus_reported_description(device)
            info['strings'] = 'pnp'
        return info
    return None


# ---------------------------------------------------------------------------------------

def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('--vid', default='1209', help='USB vendor ID, hex (default 1209)')
    ap.add_argument('--pid', default='0001', help='USB product ID, hex (default 0001)')
    ap.add_argument('--serial', default=None, help='only this USB serial number')
    args = ap.parse_args()
    vid, pid = int(args.vid, 16), int(args.pid, 16)

    ports = [p for p in list_ports.comports() if p.vid == vid and p.pid == pid
             and (args.serial is None or p.serial_number == args.serial)]
    windows = sys.platform == 'win32'
    win_functions = windows_port_functions(vid, pid) if windows else {}
    win = _Win() if windows else None

    found = {}
    for p in sorted(ports, key=lambda x: x.device):
        info = windows_usb_info(win, win_functions.get(p.device, [])) if windows else None
        if info is None:
            itf = None
            if p.location and ':' in p.location:
                itf = int(p.location.rsplit('.', 1)[-1])
            info = {'interface': itf, 'interface_name': p.interface,
                    'manufacturer': p.manufacturer, 'product': p.product, 'strings': 'pyserial'}
        role = ROLES.get(info['interface'], 'unknown')
        found.setdefault(p.serial_number, set()).add(role)
        print(json.dumps({'device': p.device, 'vid': f'{p.vid:04X}', 'pid': f'{p.pid:04X}',
                          'serial': p.serial_number, 'manufacturer': info['manufacturer'],
                          'product': info['product'], 'interface': info['interface'],
                          'role': role, 'interface_name': info['interface_name'],
                          'strings': info['strings']}))
    ok = bool(found) and all({'debug', 'data'} <= roles for roles in found.values())
    return 0 if ok else 1


if __name__ == '__main__':
    sys.exit(main())
