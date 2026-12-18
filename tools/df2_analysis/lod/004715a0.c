
void FUN_004715a0(void)

{
  int iVar1;
  int iVar2;
  
  iVar1 = FUN_00471640();
  DAT_0051d608 = iVar1;
  if (DAT_00535adc != 0) {
    FUN_0046aba0(*(int *)(DAT_0051a544 + 0x20) +
                 *(int *)(DAT_0051a544 + 0x24) * *(int *)(DAT_0051a544 + 0x38) * 4,0x7fffffff,
                 ((*(int *)(DAT_0051a544 + 0x40) - *(int *)(DAT_0051a544 + 0x38)) + 1) *
                 *(int *)(DAT_0051a544 + 0x24) * 4);
    return;
  }
  if ((DAT_0051a540 & 4) == 0) {
    if (*(int *)(DAT_0051a544 + 0x40) < iVar1) {
      iVar1 = *(int *)(DAT_0051a544 + 0x40);
    }
    FUN_004718f0(*(undefined4 *)(DAT_0051a544 + 0x38),iVar1);
  }
  else {
    iVar2 = *(int *)(DAT_0051a544 + 0x38);
    if (iVar2 <= iVar1) {
      while (iVar2 <= *(int *)(DAT_0051a544 + 0x40)) {
        FUN_00472180(iVar2);
        iVar2 = iVar2 + 1;
        if (iVar1 < iVar2) {
          return;
        }
      }
    }
  }
  return;
}

