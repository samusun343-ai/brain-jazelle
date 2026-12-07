# Jazelle 全バイトコード実測対応表 — ED-AJ2 (ARM926EJ-S、JIDR=0x64100004)

> **2026-12-08 更新注記**: 2026-12-05〜12-08 の再測定 (全域スイープ JzSweep v1〜v2.3、PW-AJ2 実機) で全256件を取り直し、本表の分類と全件一致することを機械照合した (配送先エントリ番号 = op 値も全件一致)。相違したのは impdep1 / impdep2 の2件のみで、本注記と同日に更新した: impdep1 (0xFE) は自身のエントリ 254 へ HANDLER 配送、impdep2 (0xFF) は BXJ 進入後に復帰も配送もなく停止 (2回再現、機序は未確定)。集計は ハード実行 136 / ハンドラ 119 / 停止 1。これ以外の行の根拠欄は旧測定系 (D / D2 / E / M) の記録のままである。再測定の方法と判定は specs/share/jazelle-spec.md §6・§9 を参照。

本個体での実測による、バイトコード 0x00〜0xFF 全256件の判定表。
DDI 0225 (非公開・入手不能) にしか存在しない被覆表の一次データによる置き換え。
親報告書: `jvm-jazelle.md` §13 (設計)、§14 (プローブD 部分結果)、§15 (統合解析)。

## 測定条件

- 実機: SHARP Brain ED-AJ2、ARM926EJ-S、JIDR=0x64100004 (Jazelle V1、non-trivial)
- 設定 (全スイープ共通): JPR=0x1200、JMCR=0x20000001 (JE=1、AP=1、FP ビット=0)。
  ただしプローブD の68件のみ JMCR=1 (AP=0) で測定した (非配列テストは参照を
  参照外ししないため AP の影響を受けない。§14.4 参照)
- 判定規則 (§13.2): path=1 (終端 ireturn 到達) → ハード実行、path=3 → ハンドラ、
  path=6/7 → 専用エントリ +0x400/+0x404。ハード実行の全件で結果値を JVM 意味論と照合済み
- 結果ファイル: `work-jazelle/realdevice-2026-11-30/jzprobe_d{,_d2a,_d2b}.txt`
  (D: 68件、D2a: 172件、D2b: 24件、計264テスト・236オプコードを測定)

## 集計

- **ハード実行: 136 件** (ARM 公称値 138、§9.7。差異については親報告書 §15)
- ハンドラ: 119 件 (ireturn の「自身のエントリ」を含む。旧集計 118 件に、2026-12-08 再測定で確定した impdep1 を加えた)
- 停止: 1 件 (impdep2 のみ。BXJ 進入後に復帰もハンドラ配送もなく停止。2026-12-08 再測定で2回再現。機序は未確定)
- 専用エントリ: +0x400 (null) と +0x404 (範囲外) の発火を実測。
  +0x408 は D系264 + プローブE 52 の全316テストで一度も発火しなかった

## 統合対応表 (全256バイトコード)

| op | 名称 | 判定 | 根拠 (テスト別 path) |
|---|---|---|---|
| 0x00 | nop | ハード実行 | D:nop=path1 |
| 0x01 | aconst_null | ハード実行 | D:aconst_null=path1 |
| 0x02 | iconst_m1 | ハード実行 | D:iconst_m1=path1 |
| 0x03 | iconst_0 | ハード実行 | D:iconst_0=path1 |
| 0x04 | iconst_1 | ハード実行 | D:iconst_1=path1 |
| 0x05 | iconst_2 | ハード実行 | D:iconst_2=path1 |
| 0x06 | iconst_3 | ハード実行 | D:iconst_3=path1 |
| 0x07 | iconst_4 | ハード実行 | D:iconst_4=path1 |
| 0x08 | iconst_5 | ハード実行 | D:iconst_5=path1 |
| 0x09 | lconst_0 | ハード実行 | D:lconst_0=path1 |
| 0x0A | lconst_1 | ハード実行 | D:lconst_1=path1 |
| 0x0B | fconst_0 | ハード実行 | D:fconst_0=path1 |
| 0x0C | fconst_1 | ハード実行 | D:fconst_1=path1 |
| 0x0D | fconst_2 | ハード実行 | D:fconst_2=path1 |
| 0x0E | dconst_0 | ハード実行 | D:dconst_0=path1 |
| 0x0F | dconst_1 | ハンドラ | D:dconst_1=path3 |
| 0x10 | bipush | ハード実行 | D:bipush=path1 |
| 0x11 | sipush | ハード実行 | D:sipush=path1 |
| 0x12 | ldc | ハンドラ | D2a:ldc#x=path3 |
| 0x13 | ldc_w | ハンドラ | D2a:ldc_w#x=path3 |
| 0x14 | ldc2_w | ハンドラ | M:t_ldc2w raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0x15 | iload | ハード実行 | D:iload=path1 |
| 0x16 | lload | ハード実行 | D:lload=path1 |
| 0x17 | fload | ハード実行 | D:fload=path1 |
| 0x18 | dload | ハード実行 | D:dload=path1 |
| 0x19 | aload | ハード実行 | D:aload=path1 |
| 0x1A | iload_0 | ハード実行 | D:iload_0=path1 |
| 0x1B | iload_1 | ハード実行 | D:iload_1=path1 |
| 0x1C | iload_2 | ハード実行 | D:iload_2=path1 |
| 0x1D | iload_3 | ハード実行 | D:iload_3=path1 |
| 0x1E | lload_0 | ハード実行 | D:lload_0=path1 |
| 0x1F | lload_1 | ハード実行 | D:lload_1=path1 |
| 0x20 | lload_2 | ハード実行 | D:lload_2=path1 |
| 0x21 | lload_3 | ハード実行 | D:lload_3=path1 |
| 0x22 | fload_0 | ハード実行 | D:fload_0=path1 |
| 0x23 | fload_1 | ハード実行 | D:fload_1=path1 |
| 0x24 | fload_2 | ハード実行 | D:fload_2=path1 |
| 0x25 | fload_3 | ハード実行 | D:fload_3=path1 |
| 0x26 | dload_0 | ハード実行 | D:dload_0=path1 |
| 0x27 | dload_1 | ハード実行 | D:dload_1=path1 |
| 0x28 | dload_2 | ハード実行 | D:dload_2=path1 |
| 0x29 | dload_3 | ハード実行 | D:dload_3=path1 |
| 0x2A | aload_0 | ハード実行 | D:aload_0=path1 |
| 0x2B | aload_1 | ハード実行 | D:aload_1=path1 |
| 0x2C | aload_2 | ハード実行 | D:aload_2=path1 |
| 0x2D | aload_3 | ハード実行 | D:aload_3=path1 |
| 0x2E | iaload | ハード実行 (例外条件で専用エントリ) | D2b:iaload=path1, D2b:iaload#null=path6, D2b:iaload#oob=path7; null 時 +0x400、範囲外時 +0x404 へ入ることを実測 |
| 0x2F | laload | ハード実行 | D2b:laload=path1 |
| 0x30 | faload | ハード実行 | D2b:faload=path1 |
| 0x31 | daload | ハード実行 | D2b:daload=path1 |
| 0x32 | aaload | ハード実行 | D2b:aaload=path1 |
| 0x33 | baload | ハード実行 (例外条件で専用エントリ) | D2b:baload=path1, D2b:baload#sx=path1, D2b:baload#null=path6; null 時 +0x400 へ入ることを実測 |
| 0x34 | caload | ハード実行 | D2b:caload=path1 |
| 0x35 | saload | ハード実行 | D2b:saload=path1 |
| 0x36 | istore | ハード実行 | D:istore=path1 |
| 0x37 | lstore | ハード実行 | D:lstore=path1 |
| 0x38 | fstore | ハード実行 | D:fstore=path1 |
| 0x39 | dstore | ハード実行 | D:dstore=path1 |
| 0x3A | astore | ハード実行 | D:astore=path1 |
| 0x3B | istore_0 | ハード実行 | D:istore_0=path1 |
| 0x3C | istore_1 | ハード実行 | D:istore_1=path1 |
| 0x3D | istore_2 | ハード実行 | D:istore_2=path1 |
| 0x3E | istore_3 | ハード実行 | D:istore_3=path1 |
| 0x3F | lstore_0 | ハード実行 | D:lstore_0=path1 |
| 0x40 | lstore_1 | ハード実行 | D:lstore_1=path1 |
| 0x41 | lstore_2 | ハード実行 | D:lstore_2=path1 |
| 0x42 | lstore_3 | ハード実行 | D:lstore_3=path1 |
| 0x43 | fstore_0 | ハード実行 | D:fstore_0=path1 |
| 0x44 | fstore_1 | ハード実行 | D:fstore_1=path1 |
| 0x45 | fstore_2 | ハード実行 | D:fstore_2=path1 |
| 0x46 | fstore_3 | ハード実行 | D:fstore_3=path1 |
| 0x47 | dstore_0 | ハード実行 | D:dstore_0=path1 |
| 0x48 | dstore_1 | ハード実行 | D:dstore_1=path1 |
| 0x49 | dstore_2 | ハード実行 | D:dstore_2=path1 |
| 0x4A | dstore_3 | ハード実行 | D:dstore_3=path1 |
| 0x4B | astore_0 | ハード実行 | D:astore_0=path1 |
| 0x4C | astore_1 | ハード実行 | D:astore_1=path1 |
| 0x4D | astore_2 | ハード実行 | D:astore_2=path1 |
| 0x4E | astore_3 | ハード実行 | D:astore_3=path1 |
| 0x4F | iastore | ハード実行 (例外条件で専用エントリ) | D2b:iastore=path1, D2b:iastore#oob=path7; 範囲外時 +0x404 へ入ることを実測 |
| 0x50 | lastore | ハード実行 | D2b:lastore=path1 |
| 0x51 | fastore | ハード実行 | D2b:fastore=path1 |
| 0x52 | dastore | ハード実行 | D2b:dastore=path1 |
| 0x53 | aastore | ハンドラ | D2b:aastore=path3, D2b:aastore#badtype=path3 |
| 0x54 | bastore | ハード実行 | D2b:bastore=path1 |
| 0x55 | castore | ハード実行 | D2b:castore=path1 |
| 0x56 | sastore | ハード実行 | D2b:sastore=path1 |
| 0x57 | pop | ハード実行 | D2a:pop=path1 |
| 0x58 | pop2 | ハード実行 | D2a:pop2=path1 |
| 0x59 | dup | ハード実行 | D2a:dup=path1 |
| 0x5A | dup_x1 | ハード実行 | D2a:dup_x1=path1 |
| 0x5B | dup_x2 | ハード実行 | D2a:dup_x2=path1 |
| 0x5C | dup2 | ハード実行 | D2a:dup2=path1 |
| 0x5D | dup2_x1 | ハード実行 | D2a:dup2_x1=path1 |
| 0x5E | dup2_x2 | ハード実行 | D2a:dup2_x2=path1 |
| 0x5F | swap | ハード実行 | D2a:swap=path1 |
| 0x60 | iadd | ハード実行 | D2a:iadd=path1 |
| 0x61 | ladd | ハード実行 | D2a:ladd=path1 |
| 0x62 | fadd | ハンドラ | D2a:fadd=path3 |
| 0x63 | dadd | ハンドラ | D2a:dadd=path3 |
| 0x64 | isub | ハード実行 | D2a:isub=path1 |
| 0x65 | lsub | ハード実行 | D2a:lsub=path1 |
| 0x66 | fsub | ハンドラ | D2a:fsub=path3 |
| 0x67 | dsub | ハンドラ | D2a:dsub=path3 |
| 0x68 | imul | ハード実行 | D2a:imul=path1 |
| 0x69 | lmul | ハード実行 | D2a:lmul=path1 |
| 0x6A | fmul | ハンドラ | D2a:fmul=path3 |
| 0x6B | dmul | ハンドラ | D2a:dmul=path3 |
| 0x6C | idiv | ハンドラ | D2a:idiv=path3, D2a:idiv#zero=path3 |
| 0x6D | ldiv | ハンドラ | D2a:ldiv=path3, D2a:ldiv#zero=path3 |
| 0x6E | fdiv | ハンドラ | D2a:fdiv=path3 |
| 0x6F | ddiv | ハンドラ | D2a:ddiv=path3 |
| 0x70 | irem | ハンドラ | D2a:irem=path3, D2a:irem#zero=path3 |
| 0x71 | lrem | ハンドラ | D2a:lrem=path3 |
| 0x72 | frem | ハンドラ | D2a:frem=path3 |
| 0x73 | drem | ハンドラ | D2a:drem=path3 |
| 0x74 | ineg | ハード実行 | D2a:ineg=path1 |
| 0x75 | lneg | ハード実行 | D2a:lneg=path1 |
| 0x76 | fneg | ハード実行 | D2a:fneg=path1 |
| 0x77 | dneg | ハンドラ | D2a:dneg=path3 |
| 0x78 | ishl | ハード実行 | D2a:ishl=path1 |
| 0x79 | lshl | ハンドラ | D2a:lshl=path3 |
| 0x7A | ishr | ハード実行 | D2a:ishr=path1 |
| 0x7B | lshr | ハンドラ | D2a:lshr=path3 |
| 0x7C | iushr | ハード実行 | D2a:iushr=path1 |
| 0x7D | lushr | ハンドラ | D2a:lushr=path3 |
| 0x7E | iand | ハード実行 | D2a:iand=path1 |
| 0x7F | land | ハード実行 | D2a:land=path1 |
| 0x80 | ior | ハード実行 | D2a:ior=path1 |
| 0x81 | lor | ハード実行 | D2a:lor=path1 |
| 0x82 | ixor | ハード実行 | D2a:ixor=path1 |
| 0x83 | lxor | ハード実行 | D2a:lxor=path1 |
| 0x84 | iinc | ハード実行 | D2a:iinc=path1 |
| 0x85 | i2l | ハード実行 | D2a:i2l=path1 |
| 0x86 | i2f | ハンドラ | D2a:i2f=path3 |
| 0x87 | i2d | ハンドラ | D2a:i2d=path3 |
| 0x88 | l2i | ハード実行 | D2a:l2i=path1 |
| 0x89 | l2f | ハンドラ | D2a:l2f=path3 |
| 0x8A | l2d | ハンドラ | D2a:l2d=path3 |
| 0x8B | f2i | ハンドラ | D2a:f2i=path3 |
| 0x8C | f2l | ハンドラ | D2a:f2l=path3 |
| 0x8D | f2d | ハンドラ | D2a:f2d=path3 |
| 0x8E | d2i | ハンドラ | D2a:d2i=path3 |
| 0x8F | d2l | ハンドラ | D2a:d2l=path3 |
| 0x90 | d2f | ハンドラ | D2a:d2f=path3 |
| 0x91 | i2b | ハード実行 | D2a:i2b=path1 |
| 0x92 | i2c | ハード実行 | D2a:i2c=path1 |
| 0x93 | i2s | ハード実行 | D2a:i2s=path1 |
| 0x94 | lcmp | ハード実行 | D2a:lcmp=path1 |
| 0x95 | fcmpl | ハンドラ | D2a:fcmpl=path3 |
| 0x96 | fcmpg | ハンドラ | D2a:fcmpg=path3 |
| 0x97 | dcmpl | ハンドラ | D2a:dcmpl=path3 |
| 0x98 | dcmpg | ハンドラ | D2a:dcmpg=path3 |
| 0x99 | ifeq | ハード実行 | D2a:ifeq=t=path1, D2a:ifeq=n=path1 |
| 0x9A | ifne | ハード実行 | D2a:ifne=t=path1, D2a:ifne=n=path1 |
| 0x9B | iflt | ハード実行 | D2a:iflt=t=path1, D2a:iflt=n=path1 |
| 0x9C | ifge | ハード実行 | D2a:ifge=t=path1, D2a:ifge=n=path1 |
| 0x9D | ifgt | ハード実行 | D2a:ifgt=t=path1, D2a:ifgt=n=path1 |
| 0x9E | ifle | ハード実行 | D2a:ifle=t=path1, D2a:ifle=n=path1 |
| 0x9F | if_icmpeq | ハード実行 | D2a:if_icmpeq=t=path1, D2a:if_icmpeq=n=path1 |
| 0xA0 | if_icmpne | ハード実行 | D2a:if_icmpne=t=path1, D2a:if_icmpne=n=path1 |
| 0xA1 | if_icmplt | ハード実行 | D2a:if_icmplt=t=path1, D2a:if_icmplt=n=path1 |
| 0xA2 | if_icmpge | ハード実行 | D2a:if_icmpge=t=path1, D2a:if_icmpge=n=path1 |
| 0xA3 | if_icmpgt | ハード実行 | D2a:if_icmpgt=t=path1, D2a:if_icmpgt=n=path1 |
| 0xA4 | if_icmple | ハード実行 | D2a:if_icmple=t=path1, D2a:if_icmple=n=path1 |
| 0xA5 | if_acmpeq | ハード実行 | D2a:if_acmpeq=t=path1, D2a:if_acmpeq=n=path1 |
| 0xA6 | if_acmpne | ハード実行 | D2a:if_acmpne=t=path1, D2a:if_acmpne=n=path1 |
| 0xA7 | goto | ハード実行 | D2a:goto=path1 |
| 0xA8 | jsr | ハード実行 | D2a:jsr+ret=path1 |
| 0xA9 | ret | ハード実行 | jsr+ret ペアが path=1 で完走し戻りアドレス/値が正しいため、ペア内でハード実行されたと判定 |
| 0xAA | tableswitch | ハンドラ | D2a:tableswitch=hit=path3, D2a:tableswitch=default=path3 |
| 0xAB | lookupswitch | ハンドラ | D2a:lookupswitch=hit=path3, D2a:lookupswitch=default=path3 |
| 0xAC | ireturn | ハンドラ (自身のエントリ) | 単独実行で ireturn 自身のエントリが path=1 で捕捉 (lroff=0) |
| 0xAD | lreturn | ハンドラ | D2a:lreturn=path3 |
| 0xAE | freturn | ハンドラ | D2a:freturn=path3 |
| 0xAF | dreturn | ハンドラ | D2a:dreturn=path3 |
| 0xB0 | areturn | ハンドラ | D2a:areturn=path3 |
| 0xB1 | return | ハンドラ | D2a:return=path3 |
| 0xB2 | getstatic | ハンドラ | M:t_getstatic raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB3 | putstatic | ハンドラ | M:t_putstatic raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB4 | getfield | ハンドラ | M:t_getfield/t_getfieldL raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB5 | putfield | ハンドラ | M:t_putfield raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB6 | invokevirtual | ハンドラ | M:t_invokevirtual raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB7 | invokespecial | ハンドラ | M:<init> raw=2 pc=1 / t_special raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB8 | invokestatic | ハンドラ | M:t_invokestatic raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xB9 | invokeinterface | ハンドラ | M:t_invokeinterface raw=2 pc=2 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBA | invokedynamic | ハンドラ | M:t_indy raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBB | new | ハンドラ | M:t_new raw=2 pc=0 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBC | newarray | ハンドラ | D2a:newarray#x=path3 |
| 0xBD | anewarray | ハンドラ | M:t_anewarray raw=2 pc=1 (JVM文脈測定 §19.8、ケース PASS) |
| 0xBE | arraylength | ハード実行 (例外条件で専用エントリ) | D2b:arraylength=path1, D2b:arraylength#null=path6; null 時 +0x400 へ入ることを実測 |
| 0xBF | athrow | ハンドラ | E1:athrow=path3 (eoff=764)。偽例外オブジェクト (bigbuf アンカー) での実測 (jazelle-probe-e.md 実測節) |
| 0xC0 | checkcast | ハンドラ | M:t_checkcast raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC1 | instanceof | ハンドラ | M:t_instanceof raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC2 | monitorenter | ハンドラ | M:t_monitorenter raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS。null ケースも自前ハンドラで +0x400 帰属なし) |
| 0xC3 | monitorexit | ハンドラ | M:t_monitorexit raw=2 pc=1 (JVM文脈測定 §19.9、ケース PASS) |
| 0xC4 | wide | ハンドラ | D2a:wide_iload=path3, D2a:wide_iinc=path3 |
| 0xC5 | multianewarray | ハンドラ | M:t_multianewarray raw=2 pc=2 (JVM文脈測定 §19.9、ケース PASS) |
| 0xC6 | ifnull | ハード実行 | D2a:ifnull=t=path1, D2a:ifnull=n=path1 |
| 0xC7 | ifnonnull | ハード実行 | D2a:ifnonnull=t=path1, D2a:ifnonnull=n=path1 |
| 0xC8 | goto_w | ハンドラ | D2a:goto_w=path3 |
| 0xC9 | jsr_w | ハンドラ | D2a:jsr_w+ret=path3 |
| 0xCA | breakpoint | ハンドラ | D2a:breakpoint=path3 |
| 0xCB | (未定義) | ハンドラ | D2a:undef_cb=path3 |
| 0xCC | (未定義) | ハンドラ | D2a:undef_cc=path3 |
| 0xCD | (未定義) | ハンドラ | D2a:undef_cd=path3 |
| 0xCE | (未定義) | ハンドラ | D2a:undef_ce=path3 |
| 0xCF | (未定義) | ハンドラ | D2a:undef_cf=path3 |
| 0xD0 | (未定義) | ハンドラ | D2a:undef_d0=path3 |
| 0xD1 | (未定義) | ハンドラ | D2a:undef_d1=path3 |
| 0xD2 | (未定義) | ハンドラ | D2a:undef_d2=path3 |
| 0xD3 | (未定義) | ハンドラ | D2a:undef_d3=path3 |
| 0xD4 | (未定義) | ハンドラ | D2a:undef_d4=path3 |
| 0xD5 | (未定義) | ハンドラ | D2a:undef_d5=path3 |
| 0xD6 | (未定義) | ハンドラ | D2a:undef_d6=path3 |
| 0xD7 | (未定義) | ハンドラ | D2a:undef_d7=path3 |
| 0xD8 | (未定義) | ハンドラ | D2a:undef_d8=path3 |
| 0xD9 | (未定義) | ハンドラ | D2a:undef_d9=path3 |
| 0xDA | (未定義) | ハンドラ | D2a:undef_da=path3 |
| 0xDB | (未定義) | ハンドラ | D2a:undef_db=path3 |
| 0xDC | (未定義) | ハンドラ | D2a:undef_dc=path3 |
| 0xDD | (未定義) | ハンドラ | D2a:undef_dd=path3 |
| 0xDE | (未定義) | ハンドラ | D2a:undef_de=path3 |
| 0xDF | (未定義) | ハンドラ | D2a:undef_df=path3 |
| 0xE0 | (未定義) | ハンドラ | D2a:undef_e0=path3 |
| 0xE1 | (未定義) | ハンドラ | D2a:undef_e1=path3 |
| 0xE2 | (未定義) | ハンドラ | D2a:undef_e2=path3 |
| 0xE3 | (未定義) | ハンドラ | D2a:undef_e3=path3 |
| 0xE4 | (未定義) | ハンドラ | D2a:undef_e4=path3 |
| 0xE5 | (未定義) | ハンドラ | D2a:undef_e5=path3 |
| 0xE6 | (未定義) | ハンドラ | D2a:undef_e6=path3 |
| 0xE7 | (未定義) | ハンドラ | D2a:undef_e7=path3 |
| 0xE8 | (未定義) | ハンドラ | D2a:undef_e8=path3 |
| 0xE9 | (未定義) | ハンドラ | D2a:undef_e9=path3 |
| 0xEA | (未定義) | ハンドラ | D2a:undef_ea=path3 |
| 0xEB | (未定義) | ハンドラ | D2a:undef_eb=path3 |
| 0xEC | (未定義) | ハンドラ | D2a:undef_ec=path3 |
| 0xED | (未定義) | ハンドラ | D2a:undef_ed=path3 |
| 0xEE | (未定義) | ハンドラ | D2a:undef_ee=path3 |
| 0xEF | (未定義) | ハンドラ | D2a:undef_ef=path3 |
| 0xF0 | (未定義) | ハンドラ | D2a:undef_f0=path3 |
| 0xF1 | (未定義) | ハンドラ | D2a:undef_f1=path3 |
| 0xF2 | (未定義) | ハンドラ | D2a:undef_f2=path3 |
| 0xF3 | (未定義) | ハンドラ | D2a:undef_f3=path3 |
| 0xF4 | (未定義) | ハンドラ | D2a:undef_f4=path3 |
| 0xF5 | (未定義) | ハンドラ | D2a:undef_f5=path3 |
| 0xF6 | (未定義) | ハンドラ | D2a:undef_f6=path3 |
| 0xF7 | (未定義) | ハンドラ | D2a:undef_f7=path3 |
| 0xF8 | (未定義) | ハンドラ | D2a:undef_f8=path3 |
| 0xF9 | (未定義) | ハンドラ | D2a:undef_f9=path3 |
| 0xFA | (未定義) | ハンドラ | D2a:undef_fa=path3 |
| 0xFB | (未定義) | ハンドラ | D2a:undef_fb=path3 |
| 0xFC | (未定義) | ハンドラ | D2a:undef_fc=path3 |
| 0xFD | (未定義) | ハンドラ | D2a:undef_fd=path3 |
| 0xFE | impdep1 | ハンドラ | 2026-12-08 再測定 (全域スイープ v2.2): 自身のエントリ 254 へ配送 |
| 0xFF | impdep2 | 停止 | 2026-12-08 再測定 (全域スイープ v2.2 / v2.3): BXJ 進入後に復帰・配送なし (2回再現)。機序は未確定 |

## 付録A: プローブD2a テスト別結果 (172件)

### D2a: per-test results (172 rows)

| idx | op | name | path | 判定 | 値検証 |
|---|---|---|---|---|---|
| 0 | 0x57 | pop | 1 | ハード実行 | OK (0xa0000001) |
| 1 | 0x58 | pop2 | 1 | ハード実行 | OK () |
| 2 | 0x59 | dup | 1 | ハード実行 | OK (0xa0000001, 0xb0000002, 0xb0000002) |
| 3 | 0x5A | dup_x1 | 1 | ハード実行 | OK (0xb0000002, 0xa0000001, 0xb0000002) |
| 4 | 0x5B | dup_x2 | 1 | ハード実行 | OK (0xc0000003, 0xa0000001, 0xb0000002, 0xc0000003) |
| 5 | 0x5C | dup2 | 1 | ハード実行 | OK (0xa0000001, 0xb0000002, 0xa0000001, 0xb0000002) |
| 6 | 0x5D | dup2_x1 | 1 | ハード実行 | OK (0xb0000002, 0xc0000003, 0xa0000001, 0xb0000002, 0xc0000003) |
| 7 | 0x5E | dup2_x2 | 1 | ハード実行 | OK (0xc0000003, 0xd0000004, 0xa0000001, 0xb0000002, 0xc0000003, 0xd0000004) |
| 8 | 0x5F | swap | 1 | ハード実行 | OK (0xb0000002, 0xa0000001) |
| 9 | 0x60 | iadd | 1 | ハード実行 | OK (0x33333333) |
| 10 | 0x64 | isub | 1 | ハード実行 | OK (0x11111111) |
| 11 | 0x68 | imul | 1 | ハード実行 | OK (0x00100000) |
| 12 | 0x6C | idiv | 3 | ハンドラ | OK (進入時不変) |
| 13 | 0x70 | irem | 3 | ハンドラ | OK (進入時不変) |
| 14 | 0x74 | ineg | 1 | ハード実行 | OK (0xfffffffb) |
| 15 | 0x78 | ishl | 1 | ハード実行 | OK (0x00000008) |
| 16 | 0x7A | ishr | 1 | ハード実行 | OK (0xfffffffc) |
| 17 | 0x7C | iushr | 1 | ハード実行 | OK (0x7ffffffc) |
| 18 | 0x7E | iand | 1 | ハード実行 | OK (0x0f000f00) |
| 19 | 0x80 | ior | 1 | ハード実行 | OK (0xfff0fff0) |
| 20 | 0x82 | ixor | 1 | ハード実行 | OK (0xf0f0f0f0) |
| 21 | 0x84 | iinc | 1 | ハード実行 | OK () |
| 22 | 0x61 | ladd | 1 | ハード実行 | OK (0x00000001, 0x00000002) |
| 23 | 0x65 | lsub | 1 | ハード実行 | OK (0xffffffff, 0x00000001) |
| 24 | 0x69 | lmul | 1 | ハード実行 | OK (0x0000000c, 0x00000000) |
| 25 | 0x6D | ldiv | 3 | ハンドラ | OK (進入時不変) |
| 26 | 0x71 | lrem | 3 | ハンドラ | OK (進入時不変) |
| 27 | 0x75 | lneg | 1 | ハード実行 | OK (0xffffffff, 0xffffffff) |
| 28 | 0x79 | lshl | 3 | ハンドラ | OK (進入時不変) |
| 29 | 0x7B | lshr | 3 | ハンドラ | OK (進入時不変) |
| 30 | 0x7D | lushr | 3 | ハンドラ | OK (進入時不変) |
| 31 | 0x7F | land | 1 | ハード実行 | OK (0x0f000f00, 0x0f000f00) |
| 32 | 0x81 | lor | 1 | ハード実行 | OK (0xfff0fff0, 0xfff0fff0) |
| 33 | 0x83 | lxor | 1 | ハード実行 | OK (0xf0f0f0f0, 0xf0f0f0f0) |
| 34 | 0x62 | fadd | 3 | ハンドラ | OK (進入時不変) |
| 35 | 0x66 | fsub | 3 | ハンドラ | OK (進入時不変) |
| 36 | 0x6A | fmul | 3 | ハンドラ | OK (進入時不変) |
| 37 | 0x6E | fdiv | 3 | ハンドラ | OK (進入時不変) |
| 38 | 0x72 | frem | 3 | ハンドラ | OK (進入時不変) |
| 39 | 0x76 | fneg | 1 | ハード実行 | OK (0xbf800000) |
| 40 | 0x63 | dadd | 3 | ハンドラ | OK (進入時不変) |
| 41 | 0x67 | dsub | 3 | ハンドラ | OK (進入時不変) |
| 42 | 0x6B | dmul | 3 | ハンドラ | OK (進入時不変) |
| 43 | 0x6F | ddiv | 3 | ハンドラ | OK (進入時不変) |
| 44 | 0x73 | drem | 3 | ハンドラ | OK (進入時不変) |
| 45 | 0x77 | dneg | 3 | ハンドラ | OK (進入時不変) |
| 46 | 0x85 | i2l | 1 | ハード実行 | OK (0xffffffff, 0xffffffff) |
| 47 | 0x86 | i2f | 3 | ハンドラ | OK (進入時不変) |
| 48 | 0x87 | i2d | 3 | ハンドラ | OK (進入時不変) |
| 49 | 0x88 | l2i | 1 | ハード実行 | OK (0x89abcdef) |
| 50 | 0x89 | l2f | 3 | ハンドラ | OK (進入時不変) |
| 51 | 0x8A | l2d | 3 | ハンドラ | OK (進入時不変) |
| 52 | 0x8B | f2i | 3 | ハンドラ | OK (進入時不変) |
| 53 | 0x8C | f2l | 3 | ハンドラ | OK (進入時不変) |
| 54 | 0x8D | f2d | 3 | ハンドラ | OK (進入時不変) |
| 55 | 0x8E | d2i | 3 | ハンドラ | OK (進入時不変) |
| 56 | 0x8F | d2l | 3 | ハンドラ | OK (進入時不変) |
| 57 | 0x90 | d2f | 3 | ハンドラ | OK (進入時不変) |
| 58 | 0x91 | i2b | 1 | ハード実行 | OK (0xffffffff) |
| 59 | 0x92 | i2c | 1 | ハード実行 | OK (0x0000ffff) |
| 60 | 0x93 | i2s | 1 | ハード実行 | OK (0xffff8000) |
| 61 | 0x94 | lcmp | 1 | ハード実行 | OK (0x00000001) |
| 62 | 0x95 | fcmpl | 3 | ハンドラ | OK (進入時不変) |
| 63 | 0x96 | fcmpg | 3 | ハンドラ | OK (進入時不変) |
| 64 | 0x97 | dcmpl | 3 | ハンドラ | OK (進入時不変) |
| 65 | 0x98 | dcmpg | 3 | ハンドラ | OK (進入時不変) |
| 66 | 0x99 | ifeq=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 67 | 0x99 | ifeq=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 68 | 0x9A | ifne=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 69 | 0x9A | ifne=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 70 | 0x9B | iflt=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 71 | 0x9B | iflt=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 72 | 0x9C | ifge=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 73 | 0x9C | ifge=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 74 | 0x9D | ifgt=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 75 | 0x9D | ifgt=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 76 | 0x9E | ifle=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 77 | 0x9E | ifle=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 78 | 0x9F | if_icmpeq=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 79 | 0x9F | if_icmpeq=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 80 | 0xA0 | if_icmpne=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 81 | 0xA0 | if_icmpne=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 82 | 0xA1 | if_icmplt=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 83 | 0xA1 | if_icmplt=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 84 | 0xA2 | if_icmpge=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 85 | 0xA2 | if_icmpge=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 86 | 0xA3 | if_icmpgt=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 87 | 0xA3 | if_icmpgt=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 88 | 0xA4 | if_icmple=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 89 | 0xA4 | if_icmple=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 90 | 0xA5 | if_acmpeq=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 91 | 0xA5 | if_acmpeq=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 92 | 0xA6 | if_acmpne=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 93 | 0xA6 | if_acmpne=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 94 | 0xC6 | ifnull=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 95 | 0xC6 | ifnull=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 96 | 0xC7 | ifnonnull=t | 1 | ハード実行 | OK (分岐成立, S0=3) |
| 97 | 0xC7 | ifnonnull=n | 1 | ハード実行 | OK (不成立, S0=5) |
| 98 | 0xA7 | goto | 1 | ハード実行 | OK (S0=3) |
| 99 | 0xC8 | goto_w | 3 | ハンドラ | OK (進入時不変) |
| 100 | 0xA8 | jsr+ret | 1 | ハード実行 | OK (S0=5, L1=0x00019033=code+3) |
| 101 | 0xC9 | jsr_w+ret | 3 | ハンドラ | OK (進入時不変) |
| 102 | 0xAA | tableswitch=hit | 3 | ハンドラ | OK (進入時不変) |
| 103 | 0xAA | tableswitch=default | 3 | ハンドラ | OK (進入時不変) |
| 104 | 0xAB | lookupswitch=hit | 3 | ハンドラ | OK (進入時不変) |
| 105 | 0xAB | lookupswitch=default | 3 | ハンドラ | OK (進入時不変) |
| 106 | 0xAC | ireturn | 1 | ハード実行 | OK (自身のエントリで捕捉、値 0x2A) |
| 107 | 0xAD | lreturn | 3 | ハンドラ | OK (進入時不変) |
| 108 | 0xAE | freturn | 3 | ハンドラ | OK (進入時不変) |
| 109 | 0xAF | dreturn | 3 | ハンドラ | OK (進入時不変) |
| 110 | 0xB0 | areturn | 3 | ハンドラ | OK (進入時不変) |
| 111 | 0xB1 | return | 3 | ハンドラ | OK (進入時不変) |
| 112 | 0xC4 | wide_iload | 3 | ハンドラ | OK (進入時不変) |
| 113 | 0xC4 | wide_iinc | 3 | ハンドラ | OK (進入時不変) |
| 114 | 0xCA | breakpoint | 3 | ハンドラ | OK (進入時不変) |
| 115 | 0xCB | undef_cb | 3 | ハンドラ | OK (進入時不変) |
| 116 | 0xCC | undef_cc | 3 | ハンドラ | OK (進入時不変) |
| 117 | 0xCD | undef_cd | 3 | ハンドラ | OK (進入時不変) |
| 118 | 0xCE | undef_ce | 3 | ハンドラ | OK (進入時不変) |
| 119 | 0xCF | undef_cf | 3 | ハンドラ | OK (進入時不変) |
| 120 | 0xD0 | undef_d0 | 3 | ハンドラ | OK (進入時不変) |
| 121 | 0xD1 | undef_d1 | 3 | ハンドラ | OK (進入時不変) |
| 122 | 0xD2 | undef_d2 | 3 | ハンドラ | OK (進入時不変) |
| 123 | 0xD3 | undef_d3 | 3 | ハンドラ | OK (進入時不変) |
| 124 | 0xD4 | undef_d4 | 3 | ハンドラ | OK (進入時不変) |
| 125 | 0xD5 | undef_d5 | 3 | ハンドラ | OK (進入時不変) |
| 126 | 0xD6 | undef_d6 | 3 | ハンドラ | OK (進入時不変) |
| 127 | 0xD7 | undef_d7 | 3 | ハンドラ | OK (進入時不変) |
| 128 | 0xD8 | undef_d8 | 3 | ハンドラ | OK (進入時不変) |
| 129 | 0xD9 | undef_d9 | 3 | ハンドラ | OK (進入時不変) |
| 130 | 0xDA | undef_da | 3 | ハンドラ | OK (進入時不変) |
| 131 | 0xDB | undef_db | 3 | ハンドラ | OK (進入時不変) |
| 132 | 0xDC | undef_dc | 3 | ハンドラ | OK (進入時不変) |
| 133 | 0xDD | undef_dd | 3 | ハンドラ | OK (進入時不変) |
| 134 | 0xDE | undef_de | 3 | ハンドラ | OK (進入時不変) |
| 135 | 0xDF | undef_df | 3 | ハンドラ | OK (進入時不変) |
| 136 | 0xE0 | undef_e0 | 3 | ハンドラ | OK (進入時不変) |
| 137 | 0xE1 | undef_e1 | 3 | ハンドラ | OK (進入時不変) |
| 138 | 0xE2 | undef_e2 | 3 | ハンドラ | OK (進入時不変) |
| 139 | 0xE3 | undef_e3 | 3 | ハンドラ | OK (進入時不変) |
| 140 | 0xE4 | undef_e4 | 3 | ハンドラ | OK (進入時不変) |
| 141 | 0xE5 | undef_e5 | 3 | ハンドラ | OK (進入時不変) |
| 142 | 0xE6 | undef_e6 | 3 | ハンドラ | OK (進入時不変) |
| 143 | 0xE7 | undef_e7 | 3 | ハンドラ | OK (進入時不変) |
| 144 | 0xE8 | undef_e8 | 3 | ハンドラ | OK (進入時不変) |
| 145 | 0xE9 | undef_e9 | 3 | ハンドラ | OK (進入時不変) |
| 146 | 0xEA | undef_ea | 3 | ハンドラ | OK (進入時不変) |
| 147 | 0xEB | undef_eb | 3 | ハンドラ | OK (進入時不変) |
| 148 | 0xEC | undef_ec | 3 | ハンドラ | OK (進入時不変) |
| 149 | 0xED | undef_ed | 3 | ハンドラ | OK (進入時不変) |
| 150 | 0xEE | undef_ee | 3 | ハンドラ | OK (進入時不変) |
| 151 | 0xEF | undef_ef | 3 | ハンドラ | OK (進入時不変) |
| 152 | 0xF0 | undef_f0 | 3 | ハンドラ | OK (進入時不変) |
| 153 | 0xF1 | undef_f1 | 3 | ハンドラ | OK (進入時不変) |
| 154 | 0xF2 | undef_f2 | 3 | ハンドラ | OK (進入時不変) |
| 155 | 0xF3 | undef_f3 | 3 | ハンドラ | OK (進入時不変) |
| 156 | 0xF4 | undef_f4 | 3 | ハンドラ | OK (進入時不変) |
| 157 | 0xF5 | undef_f5 | 3 | ハンドラ | OK (進入時不変) |
| 158 | 0xF6 | undef_f6 | 3 | ハンドラ | OK (進入時不変) |
| 159 | 0xF7 | undef_f7 | 3 | ハンドラ | OK (進入時不変) |
| 160 | 0xF8 | undef_f8 | 3 | ハンドラ | OK (進入時不変) |
| 161 | 0xF9 | undef_f9 | 3 | ハンドラ | OK (進入時不変) |
| 162 | 0xFA | undef_fa | 3 | ハンドラ | OK (進入時不変) |
| 163 | 0xFB | undef_fb | 3 | ハンドラ | OK (進入時不変) |
| 164 | 0xFC | undef_fc | 3 | ハンドラ | OK (進入時不変) |
| 165 | 0xFD | undef_fd | 3 | ハンドラ | OK (進入時不変) |
| 166 | 0x6C | idiv#zero | 3 | ハンドラ | OK (進入時不変) |
| 167 | 0x70 | irem#zero | 3 | ハンドラ | OK (進入時不変) |
| 168 | 0x6D | ldiv#zero | 3 | ハンドラ | OK (進入時不変) |
| 169 | 0x12 | ldc#x | 3 | ハンドラ | OK (進入時不変) |
| 170 | 0x13 | ldc_w#x | 3 | ハンドラ | OK (進入時不変) |
| 171 | 0xBC | newarray#x | 3 | ハンドラ | OK (進入時不変) |

D2a path counts: {1: 69, 3: 103}

## 付録B: プローブD2b テスト別結果 (24件)

### D2b: per-test results (24 rows)

| idx | op | name | path | 判定 | 値検証/復号 |
|---|---|---|---|---|---|
| 0 | 0x2E | iaload | 1 | ハード実行 | S0=0x00000503 = パターン word 1027 (アンカー相対 +3 ワード) |
| 1 | 0x2F | laload | 1 | ハード実行 | S=[word 1668 (+4), word 1669 (+5)] |
| 2 | 0x30 | faload | 1 | ハード実行 | S0=0x00000a02 = パターン word 2306 (アンカー相対 +2 ワード) |
| 3 | 0x31 | daload | 1 | ハード実行 | S=[word 2946 (+2), word 2947 (+3)] |
| 4 | 0x32 | aaload | 1 | ハード実行 | S0=0x00000f03 = パターン word 3587 (アンカー相対 +3 ワード) |
| 5 | 0x33 | baload | 1 | ハード実行 | S0=0x00000011 (期待: word 4226 の byte 1 = 0x11 -> 0x00000011) 一致 |
| 6 | 0x33 | baload#sx | 1 | ハード実行 | S0=0x00000000 (期待: word 4227 の byte 3 = 0x00 -> 0x00000000) 一致 |
| 7 | 0x34 | caload | 1 | ハード実行 | S0=0x00000000 (期待: word 4866 の half 1 = 0x0000 -> 0x00000000) 一致 |
| 8 | 0x35 | saload | 1 | ハード実行 | S0=0x00001682 (期待: word 5506 の half 0 = 0x1682 -> 0x00001682) 一致 |
| 9 | 0xBE | arraylength | 1 | ハード実行 | S0=0x00000501 = パターン word 1025 (アンカー相対 +1 ワード) |
| 10 | 0x4F | iastore | 1 | ハード実行 | OK (chk=0x0def5678, spoff=0) |
| 11 | 0x50 | lastore | 1 | ハード実行 | OK (chk=0x89abcdef, spoff=0) |
| 12 | 0x51 | fastore | 1 | ハード実行 | OK (chk=0x40200000, spoff=0) |
| 13 | 0x52 | dastore | 1 | ハード実行 | OK (chk=0x89abcdef, spoff=0) |
| 14 | 0x53 | aastore | 3 | ハンドラ | OK (進入時不変); chk=0x00000f03 (未書込みのパターン値で一致) |
| 15 | 0x54 | bastore | 1 | ハード実行 | OK (chk=0x000011ff, spoff=0) |
| 16 | 0x55 | castore | 1 | ハード実行 | OK (chk=0x56781402, spoff=0) |
| 17 | 0x56 | sastore | 1 | ハード実行 | OK (chk=0xabcd1682, spoff=0) |
| 18 | 0x2E | iaload#null | 6 | 専用エントリ +0x400 | OK (eoff=0x400, r5l=0x8) |
| 19 | 0x33 | baload#null | 6 | 専用エントリ +0x400 | OK (eoff=0x400, r5l=0x8) |
| 20 | 0xBE | arraylength#null | 6 | 専用エントリ +0x400 | OK (eoff=0x400, r5l=0x4) |
| 21 | 0x2E | iaload#oob | 7 | 専用エントリ +0x404 | OK (eoff=0x404, r5l=0x8) |
| 22 | 0x4F | iastore#oob | 7 | 専用エントリ +0x404 | OK (eoff=0x404, r5l=0xc) |
| 23 | 0x53 | aastore#badtype | 3 | ハンドラ | OK (進入時不変); chk=0x00000f02 (未書込みのパターン値で一致) |

D2b path counts: {1: 17, 3: 2, 6: 3, 7: 2}

(プローブD の68件のテスト別結果は親報告書 §14.2 の表を参照。)
