# NOTICE — provenance of this fork

`chizuki67889/uefi-kebab` is a fork of
[`Project-Silicium/Mu-Silicium`](https://github.com/Project-Silicium/Mu-Silicium)
that adds OnePlus 8T (kebab, SM8250) platform support. This file records what
the fork adds and what it inherits, so nothing here is mistaken for a
redistribution of vendor firmware.

## What this fork adds

Source only. The kebab changes add or modify only source and build-description
files (`.c`, `.h`, `.inf`, `.dec`, `.dsc`, `.fdf`, `.inc`, `.toml`, `.S`, `.md`):

| Path | Purpose |
| --- | --- |
| `Platforms/OnePlus/kebabPkg/` | board platform package: DSC, FDF, APRIORI/DXE includes, memory and configuration maps, `KebabBootLog` |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabUfsClockDxe/` | UFS GDSC, branch clocks, RCG roots, SMMU stream re-open, vendor QMP v4 PHY bring-up |
| `Silicon/Silicium/SiliciumPkg/Drivers/QcomUfsDxe/` | UFS host adapter for the EDK2 UFS stack, adapted from [GFander/kebab-UEFI](https://github.com/GFander/kebab-UEFI) (BSD-2-Clause-Patent) |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabFwLogDxe/`, `Include/KebabFwLog.h` | firmware log ring |
| `Silicon/Silicium/SiliciumPkg/Drivers/KebabRpmhProbeDxe/` | RPMh protocol probe |
| `Silicon/Silicium/SiliciumPkg/Library/FrameBufferSerialPortLib/` | form-feed and newline fixes for the frame-buffer console |

No binary, blob or firmware image is added by the fork. The kebab platform does
not build the EDK2 `UfsPassThruDxe`, `ScsiBusDxe` and `ScsiDiskDxe` components
or the source-only `QcomUfsDxe` adapter. On 2026-12-23 it re-enabled the vendor
`Binaries/kebab/QcomPkg/Drivers/UFSDxe` from upstream for firmware-side
host/IOMMU initialization experiments.

## What it inherits from upstream

* The `Binaries` submodule points at
  [`Project-Silicium/Device-Binaries`](https://github.com/Project-Silicium/Device-Binaries),
  the project's own vendor-binary repository. The fork carries only the
  submodule **pointer**; the device images, including the kebab ones, are
  published there by the upstream project, not by this fork.
* A few vendor binaries are tracked directly in the upstream tree and come along
  with the fork unchanged:
  `Silicon/Samsung/S5E7885Pkg/Include/Firmware/Hyp.bin`,
  `Silicon/Samsung/S5E9810Pkg/Include/Firmware/Hyp.bin`,
  `Silicon/Silicium/SiliciumPkg/Applications/UFP/ufpdevicefw.efi`,
  `Platforms/Xiaomi/nitrogenPkg/Drivers/TscResConfigDxe/TscResConfigDxe.efi`,
  `Silicon/Qualcomm/KamortaPkg/Drivers/UsbPwrEnablerDxe/UsbPwrEnablerDxe.efi`,
  `Silicon/Qualcomm/NicobarPkg/Drivers/UsbPwrEnablerDxe/UsbPwrEnablerDxe.efi`.
  They belong to upstream; remove them from the fork if you need a tree with no
  vendor binaries at all.
* Vendors' device trees under `Resources/DTBs/`, including `kebab.dtb`/`kebab.dts`,
  are upstream files.

## Upstream licensing

Mu-Silicium's own `LICENSE` and each package's licence apply. The kebab
additions here are published under the same terms as the platform package they
extend (BSD-2-Clause-Patent). Nothing in this fork re-licenses vendor code.
