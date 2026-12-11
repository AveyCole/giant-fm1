---
title: NoiseとLife
intro: ENV：各ドローンのノイズとその設定、Feedback、Drift、Character、Age
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

<!-- github -->
AIで翻訳したページです。英語版：[Noise and Life](../../reference/life.md)
<!-- /github -->

## NoiseとLife {#life-and-noise}

各ドローンのノイズ：ホワイトからピンク、またはドローンの音程に合わせた2種類のノイズ。そして、ドローンを生き生きと、使い込んだ音に保つもの。

## ノブ {#knobs}

[[ENV]]でNoiseが開き、もう一度[[ENV]]でNoise setup、さらにもう一度でLifeが開きます。

<img src="../../../img/knobs-life.png" width="520" alt="Noise（各ドローンのノイズと、そのソースのおもな設定）、Noise setup（各ソースのほかの2つの設定）、Life（Feedback、Drift、Character、Age）のKNOB 1から4">

## Noise {#noise}

<img class="shot" src="../../../img/screen-tone.png" width="240" alt="Noiseページ：ドローン Iのフィルタード・ノイズはその音程の上の山として、ドローン IIのパーティクル・ノイズは粒でいっぱいの高い山として表示される">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I noise（+ SEL：ソース） | I color、reso、density | II noise（+ SEL：ソース） | II color、reso、density |

各ドローンにそれぞれのノイズ・ソースがあります。[[SEL]] + KNOB 1 / 3で選びます。Filtered、Particle、White-pinkの
順で、ひと回りして最初に戻ります。プリセットや新しいFM-1のサウンドで、ノイズのないドローンはFilteredになっているので、
ノイズを上げるとFilteredから始まります。

| ソース | 音 | KNOB 2 / 4 |
|---|---|---|
| **Filtered** | ドローンの音程に合わせたレゾナント・フィルターを通したノイズ：空気の音から口笛まで | **Reso**：幅の広い空気の帯（0）から細い口笛（100）へ |
| **Particle** | ドローンの音程のまわりで、ランダムに鳴る小さな共鳴する粒 | **Density**：ときどき鳴る粒（0）から、ざあっという音（100）へ |
| **White-pink** | 音程のないふつうのノイズ：ヒスからランブルまで | **Color**：ホワイト（左）からピンク（右）へ |

| ノブ | 働き |
|---|---|
| **Noise** | オシレーターと並べて鳴らすノイズの量：100でノコギリ波と同じレベル。100を超えると、ドローンのオシレーター、パートナー、サブが消えていき、200ではノイズだけが鳴ります（数字の下に「only」） |

## Noise setup {#noise-setup}

<img class="shot" src="../../../img/screen-noise2.png" width="240" alt="Noise setupページ：各ドローンのノイズが、note、+1、+2、+3と書かれた線の上に表示される。ドローン Iはフィルターの山、ドローン IIはひとつひとつの粒">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| I clockまたはring | I filterまたはscatter | II clockまたはring | II filterまたはscatter |

| ノブ | 働き |
|---|---|
| **Clock**（Filtered） | ノイズ自身のレート：高いとなめらか。下げるとざらついていきます |
| **Filter**（Filtered） | フィルターの形：ローパス（左）、バンドパス（中央）、ハイパス（右） |
| **Ring**（Particle） | 粒ひとつひとつの響き：タップ（左）から長いピン（右）へ |
| **Scatter**（Particle） | 粒の音程が、もとの音程のまわりにどれだけ広がるか：すべてその音程の上（0）から上下4オクターブ（100）まで |
| **Octave**（[[SEL]] + KNOB 1 / 3） | FilteredとParticleの位置：ドローンの音程、またはその1、2、3オクターブ上（最初は+1） |

White-pinkは音程がなく、ここで設定するものはありません。そのドローンの側には「white-pink: no setup」と表示されます。

## Life {#life}

<img class="shot" src="../../../img/screen-life.png" width="240" alt="Lifeページ：4つのノブの上に、フィードバックの輪、炎、手描きの波形、すり減った波形">

| KNOB 1 | KNOB 2 | KNOB 3 | KNOB 4 |
|---|---|---|---|
| Feedback | Drift | Character | Age |

| ノブ | 働き |
|---|---|
| **Feedback**（画面ではFeedbk） | ディレイとリバーブを通った最終的な音を、ドローンに戻します。共鳴して厚みの増す音色。約70を超えると、ひとりでに歌い出します |
| **Drift** | ゆっくりしたランダムなモジュレーション：各ドローンのピッチ、カットオフ、波形、レベル、パートナーのデチューンが、設定した値のまわりをさまよいます。0ではすべて止まります |
| **Character**（画面ではChar.） | オシレーターを、クリーンからビンテージへ：やわらかいエッジ、曲がったノコギリ波、わずかなピッチの揺らぎ |
| **Age** | 古いテープのような劣化：暗くなり、少しヒスが乗り、ゆっくりしたワウ・フラッター |

## 補足 {#good-to-know}

- **Feedback**のループはドローン Iのピッチに合わせてあるので、たいていはドローン Iの倍音の上で鳴ります。レゾナンスが高いと、
  かわりにフィルターのピークで歌うこともあります。歌い出しても、音の大きさはほぼ変わりません。
- **Age**は約20秒かけてかかり、同じくらいゆっくり抜けていきます。Characterはオシレーター自身の劣化、Ageはテープの劣化です。
- **ノイズの通り道：**white-pinkはドローンのフィルターを通るので、カットオフ、レゾナンス、フィルターのLFOに従います。
  FilteredとParticleはフィルターの後に入ります。それぞれ自分のフィルターやリングを持っているので、カットオフを下げても
  隠れません。LFOは各ドローンのノイズ・センド（LFO sends、[[SEL]] + KNOB 2 / 4）でこの2つに届き、FilteredのClockか
  ParticleのDensityを動かします。絵も一緒に動きます（[LFO sends](lfo-pages.md#lfo-sends)）。どちらもドローンのピッチに、そのLFOとDriftも含めて従います：音程を変えると一緒に動きます。
- **サウンドはノイズも覚えています：**各ドローンのソース、その設定、オクターブは、サウンドと一緒にシーンにも
  Presetsにも保存されます。手で選んだソースは0.5秒かけて、シーンのソースはScene timeの半分をかけて入れ替わります。
- **画面の絵：**Lifeでは、Feedbackは輪（歌い出すと外側が赤に）、Driftは炎、Characterは手描きになっていく波形、Ageは
  すり減ったノコギリ波。Noiseでは、各ドローンのノイズを、ドローンの音程の1オクターブ下から4オクターブ上までの
  ピッチに沿って、聞こえる音量の高さで（Noise 0では何もありません）表示し、white-pinkはドローンのフィルターで削ります。
  FilteredのResoは山から立ち上がるピークです。Particleの粒は点です。Noise setupでは、各ノイズ自身の形を、note、+1、
  +2、+3オクターブと書かれた線の上に、Noiseと同じ高さで表示します（Noise 0ではグレー）。Particleの粒はひとつずつ描かれ、
  現れては消えます。
