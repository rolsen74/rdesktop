# RDesktop source review

The review applied EGM's independent reviewer approach to the implementation. Three isolated reviewers covered all 41 files under `src/`, including 27 C files and 14 headers. The five-stage EGM design-document workflow was adapted for source review. The reviewers consulted the read-only SVN reference at `/home/vm/tmp/rdesktop/` where the original behavior mattered.

## Findings addressed

| Area | Finding and resolution |
| --- | --- |
| Amiga front end | Partial initialization could leave the window, AppIcon, connection bar, clipboard resources, or Workbench arguments in an inconsistent state. Added allocation checks, matched resources to their owners, and made failure cleanup safe. Empty clipboard transfers and uninitialized palette state now have defined handling. [Amiga UI](../src/amiga/amiga.c), [startup](../src/amiga/amiga_rdesktop.c), [Workbench arguments](../src/amiga/amiga_support.c), [clipboard](../src/amiga/amiga_clipboard.c), [connection bar](../src/amiga/amiga_cbar.c), [RDArgs ownership](https://wiki.amigaos.net/wiki/Basic_Input_and_Output_Programming) |
| Transport and session | Failed handshakes could leave TCP or MCS state behind. Added cleanup, bounded MCS, GCC, licensing and capability reads, and stopped activation when a required response, key exchange, or decompression failed. Corrected licence file handling and option delimiter parsing. [ISO](../src/rdp/iso.c), [MCS](../src/rdp/mcs.c), [security](../src/rdp/secure.c), [licensing](../src/rdp/licence.c), [session](../src/rdp/rdp.c), [client utilities](../src/rdp/rdesktop.c) |
| Channels and redirection | Virtual channels used buffer capacity where they needed the current message length. Reassembly now validates fragments and clears state on disconnect. Added clipboard length checks and fixed redirection and printer-cache resource leaks. [Channels](../src/rdp/channels.c), [CLIPRDR](../src/rdp/cliprdr.c), [RDPDR](../src/rdp/rdpdr.c), [printer cache](../src/rdp/printercache.c) |
| Graphics and caches | Added bounds checks to planar bitmap decoding, secondary orders, text operands and padded color cursor masks. Corrected bitmap cache teardown across banks, checked persistent cache I/O, and fixed undefined signed shifts in the MPPC decoder. [Bitmap decoder](../src/rdp/bitmap.c), [drawing orders](../src/rdp/orders.c), [RDP5](../src/rdp/rdp5.c), [bitmap cache](../src/rdp/cache.c), [persistent cache](../src/rdp/pstcache.c), [MPPC](../src/rdp/mppc.c), [RDP color pointer format](https://learn.microsoft.com/en-us/openspecs/windows_protocols/ms-rdpbcgr/71fad4fc-6ad4-4c7f-8103-a442bebaf7d2) |
| Audio | The optional AHI backend failed to compile against the current driver API. Connected it to the core playback queue, added shared sample buffers with device request ownership, updated device cleanup, and fixed packet bounds and PCM processing. The backend builds with `make WITH_RDPSND=1`. The default package keeps audio disabled. [AHI backend](../src/amiga/rdpsnd_ahi.c), [sound channel](../src/rdp/rdpsnd.c), [DSP](../src/rdp/rdpsnd_dsp.c), [AHI device API](https://wiki.amigaos.net/wiki/AHI_Device), [Exec memory allocation](https://wiki.amigaos.net/wiki/Exec_Memory_Allocation) |

## Verification

- The default and AHI-enabled PowerPC builds passed with newlib, AmiSSL SDK 6.2, and `-W -Wall -Wno-unused -Wstrict-prototypes -Wmissing-prototypes -Werror -g -O2`. The AHI-enabled build also passed with all seven compiled debug switches enabled. Together the builds compiled all 27 C files.
- Temporary host checks exercised complete and fragmented channel delivery, channel reset and reuse, MPPC literal decoding, exact planar bitmap output, consecutive secondary cache orders, bitmap cache teardown, and persistent cache success and I/O failure. Graphics and cache checks ran under AddressSanitizer and UndefinedBehaviorSanitizer with leak detection disabled in the sandbox.
- In the AmigaOS 4.1 guest with AmiSSL 6.2, the packaged executable started, reported the refused loopback connection, and returned to Workbench.
- `make lha` rebuilt the default archive. All members passed `lha t RDesktop.lha`, and the archived executable matched `bin/RDesktop` byte for byte.
- `svn status /home/vm/tmp/rdesktop` reported a clean reference checkout.

## Remaining verification

- Successful negotiation and interaction with a live RDP server remain untested. The inherited certificate and signature acceptance policy, reconnect state behavior, and remaining primary-order and fast-path bounds coverage remain open.
- The guest could not open AHI unit 0, so playback and device shutdown after a successful open remain unverified.
