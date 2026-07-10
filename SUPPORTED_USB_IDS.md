# Supported UNISOC IOT USB IDs

> Extracted from [Quectel](https://forums.quectel.com/t/unable-to-install-ec200u-cn-driver/34918)

This catalog contains **21 VID/PID values** and **105 interface records**. Commented INF entries are excluded.

| VID:PID | Interface records |
| --- | --- |
| 1782:4D00 | device-wide SPRD U2S Diag |
| 1782:4D05 | MI_00 SPRD DIAG<br>MI_01 SPRD LOG |
| 1782:4D10 | MI_00 Unisoc Usb Serial Port 0<br>MI_01 Unisoc Usb Serial Port 1<br>MI_02 Unisoc Usb Serial Port 2<br>MI_03 Unisoc Usb Serial Port 3<br>MI_04 Unisoc Usb Serial Port 4<br>MI_05 Unisoc Usb Serial Port 5<br>MI_06 Unisoc Usb Serial Port 6<br>MI_07 Unisoc Usb Serial Port 7 |
| 1782:4D11 | MI_02 Unisoc Usb Serial Port 0<br>MI_03 Unisoc Usb Serial Port 1<br>MI_04 Unisoc Usb Serial Port 2<br>MI_05 Unisoc Usb Serial Port 3<br>MI_06 Unisoc Usb Serial Port 4<br>MI_07 Unisoc Usb Serial Port 5<br>MI_08 Unisoc Usb Serial Port 6<br>MI_09 Unisoc Usb Serial Port 7 |
| 1782:4D13 | MI_02 Unisoc Usb Serial Port 0<br>MI_03 Unisoc Usb Serial Port 1<br>MI_04 Unisoc Usb Serial Port 2<br>MI_05 Unisoc Usb Serial Port 3<br>MI_06 Unisoc Usb Serial Port 4<br>MI_07 Unisoc Usb Serial Port 5<br>MI_08 Unisoc Usb Serial Port 6<br>MI_09 Unisoc Usb Serial Port 7 |
| 1782:4D17 | MI_00 UNISOC AT PORT (AT candidate)<br>MI_01 UNISOC AP LOG PORT<br>MI_02 UNISOC DB HOST PORT<br>MI_03 UNISOC CP LOG PORT |
| 1782:4D21 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG<br>MI_04 SPRD WCN LOG<br>MI_05 SPRD LOG |
| 1782:4D22 | MI_00 SPRD AT (AT candidate)<br>MI_01 SPRD DIAG<br>MI_02 SPRD WCN LOG<br>MI_03 SPRD LOG |
| 1782:4D23 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG<br>MI_04 SPRD WCN LOG<br>MI_05 SPRD LOG<br>MI_06 SPRD AT (AT candidate)<br>MI_07 SPRD AT (AT candidate) |
| 1782:4D24 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG<br>MI_04 SPRD WCN LOG<br>MI_05 SPRD LOG<br>MI_06 SPRD AT (AT candidate)<br>MI_07 SPRD AT (AT candidate) |
| 1782:4D25 | MI_08 SPRD AT (AT candidate)<br>MI_09 SPRD DIAG<br>MI_0A SPRD WCN LOG<br>MI_0B SPRD LOG<br>MI_0C SPRD AT (AT candidate)<br>MI_0D SPRD AT (AT candidate) |
| 1782:4D26 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG |
| 1782:4D27 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG<br>MI_04 SPRD AT (AT candidate)<br>MI_05 SPRD AT (AT candidate) |
| 1782:4D28 | MI_02 SPRD AT (AT candidate)<br>MI_03 SPRD DIAG<br>MI_04 SPRD AT (AT candidate)<br>MI_05 SPRD AT (AT candidate) |
| 1782:4D29 | MI_08 SPRD AT (AT candidate)<br>MI_09 SPRD DIAG<br>MI_0A SPRD AT (AT candidate)<br>MI_0B SPRD AT (AT candidate) |
| 1782:4D30 | MI_00 UNISOC NPI PORT<br>MI_01 UNISOC CP LOG PORT |
| 1782:4E00 | MI_02 Unisoc Usb Serial Port 0<br>MI_03 Unisoc Usb Serial Port 1<br>MI_04 Unisoc Usb Serial Port 2<br>MI_05 Unisoc Usb Serial Port 3<br>MI_06 Unisoc Usb Serial Port 4<br>MI_07 Unisoc Usb Serial Port 5<br>MI_08 Unisoc Usb Serial Port 6<br>MI_09 Unisoc Usb Serial Port 7 |
| 2C7C:0901 | MI_03 Quectel USB Diag Port<br>MI_04 Quectel USB MOS Port<br>MI_05 Quectel USB CP Log Port<br>MI_06 Quectel USB AP Log Port<br>MI_08 Quectel USB NMEA Port<br>MI_09 Quectel USB AT EXT Port<br>MI_20 Quectel USB REPL Port |
| 2C7C:0902 | MI_02 Quectel USB AT Port (AT candidate)<br>MI_03 Quectel USB DIAG Port<br>MI_04 Quectel USB WCN LOG Port<br>MI_05 Quectel USB LOG Port<br>MI_07 Quectel USB AT EXT Port (AT candidate) |
| 1286:4E3D | MI_02 Quectel USB DIAG Port<br>MI_03 Quectel USB AT Port (AT candidate)<br>MI_04 Quectel USB WCN LOG Port<br>MI_05 Quectel USB LOG Port<br>MI_07 Quectel USB AT EXT Port (AT candidate) |
| 2C7C:0904 | MI_02 Quectel USB AT Port (AT candidate)<br>MI_03 Quectel USB DIAG Port<br>MI_04 Quectel USB Debug Host Port<br>MI_05 Quectel USB CP Log Port<br>MI_06 Quectel USB AP Log Port<br>MI_08 Quectel USB NMEA Port<br>MI_20 Quectel USB REPL Port |

All entries use the sprdvcomIOT.sys Windows service configuration: continuous Bulk reads, optional CDC line coding/DTR, and ZLP-enabled writes. Actual availability is verified at runtime by checking for a Bulk IN/OUT endpoint pair.
