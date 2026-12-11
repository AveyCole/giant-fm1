---
title: OscとSub · Drive
intro: EDIT：各ドローンのエンジンと波形、サブ、ドライブ
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

<!-- github -->
AIで翻訳したページです。英語版：[Osc and Sub · Drive](../../reference/osc.md)
<!-- /github -->

## OscとSub · Drive {#osc-and-sub-drive}

各ドローンのエンジンと波形、サブ・オシレーター、ドライブです。

## ノブ {#knobs}

[[EDIT]]でOscが開き、もう一度[[EDIT]]でSub · Driveが開きます。KNOB 1–2がドローン I、KNOB 3–4がドローン IIです。

<img src="../../../img/knobs-osc.png" width="520" alt="Osc（Wave、幅）とSub · Drive（オシレーター／サブ、ドライブ）のKNOB 1から4。KNOB 1と2がドローン I、KNOB 3と4がドローン II">

## Osc {#osc}

<img class="shot" src="../../../img/screen-osc.png" width="240" alt="Oscページ：ドローン IはWave、ノコギリ波と矩形波の間の波形。ドローン IIはSwarmエンジン、聞こえているとおりの波形と、SELのScatter 50">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I Wave（+ SEL：エンジン） | I Width（+ SEL：Harmonics） | II Wave（+ SEL：エンジン） | II Width（+ SEL：Harmonics） |

| ノブ | 働き |
|---|---|
| **Wave** | サイン波 → 三角波 → ノコギリ波 → 矩形波となめらかに変えます |
| **Width** | 矩形波のパルス幅 |
| **エンジン** | [[SEL]]を押しながらWaveを回します。Wave、またはMutable Instruments Plaitsの6つのエンジンのひとつ |
| **Harmonics** | [[SEL]]を押しながらWidthを回します。エンジンの3つめのコントロールで、働きに合わせた名前で表示されます |

### エンジン {#engines}

各ドローンは、Waveか6つのエンジンのひとつを鳴らします。エンジンでは、WaveとWidthがその2つの主なコントロールになり、
ノブの表示もその名前に変わります。

| エンジン | Wave | Width | Harmonics（+ SEL） | 音 |
|---|---|---|---|---|
| **Analog** | Square | Saw | Detune | アナログ風の2つの波形。パルスからシンクまで |
| **Wavetable** | Row | Column | Bank | グリッドから選ぶ波形。4つのバンクをなめらかに移り、その後は段階的に切り替わります |
| **Additive** | Peak | Shape | Spread | オルガンのように重なった倍音。いちばん大きな倍音が動きます |
| **Formant** | Freq | Shape | Ratio | 2つのフォルマント。母音のような音 |
| **String machine** | Tone | Voice | Chord | 和音を弾くストリングス・アンサンブル。ストリングスからオルガンまで |
| **Swarm** | Density | Overlap | Scatter | 音程のまわりの8つのノコギリ波。コーラスからうなる雲まで |

どのエンジンもWaveとほぼ同じ音量で鳴ります。切り替えたり回したりすると、音量よりも音そのものが
変わります。初めて選んだエンジンはそれに合った設定から始まり、もう一度選ぶと離れたときの設定で戻ります。
ドローンごとに覚えていて、FM-1の電源を切るまで保たれます。

LFOは両方を動かします。ドローンのピッチ・センドを波形に切り替えると（LFOページの[[G#3]]、[[G#4]]）、Waveと、
そこから4分の1周期ずれたWidthが動き、2つが円を描きます（WavetableではRowとColumnがグリッドを巡り、Additiveではピークが
スイープしながら形を変えます）。LFOページではこれを「osc」と表示します。Harmonicsは段階的に切り替わるので、設定した
ところから動きません。

## Sub · Drive {#sub-drive}

<img class="shot" src="../../../img/screen-source.png" width="240" alt="Sub · Driveページ：ドライブで形を変えた、各ドローンのオシレーターとサブの帯、そしてサブのオクターブ">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I Osc/Sb（+ SEL：サブの波形） | I Drive | II Osc/Sb（+ SEL：サブの波形） | II Drive |

| ノブ | 働き |
|---|---|
| **Osc/Sb** | オシレーターとサブをクロスフェードします |
| **サブの波形** | [[SEL]]を押しながらOsc/Sbを回します。Sine、Triangle、Saw、Square |
| **Drive** | ドローンをフィルターに強く送り込み、歪ませます |

### サブのオクターブ {#sub-octave}

黒鍵を押すたびに、各ドローンのサブがオクターブやサブハーモニックに順に切り替わります。ドローン Iは[[G#3]]、ドローン IIは[[G#4]]。

<img src="../../../img/black-keys-sub.png" width="560" alt="2つのサブのキーを示した黒鍵：ドローン IはG#3、ドローン IIはG#4">

## 補足 {#good-to-know}

- **エンジンの選び方：**ノブの上のSELの枠が場所を示します。KNOB 1 / 3の上に「eng」、KNOB 2 / 4の上にHarmonicsとその値が表示されます。回すとエンジンがノブの上にリストで表示され、手を止めたところのエンジンが1秒かけてフェードインして鳴り始めます。途中で通り過ぎたエンジンは
  鳴りません。エンジンは離れたときの設定で戻り、Waveも同じです。FM-1の電源を切るまで保たれます。エンジンとその設定は、
  サウンドと各シーンに保存されます。
- **String machineの和音**は、弦と同じようにTuningの音にそろいます。Justでは純正の長3度になります。
- **エンジンはFM-1の2つめのコアで動きます**（弦と同じ）。1つのコアで起動したFM-1では、ドローンはWaveで鳴ります。
- **エンジンでも、パートナーとサブはそのまま**で、その後ろ（ノイズ、フィルター、ドライブ、LFO、Swell）もすべて使えます。
  LFOの波形への送りはエンジンのWaveとWidthを4分の1周期ずらして動かします（LFOページでは「→ osc」）：
  [エンジン](#engines)。
- **ハードシンク、クロスFM、Snarl**はWaveオシレーターそのものを曲げます。エンジンではパートナーとサブにだけ届き、シンクの
  ポップアップには「needs Wave、on drone II」と表示されます。
- **サイン波と三角波は**少し大きめにしてあるので、小さなスピーカーでもよく聞こえます。
- **Widthには、波形に矩形波が必要です。**ないときはグレー表示になり、「needs sqr」と出ます。
- **サブのオクターブ**は、各ドローンの名前の横に表示されます（「-1 oct」）：−1、−2、⅓、⅕、−3、−4。
- **サブの波形：**Sineはヘッドホンでいちばん深く、小さなスピーカーではいちばん聞こえにくくなります。Sawはいちばん明るい音です。
  切り替えるとなめらかに移り変わります。
- **画面の絵：**Oscでは各ドローンのエンジンの名前と波形。Waveでは、WaveとWidthが作る形の波形が流れていき、エンジンでは聞こえているとおりの波形です。Sub · Driveでは、各ドローンのオシレーターとサブの帯が、その割合の大きさで、
  ドライブで形を変えて表示されます。
