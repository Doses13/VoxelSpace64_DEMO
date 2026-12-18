
void FUN_0047180e(void)

{
  int iVar1;
  int iVar2;
  undefined4 *puVar3;
  undefined4 *puVar4;
  int iVar5;
  int *piVar6;
  
  iVar5 = 0;
  piVar6 = &DAT_0051f254;
  do {
    if ((*(byte *)(piVar6 + -1) & 1) == 0) break;
    iVar1 = FUN_004707b0(iVar5);
    FUN_004721c0(iVar5);
    if (((DAT_00535adc != 0) && (1 << ((char)DAT_00535adc + 0x10U & 0x1f) < *piVar6)) ||
       (iVar1 != 0)) goto LAB_004718b2;
    piVar6 = piVar6 + 0xe;
    iVar5 = iVar5 + 1;
  } while ((int)piVar6 < 0x51f954);
  FUN_00472290();
  iVar1 = 0;
  piVar6 = &DAT_0051f254 + iVar5 * 0xe;
  do {
    iVar2 = FUN_00470900(iVar5);
    if ((DAT_00535adc != 0) && (1 << ((char)DAT_00535adc + 0x10U & 0x1f) < *piVar6)) {
      iVar2 = 1;
    }
    FUN_004721c0(iVar5);
    if (iVar2 != 0) break;
    iVar1 = iVar1 + 1;
    iVar5 = iVar5 + 1;
    piVar6 = piVar6 + 0xe;
  } while (iVar1 < 0xb);
LAB_004718b2:
  DAT_0051f24c = iVar5;
  if (iVar5 < 0x20) {
    puVar3 = &DAT_0051f280 + iVar5 * 0xe;
    do {
      puVar4 = puVar3 + 0xe;
      *puVar3 = *(undefined4 *)(DAT_0051a544 + 0x38);
      puVar3 = puVar4;
    } while ((int)puVar4 < 0x51f980);
  }
  FUN_00472110();
  return;
}

