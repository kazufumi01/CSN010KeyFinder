# CSN010 Key Finder

Composition Study Note 010 Key Finder — 曲のキー（トニックと長調／短調）を聴いて当てる練習プラグイン。AU / VST3 / Standalone（Mac・Windows。Windows は実機未検証）。無料配布中（GitHub Releases）。

- 内蔵の問題メロディ16曲（移調して出題）、または DAW のトラックの音を解析してキーを推定
- 6つの判別方法（ホームノート／最後の音／ドローン／スケール／長調か短調か／間違えやすいキー）をヒントとして順に開く
- ビルド：`./build.sh`（Universal）／`./build.sh --native`
- テスト：`bash test/run.sh`
- 設計：SPEC.md ／ 引き継ぎ：HANDOFF.md
