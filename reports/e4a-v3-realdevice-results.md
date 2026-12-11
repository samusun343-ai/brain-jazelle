# E4a v3 実機結果の判定

作成: 2026-12-07  
対象: JzProbeE4a v3（`reports/e4a-v3-build.md`）の PW-AJ2 実機実行ログ。

## 一次資料

保存先: `results/jzprobe-e4av3-realdevice-2026-12-07/`（アップロードとバイト単位で一致）

| ファイル | sha256 |
|---|---|
| `jze4a_log.txt`（親ログ） | `d774befe098b3a0f49b0859ab0c56cd0048a2623dcf071c52d32aa2c6b82f049` |
| `jze4a_e4a_ok.txt` | `23e1cd7b5eba5b7c9f637fbf5a69571faf047aeade65a1832b73468b2fcc4b18` |
| `jze4a_e4a_null.txt` | `e07b23083b1ae258ef94125b67c7be322dddcf671872abfe81f117d83f55f098` |
| `jze4a_e4a_oob.txt` | `fd749cd38d095c1447089b556ff13aafe5b4aab0f4113ca74561adc711c763db` |

親ログは1セッション分で、3ケース × 2試行 = 6試行を行った。個別子ログ3件は tick が親ログの子と一致する。全子プロセスが終了コード0で終わり、親は `DONE` まで到達した。提出されたログの範囲では、例外・再起動の記録はない。

今回の配列は全ケース共通で、word[0]=0、word[1]=4、word[2]=10、word[3]=20、word[4]=30、word[5]=40 と子ログに明記されている。

## ケース別結果

### e4a_ok — 確定（期待値30を回収）

- attempt 1: idx 260（+0x410、Configuration Invalid）→再試行→idx 172（ireturn）。attempt 2: idx 172 のみ。両試行とも status=0。
- ireturn 進入時は両試行とも `lr(java_pc)=bytecode+3`、r0=0x1E（30）、r1=2、r6=jstack基底+4、`mem[r6-4]=0x1E`（30）だった。
- index 2 で word[4]=30 が返ったため、要素データ開始が word[2] であることが v2 に続いて再現した。

### e4a_null — 確定（+0x400 配送を再現）

- 両試行とも idx 256（+0x400）へ1回ずつ配送され、status=6 で退出した。
- 進入時 `lr(java_pc)=bytecode+2` は iaload の位置と一致する。
- これにより、Jazelle 状態で null 参照に対して iaload を実行すると専用エントリ +0x400 へ配送されることが、v2 と v3 の両方で確認された。

### e4a_oob — 確定（+0x404 配送）

- 両試行とも idx 257（+0x404）へ1回ずつ配送され、status=7 で退出した。ireturn へは進んでいない。
- 進入時 `lr(java_pc)=bytecode+3` は iaload の位置（aload_0=0、bipush 9=1..2、iaload=3）と一致する。
- 進入時レジスタは r0=0x001E0000（配列参照）、r1=9（インデックス）、r4=0x001E0000 だった。r12=0x001E002C は、配列先頭+0x2C、すなわち要素開始オフセット8バイト + index 9×4バイトの計算位置と一致する。
- v2 では word[0]=4、word[1]=10 の配列で index 9 が範囲外にならなかった。v3 では word[1]=4 とした同じ index 9 で +0x404 へ配送された。2回の比較により、範囲検査に使われる長さは word[1] であることが裏付けられた。v3 単独では word[0]=0 でも範囲外になり得るため、この長さ位置の判定は v2 との対照を含めた結論である。

**判定: Jazelle 状態で、長さ4の int 配列に対して範囲外インデックス9で iaload を実行すると、専用エントリ +0x404（idx 257）へ配送されることが AJ2 実機で確定した。**

## CV の振る舞い（本セッション内）

+0x410 を踏んだのは本セッション全体で最初の試行（e4a_ok attempt 1）の1回だけで、残り5試行では再発しなかった。

## E4a の結論

- null 参照の iaload → +0x400（idx 256）: 確定。
- 範囲外インデックスの iaload → +0x404（idx 257）: 確定。
- 正常な iaload はハードウェア実行され、今回の JPR=0x1200 設定では要素データは配列参照から word[2]、長さは word[1] に置くレイアウトで動作した。
