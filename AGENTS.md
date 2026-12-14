# Working in this repository

This repository continues the Amiga port of rdesktop, a Remote Desktop Protocol (RDP) client written in C. Use the SVN checkout at `/home/vm/tmp/rdesktop/` as the reference for source, build configuration, and original behavior. Keep the checkout read-only and make changes in this Git repository.

Preserve the reference client's behavior, including its command-line and Workbench entry points, RDP session handling, and Amiga integration. Keep changes focused. Preserve routine names, subsystem boundaries, data flow, and control flow where practical. Explain deliberate changes to behavior or platform interfaces.

The target is AmigaOS 4 on PowerPC with newlib and AmiSSL v6 or newer.

## File layout

EGM artifact directory: docs/

- In the reference checkout, the top-level `amiga*.c` files implement the Amiga front end and `rdpsnd_ahi.c` contains the AHI sound backend. The Amiga build takes its shared RDP core from `rdesktop-RDESKTOP-1-6-0/`. See the top-level `RDesktop.readme.in` for the Amiga client interface and options.
- Keep source and test code under `src/`, compiled executables under `bin/`, object and dependency files under `obj/`, and data files under `data/`.
- Keep the Amiga front end, device backends, and shared RDP core separate. Keep platform headers and calls in the modules that use them. When a behavior is hard to trace, record the reference file and routine.

## Licensing

Use GPLv3 for distribution of the application. Keep the SPDX and attribution header at the top of each C source and header. New port contributions use GPL-3.0-or-later. The inherited GPL-2.0-or-later notices record the original grants that permit distribution under GPLv3. Preserve existing copyright, attribution, and license notices, including the terms of separately licensed files. The repository's `LICENSE` contains GPLv3 and is packaged as `COPYING` for the Workbench icon.

## C style

Match the surrounding style in imported files. Use the following header for the C sources and headers in this port. Use the same text in `#` comments for new Python files, after any shebang or encoding declaration.

```c

/*
** Original rdesktop by Matthew Chapman and contributors.
** Amiga port by Martin Blom, Joerg Strohmayer, and contributors.
** Updated by Rene W. Olsen, 2026.
**
** SPDX-License-Identifier: GPL-3.0-or-later
*/

// --

```

For new port-authored C files, follow these conventions.

- Use `// --` section markers around functions.
- Put a function's return type, including `static` or section qualifiers, on its own line. Put the function name and parameter list on the next line.
- Use tabs for indentation. Put each opening and closing brace on its own line, with the opening brace at the same indentation as its `if`, `while`, `switch`, `case`, or other control statement. Follow local alignment.
- For a null or false check, prefer `if ( ! xx )` over `if ( xx == NULL )`. Put parentheses around each part of a compound `if` or `while` condition, as in `if ( ( xx ) && ( yy ) )` or `while( ( xx ) && ( yy ) || ( zz ) )`.
- Leave one blank line before an `if` when it follows another statement, including an assignment. An `if` at the start of a block can follow the opening brace directly. Leave one blank line after the completed `if` block before the next statement. Keep an attached `else` or `else if` directly after its `if` block. Also separate successive `while` blocks and other completed control-flow blocks from the next logical step.
- Put a blank line before and after every statement that calls a function when it is next to another statement, including a call assigned to a variable or used in an `if` condition. No blank line is needed immediately inside an opening or closing brace. Keep consecutive assignments without calls together.
- Write value returns with an outer pair of parentheses and spaces: `return ( TRUE );`, `return ( value );`, or `return ( GetValue() );`. Keep plain `return;` in `void` functions.
- Leave one blank line before a `return` when it follows another statement or a completed block. A `return` that is the first statement inside `{` does not need a blank line.
- Declare one variable per line.
- At the start of each function or block, declare local `struct` and `enum` variables first, including pointers to those types. Leave one blank line before the remaining declarations.
- Declare locals without initializers. After all declarations, leave one blank line before assigning initial values. Leave one more blank line between those assignments and the rest of the code. Skip groups that have no entries.
- Use the fixed-width types in `src/rdp/rdp_types.h` for protocol values and byte buffers. Use `RD_BOOL` from `types.h` for rdesktop flags and Amiga SDK types at the platform interface.
- Keep comments short and explain format constraints, ownership, or unusual control flow.

```c
if ( ! xx )
{
	return ( FALSE );
}

if ( ( xx ) && ( yy ) )
{
	DoSomething();
}

while( ( xx ) && ( yy ) || ( zz ) )
{
	DoMore();
}
```

## Build and verification

Use GNU Make from the repository root. The default compiler is `ppc-amigaos-gcc` and the build explicitly selects newlib.

```sh
make
make -f makefile_archive
lha t RDesktop.lha
```

Use the AmiSSL v6 or newer SDK and the toolchain's `libauto`. If the AmiSSL headers are outside the compiler's default paths, set `AMISSL_SDK` to the SDK's `Developer` directory. Extracting the SDK archive under `obj/` also works. The executable is written to `bin/RDesktop` and requires the runtime matching the SDK's API. The AmigaOS 4 guest was tested with AmiSSL 6.2. [AmiSSL 6.2 SDK and runtime](https://github.com/jens-maus/amissl/releases/tag/6.2)

- Check allocations and release owned resources on failure. Preserve the lifecycle ordering of Amiga libraries, interfaces, message ports, and device requests.
- Use the stream helpers in `parse.h` with the byte order required by each protocol field. Check packet lengths, structure layout, alignment, and integer conversions at protocol, cache, and device boundaries.
- Report build results separately from runtime checks. When the target and an RDP server are available, compare affected behavior with the reference under the same options and inputs.
- After code changes, rebuild and verify the archive with the commands above.
