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
| Drivers | `Silicon/Silicium/SiliciumPkg/Drivers/Kebab*`, `Silicon/Silicium/SiliciumPkg/Drivers/QcomUfsDxe/`, `Platforms/OnePlus/kebabPkg/Driver/` |
| Device tree | `Resources/Configs/kebab.toml` (FD geometry), the device repository's `dts/kebab.dts` |
| Provenance | `NOTICE.md` |
| Boot handoff | `Silicon/Silicium/SiliciumPkg/Sec/` (the SEC publishes the entry-argument HOB that carries the firmware FDT address to `UniXNURamDiskDxe`) |

## Build

The firmware is built from the device repository, which passes this checkout as
`--uefi`:

```sh
UNIXNU_UNIQUE_CHIP_ID=<8 hex digits> scripts/package.sh --os 17 --uefi ../uefi-kebab
```

The FD is the 3 MiB FVMAIN only (`Resources/Configs/kebab.toml` `[uefi_fd]`,
matching the `UEFI FD` entry of `MemoryMapLib`). The payload FAT image travels as
the boot image's Android ramdisk; `UniXNURamDiskDxe` publishes it from the
`/chosen/linux,initrd-start` range the bootloader writes into the firmware FDT.
The SEC builds the entry-argument HOB (`DAEE82E6-8090-4E72-BFB9-78C13CD4E359`)
that carries that FDT address; without it the driver reports `no entry argument
HOB` and the menu has no entries. The device preflight only applies the
DarwinBoot patch now.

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
| `UniXNUPkg/Driver/UniXNURamDiskDxe` (upstream) | publishes the boot image's payload ramdisk through the FDT handoff; the payload is no longer embedded in the FD |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabUfsClockDxe/` | UFS GDSC, branch clocks, RCG roots, SMMU stream mapping through bypass context banks, vendor QMP v4 PHY bring-up; optional `KEBAB_UFS_DUMP_ONLY=1` read-only host/SMMU dump mode |
| `Silicon/Silicium/SiliciumPkg/Drivers/QcomUfsDxe/` | source-only UFS host adapter for the EDK2 UFS stack (from GFander/kebab-UEFI); not built since 2026-12-21 |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabFwLogDxe/`, `Include/KebabFwLog.h` | firmware log ring |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabRpmhProbeDxe/` | RPMh protocol probe |
| `Resources/MuPatches/` | patches for the edk2 (Mu_Basecore) checkout |

`KebabUfsClockDxe` normally runs its PHY bring-up every boot: XNU cannot do that
work itself (a store to `REG_UFS_CFG1` never retires, `phy+0x0d80` cannot be
read, UIC DME commands wedge the controller). It also maps the UFS streams
through bypass context banks (`SCTLR=0`, `CBAR=0x10000`, `CBA2R=1`) rather than a
`TYPE=BYPASS` S2CR entry. With `KEBAB_UFS_DUMP_ONLY=1` it instead prints the
untouched `UFSDxe` HCE/HCS/UTRLBA/UTMRLBA and apps-SMMU state for `0x0e0`/
`0x4e0`, then returns `EFI_SUCCESS` before any UFS, clock, PHY or SMMU write.
The default is `KEBAB_UFS_DUMP_ONLY=0`. The provenance of the fork, including
the vendor binaries it inherits from upstream, is in `NOTICE.md`.

The kebab DSC/FDF no longer build the EDK2 UFS stack (`UfsPassThruDxe`,
`ScsiBusDxe`, `ScsiDiskDxe`) or its `QcomUfsDxe` adapter; the adapter source
remains for reference and is not in the FV. On 2026-12-23 the vendor
`Binaries/kebab/QcomPkg/Drivers/UFSDxe` was re-enabled in `DXE.inc` and
`APRIORI.inc` for firmware-side host/IOMMU initialization; it reaches the
kernel, but the kernel's first descriptor fetch still stalls. `TzDxeLA` and
`PILDxe` stay unbuilt: adding them with the vendor UFSDxe black-screened before
the menu. On 2026-12-20 the open-source stack had installed, bound through the
PreLinkStartup callback, and failed because `DME_LINKSTARTUP` returned UIC
result `0x1` (FAILURE) while HCS already reported DP; adopting the existing link
dropped to 900E during the UEFI stage before reading any UFS descriptor. The
kernel `kebab_ufs.c` driver now owns the controller; the measurements and the
remaining data-path work are in the device repository's `docs/bring-up.md`.

`DeviceBuild.py` is upstream's Python build helper and is not used by the device
pipeline; the packaging script drives EDK II directly.
