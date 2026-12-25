> **OnePlus 8T (kebab) firmware fork.** This tree is a fork of
> Project-Silicium/Mu-Silicium for the OnePlus 8T (kebab, SM8250). The kebab
> platform package lives under `Platforms/OnePlus/kebabPkg/`, its firmware drivers
> under `Silicon/Silicium/SiliciumPkg/Drivers/Kebab*` and `QcomUfsDxe`, and the device repository
> is [UniXNU-kebab](https://github.com/chizuki67889/UniXNU-kebab). What the fork
> adds and what it inherits is in [NOTICE.md](NOTICE.md); the build inputs and the
> payload-region preflight are described in `AGENTS.md`. Current status: the
> menu boots and the kernel UFS driver owns the controller. The vendor `UFSDxe`
> is enabled for host/IOMMU initialization; it reaches the kernel, but the first
> UFS descriptor fetch still stalls. `KebabUfsClockDxe` has a compile-time
> `KEBAB_UFS_DUMP_ONLY` mode (default 0) that dumps the untouched `UFSDxe`
> host/SMMU state and returns without writing any UFS, clock, PHY or SMMU
> register; the device Experiment C images use it with the kernel's own SMMU
> mapping. See the device repository's `docs/bring-up.md`.

# Project Silicium UEFI for ARM64-Based Devices

<!-- ![Banner](https://github.com/Project-Silicium/Mu-Silicium/blob/main/Resources/Pictures/Banner.png) -->

## Description

This Project focuses on Making ARM-Based Devices Boot Operating Systems like Windows or Linux using Custom UEFI Firmware.

## Resources

- [Status](Status.md)
- [Building](Building.md)
- [Guides](https://github.com/Project-Silicium/Guides/blob/main/README.md)
- [Discord Server](https://discord.gg/Dx2QgMx7Sv)

## Frequently asked Questions

### **Is my Device Supported in this Project?**
- To Check if your Device is Supported, Take a Look at the Status Page Referenced in the Section Above.

### **What do I do if my Device isn't Supported in this Project?**
- We made some Guides that Explain How to Port your Device that are Referenced in the Section Above.

## Credits

[Microsoft](https://github.com/microsoft/) for their [Project Mu](https://microsoft.github.io/mu/) which Powers this Project. <br>
[WOA-Project](https://github.com/WOA-Project/) for their [mu_andromeda_platforms](https://github.com/WOA-Project/mu_andromeda_platforms/) which is used as Base for this Project. <br>
[Project Aloha](https://github.com/Project-Aloha/) for their [mu_aloha_platforms](https://github.com/Project-Aloha/mu_aloha_platforms/) which is used as Reference for some SoCs. <br>
[Open Surface RT](https://openrt.gitbook.io/open-surfacert/) for their Help on Tegra Related Stuff.

[sonic011gamer](https://github.com/sonic011gamer/) and [halal-beef](https://github.com/halal-beef/) for their Amazing Work on Exynos Related Stuff.

## License

All code except drivers in `GPLDrivers` & `GPLApplications` & `GPLLibrary` directories are licensed under BSD-2-Clause. <br />
GPL Drivers are licensed under `GPLv2` or later license.
