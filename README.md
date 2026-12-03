# Darkest Hour 日本語化パッチ

「Darkest Hour: A Hearts of Iron Game」の Steam 版（1.05.2）を日本語で遊べるようにする、非公式のファンメイド日本語化パッチです。
開発元・販売元とは関係ありません。

DH 1.05.1 用に作られた有志の和訳「JPN1051_classic_a02」（クラシック α02）を、日本語を表示する DLL と、Steam 版 1.05.2 に合わせる差分ファイルといっしょに配布しています。

- Steam のストアページ: https://store.steampowered.com/app/73170/
- サイト（紹介・入れ方）: https://higesho.github.io/darkesthour-ja/
- ダウンロード: [リリース](https://github.com/higesho/darkesthour-ja/releases/latest) の `DarkestHour_JP.zip`
- 日本語化プロジェクトの一覧: https://higesho.github.io/ja/

## 入れ方

1. `DarkestHour_JP.zip` の中の `JPN1051_classic_a02\Darkest Hour` の中身を、ゲームのフォルダ（`Darkest Hour.exe` があるフォルダ）へ上書きコピーします。
2. `JPN1052_diff\Darkest Hour` の中身を、同じくゲームのフォルダへ上書きコピーします（必ず 1 の後）。
3. `winmm.dll` をゲームのフォルダに置きます。
4. いつもどおり Steam から起動します。

外すときは、`winmm.dll` を消してから、Steam の「ゲームファイルの整合性を確認」で英語のファイルに戻します。

確認した版: Steam 版 1.05.2（KVZZ）

## ご意見・不具合の報告

表示の不具合などに気づいたら、Issues で教えてください。

## クレジット・権利

- 和訳: 「JPN1051_classic_a02」（DH 1.05.1 用 和訳 クラシック α02）の訳者の皆さん。クレジットは配布物の `JPN1051_classic_a02\Documents\Guides\Manual\Credit.txt` にあります。
- 日本語の表示に BIZ UDGothic（Copyright 2022 The BIZ UDGothic Project Authors、SIL Open Font License 1.1）、東雲フォント（The Electronic Font Open Laboratory、パブリックドメイン）、美咲フォント（Copyright(C) 2002-2021 Num Kadoma）を使っています。
- Darkest Hour の権利は原作の権利者にあります。ゲームの画像・文章・データの権利は原作の権利者にあります。
- このリポジトリの自作のプログラム（`src/`）は MIT License です。
