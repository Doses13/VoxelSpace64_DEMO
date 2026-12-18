
void FUN_004721c0(int param_1)

{
  int iVar1;
  int iVar2;
  int iVar3;
  int iVar4;
  int iVar5;
  int iVar6;
  uint uVar7;
  int *piVar8;
  
  iVar5 = DAT_0051a544;
  if ((DAT_0051a540 & 2) != 0) {
    iVar6 = *(int *)(DAT_0051a544 + 0x34);
    iVar4 = *(int *)(DAT_0051a544 + 0x30);
    iVar1 = *(int *)(DAT_0051a544 + 0x28);
    iVar2 = *(int *)(DAT_0051a544 + 100);
    if (iVar6 <= *(int *)(DAT_0051a544 + 0x3c)) {
      piVar8 = (int *)(&DAT_0051f95c + (iVar6 >> 1) * 0x38);
      do {
        iVar3 = *(int *)(iVar5 + 0x24) + *piVar8;
        if ((0 < iVar3) && (iVar3 < iVar4 * iVar1)) {
          *(undefined4 *)(iVar2 + iVar3 * 4) = 0xffffffff;
          *(undefined4 *)(iVar2 + 4 + iVar3 * 4) = 0xffffffff;
          iVar5 = DAT_0051a544;
        }
        iVar6 = iVar6 + 2;
        piVar8 = piVar8 + 0xe;
      } while (iVar6 <= *(int *)(iVar5 + 0x3c));
    }
  }
  iVar6 = *(int *)(iVar5 + 0x34);
  iVar4 = 0;
  if (iVar6 <= *(int *)(iVar5 + 0x3c)) {
    piVar8 = (int *)(&DAT_0051f95c + (iVar6 >> 1) * 0x38);
    uVar7 = (*(int *)(iVar5 + 0x3c) - iVar6) + 2U >> 1;
    do {
      if (iVar4 < *piVar8) {
        iVar4 = *piVar8;
      }
      piVar8 = piVar8 + 0xe;
      uVar7 = uVar7 - 1;
    } while (uVar7 != 0);
  }
  (&DAT_0051f280)[param_1 * 0xe] = iVar4 / *(int *)(iVar5 + 0x30) + 1;
  return;
}

