/** @file
  Kebab UFS clock bring-up (firmware side).

  XNU cannot touch the UFS RCG roots: raising CMD.UPDATE wedges the interconnect
  on the very next read of the same register, at every parent configuration and
  with HW_CLK_CTRL untouched.  This driver performs the same programming from DXE
  instead, where the clock controller is driven through the platform's own
  RPMh/clock environment.

  It is write-then-wait only: after UPDATE the RCG register is not read back,
  because that read is what stalls.  The outcome is observed later from XNU
  (KebabRpmhProbeDxe style logging plus the kebab_ufs GCC probe).

  Register facts, all from the vendor kernel through
  drivers/Sm8250Ufs/Sm8250Facts.h of the sibling port:
    GCC base            0x00100000
    UFS PHY GDSC        0x77004   bit0 SW_COLLAPSE, bit31 PWR_ON
    UFS branches        0x77010 0x77018 0x7701c 0x77020 0x7705c 0x77064
                        0x7709c 0x770b8 0x770cc   (bit0 enable, bit1 hw gate)
    RCG roots           0x77024 0x7706c 0x77084 (parent map_0: BI_TCXO 0,
                        GPLL0_OUT_MAIN 1, GPLL0_OUT_EVEN 6) and 0x770a0
                        (map_3: BI_TCXO 0)
    CMD_RCGR            bit0 UPDATE, bit1 ROOT_EN, bit31 ROOT_OFF
    CFG_RCGR            [4:0] SRC_DIV, [10:8] SRC_SEL
**/
#include <Uefi.h>
#include <Library/UefiBootServicesTableLib.h>
#include <Library/DebugLib.h>
#include <Library/IoLib.h>
#include <Library/BaseLib.h>

#ifndef KEBAB_UFS_DUMP_ONLY
#define KEBAB_UFS_DUMP_ONLY 0
#endif

#define KEBAB_GCC_BASE        0x00100000ULL
#define KEBAB_PHY_BASE        0x01D87000ULL
#define KEBAB_UFS_HC_BASE     0x01D84000ULL
#define KEBAB_UFS_CFG1        0x0DC
#define KEBAB_UFS_HCE         0x034
#define KEBAB_UFS_HCS         0x030
#define KEBAB_UFS_PHY_SOFT_RESET  (1U << 1)
#define KEBAB_UFS_QUNIPRO_SEL     (1U << 0)
#define KEBAB_PHY_POWER_DOWN  0x0C04
#define KEBAB_PHY_SW_RESET    0x0C08
#define KEBAB_PHY_START       0x0C00
#define KEBAB_PHY_PCS_READY   0x0D80
#define KEBAB_PHY_RX0_IF_MODE 0x0734
#define KEBAB_UFS_HCS         0x030
#define KEBAB_UFS_HCE         0x034
#define KEBAB_UFS_IS          0x020
#define KEBAB_UFS_UIC_CMD     0x090
#define KEBAB_UFS_UIC_ARG1    0x094
#define KEBAB_UFS_UIC_ARG2    0x098
#define KEBAB_UFS_UIC_ARG3    0x09C
#define KEBAB_UFS_UTRLBA      0x050
#define KEBAB_UFS_UTRLBAU     0x054
#define KEBAB_UFS_UTMRLBA     0x070
#define KEBAB_UFS_UTMRLBAU    0x074
#define KEBAB_UFS_UTRLRSR     0x060
#define KEBAB_UFS_UTMRLRSR    0x080
#define KEBAB_UFS_IS_UCCS     (1U << 10)
#define KEBAB_UFS_HCS_UIC_READY  (1U << 4)

#define KEBAB_UIC_DME_GET     0x01
#define KEBAB_UIC_DME_SET     0x02
#define KEBAB_UIC_DME_ENABLE  0x12
#define KEBAB_UIC_DME_RESET   0x14

/* UniPro MIB attributes, from the vendor ufs-qcom.h and the UniPro spec. */
#define KEBAB_MIB_PA_LOCAL_TX_LCC_ENABLE   0x0026
#define KEBAB_MIB_DME_VS_CORE_CLK_CTRL     0xD002
#define KEBAB_MIB_PA_VS_CORE_CLK_40NS      0x9007

#define KEBAB_PHY_RX1_IF_MODE 0x0B34

/* apps-SMMU (sm8250: iommu@15000000), layout from QcomPkg ArmSmmuDetachLib. */
#define KEBAB_SMMU_BASE        0x15000000ULL
#define KEBAB_SMMU_ID0         0x020
#define KEBAB_SMMU_ID1         0x024
#define KEBAB_SMMU_ID2         0x028
#define KEBAB_SMMU_SMR(n)      (0x800 + ((n) * 4))
#define KEBAB_SMMU_S2CR(n)     (0xC00 + ((n) * 4))
#define KEBAB_SMMU_CBAR(n)     (0x1000 + ((n) * 4))
#define KEBAB_SMMU_CBA2R(n)    (0x1800 + ((n) * 4))
#define KEBAB_SMMU_SMR_VALID   (1U << 31)
#define KEBAB_SMMU_S2CR_BYPASS (1U << 16)
#define KEBAB_SMMU_CB_FSR     0x58
#define KEBAB_SMMU_CB_FAR     0x60
#define KEBAB_SMMU_CB_TTBR0   0x20
#define KEBAB_SMMU_TLBIALLNSNH 0x070
#define KEBAB_SMMU_STLBGSTATUS 0x074


#define KEBAB_RCG_CMD(off)   (KEBAB_GCC_BASE + (off))
#define KEBAB_RCG_CFG(off)   (KEBAB_GCC_BASE + (off) + 4)

/* Vendor QMP v4 calibration tables (phy-qcom-ufs-qmp-v4.h), offsets in the PHY window. */
STATIC CONST UINT32  KebabPhyRateA[76][2] = {
	{ 0xC04, 0x01 }, { 0x094, 0xD9 }, { 0x158, 0x11 }, { 0x15C, 0x00 }, { 0x0A4, 0x01 }, 
	{ 0x10C, 0x02 }, { 0x058, 0x0F }, { 0x124, 0x00 }, { 0x1BC, 0x11 }, { 0x0BC, 0x82 }, 
	{ 0x074, 0x06 }, { 0x07C, 0x16 }, { 0x084, 0x36 }, { 0x0AC, 0xFF }, { 0x0B0, 0x0C }, 
	{ 0x1AC, 0xAC }, { 0x1B0, 0x1E }, { 0x0C4, 0x98 }, { 0x078, 0x06 }, { 0x080, 0x16 }, 
	{ 0x088, 0x36 }, { 0x0B4, 0x32 }, { 0x0B8, 0x0F }, { 0x1B4, 0xDD }, { 0x1B8, 0x23 }, 
	{ 0x4D8, 0x06 }, { 0x4DC, 0x03 }, { 0x4E0, 0x01 }, { 0x4E4, 0x00 }, { 0x484, 0xE5 }, 
	{ 0x4B8, 0x0C }, { 0x720, 0x24 }, { 0x71C, 0x0F }, { 0x724, 0x1E }, { 0x728, 0x18 }, 
	{ 0x630, 0x0A }, { 0x634, 0x5A }, { 0x644, 0xF1 }, { 0x63C, 0x80 }, { 0x648, 0x81 }, 
	{ 0x608, 0x0E }, { 0x614, 0x04 }, { 0x680, 0x6F }, { 0x6E8, 0x04 }, { 0x6EC, 0x00 }, 
	{ 0x6F0, 0x09 }, { 0x6F4, 0x07 }, { 0x710, 0x17 }, { 0x714, 0x00 }, { 0x700, 0x20 }, 
	{ 0x6F8, 0x80 }, { 0x6FC, 0x01 }, { 0x770, 0x3F }, { 0x774, 0xFF }, { 0x778, 0xFF }, 
	{ 0x77C, 0x7F }, { 0x780, 0x2C }, { 0x784, 0x6D }, { 0x788, 0x6D }, { 0x78C, 0xED }, 
	{ 0x790, 0x3B }, { 0x794, 0x3C }, { 0x798, 0xE0 }, { 0x79C, 0xC8 }, { 0x7A0, 0xC8 }, 
	{ 0x7A4, 0x3B }, { 0x7A8, 0xB1 }, { 0x7BC, 0x0C }, { 0x6DC, 0x0F }, { 0xD58, 0x6D }, 
	{ 0xC30, 0x10 }, { 0xC38, 0x02 }, { 0xDD8, 0x43 }, { 0xD24, 0x1F }, { 0xD50, 0xFF }, 
	{ 0xC60, 0x0A }, 
};

STATIC CONST UINT32  KebabPhySecondLane[45][2] = {
	{ 0x8D8, 0x06 }, { 0x8DC, 0x03 }, { 0x8E0, 0x01 }, { 0x8E4, 0x00 }, { 0x884, 0xE5 }, 
	{ 0x8B8, 0x0C }, { 0xB20, 0x24 }, { 0xB1C, 0x0F }, { 0xB24, 0x1E }, { 0xB28, 0x18 }, 
	{ 0xA30, 0x0A }, { 0xA34, 0x5A }, { 0xA44, 0xF1 }, { 0xA3C, 0x80 }, { 0xA48, 0x81 }, 
	{ 0xA08, 0x0E }, { 0xA14, 0x04 }, { 0xA80, 0x6F }, { 0xAE8, 0x04 }, { 0xAEC, 0x00 }, 
	{ 0xAF0, 0x09 }, { 0xAF4, 0x07 }, { 0xB10, 0x17 }, { 0xB14, 0x00 }, { 0xB00, 0x20 }, 
	{ 0xAF8, 0x80 }, { 0xAFC, 0x01 }, { 0xB70, 0x3F }, { 0xB74, 0xFF }, { 0xB78, 0xFF }, 
	{ 0xB7C, 0x7F }, { 0xB80, 0x2C }, { 0xB84, 0x6D }, { 0xB88, 0x6D }, { 0xB8C, 0xED }, 
	{ 0xB90, 0x3B }, { 0xB94, 0x3C }, { 0xB98, 0xE0 }, { 0xB9C, 0xC8 }, { 0xBA0, 0xC8 }, 
	{ 0xBA4, 0x3B }, { 0xBA8, 0xB1 }, { 0xBBC, 0x0C }, { 0xADC, 0x0F }, { 0xDE0, 0x02 }, 
};

/*
 * Map the UFS stream through an unused context bank configured as a bypass
 * (SCTLR=0, CBAR=0x10000, CBA2R=1) the way the SM8250/sheng UFS takeover does.
 * The OnePlus 8 Pro port (drivers/Sm8250Ufs/SmmuTakeover.h) and the sheng UFS
 * driver both use this; its SM8150 notes record that a TYPE=BYPASS S2CR is
 * rejected by the firmware and reads back as TYPE=FAULT.
 */
STATIC
VOID
KebabSmmuOpenStream (
  IN UINT32  Sid
  )
{
  UINT32  Index;
  UINT32  J;
  UINT32  Num;
  UINT32  Banks;
  UINT32  Pages;
  UINT32  Id1;
  UINT32  Id2;
  UINT32  Bank = 0xFFFFFFFFU;
  UINT32  Slot = 0xFFFFFFFFU;
  UINT32  Smr;
  UINT32  S2cr;

  Num   = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID0) & 0xFFU;
  Id1   = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID1);
  Id2   = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID2);
  Banks = Id1 & 0xFFU;
  Pages = 1U << (((Id1 >> 28) & 7U) + 1U);
  if (Num == 0 || Num > 128 || Banks < 2 || Banks > 128 || Pages > 128 ||
      (Pages + Banks) * 4096U > 0xD0000U || (Id1 >> 31) != 0 ||
      (Id2 & (1U << 12)) == 0) {
    DEBUG ((DEBUG_ERROR,
      "[KUFSMMU] sid %x unsupported geometry id0 %x id1 %x id2 %x\n",
      Sid, Num, Id1, Id2));
    return;
  }

  /* Prefer the slot that already matches this stream id. */
  for (Index = 0; Index < Num; Index++) {
    Smr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Index));
    if (((Smr & KEBAB_SMMU_SMR_VALID) != 0) && ((Smr & 0xFFFFU) == Sid)) {
      Slot = Index;
      break;
    }
  }

  /* Otherwise take a slot that is currently invalid. */
  if (Slot == 0xFFFFFFFFU) {
    for (Index = 0; Index < Num; Index++) {
      Smr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Index));
      if ((Smr & KEBAB_SMMU_SMR_VALID) == 0) {
        Slot = Index;
        break;
      }
    }
  }

  if (Slot == 0xFFFFFFFFU) {
    DEBUG ((DEBUG_ERROR, "[KUFSMMU] sid %x: no free stream slot of %u\n", Sid, Num));
    return;
  }

  /* Take a context bank no other stream references and whose translation is off. */
  for (Index = 0; Index < Banks; Index++) {
    UINT32  Candidate = Banks - 1U - Index;
    BOOLEAN Used = FALSE;

    for (J = 0; J < Num; J++) {
      if (J == Slot) {
        continue;
      }
      Smr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (J));
      if ((Smr & KEBAB_SMMU_SMR_VALID) == 0) {
        continue;
      }
      S2cr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_S2CR (J));
      if (((S2cr >> 16) & 3U) == 0 && (S2cr & 0xFFU) == Candidate) {
        Used = TRUE;
        break;
      }
    }
    if (Used) {
      continue;
    }
    if ((MmioRead32 (KEBAB_SMMU_BASE + (Pages + Candidate) * 4096U) & 1U) != 0) {
      continue;
    }
    Bank = Candidate;
    break;
  }

  if (Bank == 0xFFFFFFFFU) {
    DEBUG ((DEBUG_ERROR, "[KUFSMMU] sid %x: no free bypass context bank of %u\n",
      Sid, Banks));
    return;
  }

  Smr  = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Slot));
  S2cr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_S2CR (Slot));
  DEBUG ((DEBUG_ERROR, "[KUFSMMU] sid %x slot %u bank %u before smr %x s2cr %x\n",
    Sid, Slot, Bank, Smr, S2cr));

  MmioWrite32 (KEBAB_SMMU_BASE + (Pages + Bank) * 4096U, 0);
  MmioWrite32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBA2R (Bank), 1);
  MmioWrite32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBAR (Bank), 0x10000);
  MmioWrite32 (KEBAB_SMMU_BASE + KEBAB_SMMU_S2CR (Slot), Bank);
  MmioWrite32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Slot),
    KEBAB_SMMU_SMR_VALID | (Sid & 0xFFFFU));
  MemoryFence ();

  DEBUG ((DEBUG_ERROR,
    "[KUFSMMU] sid %x slot %u bank %u after smr %x s2cr %x cbar %x cba2r %x sctlr %x\n",
    Sid, Slot, Bank,
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Slot)),
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_S2CR (Slot)),
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBAR (Bank)),
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBA2R (Bank)),
    MmioRead32 (KEBAB_SMMU_BASE + (Pages + Bank) * 4096U)));
}

STATIC
VOID
KebabSmmuSetup (
  VOID
  )
{
  UINT32  Index;

  DEBUG ((DEBUG_ERROR, "[KUFSMMU] id0 %x\n",
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID0)));

  /* The two stream ids Linux lists for the sm8250 UFS node. */
  KebabSmmuOpenStream (0x0E0);
  KebabSmmuOpenStream (0x4E0);

  MmioWrite32 (KEBAB_SMMU_BASE + KEBAB_SMMU_TLBIALLNSNH, 1);
  for (Index = 0; Index < 100; Index++) {
    if ((MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_STLBGSTATUS) & 1U) == 0) {
      break;
    }
    gBS->Stall (10);
  }

  DEBUG ((DEBUG_ERROR, "[KUFSMMU] tlb gstatus %x\n",
    MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_STLBGSTATUS)));
}

STATIC
VOID
KebabPhyWriteTable (
  IN UINT32        Base,
  IN CONST UINT32  (*Table)[2],
  IN UINT32        Count
  )
{
  UINT32  Index;

  for (Index = 0; Index < Count; Index++) {
    MmioWrite32 (Base + Table[Index][0], Table[Index][1]);
  }
}

/*
 * The full vendor sequence from ufs_qcom_power_up_sequence() and
 * ufs_qcom_phy_qmp_v4_{power_control,phy_calibrate,start_serdes,is_pcs_ready}().
 * XNU cannot run it: a store to REG_UFS_CFG1 does not retire once the QSERDES PLL
 * has been reset (noBootLog241-A), and after the SerDes start even a CFG1 load
 * stalls (noBootLog244-A), so the controller-side PHY reset and the QUNIPRO select
 * have to happen here, where the whole sequence retires.
 */
STATIC
EFI_STATUS
KebabUfsPhyBringUp (
  VOID
  )
{
  UINT32  Cfg1;
  UINT32  Index;
  UINT32  Pcs;
  UINT32  Hcs;
  UINT32  Value;

  /* 1. CFG1 PHY soft reset pulse: assert, >=125 us, deassert, 1 ms. */
  Cfg1 = MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] cfg1 before %x\n", Cfg1));
  MmioWrite32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1, Cfg1 | KEBAB_UFS_PHY_SOFT_RESET);
  gBS->Stall (200);
  MmioWrite32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1, Cfg1 & ~KEBAB_UFS_PHY_SOFT_RESET);
  gBS->Stall (1000);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] cfg1 after %x\n",
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1)));

  /* 2. power control: clear the RX clock-edge select, leave analog collapse. */
  Value = MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_RX0_IF_MODE);
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_RX0_IF_MODE, Value & ~(1U << 5));
  Value = MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_RX1_IF_MODE);
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_RX1_IF_MODE, Value & ~(1U << 5));
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_POWER_DOWN, 0x1);
  gBS->Stall (1000);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] power down ctrl %x\n",
    MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_POWER_DOWN)));

  /* 3. calibration tables between a QSERDES COM software reset. */
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_SW_RESET, 0x01);
  KebabPhyWriteTable (KEBAB_PHY_BASE, KebabPhyRateA, ARRAY_SIZE (KebabPhyRateA));
  KebabPhyWriteTable (KEBAB_PHY_BASE, KebabPhySecondLane, ARRAY_SIZE (KebabPhySecondLane));
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_SW_RESET, 0x00);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] tables done %u + %u\n",
    (UINT32)ARRAY_SIZE (KebabPhyRateA), (UINT32)ARRAY_SIZE (KebabPhySecondLane)));

  /* 4. SerDes start, then poll the PCS. */
  Value = MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_START);
  MmioWrite32 (KEBAB_PHY_BASE + KEBAB_PHY_START, Value | 0x1);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] serdes start %x\n",
    MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_START)));

  Pcs = 0;
  for (Index = 0; Index < 200; Index++) {
    Pcs = MmioRead32 (KEBAB_PHY_BASE + KEBAB_PHY_PCS_READY);
    if ((Pcs & 1U) != 0) {
      break;
    }
    gBS->Stall (1000);
  }
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] pcs raw %x ready %u at %u ms\n",
    Pcs, (Pcs & 1U), Index));

  /* 5. QUNIPRO select, as ufs_qcom_select_unipro_mode() does after PCS ready. */
  Cfg1 = MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1);
  MmioWrite32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1, Cfg1 | KEBAB_UFS_QUNIPRO_SEL);
  Hcs = MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_HCS);
  DEBUG ((DEBUG_ERROR, "[KUFSPHY] cfg1 qunipro %x hcs %x\n",
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_CFG1), Hcs));

  return EFI_SUCCESS;
}

STATIC
VOID
KebabUfsClockRcg (
  IN UINT32  CmdOff,
  IN UINT32  SrcSel
  )
{
  UINT32  Cmd;
  UINT32  Cfg;

  Cmd = MmioRead32 (KEBAB_RCG_CMD (CmdOff));
  Cfg = MmioRead32 (KEBAB_RCG_CFG (CmdOff));
  DEBUG ((DEBUG_ERROR, "[KUFSCLK] rcg %x before cmd %x cfg %x\n", CmdOff, Cmd, Cfg));

  Cfg &= ~(0x7U << 8);
  Cfg |= (SrcSel & 7U) << 8;
  MmioWrite32 (KEBAB_RCG_CFG (CmdOff), Cfg);
  DEBUG ((DEBUG_ERROR, "[KUFSCLK] rcg %x cfg <- %x (sel %u)\n", CmdOff, Cfg, SrcSel));

  MmioWrite32 (KEBAB_RCG_CMD (CmdOff), Cmd | (1U << 1));           /* ROOT_EN */
  MmioWrite32 (KEBAB_RCG_CMD (CmdOff), Cmd | (1U << 1) | (1U << 0)); /* UPDATE */
  gBS->Stall (10000);
  /* deliberately no read-back: that read is what stalls the bus */
}

#if KEBAB_UFS_DUMP_ONLY
STATIC
VOID
KebabUfsDumpSmmu (
  VOID
  )
{
  STATIC CONST UINT32  Sids[] = { 0x0e0U, 0x4e0U };
  UINT32  Id0;
  UINT32  Id1;
  UINT32  Id2;
  UINT32  Streams;
  UINT32  Banks;
  UINT32  Pages;
  UINT32  Index;
  UINT32  N;

  Id0 = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID0);
  Id1 = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID1);
  Id2 = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_ID2);
  DEBUG ((DEBUG_ERROR,
    "[KUFSNATIVE] smmu scr0 %x acr %x id0 %x id1 %x id2 %x gfsr %x gsyn0 %x gsyn1 %x\n",
    MmioRead32 (KEBAB_SMMU_BASE + 0x00), MmioRead32 (KEBAB_SMMU_BASE + 0x30),
    Id0, Id1, Id2, MmioRead32 (KEBAB_SMMU_BASE + 0x48),
    MmioRead32 (KEBAB_SMMU_BASE + 0x50), MmioRead32 (KEBAB_SMMU_BASE + 0x54)));
  Streams = Id0 & 0xFFU;
  Banks = Id1 & 0xFFU;
  Pages = 1U << (((Id1 >> 28) & 7U) + 1U);
  if (Streams == 0 || Streams > 128 || Banks < 2 || Banks > 128 || Pages > 128 ||
      (Pages + Banks) * 4096U > 0xD0000U || (Id1 >> 31) != 0 ||
      (Id2 & (1U << 12)) == 0) {
    DEBUG ((DEBUG_ERROR, "[KUFSNATIVE] smmu unsupported geometry\n"));
    return;
  }
  for (N = 0; N < ARRAY_SIZE (Sids); N++) {
    UINT32  Sid = Sids[N];
    BOOLEAN Matched = FALSE;
    for (Index = 0; Index < Streams; Index++) {
      UINT32  Smr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_SMR (Index));
      UINT32  Mask;
      UINT32  S2cr;
      UINT32  Bank;
      UINT32  Type;
      if ((Smr & 0x80000000U) == 0) {
        continue;
      }
      Mask = (Smr >> 16) & 0x7FFFU;
      if (((Smr ^ Sid) & 0xFFFFU & ~Mask) != 0) {
        continue;
      }
      Matched = TRUE;
      S2cr = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_S2CR (Index));
      Bank = S2cr & 0xFFU;
      Type = (S2cr >> 16) & 3U;
      DEBUG ((DEBUG_ERROR,
        "[KUFSNATIVE] smmu match sid %x slot %u smr %x mask %x s2cr %x bank %u type %u\n",
        Sid, Index, Smr, Mask, S2cr, Bank, Type));
      if (Type == 0 && Bank < Banks) {
        UINT32  Cb = (Pages + Bank) * 4096U;
        UINT32  Cbar = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBAR (Bank));
        UINT32  Cba2r = MmioRead32 (KEBAB_SMMU_BASE + KEBAB_SMMU_CBA2R (Bank));
        UINT32  Sctlr = MmioRead32 (KEBAB_SMMU_BASE + Cb);
        UINT32  CbFsr = MmioRead32 (KEBAB_SMMU_BASE + Cb + KEBAB_SMMU_CB_FSR);
        UINT32  CbFar = MmioRead32 (KEBAB_SMMU_BASE + Cb + KEBAB_SMMU_CB_FAR);
        UINT32  Ttbr0Lo = MmioRead32 (KEBAB_SMMU_BASE + Cb + KEBAB_SMMU_CB_TTBR0);
        UINT32  Ttbr0Hi = MmioRead32 (KEBAB_SMMU_BASE + Cb + KEBAB_SMMU_CB_TTBR0 + 4);
        DEBUG ((DEBUG_ERROR,
          "[KUFSNATIVE] smmu cb sid %x slot %u bank %u cbar %x cba2r %x sctlr %x cb_fsr %x cb_far %x ttbr0 %08x%08x\n",
          Sid, Index, Bank, Cbar, Cba2r, Sctlr, CbFsr, CbFar, Ttbr0Hi, Ttbr0Lo));
      }
    }
    if (!Matched) {
      DEBUG ((DEBUG_ERROR, "[KUFSNATIVE] smmu no match sid %x\n", Sid));
    }
  }
}

STATIC
VOID
KebabUfsDumpNative (
  VOID
  )
{
  DEBUG ((DEBUG_ERROR,
    "[KUFSNATIVE] dump-only: no clock/PHY/SMMU writes\n"));
  DEBUG ((DEBUG_ERROR,
    "[KUFSNATIVE] HCE %x HCS %x IS %x UTRLBA %x UTRLBAU %x UTMRLBA %x UTMRLBAU %x UTRLRSR %x UTMRLRSR %x\n",
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_HCE),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_HCS),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_IS),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTRLBA),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTRLBAU),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTMRLBA),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTMRLBAU),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTRLRSR),
    MmioRead32 (KEBAB_UFS_HC_BASE + KEBAB_UFS_UTMRLRSR)));
  KebabUfsDumpSmmu ();
}
#endif

EFI_STATUS
EFIAPI
KebabUfsClockDxeEntry (
  IN EFI_HANDLE        ImageHandle,
  IN EFI_SYSTEM_TABLE  *SystemTable
  )
{
  STATIC CONST UINT32  Branches[] = {
    0x77010, 0x77018, 0x7701c, 0x77020, 0x7705c, 0x77064, 0x7709c, 0x770b8, 0x770cc,
  };
  STATIC CONST UINT32  Roots[]  = { 0x77024, 0x7706c, 0x77084, 0x770a0 };
  STATIC CONST UINT32  SrcSel[] = { 1, 1, 1, 0 };
  UINT32               Gdsc;
  UINT32               Index;
  UINT32               Value;

#if KEBAB_UFS_DUMP_ONLY
  KebabUfsDumpNative ();
  return EFI_SUCCESS;
#endif

  /* 1. power domain */
  Gdsc = MmioRead32 (KEBAB_GCC_BASE + 0x77004);
  DEBUG ((DEBUG_ERROR, "[KUFSCLK] gdsc before %x\n", Gdsc));
  MmioWrite32 (KEBAB_GCC_BASE + 0x77004, Gdsc & ~1U);
  for (Index = 0; Index < 1000; Index++) {
    if ((MmioRead32 (KEBAB_GCC_BASE + 0x77004) & (1U << 31)) != 0) {
      break;
    }
    gBS->Stall (10);
  }
  DEBUG ((DEBUG_ERROR, "[KUFSCLK] gdsc after %x\n", MmioRead32 (KEBAB_GCC_BASE + 0x77004)));

  /* 2. branch clocks: enable, drop hardware gating */
  for (Index = 0; Index < ARRAY_SIZE (Branches); Index++) {
    Value = MmioRead32 (KEBAB_GCC_BASE + Branches[Index]);
    MmioWrite32 (KEBAB_GCC_BASE + Branches[Index], (Value | 1U) & ~2U);
    DEBUG ((DEBUG_ERROR, "[KUFSCLK] branch %x %x -> %x\n", Branches[Index], Value,
      MmioRead32 (KEBAB_GCC_BASE + Branches[Index])));
  }

  /* 3. roots */
  for (Index = 0; Index < ARRAY_SIZE (Roots); Index++) {
    KebabUfsClockRcg (Roots[Index], SrcSel[Index]);
  }

  DEBUG ((DEBUG_ERROR, "[KUFSCLK] done, no read-back after UPDATE\n"));

  KebabSmmuSetup ();
  KebabUfsPhyBringUp ();

  return EFI_SUCCESS;
}
