
void FUN_00472380(void)

{
  int iVar1;
  int iVar2;
  uint uVar3;
  uint *puVar4;
  int iVar5;
  uint *puVar6;
  
  iVar2 = DAT_00539010;
  iVar1 = DAT_00537754;
  if ((DAT_0050aa70 != DAT_005386f8) || (DAT_0050aa74 != DAT_005386f4)) {
    iVar5 = 0;
    DAT_0050aa70 = DAT_005386f8;
    DAT_0050aa74 = DAT_005386f4;
    if (0 < DAT_00539010) {
      puVar4 = &DAT_00531e14;
      puVar6 = DAT_00537738;
      do {
        uVar3 = (uint)*(byte *)(iVar5 + iVar1) << 4 | (uint)(*(byte *)(iVar5 + iVar1) >> 4);
        uVar3 = uVar3 | uVar3 << 0x10;
        puVar4[-1] = uVar3;
        *puVar4 = uVar3;
        puVar4[-0x201] = (*puVar6 & 0xff00) * 0x100 + (*puVar6 & 0xff);
        iVar5 = iVar5 + 1;
        puVar4[-0x200] = (*puVar6 >> 0x10 & 0xff) + (*puVar6 >> 8 & 0xff0000);
        puVar4 = puVar4 + 2;
        puVar6 = puVar6 + 1;
      } while (iVar5 < iVar2);
    }
  }
  return;
}

