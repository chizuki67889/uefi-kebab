/** @file
  Reads the stage-1 checkpoint flags that the kernel probe stubs leave in RAM.

  Each checkpoint writes one byte into the last 32 bytes of the reserved
  panic-log page (0x17F00FE0) and waits for the write to reach memory. This
  driver runs before the payload is loaded, prints which bytes are set, clears
  them and holds the panel so the result can be photographed. A warm reset
  keeps the panic-log page, which is what makes the hand-over work.
**/

#include <Uefi.h>
#include <Library/BaseLib.h>
#include <Library/BaseMemoryLib.h>
#include <Library/CacheMaintenanceLib.h>
#include <Library/DebugLib.h>
#include <Library/UefiBootServicesTableLib.h>

#define KEBAB_PROBE_PRAM_BASE   0x17F00000ULL
#define KEBAB_PROBE_PRAM_SIZE   0x00001000ULL
#define KEBAB_PROBE_FLAG_OFFSET 0x20ULL
#define KEBAB_PROBE_BASE        (KEBAB_PROBE_PRAM_BASE + KEBAB_PROBE_PRAM_SIZE - KEBAB_PROBE_FLAG_OFFSET)
#define KEBAB_PROBE_COUNT       32

EFI_STATUS
EFIAPI
KebabBootLogEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  volatile UINT8  *Flags;
  UINT32          Index;
  UINT32          Last;
  BOOLEAN         Any;

  Flags = (volatile UINT8 *)(UINTN)KEBAB_PROBE_BASE;

  DEBUG ((DEBUG_ERROR, "\n================ KEBAB BOOTLOG ================\n"));
  DEBUG ((DEBUG_ERROR, "BOOTLOG probe base=%lx pram=%lx+%lx count=%u\n",
          (UINT64)KEBAB_PROBE_BASE, (UINT64)KEBAB_PROBE_PRAM_BASE,
          (UINT64)KEBAB_PROBE_PRAM_SIZE, KEBAB_PROBE_COUNT));

  InvalidateDataCacheRange ((VOID *)(UINTN)KEBAB_PROBE_BASE, KEBAB_PROBE_COUNT);

  Any  = FALSE;
  Last = 0;
  for (Index = 0; Index < KEBAB_PROBE_COUNT; Index++) {
    if (Flags[Index] != 0) {
      Any  = TRUE;
      Last = Index;
    }
  }

  for (Index = 0; Index < KEBAB_PROBE_COUNT; Index += 8) {
    DEBUG ((DEBUG_ERROR, "BOOTLOG %02u: %02x %02x %02x %02x %02x %02x %02x %02x\n",
            Index,
            Flags[Index + 0], Flags[Index + 1], Flags[Index + 2], Flags[Index + 3],
            Flags[Index + 4], Flags[Index + 5], Flags[Index + 6], Flags[Index + 7]));
  }

  if (Any) {
    DEBUG ((DEBUG_ERROR, "BOOTLOG set:"));
    for (Index = 0; Index < KEBAB_PROBE_COUNT; Index++) {
      if (Flags[Index] != 0) {
        DEBUG ((DEBUG_ERROR, " %u", Index));
      }
    }
    DEBUG ((DEBUG_ERROR, "\nBOOTLOG last=%u next=%u\n", Last, Last + 1));
  } else {
    DEBUG ((DEBUG_ERROR, "BOOTLOG no checkpoint was reached\n"));
  }

  SetMem ((VOID *)(UINTN)KEBAB_PROBE_BASE, KEBAB_PROBE_COUNT, 0);
  WriteBackDataCacheRange ((VOID *)(UINTN)KEBAB_PROBE_BASE, KEBAB_PROBE_COUNT);
  gBS->Stall (5000000);
  return EFI_SUCCESS;
}
