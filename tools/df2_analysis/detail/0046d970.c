
void FUN_0046d970(void)

{
  byte *pbVar1;
  undefined4 uVar2;
  undefined4 uVar3;
  undefined4 uVar4;
  undefined4 uVar5;
  ushort uVar6;
  uint uVar7;
  uint uVar8;
  byte bVar9;
  undefined4 *puVar10;
  int iVar11;
  undefined4 *puVar12;
  uint uVar13;
  byte *pbVar14;
  byte bVar15;
  undefined4 *puVar16;
  byte *pbVar17;
  int iVar18;
  int iVar19;
  int iVar20;
  undefined4 *puVar21;
  byte *pbVar22;
  ushort uVar23;
  ushort uVar24;
  ushort uVar25;
  ushort uVar26;
  uint5 uVar27;
  uint5 uVar28;
  undefined4 *local_28;
  uint local_20;
  uint local_1c;
  int *local_18;
  byte *local_14;
  byte local_c [8];
  
  bVar15 = 6;
  local_14 = (byte *)&DAT_0053774c;
  do {
    puVar12 = *(undefined4 **)((int)local_14 + 4);
    iVar19 = 1 << (bVar15 & 0x1f);
    puVar21 = *(undefined4 **)local_14;
    if (0 < DAT_00539010 * iVar19) {
      local_18 = (int *)(DAT_00539010 * iVar19 + 1U >> 1);
      do {
        puVar16 = puVar12 + iVar19;
        if (0 < iVar19) {
          uVar13 = iVar19 + 1U >> 1;
          puVar10 = puVar12;
          do {
            uVar2 = *puVar10;
            uVar3 = puVar10[1];
            uVar4 = *puVar16;
            uVar5 = puVar16[1];
            uVar26 = (ushort)(((uint7)(byte)((uint)uVar2 >> 0x18) << 0x30) >> 0x28);
            uVar6 = (ushort)(((uint7)(byte)((uint)uVar3 >> 0x18) << 0x30) >> 0x28);
            uVar7 = (uint)(CONCAT34((int3)(CONCAT25((short)(((uint7)(byte)((uint)uVar4 >> 0x18) <<
                                                            0x30) >> 0x28),
                                                    CONCAT14((char)((uint)uVar4 >> 0x10),uVar4)) >>
                                          0x20),uVar4) >> 0x18);
            uVar27 = (uint5)uVar7 & 0xffffffff00;
            uVar8 = (uint)(CONCAT34((int3)(CONCAT25((short)(((uint7)(byte)((uint)uVar5 >> 0x18) <<
                                                            0x30) >> 0x28),
                                                    CONCAT14((char)((uint)uVar5 >> 0x10),uVar5)) >>
                                          0x20),uVar5) >> 0x18);
            uVar28 = (uint5)uVar8 & 0xffffffff00;
            uVar23 = (ushort)((ushort)(byte)uVar2 + (ushort)(byte)uVar3 +
                             ((ushort)uVar4 & 0xff) + ((ushort)uVar5 & 0xff)) >> 2;
            uVar24 = (ushort)((ushort)(byte)((uint)uVar2 >> 8) + (ushort)(byte)((uint)uVar3 >> 8) +
                             ((ushort)(CONCAT43(uVar7,CONCAT12((char)((uint)uVar4 >> 8),
                                                               (ushort)uVar4)) >> 0x10) & 0xff) +
                             ((ushort)(CONCAT43(uVar8,CONCAT12((char)((uint)uVar5 >> 8),
                                                               (ushort)uVar5)) >> 0x10) & 0xff)) >>
                     2;
            uVar25 = (ushort)((short)(CONCAT25(uVar26,CONCAT14((char)((uint)uVar2 >> 0x10),uVar2))
                                     >> 0x20) +
                              (short)(CONCAT25(uVar6,CONCAT14((char)((uint)uVar3 >> 0x10),uVar3)) >>
                                     0x20) + (short)(uVar27 >> 8) + (short)(uVar28 >> 8)) >> 2;
            uVar26 = (ushort)((uVar26 >> 8) + (uVar6 >> 8) +
                             (short)(uVar27 >> 0x18) + (short)(uVar28 >> 0x18)) >> 2;
            puVar10 = puVar10 + 2;
            *puVar21 = CONCAT13((uVar26 != 0) * (uVar26 < 0x100) * (char)uVar26 - (0xff < uVar26),
                                CONCAT12((uVar25 != 0) * (uVar25 < 0x100) * (char)uVar25 -
                                         (0xff < uVar25),
                                         CONCAT11((uVar24 != 0) * (uVar24 < 0x100) * (char)uVar24 -
                                                  (0xff < uVar24),
                                                  (uVar23 != 0) * (uVar23 < 0x100) * (char)uVar23 -
                                                  (0xff < uVar23))));
            puVar21 = puVar21 + 1;
            puVar16 = puVar16 + 2;
            uVar13 = uVar13 - 1;
          } while (uVar13 != 0);
        }
        puVar12 = puVar12 + iVar19 * 2;
        local_18 = (int *)((int)local_18 - 1);
      } while (local_18 != (int *)0x0);
    }
    local_14 = (byte *)((int)local_14 + -4);
    bVar15 = bVar15 - 1;
  } while (0x537734 < (int)local_14);
  bVar15 = 6;
  local_18 = &DAT_00537768;
  do {
    local_14 = (byte *)*local_18;
    iVar19 = 1 << (bVar15 & 0x1f);
    if (0 < DAT_00539010 * iVar19) {
      pbVar14 = (byte *)(local_18[1] + 1);
      local_1c = DAT_00539010 * iVar19 + 1U >> 1;
      do {
        iVar11 = 0;
        pbVar17 = pbVar14 + iVar19 + -1;
        pbVar22 = pbVar14;
        if (0 < iVar19) {
          do {
            iVar20 = iVar11 + -1;
            pbVar1 = pbVar17 + 1;
            iVar11 = iVar11 + 2;
            bVar9 = *pbVar17;
            pbVar17 = pbVar17 + 2;
            *local_14 = (char)((uint)pbVar14[iVar20] + (uint)*pbVar1 + (uint)bVar9 + 2 +
                               (uint)*pbVar22 >> 2);
            local_14 = local_14 + 1;
            pbVar22 = pbVar22 + 2;
          } while (iVar11 < iVar19);
        }
        pbVar14 = pbVar14 + iVar19 * 2;
        local_1c = local_1c - 1;
      } while (local_1c != 0);
    }
    local_18 = local_18 + -1;
    bVar15 = bVar15 - 1;
  } while (0x537750 < (int)local_18);
  bVar15 = 6;
  local_28 = &DAT_00537784;
  do {
    local_14 = (byte *)*local_28;
    iVar19 = 1 << (bVar15 & 0x1f);
    if (0 < DAT_00539010 * iVar19) {
      iVar11 = local_28[1] + 1;
      local_20 = DAT_00539010 * iVar19 + 1U >> 1;
      do {
        iVar20 = 0;
        if (0 < iVar19) {
          do {
            bVar9 = *(byte *)(iVar11 + -1 + iVar20);
            iVar18 = 1;
            do {
              if (bVar9 < local_c[iVar18]) {
                bVar9 = local_c[iVar18];
              }
              iVar18 = iVar18 + 1;
            } while (iVar18 < 4);
            iVar20 = iVar20 + 2;
            *local_14 = bVar9;
            local_14 = local_14 + 1;
          } while (iVar20 < iVar19);
        }
        iVar11 = iVar11 + iVar19 * 2;
        local_20 = local_20 - 1;
      } while (local_20 != 0);
    }
    local_28 = local_28 + -1;
    bVar15 = bVar15 - 1;
  } while (0x53776c < (int)local_28);
  iVar19 = 0;
  if (0 < DAT_00539010) {
    do {
      *(char *)(iVar19 + DAT_00537754) = -1 - *(char *)(iVar19 + DAT_00537754);
      iVar19 = iVar19 + 1;
    } while (iVar19 < DAT_00539010);
  }
  return;
}

