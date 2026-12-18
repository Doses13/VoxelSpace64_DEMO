
/* WARNING: Globals starting with '_' overlap smaller symbols at the same address */

void FUN_00472440(float param_1,float param_2)

{
  float fVar1;
  float fVar2;
  undefined4 uVar3;
  double *pdVar4;
  byte bVar5;
  int iVar6;
  int iVar7;
  int *piVar8;
  int *piVar9;
  int iVar10;
  int iVar11;
  int iVar12;
  undefined4 *puVar13;
  int iVar14;
  float10 fVar15;
  float10 extraout_ST1;
  
  if (DAT_004d8428 != DAT_00535acc) {
    DAT_004d8428 = DAT_00535acc;
    fVar15 = (float10)_DAT_004ac448;
    puVar13 = &DAT_00534580;
    do {
      fsin(fVar15);
      uVar3 = __ftol();
      *puVar13 = uVar3;
      puVar13 = puVar13 + 1;
      fVar15 = extraout_ST1 + (float10)_DAT_004ac4b8;
    } while ((int)puVar13 < 0x535980);
  }
  iVar7 = DAT_005311cc;
  iVar10 = (*(int *)(DAT_0051a544 + 0x3c) - *(int *)(DAT_0051a544 + 0x34)) + 1;
  if ((((iVar10 != DAT_0050aa78) || (*(int *)(DAT_0051a544 + 0x4c) != DAT_0050aa7c)) ||
      (_DAT_005311bc != param_1)) || ((_DAT_005311c0 != param_2 || (DAT_004d842c != DAT_005311cc))))
  {
    DAT_0050aa7c = *(int *)(DAT_0051a544 + 0x4c);
    DAT_004d842c = DAT_005311cc;
    iVar11 = *(int *)(DAT_0051a544 + 0x50);
    iVar12 = 0;
    _DAT_005311bc = param_1;
    _DAT_005311c0 = param_2;
    iVar14 = 0;
    DAT_0050aa78 = iVar10;
    if (0 < DAT_005311cc) {
      pdVar4 = (double *)&DAT_0051f258;
      iVar6 = DAT_005311cc;
      do {
        *(undefined4 *)(pdVar4 + -1) = 1;
        bVar5 = (byte)iVar6;
        *(int *)((int)pdVar4 + 0x1c) = iVar6;
        iVar6 = iVar6 + -1;
        fVar1 = (float)_DAT_004ac3c8 / (float)(1 << (bVar5 & 0x1f));
        pdVar4[2] = (double)fVar1;
        *pdVar4 = (double)(fVar1 * ((float)iVar11 / param_1));
        pdVar4[1] = (double)fVar1;
        pdVar4 = pdVar4 + 7;
        iVar14 = iVar7;
      } while (0 < iVar6);
    }
    iVar7 = 0;
    fVar1 = (float)iVar11 / _DAT_005311c0;
    pdVar4 = (double *)(&DAT_0051f258 + iVar14 * 7);
    do {
      *(undefined4 *)(pdVar4 + -1) = 0;
      iVar11 = 1 << ((byte)iVar7 & 0x1f);
      *(int *)((int)pdVar4 + 0x1c) = iVar7;
      iVar7 = iVar7 + 1;
      fVar2 = (float)iVar11;
      pdVar4[2] = (double)iVar11;
      *pdVar4 = (double)(fVar2 * fVar1);
      pdVar4[1] = (double)(fVar2 * (float)_DAT_004ac4b0);
      pdVar4 = pdVar4 + 7;
    } while (iVar7 < 9);
    if (0 < iVar14 + 9) {
      puVar13 = &DAT_0051f27c;
      do {
        puVar13[-1] = 0;
        uVar3 = __ftol();
        *puVar13 = uVar3;
        uVar3 = __ftol();
        puVar13[-10] = uVar3;
        uVar3 = __ftol();
        puVar13[-3] = uVar3;
        iVar12 = iVar12 + 1;
        puVar13 = puVar13 + 0xe;
      } while (iVar12 < iVar14 + 9);
    }
    iVar7 = 0;
    if (0 < *(int *)(DAT_0051a544 + 0x28)) {
      puVar13 = &DAT_0051a90c;
      do {
        uVar3 = __ftol();
        puVar13[-1] = uVar3;
        uVar3 = __ftol();
        *puVar13 = uVar3;
        uVar3 = __ftol();
        puVar13[1] = uVar3;
        iVar7 = iVar7 + 1;
        puVar13 = puVar13 + 3;
      } while (iVar7 < *(int *)(DAT_0051a544 + 0x28));
    }
    iVar7 = DAT_0051a544;
    iVar11 = 0;
    if (0 < *(int *)(DAT_0051a544 + 0x38)) {
      puVar13 = &DAT_00533620;
      do {
        *puVar13 = 0;
        iVar11 = iVar11 + 1;
        puVar13 = puVar13 + 1;
      } while (iVar11 < *(int *)(iVar7 + 0x38));
    }
    iVar7 = *(int *)(iVar7 + 0x40) + 1;
    if (iVar7 < 0x300) {
      puVar13 = &DAT_00533620 + iVar7;
      for (iVar11 = 0x300 - iVar7; iVar11 != 0; iVar11 = iVar11 + -1) {
        *puVar13 = 0;
        puVar13 = puVar13 + 1;
      }
    }
    iVar7 = 1;
    piVar8 = &DAT_005311d4;
    do {
      piVar9 = piVar8 + 1;
      *piVar8 = (int)(0x10000 / (longlong)iVar7) >> 1;
      iVar7 = iVar7 + 1;
      piVar8 = piVar9;
    } while ((int)piVar9 < 0x5315d0);
    iVar7 = 0;
    _DAT_005311d0 = 0;
    if (0 < iVar10) {
      puVar13 = &DAT_00532610;
      do {
        uVar3 = __ftol();
        *puVar13 = uVar3;
        iVar7 = iVar7 + 1;
        puVar13 = puVar13 + 1;
      } while (iVar7 < iVar10);
    }
  }
  return;
}

