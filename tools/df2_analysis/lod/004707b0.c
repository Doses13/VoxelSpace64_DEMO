
/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

undefined8 FUN_004707b0(int param_1)

{
  int iVar1;
  undefined4 extraout_EDX;
  
  iVar1 = (&DAT_0051f27c)[param_1 * 0xe];
  _DAT_00531184 = DAT_00535aec;
  _DAT_00531188 = DAT_00535b14;
  _DAT_0053118c = (&DAT_0051f274)[param_1 * 0xe] + 1;
  _DAT_00531190 = 9;
  _DAT_0053115c = (&DAT_005315d8)[(&DAT_0051f274)[param_1 * 0xe]];
  _DAT_00531150 = (&DAT_0051f274)[param_1 * 0xe];
  _DAT_00531154 = DAT_005315d4;
  _DAT_00531164 = *(undefined4 *)(DAT_0051a544 + 100);
  _DAT_00531168 = *(undefined4 *)(DAT_0051a544 + 0xc64);
  _DAT_00531178 = *(int *)(DAT_0051a544 + 0x30);
  _DAT_0053117c = *(int *)(DAT_0051a544 + 0x38) * _DAT_00531178;
  _DAT_00531194 = &DAT_0051f950 + (*(int *)(DAT_0051a544 + 0x34) >> 1) * 0x38;
  _DAT_00531198 = (*(int *)(DAT_0051a544 + 0x3c) - *(int *)(DAT_0051a544 + 0x34) >> 1) + 1;
  _DAT_005311b8 = (&DAT_0051f27c)[param_1 * 0xe];
  _DAT_005311a4 = (&DAT_0051f270)[param_1 * 0xe];
  _DAT_005311a8 = (&DAT_0051f254)[param_1 * 0xe];
  FUN_004902fe(&DAT_00531150);
  DAT_005311ac = (uint)((longlong)(int)DAT_005311ac * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311ac * (longlong)iVar1) >> 0x20) << 0x10;
  DAT_005311b0 = (uint)((longlong)(int)DAT_005311b0 * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311b0 * (longlong)iVar1) >> 0x20) << 0x10;
  DAT_005311b4 = (uint)((longlong)(int)DAT_005311b4 * (longlong)iVar1) >> 0x10 |
                 (int)((ulonglong)((longlong)(int)DAT_005311b4 * (longlong)iVar1) >> 0x20) << 0x10;
  return CONCAT44(extraout_EDX,DAT_005311a0);
}

