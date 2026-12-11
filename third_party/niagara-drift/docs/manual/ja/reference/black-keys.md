---
title: 黒鍵
intro: スイッチと、LFOページでのLFOのルーティング
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

<!-- github -->
AIで翻訳したページです。英語版：[Black keys](../../reference/black-keys.md)
<!-- /github -->

## 黒鍵 {#black-keys}

11個の黒鍵はスイッチで、2組の働きがあります。LFOページ以外のすべてのページではドローンのため、LFOページを開いている間は
LFOのためです。LFO reset（[[D#4]]）とX-mod（[[F#5]]）は、どちらでも同じ働きです。

キーは、選択肢のノブと同じように、設定をノブの上に表示します：その名前、選んでいるものが白、その前後がグレーです。
選択肢がいくつもあるキー（Sub、Filter、X-mod、LFOのキー）は、最初に押すと今の設定を表示するだけで、何も変わりません。
表示されている間にもう一度押すと、次の選択肢に進みます。タップを止めたところで音が切り替わるので、通り過ぎた選択肢は
鳴りません。オン・オフのキーはすぐに切り替わり、新しい状態を表示します。

## ドローンのキー {#drone-keys}

LFOページ以外では、各ドローンに3つのキーがあり、さらに5つが両方のためのキーです。

<img src="../../../img/black-keys-drones.png" width="720" alt="ドローンのための黒鍵：ドローン IはF#3 Partner、G#3 Sub、A#3 Filter。C#4 Pitch lock、D#4 LFO reset。ドローン IIはF#4 Partner、G#4 Sub、A#4 Filter。C#5 Pitch link、D#5 Hard sync、F#5 X-mod">

各ドローン自身のキー：

| スイッチ | ドローン I | ドローン II | 選択肢 |
|---|---|---|---|
| **Partner** | [[F#3]] | [[F#4]] | オンかオフ |
| **Sub** | [[G#3]] | [[G#4]] | −1 oct、−2 oct、⅓、⅕、−3 oct、−4 oct |
| **Filter** | [[A#3]] | [[A#4]] | ローパス、バンドパス、ハイパス（画面ではLP、BP、HP） |

両方のためのキー：

| キー | スイッチ | 働き |
|---|---|---|
| [[C#4]] | **Pitch lock**（画面では「Pitch lock btwn scenes」） | シーンやプリセットでも、ドローンのピッチを保ちます（初期設定はオン）。ピッチのノブはそのまま使えます |
| [[D#4]] | **LFO reset** | LFOをリスタートします。長押しでSwellに同期 |
| [[C#5]] | **Pitch link** | ドローン IIがドローン Iに従います |
| [[D#5]] | **Hard sync** | ドローン IIがドローン Iに同期します |
| [[F#5]] | **X-mod** | クロス・モジュレーションのモード：オフ、**cutoff**（ドローン Iがドローン IIのカットオフを動かす）、**pitch**（ドローンが互いのピッチを曲げる）、**snarl** |

## LFOのキー {#lfo-keys}

[LFOページ](lfo-pages.md)では、各ドローンの4つのキーで、その2つのセンドを設定します。

<img src="../../../img/black-keys-lfo.png" width="720" alt="LFOページの黒鍵：ドローン IはF#3 Pitch LFO、G#3 Pitch to Wave、A#3 Cutoff LFO、C#4 Cutoff to reso。D#4 LFO reset。ドローン IIはF#4、G#4、A#4、C#5で同じ。D#5 FX LFO。F#5 X-mod">

各ドローン自身のキー：

| スイッチ | ドローン I | ドローン II | 選択肢 |
|---|---|---|---|
| **Pitch LFO**（画面ではOsc LFO） | [[F#3]] | [[F#4]] | どのLFOがピッチを動かすか：I、II、または両方 |
| **Pitch to Wave**（Osc to） | [[G#3]] | [[G#4]] | ピッチ・センドが代わりに波形を動かします（エンジンでは「osc」：そのWaveとWidth） |
| **Cutoff LFO**（Filt LFO） | [[A#3]] | [[A#4]] | どのLFOがカットオフを動かすか：I、II、または両方 |
| **Cutoff to reso**（Filt to） | [[C#4]] | [[C#5]] | カットオフ・センドが代わりにレゾナンスを動かします |

そのほか：

| キー | スイッチ | 選択肢 |
|---|---|---|
| [[D#5]] | **FX LFO** | [FX LFO](lfo-pages.md#fx-lfo)でどのLFOがエフェクトを動かすか：I、II、または両方 |
| [[D#4]] · [[F#5]] | **LFO reset**、**X-mod** | ほかのページと同じ |

## 補足 {#good-to-know}

**ライト：**消えていればオフ、点灯していればオン。選択肢がいくつかあるキーは、ライトでどれかを示します：

| キー | 暗く点灯 | 点灯 | 点滅 |
|---|---|---|---|
| **Filter** | ローパス | ハイパス | バンドパス |
| **Sub** | −1 oct | −2、−3、−4 oct | ⅓、⅕ |
| **LFOのキー** | LFO I | LFO II | 両方 |
| **Pitch to Wave**、**Cutoff to reso** | Pitch、Cutoff | Wave、Reso | |
| **X-mod** | | Cutoff | Pitch、Snarl |
| **LFO reset** | | Swellに同期 | |

- **LFOのキーを切り替えると、**画面にキーの名前と選択が出ます（「Osc LFO I」「II」）。何が何を動かして
  いるかはLFO sendsページに描かれます。
- **Pitch lock：**オンでも、ピッチのノブでチューニングできます。ロックはシーンやプリセットでもピッチを保ちます。オンのまま
  最初にシーンやプリセットをタップしたとき、ヒントが出ます：「PITCH LOCKED: [C#4]」。
- **Pitch link：**PitchのKNOB 3で間隔を決めます（「+7 st」）。
- **LFO reset：**0.5秒長押しでLFOをSwellに同期し、もう一度長押しで外れます。Swellがオフのまま同期すると、
  ポップアップに「turn on Swell、[ARP] twice」と出ます。[[ARP]]でSwellページが開き、もう一度タップでオンになります。
- **Osc/Sbがオシレーター側いっぱいのときのSub：**サブは聞こえないので、ポップアップの名前の下に
  「turn up sub、[EDIT] page 2」と出ます。Osc/Sbは[[EDIT]]の2ページ目、Sub · Driveにあります。
- **ドローン IIがエンジンのときのHard sync：**ポップアップに「needs Wave、on drone II」と出ます（シンクが
  曲げるのはWaveオシレーターだけです）。
- **画面が枠で示すキーやボタン**（「needs [F#3]」「[EDIT] page 2」）は、そのメッセージが出ている間、点滅します。
