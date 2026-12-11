---
title: コントロール
intro: ノブ、ボタン、画面のヘッダー
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

<!-- github -->
AIで翻訳したページです。英語版：[Controls](../../reference/controls.md)
<!-- /github -->

## コントロール {#controls}

FM-1のノブとボタン、そして画面の上にあるヘッダーです。

## ノブ {#knobs}

<img class="shot" src="../../../img/panel-left.png" width="200" alt="FM-1の左のノブ：MASTERは音量、SELECTはLFOのレート、PRESETSはGesture time、ALGORITHMはMovement。OCT−とOCT+でLFO IとIIの波形を選ぶ">

<img src="../../../img/panel-knobs.png" width="360" alt="FM-1のKNOB 1から4：KNOB 1と2はドローン I、KNOB 3と4はドローン II">

| ノブ | 働き |
|---|---|
| **MASTER** | 音量。約5分の4を超えるとオーバードライブします。音量はほぼそのままで、厚みが増します |
| **SELECT** | LFOのレート。ジェスチャー・キーを押している間は、そのジェスチャーの深さ |
| **ALGORITHM** | Movement：LFOがどれだけ音を動かすか |
| **PRESETS** | Gesture time：ジェスチャーが動く速さ |
| **KNOB 1–4** | ページに表示されているもの。ドローンのページでは、KNOB 1–2がドローン I、KNOB 3–4がドローン II |

## ボタン {#buttons}

<img src="../../../img/panel-buttons.png" width="400" alt="FM-1の12個のボタンと、それぞれが開くページ：FX Space、SEL Fine、ENV Noise、LFO Sends、EDIT Osc、GLO Setup、HOME Drones、SAVE Store、ARP Swell、SEQ Partner、PLAY On/off、REC Loop">

| ボタン | 働き |
|---|---|
| [[HOME]] [[FX]] [[ENV]] [[LFO]] [[EDIT]] [[SEQ]] [[GLO]] [[ARP]] | それぞれのページを、必ず最初のページで開きます：Drones、Space、Noise、LFO sends、Osc、Partner、Setup 1、Swell。もう一度タップすると次のページへ |
| [[PLAY]] | ドローンをフェード・イン、フェード・アウトします |
| [[SAVE]] | サウンドを保存します |
| [[SEL]] | 押している間は細かいステップに。ほかのコントロールと組み合わせて、2つめの働きを呼び出します |
| [[REC]] | 動きを記録し、ループします |
| [[OCT−]] [[OCT+]] | LFO IとLFO IIの波形 |

## 画面のヘッダー {#screen-header}

<img class="shot" src="../../media/r-header-0.png" width="240" alt="画面のヘッダー：左にDRONES 1/2とWASH 61%、右にP6">

| 位置 | 表示 |
|---|---|
| **左** | ページの名前、次に動いているもの：RECかLOOP、押している間か動いている間のジェスチャー、I OUTかII OUT |
| **右** | サウンド：そのバンクとキー（「3.5」「P6 SEANCE」）。動かすと「changed」が付きます（「P6 changed」：どこから始めたか。FM-1の電源を切っても残ります） |

## 補足 {#good-to-know}

### ページと画面 {#pages-and-the-screen}

- **ページのボタンを押したままにすると、のぞけます。**ノブを回して離すと、元のページに戻ります（「let go: DRONES」）。
- **ドローンのページ：**Drones、Pitch、Noise、Noise setup、Osc、Sub · Drive、Partner、LFO sends。どれもドローン Iとドローン IIを
  それぞれの色で表示します。
- **シーンへ移っている途中は、**ヘッダーに行き先が金色で表示され（「→ P3 ETHERSHIP」）、その下で金色の線が満ちていきます。
- **ヘッダーがいっぱいのときは、**少しずつ場所を空けます。ジェスチャーの名前は、%を消す前にまず小さくなります（PITCH MOVESの横の「STUTTER 40%」）。
- **Swellでは、**Swellがオンかどうかを名前の横に表示します（「SWELL on」）。右側は、どのページでも同じくサウンドです。

### ボタン {#buttons}

- **SEL + PLAY**でドローン IIだけ、**HOME + PLAY**でドローン Iだけがフェードします。演奏中はフェード・アウトし、もう一度で
  戻ります。停止中は、そのドローンだけで始まります。これはその場かぎりの操作で、次にPLAYで始めると、ドローンは最後に選んだシーンやプリセットの
  設定どおりに戻ります（Bareではドローン IIが鳴りません）。電源を入れたあとも同じです。停止中はPLAYがゆっくり明滅し、パネルのほかの部分は何も動きません。
- **SAVE**はすぐに保存します（演奏中は約50 ms音量が下がります）。保存していない変更があるときは、ほのかに光ります。
- **SEL**を押していると、ピッチのノブは1セントずつ、カットオフとレゾナンスは0.1ずつになります。押さえているジェスチャーやブレンドを、その深さでキープできるときに光ります。
- **REC：**タップで記録、タップでループ、タップで停止（ノブ、ジェスチャー、シーン、MIDIキーボードのノート）。最大5分で、時間はヘッダーに出ます。[レシピ](../recipes/performing.md#loop)を
  見てください。
- **OCT− / OCT+：**タップで次の波形、[[SEL]] + OCTで前の波形。波形はリストで表示され、LFOは止めたところの波形になります。
  それぞれのライトが、その波に合わせて脈打ちます。

### ノブ {#knobs}

- **どのノブもなめらかに動きます。**ゆっくり回すとなめらかなスイープ、速く回すとより大きく動きます。
- **選択肢のノブ**（タイプ、波形、Tuning、エンジン、パートナーの音程。MIDIクロックでは分割や音符の長さ）は、回している
  あいだノブの上にリストを表示します。選んでいるものが白、その前後がグレーです。手を止めると音が切り替わるので、途中で
  通り過ぎたものは鳴りません。リストは両方向に一周し、似たものどうしが隣に並びます。大きさの順に並ぶもの（音程、
  分割）は端で止まります。黒鍵も同じように表示します（[黒鍵](black-keys.md)）。
- **MASTERでオーバードライブさせると、**ドローンのふくらみと沈みが平らになります。
