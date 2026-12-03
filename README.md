# Darkest Hour 日本語化パッチ

「Darkest Hour: A Hearts of Iron Game」の Steam 版（1.05.2）を日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。
開発元・販売元とは関係ありません。

DH 1.05.1 用に作られた有志の和訳「JPN1051_classic_a02」（クラシック α02）を、日本語を表示する DLL と、Steam 版 1.05.2 に合わせる差分ファイルといっしょに配布しています。

- Steam のストアページ: https://store.steampowered.com/app/73170/
- サイト（紹介・入れ方）: https://higesho.github.io/darkesthour-ja/
- ダウンロード: [リリース](https://github.com/higesho/darkesthour-ja/releases/latest) の `DarkestHour_JP.zip`
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 入れ方

1. ゲームのフォルダ（`Darkest Hour.exe` があるフォルダ）を開きます。
2. `DarkestHour_JP.zip` の中の `winmm.dll` と、`JPN1051_classic_a02`・`JPN1052_diff` の 2 つのフォルダを、フォルダごとそこへ置きます。
3. いつもどおり Steam から起動します。

ゲームのファイルは何も書き換えません。ゲームが文章などのファイルを読むとき、`winmm.dll` が和訳のフォルダ（`JPN1052_diff` → `JPN1051_classic_a02` の順）にある同じ名前のファイルを代わりに読ませます。
外すときは `winmm.dll` を消せば英語に戻ります。訳文は和訳のフォルダのファイルにあるので、書き換えればそのまま画面に出ます。

確認した版: Steam 版 1.05.2（KVZZ）

## ご意見・不具合の報告

表示の不具合などに気づいたら、Issues で教えてください。

## クレジット・権利

- 和訳: 「JPN1051_classic_a02」（DH 1.05.1 用 和訳 クラシック α02）の訳者の皆さん。クレジットは配布物の `JPN1051_classic_a02\Documents\Guides\Manual\Credit.txt` にあります。
- 日本語の表示に BIZ UDGothic（Copyright 2022 The BIZ UDGothic Project Authors、SIL Open Font License 1.1）、東雲フォント（The Electronic Font Open Laboratory、パブリックドメイン）、美咲フォント（Copyright(C) 2002-2021 Num Kadoma）を使っています。
- Darkest Hour の権利は原作の権利者にあります。ゲームの画像・文章・データの権利は原作の権利者にあります。
- このリポジトリの自作のプログラム（`src/`）は MIT License です。
