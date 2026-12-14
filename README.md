# RDesktop for AmigaOS 4

RDesktop is a Remote Desktop Protocol (RDP) client for PowerPC AmigaOS 4,
based on rdesktop 1.6.0. It runs from Workbench or the Amiga Shell and
requires AmiSSL v6 or newer.

## Connect to Windows

Extract `RDesktop.lha` and open the RDesktop icon's **Information** window
to set its Tool Types. Follow the [Windows 11 setup guide](docs/Windows11-Setup.txt)
for NLA, the certificate fingerprint, and password setup. The guide is
also included in the archive.

## Build

Use GNU Make, the `ppc-amigaos-gcc` toolchain with newlib, and the AmiSSL v6
or newer SDK. Set `AMISSL_SDK` to the SDK's `Developer` directory if the
headers are outside the compiler's default search paths.

```sh
make
make -f makefile_archive
lha t RDesktop.lha
```

`make` writes `bin/RDesktop`. The archive target uses `lha` and packages the
executable, Workbench icons, and setup guide in the RDesktop drawer.

## License

This port is distributed under [GPLv3](LICENSE). See the [ChangeLog](ChangeLog)
for the project's history.
