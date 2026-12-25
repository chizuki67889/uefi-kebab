# kebabPkg — OnePlus 8T (kebab, SM8250)

Platform package for the OnePlus 8T inside the firmware tree. The device
repository is [UniXNU-kebab](https://github.com/chizuki67889/UniXNU-kebab); this
package only carries the firmware side.

What this fork adds to Mu-Silicium for kebab:

| Component | Purpose |
| --- | --- |
| `Driver/KebabBootLog` | 32-byte boot checkpoint ring the kernel reads |
| `UniXNUPkg/Driver/UniXNURamDiskDxe` | upstream UniXNU driver, included per the required integration: publishes the boot image's Android ramdisk through the Mu-Silicium FDT initrd handoff |
| `SiliciumPkg/Drivers/KebabFwLogDxe` | firmware log ring, printed by XNU |
| `SiliciumPkg/Drivers/KebabRpmhProbeDxe` | locates the RPMh protocol and prints its vtable |
| `SiliciumPkg/Drivers/KebabUfsClockDxe` | UFS GDSC, branch clocks, RCG roots, SMMU stream mapping through bypass context banks, and the vendor QMP v4 PHY bring-up; optional `KEBAB_UFS_DUMP_ONLY=1` read-only host/SMMU dump mode |
| `SiliciumPkg/Drivers/QcomUfsDxe` | source-only UFS host adapter for the EDK2 `UfsPassThruDxe`/`ScsiBusDxe`/`ScsiDiskDxe` stack, adapted from [GFander/kebab-UEFI](https://github.com/GFander/kebab-UEFI) under BSD-2-Clause-Patent; retained for reference but not built since 2026-12-21 |

`KebabUfsClockDxe` exists because XNU cannot do the PHY/clock bring-up itself:
a store to `REG_UFS_CFG1` never retires once the QSERDES PLL is reset,
`phy+0x0d80` cannot be read, and UIC DME commands wedge the controller. Running
`ufs_qcom_power_up_sequence()` here is what brought the link up on 2026-12-13;
`pcs raw 1 ready 1 at 0 ms` in the log is that result. Since the kernel UFS
bring-up the driver also maps the two UFS stream IDs (`0x0e0` and `0x4e0`)
through unused bypass context banks (`SCTLR=0`, `CBAR=0x10000`, `CBA2R=1`)
instead of a `TYPE=BYPASS` S2CR entry; the kernel writes the same mapping again
before its first doorbell.

`KEBAB_UFS_DUMP_ONLY=1` is a compile-time diagnostic mode (default 0). It prints
the untouched `UFSDxe` HCE/HCS/UTRLBA/UTMRLBA and the apps-SMMU state for
`0x0e0`/`0x4e0` (including mask matches and the full context-bank registers),
then returns `EFI_SUCCESS` before any UFS, clock, PHY or SMMU write. The device
Experiment C images use this mode and let the kernel install the SMMU mapping.

The kebab DSC/FDF no longer build the EDK2 UFS stack (`UfsPassThruDxe`,
`ScsiBusDxe`, `ScsiDiskDxe`) or its `QcomUfsDxe` adapter; the adapter source
stays in the tree for reference and is not in the FV. On 2026-12-23 the vendor
`Binaries/kebab/QcomPkg/Drivers/UFSDxe` was re-enabled in `DXE.inc` and
`APRIORI.inc` to provide firmware-side UFS host and IOMMU initialization. It
reaches the kernel and supplies a host/SMMU baseline, but the kernel's first
descriptor fetch still stalls. `TzDxeLA` and `PILDxe` remain out of the FV:
adding them with the vendor UFSDxe black-screened before the menu (FD
`ab773f91...`), while the UFSDxe-only build (FD `9cee0e4d...`) boots to the
kernel. The kernel's `kebab_ufs.c` driver now owns the controller and installs
both request-list bases and clears the AH8 idle timer itself.

The open-source UEFI stack was removed after it installed and bound through the
PreLinkStartup callback but then failed: `DME_LINKSTARTUP` returned UIC result
`0x1` (FAILURE) while HCS already reported DP, and a `SkipLinkStartup=TRUE`
build dropped to 900E during the UEFI stage before reading any UFS descriptor.
Removing it also removed its failed link-startup and host interrupts from the
handoff to the kernel. The menu still boots.

The FD is the 3 MiB FVMAIN only. The payload FAT image travels in the boot image
as its Android ramdisk; `UniXNURamDiskDxe` finds it through the
`/chosen/linux,initrd-start` range, whose FDT address the SEC passes on in the
entry-argument HOB. `KebabRamDisk`, which published a payload region embedded in
the FD, is removed.
