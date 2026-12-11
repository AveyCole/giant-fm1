---
title: ヘルプ
intro: インストール、元に戻す、トラブル、フィードバック
description: Niagara Driftのヘルプ：インストールとアップデート、インストールが通らないとき、音のトラブル、バックアップ、M-VAVEのファームウェアに戻す、フィードバック。
---

<!-- SPDX-License-Identifier: GPL-3.0-only -->

<!-- github -->
AIで翻訳したページです。英語版：[Help](../help.md)
<!-- /github -->

起きていることを選んでください。

<ul class="doors">
<li><a href="#installing-and-updating"><img class="ic" src="../../../web/manual/icons/download-simple.svg" alt="" width="24" height="24"><small>入手する</small><br><b>インストールとアップデート</b><br><span>Webインストーラー、ケーブル、サウンドを残す</span></a></li>
<li><a href="#an-install-doesn-t-take"><img class="ic" src="../../../web/manual/icons/lifebuoy.svg" alt="" width="24" height="24"><small>困ったとき</small><br><b>インストールが通らない</b><br><span>何も変わらない、エラー、止まったインストール</span></a></li>
<li><a href="#an-fm-1-that-won-t-start"><img class="ic" src="../../../web/manual/icons/arrows-clockwise.svg" alt="" width="24" height="24"><small>起動しない</small><br><b>FM-1が起動しない</b><br><span>暗い画面、セーフ・モード、アップデート・モード</span></a></li>
<li><a href="#sound-and-playing"><img class="ic" src="../../../web/manual/icons/speaker-high.svg" alt="" width="24" height="24"><small>演奏中に</small><br><b>音がおかしい</b><br><span>ドローンが鳴らない、音が飛ぶ、値がグレー、低音が出ない</span></a></li>
<li><a href="#backups"><img class="ic" src="../../../web/manual/icons/floppy-disk.svg" alt="" width="24" height="24"><small>あなたのサウンド</small><br><b>バックアップ</b><br><span>サウンドとシーンの保存と復元</span></a></li>
<li><a href="#going-back-or-to-another-firmware"><img class="ic" src="../../../web/manual/icons/arrows-left-right.svg" alt="" width="24" height="24"><small>やめるとき</small><br><b>元に戻す、または別のファームウェアへ</b><br><span>まずM-VAVEのファームウェアへ、それから他のものへ</span></a></li>
<li><a href="#send-feedback"><img class="ic" src="../../../web/manual/icons/flag.svg" alt="" width="24" height="24"><small>アイデア、ご意見、不具合</small><br><b>フィードバック</b><br><span>ほしい機能、感想、うまくいかなかったこと</span></a></li>
</ul>

## インストールとアップデート {#installing-and-updating}

| したいこと | 方法 |
|---|---|
| **インストール** | ChromeまたはEdgeで[Webインストーラー](https://evanyerburgh.github.io/niagara-drift/ja/install/)を開き、USBデータ・ケーブルでFM-1をパソコンに直接つなぎます |
| **アップデート** | インストーラーをもう一度実行します。サウンドとシーンはそのまま残ります（そのバージョンの[変更履歴](changes.md)に別の記載がある場合を除く） |

ファームウェアのインストールは自己責任で行ってください。

## インストールが通らない {#an-install-doesn-t-take}

FM-1がパッケージ全体を確認するまでは何も書き込まれないので、やり直しても安全です。次の順に試してください。

1. USBデータ・ケーブルでパソコンに直接つなぎ、MIDIを使う他のアプリ（DAW、M-UPGRADE）を閉じ、ケーブルを差し直して、
   もう一度試します。
2. 0.2や別のファームウェアから戻すときに何も書き込まれなかった場合：M-VAVEのもう一方のファイル（V16またはV15）を選びます。
   FM-1が受け付けるのは、すでに入っているブートローダーに合うバージョンだけです。0.2.1以降のNiagara Driftはどちらも受け付けます。
3. それでも直らない場合：[[OCT−]]と[[OCT+]]を5秒間押し続けます。画面に「UPDATE MODE IN」とカウントダウンが出て、FM-1はチップのアップデート・モードに入ります。
   このモードはどのファームウェアにも邪魔されません。[M-Flasher](https://github.com/jvitkauskas/m-flasher)
   （Windows、Mac、Linux）でM-VAVEのファームウェアに戻せます。インストール・ページの「インストールがうまくいかない？」に
   各手順があります。FM-1がまったく起動しない場合は[下](#an-fm-1-that-won-t-start)を見てください。

> **0.2を入れた新しいFM-1** 0.2までのNiagara Driftは、新しいFM-1の一部に使われているメモリー・チップを認識できず、
> 保存ができず、インストールも受け付けませんでした。そのFM-1で0.2を使っている場合は、手順3で抜け出してください。
> 0.2.1からは標準的なチップをすべて受け付けます：新しいUC25HQ80（ID B36014）と、最初のPuya P25Q80（856014）。

## FM-1が起動しない {#an-fm-1-that-won-t-start}

FM-1のチップには、どのファームウェアにも上書きされないアップデート・モードがあります。そのため、起動しないFM-1も、
ほとんどの場合は元に戻せます。

1. 電源を切って入れ直します。2回続けて起動に失敗すると、Niagara Driftはセーフ・モード（音は出ず、USBは使える）で
   立ち上がります。[インストール・ページ](https://evanyerburgh.github.io/niagara-drift/ja/install/)を開いてもう一度
   インストールするか、M-VAVEのファームウェアに戻します。4回続けて失敗すると、自動的にチップのアップデート・モードに入ります。
2. それでも画面が暗いまま：無料でオープンソースのガイド[Unbrick my FM-1](https://quixotic7.github.io/MvaveFM1Unbricker/)
   （英語）に従います。画面に何が出ているかをたずね、Windows、Mac、Linuxそれぞれの手順を示します。
   このガイドでは、アップデート・モードをレスキュー・モード（rescue mode）と呼んでいます。そのツールは、
   書き込む前にFM-1全体をバックアップします。

> **補足** 別のファームウェアを試す前に、[M-Flasher](https://github.com/jvitkauskas/m-flasher/releases/latest)で
> FM-1全体をバックアップしておけば、あとでファームウェア、サウンド、設定をすべて戻せます。MacやLinuxでは、Niagara Driftの
> ソースコードにあるスクリプトでも、ターミナルからM-VAVEのファームウェアに戻せます（[BUILDING.md](../../../BUILDING.md#install)、英語）。

## 音がおかしい {#sound-and-playing}

| 起きていること | すること |
|---|---|
| **何も聞こえない** | [[PLAY]]を押します：ドローンがフェード・インします（止まっているときはPLAYがゆっくり明滅）。次にMASTERを上げ、Dronesページで各ドローンのレベル（KNOB 1とKNOB 3）を上げます |
| **ドローン IIが鳴らなくなった。**[ヘッダー](reference/controls.md#screen-header)にII OUTと表示 | [[SEL]] + [[PLAY]]で戻ります |
| **ドローン Iが鳴らなくなった。**ヘッダーにI OUTと表示 | [[HOME]] + [[PLAY]]で戻ります |
| **シーンを選ぶ前の音に戻したい** | [[SEL]] + [[SAVE]]で戻ります。もう一度押すと先に進みます |
| **ドローン IIが勝手に別の音に飛ぶ** | Wanderです：Pitch movesページ（[[SEQ]]を2回、KNOB 3）で0にします |
| **ノブの値がグレー** | 今の設定では聞こえない値です。理由は画面に出ます（"needs sqr"、"needs [[F#3]]"、Movementが0%） |
| **スピーカーで低音が出ない** | スピーカーは一番低い音を出せず、クリック音になります：ヘッドホンで聴いてください |
| **プリセットが本来のピッチで鳴らない** | Pitch lock（[[C#4]]）が今のピッチを保っています：オフにします |

## バックアップ {#backups}

| いつ | 何が起きるか |
|---|---|
| Niagara Driftの上に**インストールするたび** | どちらのインストーラーも、サウンド、シーン、設定をファイルに保存します：Webインストーラーはダウンロード・フォルダーに（元に戻すこともできます）、ターミナル版は`~/niagara-drift-backups/`に |
| **いつでも** | Webインストーラーの「[サウンドをバックアップする](https://evanyerburgh.github.io/niagara-drift/ja/install/#backup)」で保存や復元ができます。`python3 tools/fm1_install.py --backup`と`--restore FILE`も同じで、互いのファイルを読めます |
| **別のファームウェアを試すとき** | 先にインストール・ページでバックアップします（他のファームウェアのツールではNiagara Driftのサウンドを保存できません）。戻ってきたら、Niagara Driftをインストールしてから、同じカードでファイルを戻します。[M-Flasher](https://github.com/jvitkauskas/m-flasher/releases/latest)なら、何が入っていてもFM-1全体をバックアップできます |
| **別のFM-1へ** | バックアップにはノブのキャリブレーション（FM-1ごとのもの）が含まれないので、別のFM-1にも入れられます |

### 復元は安全です {#restoring-is-safe}

<img class="shot" src="../media/r-help-0.png" width="240" alt="Dronesページの上にRESTORE FROM USB?と表示されたFM-1">

1. バックアップ全体がまずFM-1に送られて確認されます。この時点では何も変わりません。壊れたファイルは、
   書き込む前に拒否されます。
2. FM-1が**RESTORE FROM USB?**とたずねます：[[SEL]]で復元します。[[HOME]]を押すか、どちらも押さずに1分たつと、
   今のままになります。
3. サウンドとシーンは、すべて一度に変わるか、まったく変わらないかのどちらかです。途中で電源が切れても、
   次に電源を入れたときに完了します。

## 元に戻す、または別のファームウェアへ {#going-back-or-to-another-firmware}

| 行き先 | 方法 |
|---|---|
| **M-VAVEのファームウェア** | インストーラーの「M-VAVEのファームウェアに戻す」が、同じケーブルでV16またはV15を書き戻します。M-VAVEのアップデーターM-UPGRADE（[m-vave.com/download](https://www.m-vave.com/download)）も使えます |
| **別のファームウェア** | ほとんどはM-VAVEのファームウェアからのインストールが前提です：先に戻してから、インストールしてください |

> **セーフ・モード** Niagara Driftが2回続けて起動に失敗すると、音は出ずUSBが使える状態で立ち上がり、
> インストーラーはそのまま使えます。

## フィードバック {#send-feedback}

アイデア、要望、気に入ったところや気に入らないところ、うまくいかなかったこと：ここから送ってください。アカウントは不要です。
日本語で大丈夫です。GitHubのアカウントがあれば、[Issue](https://github.com/evanyerburgh/niagara-drift/issues)を開くこともできます。

<form class="feedback" action="https://formspree.io/f/xppdwkel" method="POST">
<label>メッセージ<textarea name="Message" rows="5" required placeholder="アイデア、感想、うまくいかなかったこと（不具合の場合は、起動画面のバージョンがあると助かります）"></textarea></label>
<label>メール・アドレス <small>任意。返事がほしい場合のみ</small><input type="email" name="email" autocomplete="email"></label>
<input type="text" name="_gotcha" class="gotcha" tabindex="-1" autocomplete="off" aria-hidden="true">
<p class="sent-note">一緒に送られるもの：このページのアドレスと、ブラウザーの名前。</p>
<button type="submit">送信</button>
<p class="feedback-status" role="status"></p>
</form>
