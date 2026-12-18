
undefined8 FUN_0046f680(void)

{
  undefined1 uVar1;
  undefined1 uVar2;
  undefined1 uVar3;
  undefined1 uVar4;
  uint uVar5;
  uint uVar6;
  uint uVar7;
  uint uVar8;
  short sVar9;
  short sVar10;
  short sVar11;
  short sVar12;
  short sVar13;
  short sVar14;
  short sVar15;
  short sVar16;
  short sVar17;
  short sVar18;
  short sVar19;
  short sVar20;
  short sVar21;
  short sVar22;
  short sVar23;
  short sVar24;
  ushort uVar25;
  ushort uVar26;
  ushort uVar27;
  ushort uVar28;
  undefined1 *puVar29;
  int iVar30;
  int iVar31;
  uint *puVar32;
  undefined4 *puVar33;
  undefined1 *puVar34;
  uint *puVar35;
  undefined4 *puVar36;
  undefined1 uVar38;
  undefined1 uVar39;
  undefined8 uVar37;
  undefined1 uVar41;
  undefined1 uVar42;
  undefined8 uVar40;
  undefined1 uVar44;
  undefined1 uVar45;
  undefined8 uVar43;
  undefined1 uVar47;
  undefined1 uVar48;
  undefined8 uVar46;
  undefined1 local_70 [16];
  undefined4 local_60;
  short local_50;
  undefined4 *local_48;
  undefined1 local_40 [16];
  int local_30;
  short local_20;
  short local_1e;
  uint *local_18;
  int local_14;
  int *local_10;
  uint *local_c;
  uint *local_8;
  
  FUN_00405c30(local_70);
  FUN_00405c40(local_40);
  FUN_0044af30(&DAT_00535a24);
  iVar30 = FUN_004057c0(local_40,&DAT_00535a24);
  if (iVar30 != 0) {
    FUN_00424b10(s__Unable_to_open_detail_color_map_004d8238);
  }
  if (local_20 != 0x40) {
    FUN_00424b10(s_Detail_color_map_is_incorrect_si_004d8214);
  }
  DAT_005386f8 = FUN_0046a9a0(local_18,local_30 * 4);
  local_8 = local_18;
  iVar30 = (int)((int)local_1e + ((int)local_1e >> 0x1f & 0x3fU)) >> 6;
  local_c = DAT_00537750;
  if (0 < iVar30) {
    local_10 = &DAT_00538c10;
    puVar32 = DAT_00537750;
    local_14 = iVar30;
    do {
      local_8 = local_18;
      if (*local_10 != 0) {
        puVar35 = puVar32;
        for (iVar31 = 0x1000; iVar31 != 0; iVar31 = iVar31 + -1) {
          *puVar35 = *local_18;
          local_18 = local_18 + 1;
          puVar35 = puVar35 + 1;
        }
        iVar31 = (int)local_20;
        FUN_0046e220(puVar32,iVar31 << 2,iVar31 * iVar31 * 4);
        puVar32 = local_c + 0x1000;
        local_c = puVar32;
      }
      local_18 = local_8 + 0x1000;
      local_10 = local_10 + 1;
      local_14 = local_14 + -1;
      local_8 = local_18;
    } while (local_14 != 0);
  }
  FUN_00405420(local_40);
  FUN_0044af30(&DAT_00535a34);
  iVar31 = FUN_00405560(local_70,&DAT_00535a34);
  if (iVar31 != 0) {
    FUN_00424b10(s_Unable_to_open_detail_elevation_m_004d81f0);
  }
  if (local_50 != 0x40) {
    FUN_00424b10(s_Detail_elevation_map_is_incorrec_004d81c8);
  }
  DAT_005386fc = FUN_0046a9a0(local_48,local_60);
  local_c = local_48;
  local_10 = DAT_00537788;
  if (0 < iVar30) {
    local_8 = &DAT_00538c10;
    puVar33 = DAT_00537788;
    do {
      local_c = local_48;
      if (*local_8 != 0) {
        puVar36 = puVar33;
        for (iVar31 = 0x400; iVar31 != 0; iVar31 = iVar31 + -1) {
          *puVar36 = *local_48;
          local_48 = local_48 + 1;
          puVar36 = puVar36 + 1;
        }
        iVar31 = (int)local_50;
        FUN_0046e220(puVar33,iVar31,iVar31 * iVar31);
        puVar33 = local_10 + 0x400;
        local_10 = puVar33;
      }
      local_48 = local_c + 0x400;
      local_8 = local_8 + 1;
      iVar30 = iVar30 + -1;
      local_c = local_48;
    } while (iVar30 != 0);
  }
  FUN_00405400(local_70);
  puVar29 = DAT_0053776c;
  iVar30 = DAT_00539010 * 0x1000;
  iVar31 = 0;
  puVar32 = DAT_00537750;
  if (0 < iVar30) {
    do {
      puVar29[iVar31] = (char)(*puVar32 >> 0x18);
      iVar31 = iVar31 + 1;
      puVar32 = puVar32 + 1;
    } while (iVar31 < iVar30);
  }
  iVar30 = DAT_00539010 << 0xc;
  puVar32 = DAT_00537750;
  if (0 < iVar30) {
    do {
      uVar5 = *puVar32;
      iVar30 = iVar30 + -1;
      *puVar32 = (((uVar5 & 0xff) * 0x80 + (uVar5 & 0xff00)) * 0x200 + (uVar5 & 0xff0000) &
                 0x3fc0000) << 6 | uVar5 & 0xffffff;
      puVar32 = puVar32 + 1;
    } while (iVar30 != 0);
    iVar30 = 0;
  }
  puVar29 = DAT_0053776c;
  iVar31 = DAT_00539010 << 0xc;
  puVar34 = DAT_0053776c;
  puVar32 = DAT_00537750;
  do {
    uVar1 = *puVar34;
    uVar2 = puVar34[1];
    uVar5 = *puVar32;
    uVar6 = puVar32[1];
    uVar3 = puVar34[2];
    uVar4 = puVar34[3];
    uVar7 = puVar32[2];
    uVar8 = puVar32[3];
    uVar38 = (undefined1)(uVar5 >> 0x18);
    uVar25 = CONCAT11(uVar38,uVar38);
    uVar39 = (undefined1)(uVar5 >> 0x10);
    uVar38 = (undefined1)(uVar5 >> 8);
    uVar41 = (undefined1)(uVar6 >> 0x18);
    uVar26 = CONCAT11(uVar41,uVar41);
    uVar42 = (undefined1)(uVar6 >> 0x10);
    uVar41 = (undefined1)(uVar6 >> 8);
    uVar44 = (undefined1)(uVar7 >> 0x18);
    uVar27 = CONCAT11(uVar44,uVar44);
    uVar45 = (undefined1)(uVar7 >> 0x10);
    uVar44 = (undefined1)(uVar7 >> 8);
    uVar47 = (undefined1)(uVar8 >> 0x18);
    uVar28 = CONCAT11(uVar47,uVar47);
    uVar48 = (undefined1)(uVar8 >> 0x10);
    uVar47 = (undefined1)(uVar8 >> 8);
    uVar37 = pmulhw(CONCAT26(uVar25 >> 4,
                             CONCAT24((ushort)(CONCAT35(CONCAT21(uVar25,uVar39),
                                                        CONCAT14(uVar39,uVar5)) >> 0x20) >> 4,
                                      CONCAT22(CONCAT11(uVar38,uVar38) >> 4,
                                               CONCAT11((char)uVar5,(char)uVar5) >> 4))),
                    CONCAT26(CONCAT11(uVar1,uVar1) >> 4,
                             CONCAT24((ushort)CONCAT31(CONCAT21(CONCAT11(uVar1,uVar1),uVar1),uVar1)
                                      >> 4,CONCAT22(CONCAT11(uVar1,uVar1) >> 4,
                                                    CONCAT11(uVar1,uVar1) >> 4))));
    uVar40 = pmulhw(CONCAT26(uVar26 >> 4,
                             CONCAT24((ushort)(CONCAT35(CONCAT21(uVar26,uVar42),
                                                        CONCAT14(uVar42,uVar6)) >> 0x20) >> 4,
                                      CONCAT22(CONCAT11(uVar41,uVar41) >> 4,
                                               CONCAT11((char)uVar6,(char)uVar6) >> 4))),
                    CONCAT26(CONCAT11(uVar2,uVar2) >> 4,
                             CONCAT24((ushort)CONCAT31(CONCAT21(CONCAT11(uVar2,uVar2),uVar2),uVar2)
                                      >> 4,CONCAT22(CONCAT11(uVar2,uVar2) >> 4,
                                                    CONCAT11(uVar2,uVar2) >> 4))));
    uVar43 = pmulhw(CONCAT26(uVar27 >> 4,
                             CONCAT24((ushort)(CONCAT35(CONCAT21(uVar27,uVar45),
                                                        CONCAT14(uVar45,uVar7)) >> 0x20) >> 4,
                                      CONCAT22(CONCAT11(uVar44,uVar44) >> 4,
                                               CONCAT11((char)uVar7,(char)uVar7) >> 4))),
                    CONCAT26(CONCAT11(uVar3,uVar3) >> 4,
                             CONCAT24((ushort)CONCAT31(CONCAT21(CONCAT11(uVar3,uVar3),uVar3),uVar3)
                                      >> 4,CONCAT22(CONCAT11(uVar3,uVar3) >> 4,
                                                    CONCAT11(uVar3,uVar3) >> 4))));
    uVar46 = pmulhw(CONCAT26(uVar28 >> 4,
                             CONCAT24((ushort)(CONCAT35(CONCAT21(uVar28,uVar48),
                                                        CONCAT14(uVar48,uVar8)) >> 0x20) >> 4,
                                      CONCAT22(CONCAT11(uVar47,uVar47) >> 4,
                                               CONCAT11((char)uVar8,(char)uVar8) >> 4))),
                    CONCAT26(CONCAT11(uVar4,uVar4) >> 4,
                             CONCAT24((ushort)CONCAT31(CONCAT21(CONCAT11(uVar4,uVar4),uVar4),uVar4)
                                      >> 4,CONCAT22(CONCAT11(uVar4,uVar4) >> 4,
                                                    CONCAT11(uVar4,uVar4) >> 4))));
    sVar9 = (short)uVar37;
    sVar13 = (short)((ulonglong)uVar37 >> 0x10);
    sVar17 = (short)((ulonglong)uVar37 >> 0x20);
    sVar21 = (short)((ulonglong)uVar37 >> 0x30);
    sVar10 = (short)uVar40;
    sVar14 = (short)((ulonglong)uVar40 >> 0x10);
    sVar18 = (short)((ulonglong)uVar40 >> 0x20);
    sVar22 = (short)((ulonglong)uVar40 >> 0x30);
    sVar11 = (short)uVar43;
    sVar15 = (short)((ulonglong)uVar43 >> 0x10);
    sVar19 = (short)((ulonglong)uVar43 >> 0x20);
    sVar23 = (short)((ulonglong)uVar43 >> 0x30);
    sVar12 = (short)uVar46;
    sVar16 = (short)((ulonglong)uVar46 >> 0x10);
    sVar20 = (short)((ulonglong)uVar46 >> 0x20);
    sVar24 = (short)((ulonglong)uVar46 >> 0x30);
    *puVar32 = CONCAT13((0 < sVar21) * (sVar21 < 0x100) * (char)((ulonglong)uVar37 >> 0x30) -
                        (0xff < sVar21),
                        CONCAT12((0 < sVar17) * (sVar17 < 0x100) * (char)((ulonglong)uVar37 >> 0x20)
                                 - (0xff < sVar17),
                                 CONCAT11((0 < sVar13) * (sVar13 < 0x100) *
                                          (char)((ulonglong)uVar37 >> 0x10) - (0xff < sVar13),
                                          (0 < sVar9) * (sVar9 < 0x100) * (char)uVar37 -
                                          (0xff < sVar9))));
    puVar32[1] = CONCAT13((0 < sVar22) * (sVar22 < 0x100) * (char)((ulonglong)uVar40 >> 0x30) -
                          (0xff < sVar22),
                          CONCAT12((0 < sVar18) * (sVar18 < 0x100) *
                                   (char)((ulonglong)uVar40 >> 0x20) - (0xff < sVar18),
                                   CONCAT11((0 < sVar14) * (sVar14 < 0x100) *
                                            (char)((ulonglong)uVar40 >> 0x10) - (0xff < sVar14),
                                            (0 < sVar10) * (sVar10 < 0x100) * (char)uVar40 -
                                            (0xff < sVar10))));
    puVar32[2] = CONCAT13((0 < sVar23) * (sVar23 < 0x100) * (char)((ulonglong)uVar43 >> 0x30) -
                          (0xff < sVar23),
                          CONCAT12((0 < sVar19) * (sVar19 < 0x100) *
                                   (char)((ulonglong)uVar43 >> 0x20) - (0xff < sVar19),
                                   CONCAT11((0 < sVar15) * (sVar15 < 0x100) *
                                            (char)((ulonglong)uVar43 >> 0x10) - (0xff < sVar15),
                                            (0 < sVar11) * (sVar11 < 0x100) * (char)uVar43 -
                                            (0xff < sVar11))));
    puVar32[3] = CONCAT13((0 < sVar24) * (sVar24 < 0x100) * (char)((ulonglong)uVar46 >> 0x30) -
                          (0xff < sVar24),
                          CONCAT12((0 < sVar20) * (sVar20 < 0x100) *
                                   (char)((ulonglong)uVar46 >> 0x20) - (0xff < sVar20),
                                   CONCAT11((0 < sVar16) * (sVar16 < 0x100) *
                                            (char)((ulonglong)uVar46 >> 0x10) - (0xff < sVar16),
                                            (0 < sVar12) * (sVar12 < 0x100) * (char)uVar46 -
                                            (0xff < sVar12))));
    puVar34 = puVar34 + 4;
    puVar32 = puVar32 + 4;
    iVar31 = iVar31 + -4;
  } while (iVar31 != 0);
  return CONCAT44(iVar30,puVar29);
}

