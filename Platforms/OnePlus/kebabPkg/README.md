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
| `SiliciumPkg/Drivers/KebabUfsClockDxe` | UFS GDSC, branch clocks, RCG roots, SMMU stream re-open, and the vendor QMP v4 PHY bring-up |
| `SiliciumPkg/Drivers/QcomUfsDxe` | UFS host adapter for the EDK2 `UfsPassThruDxe`/`ScsiBusDxe`/`ScsiDiskDxe` stack, adapted from [GFander/kebab-UEFI](https://github.com/GFander/kebab-UEFI) under BSD-2-Clause-Patent |

`KebabUfsClockDxe` exists because XNU cannot do that work itself: a store to
`REG_UFS_CFG1` never retires once the QSERDES PLL is reset, `phy+0x0d80` cannot
be read, and UIC DME commands wedge the controller. Running
`ufs_qcom_power_up_sequence()` here is what brought the link up on 2026-12-13;
`pcs raw 1 ready 1 at 0 ms` in the log is that result.

The kebab platform also builds the EDK2 UFS stack (`UfsPassThruDxe`,
`ScsiBusDxe`, `ScsiDiskDxe`) around `QcomUfsDxe`, and disables the vendor
`Binaries/kebab/QcomPkg/Drivers/UFSDxe` because it fails in its entry point.
`QcomUfsDxe` keeps `SkipHceReenable=TRUE` and, since 2026-12-20, sets
`SkipLinkStartup=TRUE`: the firmware link is already up (HCS reports DP) and
`DME_LINKSTARTUP` returns UIC result `0x1` (FAILURE), so the host adopts the
existing link instead of starting it again. It carries `[KUFSUFS]`,
`[KUFSERR]` and `[KUFSOK]` debug output while the stack is being debugged; the
milestones (`controller init`, `NOP IN`, `device init`, LUN scan,
`ExtScsiPassThru installed`) are in `Resources/MuPatches/mu-basecore-kebab.patch`.
The menu still boots, but the UEFI stack has not read UFS yet: after adopting
the link it drops to 900E in the UEFI stage (likely the first UTRL doorbell,
2026-12-20), the same data-path wall the kernel sees.

The FD is the 3 MiB FVMAIN only. The payload FAT image travels in the boot image
as its Android ramdisk; `UniXNURamDiskDxe` finds it through the
`/chosen/linux,initrd-start` range, whose FDT address the SEC passes on in the
entry-argument HOB. `KebabRamDisk`, which published a payload region embedded in
the FD, is removed.
