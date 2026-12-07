# USB device identity: standard for STM32 USBX projects

Status: implemented and hardware-verified on NUCLEO-G564RE, 2026-12-06; manufacturer/product
strings changed and re-verified 2026-12-07 (release `v0.3.0`). Applies to every STM32 project in this workspace family that
uses CubeMX2 + USBX device classes. Source tags as in
[baseline-configuration.md](baseline-configuration.md): **[src]** installed sources, **[MX2]**
CubeMX2 CLI, **[MCP-sidekick]** ST knowledge base (native MCP), **[web]** web search/fetch,
**[hw]** measured on hardware.

## 1. Rules

1. **Serial number = full 96-bit MCU UID**, 24 uppercase hexadecimal digits, never truncated,
   identical for every interface/function of the device. Read with the HAL2 API
   `HAL_GetDeviceUniqueID()` (`stm32g5xx_hal.h`) [src].
2. **One serial number per device** (USB device descriptor `iSerialNumber`). Composite functions
   have no serial number of their own; the host derives them from the parent device.
3. **VID, PID, manufacturer, product, language ID are CubeMX2 settings** (USBX
   `core/basic/device_class/device_descriptor_config/more/usbd_vid`, `usbd_pid`,
   `usbd_manufacturer_string`, `usbd_product_string`, `usbd_langid_string`) [MX2]. Never
   hard-code them in application code; the application uses the generated macros
   `USBD_VENDOR_ID`, `USBD_PRODUCT_ID`, `USBD_MANUFACTURER_STRING`, `USBD_PRODUCT_STRING`,
   `USBD_LANG_ID_STRING` (`generated/middleware/ux_stm32_device_descriptors_config.h`).
4. **Every function gets a descriptive interface string** (`iInterface` of all its
   interfaces). CubeMX2 1.2.0 has no setting for it, so the strings are defined in one
   user-owned header (`app/Inc/usb_identity.h`).
5. **Manufacturer string = `Spectral Labs`** (default for every project of this family).
   **Product string = per project**, short and descriptive (here `STM32G5 Telemetry`). Both are
   set in CubeMX2 (rule 3), never in application code.
6. **VID/PID must be legitimately allocated** (section 3). Never invent a PID under another
   company's VID.
7. The identity is built once and reused for every USBX (re)initialization, so the serial number
   stays the same across MCU resets and USB subsystem recovery.

## 2. Implementation (this project)

| Item | Where | How |
|---|---|---|
| VID / PID | CubeMX2 USBX `usbd_vid` = 4617 (0x1209), `usbd_pid` = 1 (0x0001) | ST descriptor library builds the device descriptor from the generated macros |
| Manufacturer / product | CubeMX2 `usbd_manufacturer_string` = `Spectral Labs` (family default), `usbd_product_string` = `STM32G5 Telemetry` (this project), language 1033 (0x0409) | string indices 1 and 2 (fixed by the library) |
| Serial number | `app/Src/usb_identity.c` | `HAL_GetDeviceUniqueID()`; string = hex(UID[95:64]) hex(UID[63:32]) hex(UID[31:0]), i.e. the 96-bit UID as one number, most significant word first; string index 3 (fixed by the library) |
| CubeMX2 `usbd_serial_number` | `000000000000000000000000` | placeholder only: the library still compiles it into its own string framework, which the application does not pass to USBX |
| Interface strings | `app/Inc/usb_identity.h`: index 4 `NUCLEO-G564RE Debug Log`, index 5 `NUCLEO-G564RE ADC Telemetry` | `i_interface` of both interfaces of each CDC ACM function (`app/Src/usb_device.c`; for the first function the ST library's exported `cdc_acm_interface[]` handles) |
| String framework | `usb_identity_string_framework()` | app-owned buffer passed to `ux_device_stack_initialize()` instead of the library's string framework; built once in `usb_device_init()` |

Why an app-owned string framework: the ST descriptor library
(`middleware/usbx/interfaces/usbx_stm32_device_descriptors/ux_stm32_device_descriptors.c`) copies
the serial number from the compile-time macro `USBD_SERIAL_NUMBER_STRING` and offers no run-time
serial hook [src]. The device and configuration descriptors still come from the library, and the
string framework is a plain USBX input, so no generated or vendor file is modified.

USBX string framework format (`ux_device_stack_descriptor_send.c`) [src]: for each string,
`[language ID, 2 bytes LE][index][length][ASCII]`; USBX expands to UTF-16. A string may hold at
most 126 characters (`2 + 2 × n ≤ 255` and `UX_SLAVE_REQUEST_CONTROL_MAX_LENGTH` = 256);
`usb_identity.c` checks every length with `_Static_assert`.

UID location: 0x08FFF800 (`UID_BASE`), word reads, inside the generated read-only,
non-cacheable MPU region 0 (0x08FFE000–0x08FFFFFF) [src].

Cost (map files): `usb_identity.o` 558 B (release) / 712 B (debug); static RAM +176 B (release) /
+184 B (debug). No heap use, no task, no stack change.

### Porting checklist for a new project

1. CubeMX2: set the five USBX `device_descriptor_config` parameters (section 1, rules 3 and 5:
   manufacturer `Spectral Labs`, a product string for the new project) and the serial
   placeholder to 24 zeros; regenerate.
2. Copy `app/Inc/usb_identity.h` and `app/Src/usb_identity.c`; edit only the interface
   strings and indices (one index per function, starting at 4).
3. In the USBX device initialization: set `i_interface` of each interface handle before
   `usb_device_descriptor_register_class()`, call `usb_identity_init()`, and pass
   `usb_identity_string_framework()` / `usb_identity_string_framework_length()` to
   `ux_device_stack_initialize()`. Here the device initialization is app-owned
   (`app/Src/usb_device.c`, approved exception in AGENTS.md §2). In a project that still uses
   the generated `app_usbx_device_init()`, the string framework argument is generated code:
   check for a user-code section first; otherwise follow AGENTS.md §4 before changing anything.
4. Add `app/Src/usb_identity.c` to the top-level `CMakeLists.txt` user stub.
5. Verify with `tools/usb_ports.py` (section 4) and compare the serial number with the UID read
   by STM32CubeProgrammer (`-r32 0x08FFF800 12`, three words; note the order of section 2).

## 3. VID/PID allocation

| Option | Allowed use | Source |
|---|---|---|
| **pid.codes test PID 0x1209:0x0001** (0x0001–0x0010 are test PIDs) | "reserved for use in private testing. Anyone may assign it to their device while they're testing in-house, but it MUST NOT be used on any device that will be redistributed, sold, or manufactured." Source and configuration must warn that it is not unique. | https://pid.codes/1209/0001/ [web] |
| pid.codes PID 0x1209:xxxx (own) | free, only for projects whose hardware and software are published under recognised open-source licences; requested by pull request | https://pid.codes/howto/ [web] |
| ST PID under ST VID 0x0483 (sublicence) | ST sublicenses PIDs to customers using STM32 in their products on request (sales office, distributor or ST online support); free, limited to small projects; no USB-IF logo use | ST Community threads (Sidekick KB, native MCP [MCP-sidekick]; [web]): https://community.st.com/t5/stm32-mcus-embedded-software/does-stm32-provide-any-generic-vid-and-pid/td-p/124742 |
| Own VID from USB-IF | any, including the USB logo after compliance testing | USB-IF (paid); [web] |
| ST example PIDs (0x0483:0x5710 default of CubeMX2, 0x5740 VCP …) | assigned by ST to ST's own demonstration firmware; no published permission for use in other devices was found | – |

**Decision for this project (development only):** 0x1209:0x0001, the only option with an explicit
published permission for in-house testing; approved by the user on 2026-12-07 for private in-house
development. `usb_identity.h` carries the required warning. Before
any device leaves the lab, replace it (ST sublicence, pid.codes PID for an open-source project,
or own VID) — change only the two CubeMX2 parameters and regenerate. Recorded as
[KNOWN_ISSUES.md](KNOWN_ISSUES.md) #13.

## 4. Host verification

`tools/usb_ports.py` (PySerial ≥ 3.5, otherwise only the Python standard library) lists the
device's COM ports with VID, PID, serial number, the manufacturer and product strings of the parent
USB device, USB interface number, role and interface string [hw, 2026-12-07]:

```
$ python tools/usb_ports.py
{"device": "COM6", "vid": "1209", "pid": "0001", "serial": "363733353434510F002B002F", "manufacturer": "Spectral Labs", "product": "STM32G5 Telemetry", "interface": 0, "role": "debug", "interface_name": "NUCLEO-G564RE Debug Log", "strings": "usb"}
{"device": "COM7", "vid": "1209", "pid": "0001", "serial": "363733353434510F002B002F", "manufacturer": "Spectral Labs", "product": "STM32G5 Telemetry", "interface": 2, "role": "data", "interface_name": "NUCLEO-G564RE ADC Telemetry", "strings": "usb"}
```

Where the values come from (`strings` field):

| System | Manufacturer / product | Interface number / string | `strings` |
|---|---|---|---|
| Windows | device descriptor and string descriptors (language 0x0409) of the parent USB device, read through its hub with `IOCTL_USB_GET_DESCRIPTOR_FROM_NODE_CONNECTION` (as USBView does; read-only, no reset; worked without administrator rights here). Path: COM port → function instance (registry) → parent composite device → parent hub (`CM_Get_Parent`); port number = `CM_DRP_ADDRESS`; hub path = its `GUID_DEVINTERFACE_USB_HUB` interface | registry `MI_nn` key; `DEVPKEY_Device_BusReportedDeviceDesc` of the function | `usb` |
| Windows, IOCTL failed | manufacturer `null`; product = bus-reported description of the parent device (= USB product string) | as above | `pnp` |
| Linux | PySerial `manufacturer` / `product`, read from sysfs (`/sys/bus/usb/devices/<dev>/manufacturer`, `product`) | `location` suffix `…:1.<n>`; PySerial `interface` (sysfs `interface`) | `pyserial` |
| other | the same PySerial fields, where the platform provides them | | `pyserial` |

Linux and macOS paths are not tested on hardware (general PySerial knowledge).

Select a port in scripts by **serial number + role**, never by COM number.

Windows PnP view (`Get-PnpDevice`, `DEVPKEY_Device_BusReportedDeviceDesc`) [hw]:

| Instance | Service | Bus-reported description | Friendly name |
|---|---|---|---|
| `USB\VID_1209&PID_0001\363733353434510F002B002F` | usbccgp | STM32G5 Telemetry | USB Composite Device |
| `USB\VID_1209&PID_0001&MI_00\8&1C98D0BF&0&0000` | usbser | NUCLEO-G564RE Debug Log | USB Serial Device (COM6) |
| `USB\VID_1209&PID_0001&MI_02\8&1C98D0BF&0&0002` | usbser | NUCLEO-G564RE ADC Telemetry | USB Serial Device (COM7) |

### Windows composite-device limitations (observed, Windows 11, inbox usbccgp/usbser)

1. **Friendly name is generic.** The inbox `usbser.inf` names every CDC ACM port
   `USB Serial Device (COMn)`; the interface string appears only as the *bus-reported device
   description* (Device Manager → Details). Changing the friendly name needs a custom INF
   (signed driver package) — not done.
2. **The function's own instance ID carries no serial number.** Functions are
   `…&MI_nn\<parent-derived ID>`; the serial number is visible only on the parent
   (`DEVPKEY_Device_Parent`). PySerial resolves it from the parent.
3. **PySerial 3.5 on Windows** reports `manufacturer` = `Microsoft` (driver provider, not the
   USB manufacturer string), `product` = `None`, `interface` = `None`, `description` = the
   friendly name, and `hwid` without the interface number. `location` (`…:x.<n>`) was missing
   for interface 0 on this host (also with the earlier firmware). `DEVPKEY_Device_Manufacturer`
   is the INF provider, never the USB manufacturer string. Hence `tools/usb_ports.py` reads the
   USB strings from the device itself through the hub (table above) and the interface number from
   the device registry key (`…\VID_vvvv&PID_pppp&MI_nn\…\Device
   Parameters\PortName`).
4. **COM numbers follow the device instance (VID + PID + serial number).** The board appeared as
   COM4/COM5 with 0x0483:0x5710 and serial `000000000001`, and as COM6/COM7 after the change. With
   a UID serial, the same board keeps its COM numbers across resets, recoveries and (by Windows
   design, general knowledge, not tested here) USB ports; another board gets new numbers. The old
   instances stay registered as non-present devices; remove them in Device Manager (show hidden
   devices) to free COM4/COM5.
5. **Identification strings are read at enumeration.** After changing VID/PID the device
   enumerated as a new device without any manual step. After changing only the manufacturer and
   product strings (same VID/PID/serial, 2026-12-07), the bus-reported descriptions showed the new
   product string after flashing and re-enumeration, without removing the device [hw].

Not tested: Linux/macOS (there PySerial reports `manufacturer`, `product` and `interface` from
sysfs and `location` `…:1.<n>`; general knowledge).
