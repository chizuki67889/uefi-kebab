# Mu_Basecore patches

Patches applied to the `edk2` (Mu_Basecore) checkout of the firmware build by
`board.toml` `[firmware] patches` in the device repository. The build applies
them before compiling and reverts them afterwards.

| Patch | What it does |
| --- | --- |
| `mu-basecore-kebab.patch` | kebab boot fixes in the DXE core: skip the ExitBootServices notification list (`Event.c`), paint the EBS checkpoint marks (`DxeMain.c`), return early from `LockCapsuleInterface` because that handler hangs on this board (`CapsuleService.c`), and drop `RamDisk.asl` from the RamDiskDxe INF because `iasl` is not available |
