
/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

undefined8 FUN_00470900(int param_1)

{
  int iVar1;
  int iVar2;
  undefined4 extraout_EDX;
  undefined4 extraout_EDX_00;
  undefined4 uVar3;
  
  iVar1 = (&DAT_0051f27c)[param_1 * 0xe];
  iVar2 = (&DAT_0051f274)[param_1 * 0xe];
  _DAT_0053118c = 2;
  _DAT_00531184 = (&DAT_00535af0)[iVar2];
  _DAT_00531188 = (&DAT_00535b18)[iVar2];
  _DAT_00531190 = 8 - iVar2;
  _DAT_0053115c = (&DAT_00535ae8)[iVar2];
  _DAT_00531160 = (&DAT_00535b10)[iVar2];
  _DAT_00531150 = (&DAT_0051f274)[param_1 * 0xe];
  _DAT_00531164 = *(undefined4 *)(DAT_0051a544 + 100);
  _DAT_00531168 = *(undefined4 *)(DAT_0051a544 + 0xc64);
  _DAT_0053116c = DAT_0053778c;
  _DAT_00531174 = &DAT_00531610;
  _DAT_00531170 = &DAT_00531e10;
  _DAT_00531178 = *(int *)(DAT_0051a544 + 0x30);
  _DAT_0053117c = *(int *)(DAT_0051a544 + 0x38) * _DAT_00531178;
  _DAT_00531180 = 0;
  _DAT_00531194 = &DAT_0051f950 + (*(int *)(DAT_0051a544 + 0x34) >> 1) * 0x38;
  _DAT_00531198 = (*(int *)(DAT_0051a544 + 0x3c) - *(int *)(DAT_0051a544 + 0x34) >> 1) + 1;
  _DAT_005311b8 = (&DAT_0051f27c)[param_1 * 0xe];
  _DAT_005311a4 = (&DAT_0051f270)[param_1 * 0xe];
  _DAT_005311a8 = (&DAT_0051f254)[param_1 * 0xe];
  if (iVar2 == 0) {
    FUN_00472380();
    FUN_00490a79(&DAT_00531150);
    uVar3 = extraout_EDX_00;
  }
  else {
    FUN_00490729(&DAT_00531150);
    uVar3 = extraout_EDX;
  }
  DAT_005311ac = (uint)((longlong)(int)DAT_005311ac * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311ac * (longlong)iVar1) >> 0x20) << 0x10;
  DAT_005311b0 = (uint)((longlong)(int)DAT_005311b0 * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311b0 * (longlong)iVar1) >> 0x20) << 0x10;
  DAT_005311b4 = (uint)((longlong)(int)DAT_005311b4 * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311b4 * (longlong)iVar1) >> 0x20) << 0x10;
  return CONCAT44(uVar3,DAT_005311a0);
}

