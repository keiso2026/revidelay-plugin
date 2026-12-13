# ReviDelay

Three-tap vocal delay (Left / Center / Right) with tempo sync, in-loop filters, ducking and modulation, designed for send use.

- ON/OFF with a ~40 ms crossfade (DSP keeps running while bypassed)
- Left / Center / Right taps, each with ON/OFF, time (ms or tempo-synced division) and level
- One Feedback knob, in-loop HPF/LPF (repeats darken progressively)
- Duck (wet dips while you sing, tail blooms in the gaps) and Mod (0.3 Hz stereo widening)
- Mix defaults to 100% for send/aux use; mono or stereo in, stereo out, zero latency
- 20 factory presets, user preset save/delete
  ("User: <name>"), A/B comparison with A->B copy (persisted in the
  DAW project)

Formats: VST3 / AU / Standalone (JUCE 8.0.10).
Minimum macOS: Intel 10.13 or later / Apple Silicon 11 or later
(deployment target 10.13, verified with vtool after a Mac build).

Status: v1.0.0 source implemented and verified locally on Linux (DSP + editor sequence tests, UI capture). GitHub upload and the Mac build wait for the user's instruction; DAW check pending. See SPEC.md and PROGRESS.md.

## 手順

### 1. Actions でビルドを実行する

- ファイルをアップロード（main ブランチへの push）すると自動でビルドが始まります
- 手動実行は、リポジトリの **Actions** タブ →「Build macOS plugin」→「Run workflow」

### 2. 成果物をダウンロードする

1. Actions タブで完了した実行（run）を開きます
2. ページ下部の **Artifacts** から `ReviDelay-macOS` をダウンロードします（要GitHubログイン）
3. zip を展開すると、中に次の2つが入っています
   - `ReviDelay.vst3`
   - `ReviDelay.component`

### 3. Mac にインストールする

| ファイル | コピー先 |
|---|---|
| `ReviDelay.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `ReviDelay.component` | `~/Library/Audio/Plug-Ins/Components/` |

すでに古い版が入っている場合は、先に古い版を削除してからコピーしてください。

### 4. 隔離属性を外す（未署名ビルドのため必要）

そのままコピー＆ペーストで使えます。

```sh
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"ReviDelay.vst3"
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/"ReviDelay.component"
```


#### 毎回コマンドを入力しなくて済む方法（Automator のフォルダアクション）

一度設定しておくと、プラグインをコピー先フォルダへ入れた時点で隔離属性が自動で外れるので、上のコマンドを毎回入力しなくて済みます。

1. Automator を起動し、新規書類で「フォルダアクション」を選びます
2. 画面上部で、対象フォルダに `~/Library/Audio/Plug-Ins/VST3` を指定します
3. 左側のライブラリから「シェルスクリプトを実行」を右側へドラッグします
4. シェルは `/bin/bash`、**入力の引き渡し方法は「引数として」に変更**します（「stdinへ」のままだとファイル名が渡らず、動きません）
5. スクリプト欄に次を貼り付けます

```sh
for f in "$@"
do
    case "$f" in
        *.vst3|*.component)
            xattr -dr com.apple.quarantine "$f"
            ;;
    esac
done
```

6. 名前を付けて保存します（例：`VST3検疫解除`）
7. AU（`.component`）も使う場合は、対象フォルダを `~/Library/Audio/Plug-Ins/Components` にした同じフォルダアクションをもう1つ作ります

注意：このフォルダへ入れた `.vst3` / `.component` は、出所を問わず自動で隔離属性が外れます。自分でビルドしたものや、信頼できる入手先のものだけを入れてください。DAW で認識されないときは、上のコマンドを手動で実行してください。

### 5. DAW で確認する

1. Studio One などの DAW を起動します（起動時にスキャンされます）。すでに起動していた場合はプラグインの再スキャンを実行してください
2. エフェクト一覧に **ReviDelay**（keiso 製）が表示されれば成功です
3. ボーカルを送るAUX（センド）に挿し、プリセット（Vocal Slap / Dotted Eighth Vocal / Ducking Quarter など）を切り替えて、タップのON/OFF・Sync/MS切替・Duck・Modの効きと、プリセット再選択で値が戻ることを確認してください

## Changelog

### v1.0.0

- First release: 3-tap (Left/Center/Right) vocal delay, per-tap ms/tempo-sync times and levels, common feedback with in-loop HPF/LPF, Duck and Mod, 20 vocal-first factory presets.

## Licence

AGPLv3. See LICENSE.
