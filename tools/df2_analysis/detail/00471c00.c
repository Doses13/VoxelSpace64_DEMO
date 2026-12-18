
/* WARNING: Restarted to delay deadcode elimination for space: stack */

void FUN_00471c00(uint param_1,uint param_2,byte *param_3)

{
  byte bVar1;
  int iVar2;
  undefined4 uVar3;
  undefined4 uVar4;
  undefined4 uVar5;
  undefined4 uVar6;
  byte bVar7;
  int iVar8;
  undefined4 *puVar9;
  byte bVar10;
  byte bVar11;
  byte bVar12;
  int iVar13;
  int iVar14;
  char *pcVar15;
  int iVar16;
  int iVar17;
  int iVar18;
  uint uVar19;
  uint uVar20;
  int *piVar21;
  undefined4 *puVar22;
  int iVar23;
  undefined4 *puVar24;
  undefined4 *puVar25;
  short sVar26;
  undefined1 uVar28;
  undefined1 uVar29;
  ushort uVar30;
  short sVar31;
  short sVar32;
  ushort uVar33;
  undefined8 uVar27;
  short sVar35;
  ushort uVar36;
  ushort uVar37;
  ushort uVar38;
  ushort uVar39;
  char cVar40;
  undefined1 uVar42;
  undefined1 uVar43;
  undefined8 uVar41;
  int *local_1c;
  uint *local_18;
  int local_14;
  int *local_10;
  ushort uVar34;
  
  iVar8 = DAT_005315d0;
  iVar2 = (&DAT_005315d8)[param_1];
  uVar19 = param_2 >> 0x16;
  iVar13 = ((uint)param_3 >> 0x16) * 0x400;
  iVar17 = uVar19 + iVar13;
  uVar20 = uVar19 + 1 & 0x3ff;
  iVar13 = iVar13 + uVar20;
  iVar14 = (((uint)param_3 >> 0x16) + 1 & 0x3ff) * 0x400;
  iVar23 = uVar19 + iVar14;
  iVar14 = iVar14 + uVar20;
  uVar3 = *(undefined4 *)(DAT_00535b10 + iVar17 * 4);
  uVar4 = *(undefined4 *)(DAT_00535b10 + iVar13 * 4);
  uVar5 = *(undefined4 *)(DAT_00535b10 + iVar23 * 4);
  uVar6 = *(undefined4 *)(DAT_00535b10 + iVar14 * 4);
  iVar16 = (uint)*(ushort *)(DAT_00535ae8 + iVar17 * 2) +
           (uint)*(byte *)((uint)*(byte *)(DAT_0053778c + iVar17) + DAT_00537770) * 0x7fffe;
  iVar13 = (uint)*(ushort *)(DAT_00535ae8 + iVar13 * 2) +
           (uint)*(byte *)((uint)*(byte *)(DAT_0053778c + iVar13) + DAT_00537770) * 0x7fffe;
  bVar1 = *(byte *)((uint)*(byte *)(DAT_0053778c + iVar14) + DAT_00537770);
  local_10 = &DAT_0050a594;
  uVar39 = *(ushort *)(DAT_00535ae8 + iVar14 * 2);
  bVar7 = (byte)param_1;
  cVar40 = (char)DAT_005315d4;
  bVar10 = (cVar40 - bVar7) + 0x16;
  uVar19 = (uint)param_3 >> (bVar10 & 0x1f);
  iVar18 = 1 << (bVar7 & 0x1f);
  bVar11 = (bVar7 - cVar40) + 10;
  bVar12 = (bVar7 - cVar40) + 0x20;
  iVar14 = (((uint)((int)param_3 << (bVar11 & 0x1f)) >> (bVar12 & 0x1f)) << (cVar40 + bVar7 & 0x1f))
           + (((param_2 << (bVar11 & 0x1f)) >> (bVar12 & 0x1f)) << (bVar7 & 0x1f));
  iVar17 = (uint)*(byte *)(DAT_0053778c + iVar17) << (bVar7 * '\x02' & 0x1f);
  puVar22 = (undefined4 *)((&DAT_00537738)[param_1] + iVar17 * 4);
  pcVar15 = (char *)((&DAT_00537754)[param_1] + iVar17);
  param_3 = (byte *)((&DAT_00537770)[param_1] + iVar17);
  iVar17 = (int)(((uint)*(ushort *)(DAT_00535ae8 + iVar23 * 2) +
                 (uint)*(byte *)((uint)*(byte *)(DAT_0053778c + iVar23) + DAT_00537770) * -2) *
                 0x2000 + iVar16 * -0x2000) >> (bVar7 & 0x1f);
  iVar16 = (iVar17 >> 1) + iVar16 * 0x2000;
  local_14 = iVar18;
  if (0 < iVar18) {
    do {
      *local_10 = iVar16;
      local_10 = local_10 + 2;
      iVar16 = iVar16 + iVar17;
      local_14 = local_14 + -1;
    } while (local_14 != 0);
  }
  iVar17 = (int)(((uint)uVar39 + (uint)bVar1 * 0x7fffe) * 0x2000 + iVar13 * -0x2000) >>
           (bVar7 & 0x1f);
  piVar21 = &DAT_0050a598;
  iVar16 = (iVar17 >> 1) + iVar13 * 0x2000;
  local_18 = (uint *)iVar18;
  if (0 < iVar18) {
    do {
      *piVar21 = iVar16;
      iVar16 = iVar16 + iVar17;
      piVar21 = piVar21 + 2;
      local_18 = (uint *)((int)local_18 + -1);
    } while (local_18 != (uint *)0x0);
  }
  local_10 = (int *)0x0;
  if (0 < iVar18) {
    local_1c = &DAT_0050a594;
    do {
      iVar13 = local_1c[1] - *local_1c >> (bVar7 & 0x1f);
      iVar16 = (iVar13 >> 1) + *local_1c;
      local_18 = (uint *)(iVar2 + ((int)local_10 * DAT_005315d0 + iVar14) * 8);
      local_14 = iVar18;
      do {
        uVar20 = (uint)*param_3 * 0x4000 + iVar16;
        iVar16 = iVar16 + iVar13;
        *local_18 = uVar20 & 0xffff0000 | uVar19 * 0x100 + (param_2 >> (bVar10 & 0x1f));
        param_3 = param_3 + 1;
        local_14 = local_14 + -1;
        local_18 = local_18 + 2;
      } while (local_14 != 0);
      local_10 = (int *)((int)local_10 + 1);
      local_1c = local_1c + 2;
    } while ((int)local_10 < iVar18);
  }
  puVar24 = &DAT_0050a594;
  iVar16 = 0x10001 << (bVar7 - 1 & 0x1f);
  uVar28 = (undefined1)((uint)uVar3 >> 0x18);
  uVar39 = CONCAT11(uVar28,uVar28);
  uVar29 = (undefined1)((uint)uVar3 >> 0x10);
  uVar28 = (undefined1)((uint)uVar3 >> 8);
  uVar42 = (undefined1)((uint)uVar5 >> 0x18);
  uVar30 = CONCAT11(uVar42,uVar42);
  uVar43 = (undefined1)((uint)uVar5 >> 0x10);
  uVar42 = (undefined1)((uint)uVar5 >> 8);
  uVar36 = CONCAT11((char)uVar3,(char)uVar3) >> 2;
  uVar37 = CONCAT11(uVar28,uVar28) >> 2;
  uVar38 = (ushort)(CONCAT35(CONCAT21(uVar39,uVar29),CONCAT14(uVar29,uVar3)) >> 0x20) >> 2;
  uVar39 = uVar39 >> 2;
  uVar27 = CONCAT26(uVar39,CONCAT24(uVar38,CONCAT22(uVar37,uVar36)));
  sVar31 = (short)((uint)iVar16 >> 0x10);
  sVar26 = (short)iVar16;
  uVar41 = psraw(CONCAT26(((uVar30 >> 2) - uVar39) + sVar31,
                          CONCAT24((((ushort)(CONCAT35(CONCAT21(uVar30,uVar43),
                                                       CONCAT14(uVar43,uVar5)) >> 0x20) >> 2) -
                                   uVar38) + sVar31,
                                   CONCAT22(((CONCAT11(uVar42,uVar42) >> 2) - uVar37) + sVar26,
                                            ((CONCAT11((char)uVar5,(char)uVar5) >> 2) - uVar36) +
                                            sVar26))),(ulonglong)param_1);
  iVar16 = iVar18;
  do {
    uVar39 = (ushort)uVar27 >> 6;
    uVar36 = (ushort)((ulonglong)uVar27 >> 0x10);
    uVar30 = uVar36 >> 6;
    uVar37 = (ushort)((ulonglong)uVar27 >> 0x20);
    uVar34 = (ushort)((ulonglong)uVar27 >> 0x30);
    uVar38 = uVar37 >> 6;
    uVar33 = uVar34 >> 6;
    uVar27 = CONCAT26(uVar34 + (short)((ulonglong)uVar41 >> 0x30),
                      CONCAT24(uVar37 + (short)((ulonglong)uVar41 >> 0x20),
                               CONCAT22(uVar36 + (short)((ulonglong)uVar41 >> 0x10),
                                        (ushort)uVar27 + (short)uVar41)));
    *puVar24 = CONCAT13((uVar33 != 0) * (uVar33 < 0x100) * (char)uVar33 - (0xff < uVar33),
                        CONCAT12((uVar38 != 0) * (uVar38 < 0x100) * (char)uVar38 - (0xff < uVar38),
                                 CONCAT11((uVar30 != 0) * (uVar30 < 0x100) * (char)uVar30 -
                                          (0xff < uVar30),
                                          (uVar39 != 0) * (uVar39 < 0x100) * (char)uVar39 -
                                          (0xff < uVar39))));
    puVar24 = puVar24 + 2;
    iVar16 = iVar16 + -1;
  } while (iVar16 != 0);
  iVar16 = 0x10001 << (bVar7 - 1 & 0x1f);
  uVar28 = (undefined1)((uint)uVar4 >> 0x18);
  uVar39 = CONCAT11(uVar28,uVar28);
  uVar29 = (undefined1)((uint)uVar4 >> 0x10);
  uVar28 = (undefined1)((uint)uVar4 >> 8);
  uVar42 = (undefined1)((uint)uVar6 >> 0x18);
  uVar30 = CONCAT11(uVar42,uVar42);
  uVar43 = (undefined1)((uint)uVar6 >> 0x10);
  uVar42 = (undefined1)((uint)uVar6 >> 8);
  uVar36 = CONCAT11((char)uVar4,(char)uVar4) >> 2;
  uVar37 = CONCAT11(uVar28,uVar28) >> 2;
  uVar38 = (ushort)(CONCAT35(CONCAT21(uVar39,uVar29),CONCAT14(uVar29,uVar4)) >> 0x20) >> 2;
  uVar39 = uVar39 >> 2;
  uVar27 = CONCAT26(uVar39,CONCAT24(uVar38,CONCAT22(uVar37,uVar36)));
  sVar31 = (short)((uint)iVar16 >> 0x10);
  sVar26 = (short)iVar16;
  puVar24 = &DAT_0050a598;
  uVar41 = psraw(CONCAT26(((uVar30 >> 2) - uVar39) + sVar31,
                          CONCAT24((((ushort)(CONCAT35(CONCAT21(uVar30,uVar43),
                                                       CONCAT14(uVar43,uVar6)) >> 0x20) >> 2) -
                                   uVar38) + sVar31,
                                   CONCAT22(((CONCAT11(uVar42,uVar42) >> 2) - uVar37) + sVar26,
                                            ((CONCAT11((char)uVar6,(char)uVar6) >> 2) - uVar36) +
                                            sVar26))),(ulonglong)param_1);
  iVar16 = iVar18;
  do {
    uVar39 = (ushort)uVar27 >> 6;
    uVar36 = (ushort)((ulonglong)uVar27 >> 0x10);
    uVar30 = uVar36 >> 6;
    uVar38 = (ushort)((ulonglong)uVar27 >> 0x20);
    uVar34 = (ushort)((ulonglong)uVar27 >> 0x30);
    uVar37 = uVar38 >> 6;
    uVar33 = uVar34 >> 6;
    uVar27 = CONCAT26(uVar34 + (short)((ulonglong)uVar41 >> 0x30),
                      CONCAT24(uVar38 + (short)((ulonglong)uVar41 >> 0x20),
                               CONCAT22(uVar36 + (short)((ulonglong)uVar41 >> 0x10),
                                        (ushort)uVar27 + (short)uVar41)));
    *puVar24 = CONCAT13((uVar33 != 0) * (uVar33 < 0x100) * (char)uVar33 - (0xff < uVar33),
                        CONCAT12((uVar37 != 0) * (uVar37 < 0x100) * (char)uVar37 - (0xff < uVar37),
                                 CONCAT11((uVar30 != 0) * (uVar30 < 0x100) * (char)uVar30 -
                                          (0xff < uVar30),
                                          (uVar39 != 0) * (uVar39 < 0x100) * (char)uVar39 -
                                          (0xff < uVar39))));
    puVar24 = puVar24 + 2;
    iVar16 = iVar16 + -1;
  } while (iVar16 != 0);
  puVar24 = &DAT_0050a594;
  puVar9 = (undefined4 *)(iVar2 + iVar14 * 8 + 4);
  iVar16 = iVar18;
  do {
    iVar13 = 0x10001 << (bVar7 & 0x1f);
    sVar31 = (short)((uint)iVar13 >> 0x10);
    sVar26 = (short)iVar13;
    uVar3 = *puVar24;
    uVar4 = puVar24[1];
    uVar28 = (undefined1)((uint)uVar3 >> 0x18);
    uVar39 = CONCAT11(uVar28,uVar28);
    uVar29 = (undefined1)((uint)uVar3 >> 0x10);
    uVar28 = (undefined1)((uint)uVar3 >> 8);
    uVar42 = (undefined1)((uint)uVar4 >> 0x18);
    uVar30 = CONCAT11(uVar42,uVar42);
    uVar43 = (undefined1)((uint)uVar4 >> 0x10);
    uVar42 = (undefined1)((uint)uVar4 >> 8);
    uVar36 = CONCAT11((char)uVar3,(char)uVar3) >> 2;
    uVar37 = CONCAT11(uVar28,uVar28) >> 2;
    uVar38 = (ushort)(CONCAT35(CONCAT21(uVar39,uVar29),CONCAT14(uVar29,uVar3)) >> 0x20) >> 2;
    uVar39 = uVar39 >> 2;
    uVar27 = CONCAT26(uVar39,CONCAT24(uVar38,CONCAT22(uVar37,uVar36)));
    uVar41 = psraw(CONCAT26(((uVar30 >> 2) - uVar39) + sVar31,
                            CONCAT24((((ushort)(CONCAT35(CONCAT21(uVar30,uVar43),
                                                         CONCAT14(uVar43,uVar4)) >> 0x20) >> 2) -
                                     uVar38) + sVar31,
                                     CONCAT22(((CONCAT11(uVar42,uVar42) >> 2) - uVar37) + sVar26,
                                              ((CONCAT11((char)uVar4,(char)uVar4) >> 2) - uVar36) +
                                              sVar26))),(ulonglong)param_1);
    iVar13 = iVar18;
    puVar25 = puVar9;
    do {
      uVar39 = (ushort)uVar27 >> 6;
      uVar30 = (ushort)((ulonglong)uVar27 >> 0x10);
      uVar36 = uVar30 >> 6;
      uVar38 = (ushort)((ulonglong)uVar27 >> 0x20);
      uVar34 = (ushort)((ulonglong)uVar27 >> 0x30);
      uVar37 = uVar38 >> 6;
      uVar33 = uVar34 >> 6;
      uVar27 = CONCAT26(uVar34 + (short)((ulonglong)uVar41 >> 0x30),
                        CONCAT24(uVar38 + (short)((ulonglong)uVar41 >> 0x20),
                                 CONCAT22(uVar30 + (short)((ulonglong)uVar41 >> 0x10),
                                          (ushort)uVar27 + (short)uVar41)));
      *puVar25 = CONCAT13((uVar33 != 0) * (uVar33 < 0x100) * (char)uVar33 - (0xff < uVar33),
                          CONCAT12((uVar37 != 0) * (uVar37 < 0x100) * (char)uVar37 - (0xff < uVar37)
                                   ,CONCAT11((uVar36 != 0) * (uVar36 < 0x100) * (char)uVar36 -
                                             (0xff < uVar36),
                                             (uVar39 != 0) * (uVar39 < 0x100) * (char)uVar39 -
                                             (0xff < uVar39))));
      puVar25 = puVar25 + 2;
      iVar13 = iVar13 + -1;
    } while (iVar13 != 0);
    puVar9 = puVar9 + iVar8 * 2;
    puVar24 = puVar24 + 2;
    iVar16 = iVar16 + -1;
  } while (iVar16 != 0);
  puVar24 = (undefined4 *)(iVar2 + 4 + iVar14 * 8);
  iVar16 = iVar18;
  iVar13 = iVar18;
  puVar9 = puVar24;
  do {
    do {
      uVar3 = *puVar24;
      uVar4 = *puVar22;
      cVar40 = -1 - *pcVar15;
      uVar28 = (undefined1)((uint)uVar3 >> 0x18);
      uVar30 = CONCAT11(uVar28,uVar28);
      uVar29 = (undefined1)((uint)uVar3 >> 0x10);
      uVar28 = (undefined1)((uint)uVar3 >> 8);
      uVar39 = (ushort)(((uint7)(byte)((uint)uVar4 >> 0x18) << 0x30) >> 0x28);
      uVar27 = pmulhw(CONCAT26(uVar30 >> 4,
                               CONCAT24((ushort)(CONCAT35(CONCAT21(uVar30,uVar29),
                                                          CONCAT14(uVar29,uVar3)) >> 0x20) >> 4,
                                        CONCAT22(CONCAT11(uVar28,uVar28) >> 4,
                                                 CONCAT11((char)uVar3,(char)uVar3) >> 4))),
                      CONCAT26(CONCAT11(cVar40,cVar40) >> 4,
                               CONCAT24((ushort)CONCAT31(CONCAT21(CONCAT11(cVar40,cVar40),cVar40),
                                                         cVar40) >> 4,
                                        CONCAT22(CONCAT11(cVar40,cVar40) >> 4,
                                                 CONCAT11(cVar40,cVar40) >> 4))));
      sVar26 = (short)uVar27 + (ushort)(byte)uVar4;
      sVar31 = (short)((ulonglong)uVar27 >> 0x10) + (ushort)(byte)((uint)uVar4 >> 8);
      sVar32 = (short)((ulonglong)uVar27 >> 0x20) +
               (short)(CONCAT25(uVar39,CONCAT14((char)((uint)uVar4 >> 0x10),uVar4)) >> 0x20);
      sVar35 = (short)((ulonglong)uVar27 >> 0x30) + (uVar39 >> 8);
      *puVar24 = CONCAT13((0 < sVar35) * (sVar35 < 0x100) * (char)sVar35 - (0xff < sVar35),
                          CONCAT12((0 < sVar32) * (sVar32 < 0x100) * (char)sVar32 - (0xff < sVar32),
                                   CONCAT11((0 < sVar31) * (sVar31 < 0x100) * (char)sVar31 -
                                            (0xff < sVar31),
                                            (0 < sVar26) * (sVar26 < 0x100) * (char)sVar26 -
                                            (0xff < sVar26))));
      puVar24 = puVar24 + 2;
      puVar22 = puVar22 + 1;
      pcVar15 = pcVar15 + 1;
      iVar16 = iVar16 + -1;
    } while (iVar16 != 0);
    puVar24 = puVar9 + iVar8 * 2;
    iVar13 = iVar13 + -1;
    iVar16 = iVar18;
    puVar9 = puVar24;
  } while (iVar13 != 0);
  (&DAT_0051ea0c)[param_1] = (&DAT_0051ea0c)[param_1] + 1;
  return;
}

