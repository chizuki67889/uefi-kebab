# kebabPkg — OnePlus 8T (kebab, SM8250)

Platform package for the OnePlus 8T inside the firmware tree. The device
repository is [UniXNU-kebab](https://github.com/chizuki67889/UniXNU-kebab); this
package only carries the firmware side.

What this fork adds to Mu-Silicium for kebab:

| Component | Purpose |
| --- | --- |
| `Driver/KebabBootLog` | 32-byte boot checkpoint ring the kernel reads |
| `UniXNUPkg/Driver/UniXNURamDiskDxe` | upstream UniXNU driver, included per the required integration: publishes the boot image's Android ramdisk through the Mu-Silicium FDT initrd handoff |
| `Driver/KebabRamDisk` | exposes the payload FAT image as a RAM disk |
| `SiliciumPkg/Drivers/KebabFwLogDxe` | firmware log ring, printed by XNU |
| `SiliciumPkg/Drivers/KebabRpmhProbeDxe` | locates the RPMh protocol and prints its vtable |
| `SiliciumPkg/Drivers/KebabUfsClockDxe` | UFS GDSC, branch clocks, RCG roots, SMMU stream re-open, and the vendor QMP v4 PHY bring-up |

`KebabUfsClockDxe` exists because XNU cannot do that work itself: a store to
`REG_UFS_CFG1` never retires once the QSERDES PLL is reset, `phy+0x0d80` cannot
be read, and UIC DME commands wedge the controller. Running
`ufs_qcom_power_up_sequence()` here is what brought the link up on 2026-12-13;
`pcs raw 1 ready 1 at 0 ms` in the log is that result.

The FDF leaves the payload as a raw region named `kebab-payload-mbr.img`; the
device packaging step writes the real file there before the firmware build.
