
undefined4 FUN_0046e2a0(void)

{
  byte *pbVar1;
  uint uVar2;
  int iVar3;
  int *piVar4;
  int iVar5;
  byte bVar6;
  undefined4 *puVar7;
  
  iVar3 = 0;
  puVar7 = &DAT_00538c10;
  for (iVar5 = 0x100; iVar5 != 0; iVar5 = iVar5 + -1) {
    *puVar7 = 0;
    puVar7 = puVar7 + 1;
  }
  DAT_00539010 = 0;
  do {
    pbVar1 = (byte *)(DAT_0053778c + iVar3);
    iVar3 = iVar3 + 1;
    (&DAT_00538c10)[*pbVar1] = (&DAT_00538c10)[*pbVar1] + 1;
  } while (iVar3 < 0x100000);
  iVar3 = 0;
  piVar4 = &DAT_00538c10;
  do {
    if (*piVar4 != 0) {
      (&DAT_00538b10)[iVar3] = (undefined1)DAT_00539010;
      DAT_00539010 = DAT_00539010 + 1;
    }
    piVar4 = piVar4 + 1;
    iVar3 = iVar3 + 1;
  } while ((int)piVar4 < 0x539010);
  iVar3 = 0;
  do {
    pbVar1 = (byte *)(DAT_0053778c + iVar3);
    iVar3 = iVar3 + 1;
    *(undefined1 *)(DAT_0053778c + -1 + iVar3) = (&DAT_00538b10)[*pbVar1];
  } while (iVar3 < 0x100000);
  bVar6 = 0;
  piVar4 = &DAT_00537738;
  do {
    iVar3 = 1 << (bVar6 & 0x1f);
    iVar3 = DAT_00539010 * iVar3 * iVar3;
    iVar5 = FUN_004776b0(iVar3 * 4,0x10,0,s_Detail_CMap_004d7fec);
    *piVar4 = iVar5;
    if (iVar5 == 0) {
      return 0;
    }
    iVar5 = FUN_004776b0(iVar3,0x10,0,s_Detail_AMap_004d7fe0);
    piVar4[7] = iVar5;
    if (*piVar4 == 0) {
      return 0;
    }
    iVar3 = FUN_004776b0(iVar3,0x10,0,s_Detail_DMap_004d7fd4);
    piVar4[0xe] = iVar3;
    uVar2 = DAT_00539010;
    if (*piVar4 == 0) {
      return 0;
    }
    piVar4 = piVar4 + 1;
    bVar6 = bVar6 + 1;
  } while ((int)piVar4 < 0x537754);
  puVar7 = DAT_00537750;
  for (iVar3 = DAT_00539010 << 0xc; iVar3 != 0; iVar3 = iVar3 + -1) {
    *puVar7 = 0;
    puVar7 = puVar7 + 1;
  }
  puVar7 = DAT_0053776c;
  for (iVar3 = (uVar2 & 0xfffff) << 10; iVar3 != 0; iVar3 = iVar3 + -1) {
    *puVar7 = 0;
    puVar7 = puVar7 + 1;
  }
  for (iVar3 = 0; iVar3 != 0; iVar3 = iVar3 + -1) {
    *(undefined1 *)puVar7 = 0;
    puVar7 = (undefined4 *)((int)puVar7 + 1);
  }
  puVar7 = DAT_00537788;
  for (iVar3 = (uVar2 & 0xfffff) << 10; iVar3 != 0; iVar3 = iVar3 + -1) {
    *puVar7 = 0;
    puVar7 = puVar7 + 1;
  }
  for (iVar3 = 0; iVar3 != 0; iVar3 = iVar3 + -1) {
    *(undefined1 *)puVar7 = 0;
    puVar7 = (undefined4 *)((int)puVar7 + 1);
  }
  return 1;
}

