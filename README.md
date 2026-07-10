# UNISOC IOT macOS USB Toolchain

This toolchain supports every active Serial_Inst entry from unisoc_iot.inf: 21 VID/PID values and 105 interface records. See [SUPPORTED_USB_IDS.md](SUPPORTED_USB_IDS.md) for the complete English reference.

## Build

```sh
cd macos-unisoc-serial
./build.sh
```

## Standalone AT terminal

```sh
./bin/unisoc-at-terminal
```

The terminal directly claims the selected USB AT interface. It does not use or start the bridge. When exactly one supported device and one AT interface are available, it connects automatically.

```sh
./bin/unisoc-at-terminal --list
./bin/unisoc-at-terminal --device 1782:4D22
./bin/unisoc-at-terminal --device 1782:4D23 --interface MI_02
```

If a device has more than one AT interface, the terminal requires --interface MI_XX. It locally echoes typed text, sends a CRLF-terminated command when Enter is pressed, displays asynchronous replies, and exits with Ctrl-C.

## USB-to-PTY bridge

```sh
./bin/unisoc-serial-bridge
```

The bridge claims every catalogued interface for one supported device that has a Bulk IN/OUT pair. PTY links are placed under:

```text
~/.unisoc-serial/VID_PID/<role>-MI_XX
```

For the existing 1782:4D22 layout, the bridge also maintains compatibility links at ~/.unisoc-serial/AT, ~/.unisoc-serial/DIAG, ~/.unisoc-serial/CM4LOG, and ~/.unisoc-serial/LOG.

Use --list to inspect connected candidates and --device VID:PID when more than one supported device is connected:

```sh
./bin/unisoc-serial-bridge --list
./bin/unisoc-serial-bridge --device 1782:4D22
```

Do not run the bridge and standalone AT terminal against the same AT interface at the same time. Both require exclusive USB ownership.

## Runtime checks

All supported INF entries use the sprdvcomIOT.sys configuration: continuous Bulk reads, optional 115200/8N1 and DTR requests, and ZLP-enabled writes. A record becomes usable only when the attached device exposes the expected interface with one Bulk IN and one Bulk OUT endpoint. This project does not include the distinct older sprdvcom.inf driver family.
