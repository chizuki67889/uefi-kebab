# Agent instructions

This repository is the OnePlus 8T (kebab, SM8250) firmware tree: a fork of
Project-Silicium/Mu-Silicium that adds the kebab platform package. Board
configuration, the device tree and packaging live in
[UniXNU-kebab](https://github.com/chizuki67889/UniXNU-kebab); shared SM8250
resources live in
[UniXNU-sm8250-common](https://github.com/chizuki67889/UniXNU-sm8250-common).

Read the following before editing:

| Task | Required reading |
| --- | --- |
| Every change | [UEFI firmware](https://unixnu.com/porting/uefi-firmware), [packaging](https://unixnu.com/porting/packaging) |
| Platform package | `Platforms/OnePlus/kebabPkg/README.md`, `kebab.dsc`, `kebab.fdf` |
| Drivers | `Silicon/Silicium/SiliciumPkg/Drivers/Kebab*`, `Platforms/OnePlus/kebabPkg/Driver/` |
| Device tree | `Resources/Configs/kebab.toml` (FD geometry), the device repository's `dts/kebab.dts` |
| Provenance | `NOTICE.md` |

## Build

The firmware is built from the device repository, which passes this checkout as
`--uefi`:

```sh
UNIXNU_UNIQUE_CHIP_ID=<8 hex digits> scripts/package.sh --os 17 --uefi ../uefi-kebab
```

A standalone firmware build needs the payload region first: `kebab.fdf` maps a raw
region at `0x00300000` to `FILE = kebab-payload-mbr.img` relative to this
workspace, and the device repository's `scripts/kebab-firmware-preflight.py`
creates that file from the payload build output (wrapped in MBR by
`scripts/pack-payload-mbr.py`). Without it the build stops with
`error 000E: File/directory not found in workspace`. The file is ignored by git.

The FD base and size come from `Resources/Configs/kebab.toml` (`[uefi_fd]`): the
pipeline reads them there and passes `FD_BASE`/`FD_SIZE`/`FD_BLOCKS` to the EDK II
build, so the device repository only names the DSC and the FD output path.

`board.toml` `[firmware] patches` applies
`Resources/MuPatches/mu-basecore-kebab.patch` to the `edk2` (Mu_Basecore)
checkout before the build and reverts it afterwards.

## What the fork adds

| Path | Purpose |
| --- | --- |
| `Platforms/OnePlus/kebabPkg/` | DSC, FDF, APRIORI/DXE includes, memory and configuration maps |
| `Platforms/OnePlus/kebabPkg/Driver/KebabBootLog/` | 32-byte boot checkpoint ring the kernel reads |
| `Platforms/OnePlus/kebabPkg/Driver/KebabRamDisk/` | publishes the payload region embedded in the FD as a BlockIo disk |
| `UniXNUPkg/Driver/UniXNURamDiskDxe` (upstream) | required-integration initrd path: publishes the boot image ramdisk through the FDT handoff |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabUfsClockDxe/` | UFS GDSC, branch clocks, RCG roots, SMMU stream re-open, vendor QMP v4 PHY bring-up |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabFwLogDxe/`, `Include/KebabFwLog.h` | firmware log ring |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabRpmhProbeDxe/` | RPMh protocol probe |
| `Resources/MuPatches/` | patches for the edk2 (Mu_Basecore) checkout |

`KebabUfsClockDxe` runs its PHY bring-up and SMMU stream re-open on every
boot: XNU cannot do that work itself (a store to `REG_UFS_CFG1` never retires,
`phy+0x0d80` cannot be read, UIC DME commands wedge the controller). The
provenance of the fork, including the vendor binaries it inherits from upstream,
is in `NOTICE.md`.

`DeviceBuild.py` is upstream's Python build helper and is not used by the device
pipeline; the packaging script drives EDK II directly.
