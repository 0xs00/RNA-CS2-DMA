# `RNA.exe` dependencies

Files that must sit next to the executable for it to start.

## DLLs

```
vmm.dll
leechcore.dll
FTD3XX.dll
```

Get `vmm.dll` and `leechcore.dll` from the MemProcFS release zip, and `FTD3XX.dll` from the FTDI D3XX driver.

Without them the log prints `Could not load a library` and aborts.

## Data files

```
renderer_global_h80.bin
collision/
    manifest.json
    *.dmcol
    visibility/
        manifest.json
        *.dmcol
```

- **`renderer_global_h80.bin`** — model loaded by the overlay on startup. Missing it causes `Overlay failed`.
- **`collision/*.dmcol`** — per-map collision geometry, used by the ESP visibility check, the aimbot "visible only" filter and the trigger wallcheck.
- **`collision/visibility/*.dmcol`** — parallel version used only for visibility rays.
- **`manifest.json`** — index of the `.dmcol` files in that folder.

If a specific map's `.dmcol` is missing, that map runs without visibility checks (everything is treated as visible).
