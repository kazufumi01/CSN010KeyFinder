#!/bin/zsh
# handoff.sh — HANDOFF.md の自動スナップショット欄（直近3件保持）を更新する（0トークン・AI不要）。
# 使い方:
#   ./scripts/handoff.sh                  # 即時スナップショット更新
#   ./scripts/handoff.sh --if-changed     # Source/CMake等がHANDOFF.mdより新しい時のみ更新
#   ./scripts/handoff.sh --quiet          # 標準出力を出さない（フック用）

set -e

QUIET=0
IF_CHANGED=0
for arg in "$@"; do
  case "$arg" in
    --quiet|-q) QUIET=1 ;;
    --if-changed) IF_CHANGED=1 ;;
  esac
done

# サンドボックス内でも動くよう Xcode 同梱 git を優先フォールバック
GIT_BIN="git"
if [[ -x "/Applications/Xcode.app/Contents/Developer/usr/bin/git" ]]; then
  GIT_BIN="/Applications/Xcode.app/Contents/Developer/usr/bin/git"
fi

SCRIPT_DIR="$(cd "$(dirname "$0")" && pwd)"
PROJ_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$PROJ_DIR"

HANDOFF="HANDOFF.md"
if [[ ! -f "$HANDOFF" && -f "docs/HANDOFF.md" ]]; then
  HANDOFF="docs/HANDOFF.md"
fi
if [[ ! -f "$HANDOFF" ]]; then
  [[ $QUIET -eq 0 ]] && echo "HANDOFF.md が見つかりません: $PROJ_DIR" >&2
  exit 0
fi

# --if-changed: Source / src / CMakeLists.txt / *.py に HANDOFF.md より新しい変更がなければスキップ
if [[ $IF_CHANGED -eq 1 ]]; then
  NEWER=$(find CMakeLists.txt Source src tools -newer "$HANDOFF" -maxdepth 3 2>/dev/null | head -1 || true)
  if [[ -z "$NEWER" ]]; then
    exit 0
  fi
fi

# CMakeLists.txt から VERSION と PLUGIN_NAME を抽出
CMAKE_VER="（CMakeLists.txt なし）"
PLUGIN_NAME=""
if [[ -f "CMakeLists.txt" ]]; then
  V=$(grep -E 'project\s*\(.*VERSION\s+[0-9]+\.[0-9]+\.[0-9]+' CMakeLists.txt 2>/dev/null | head -1 | sed -E 's/.*VERSION[[:space:]]+([0-9]+\.[0-9]+\.[0-9]+).*/\1/')
  [[ -n "$V" ]] && CMAKE_VER="$V"
  PN=$(grep -E 'PLUGIN_NAME\s+"[^"]+"' CMakeLists.txt 2>/dev/null | head -1 | sed -E 's/.*PLUGIN_NAME[[:space:]]+"([^"]+)".*/\1/')
  [[ -n "$PN" ]] && PLUGIN_NAME="$PN"
fi

INSTALL_INFO=""
if [[ -n "$PLUGIN_NAME" ]]; then
  AU_PATH="$HOME/Library/Audio/Plug-Ins/Components/${PLUGIN_NAME}.component"
  if [[ -d "$AU_PATH" ]]; then
    AU_MTIME=$(stat -f "%Sm" -t "%Y-%m-%d %H:%M" "$AU_PATH" 2>/dev/null || echo "不明")
    INSTALL_INFO="AU導入済 (${AU_MTIME})"
  fi
fi

SNAP_FILE="$(mktemp /tmp/handoff_snap.XXXXXX)"
{
  echo "### スナップショット $(date '+%Y-%m-%d %H:%M')"
  echo "- CMake VERSION: \`${CMAKE_VER}\`${INSTALL_INFO:+ / ${INSTALL_INFO}}"
  if [[ -d ".git" ]]; then
    BR=$("$GIT_BIN" branch --show-current 2>/dev/null || echo "detached")
    echo "- ブランチ: \`${BR}\`"
    ST=$("$GIT_BIN" status --porcelain 2>/dev/null | head -15 || true)
    if [[ -n "$ST" ]]; then
      echo "- 未コミット変更:"
      echo "$ST" | sed 's/^/  - `/' | sed 's/$/`/'
    else
      echo "- 未コミット変更: なし（clean）"
    fi
    LG=$("$GIT_BIN" log -5 --date=format:'%m-%d %H:%M' --format='%h %ad %s' 2>/dev/null || true)
    if [[ -n "$LG" ]]; then
      echo "- 直近コミット（5件）:"
      echo "$LG" | sed 's/^/  - /'
    fi
  else
    echo "- Git管理: なし（直近更新ファイル上位5件）:"
    find Source src CMakeLists.txt -type f 2>/dev/null | xargs ls -1t 2>/dev/null | head -5 | sed 's/^/  - `/' | sed 's/$/`/' || true
  fi
  TODOS=$(grep -rn --include='*.cpp' --include='*.h' -E 'TODO|FIXME' Source src 2>/dev/null | head -5 || true)
  if [[ -n "$TODOS" ]]; then
    echo "- Source内 TODO/FIXME:"
    echo "$TODOS" | sed 's/^/  - /'
  fi
} > "$SNAP_FILE"

# HANDOFF.md の AUTO-SNAPSHOT ブロックを更新（直近3件だけ保持して肥大化を防止）
python3 - "$HANDOFF" "$SNAP_FILE" <<'PY'
import sys, re, os

handoff_path, snap_path = sys.argv[1], sys.argv[2]
# Follow symlink if HANDOFF.md is a symlink (e.g. ReverbDesignLab -> docs/HANDOFF.md)
real_path = os.path.realpath(handoff_path)

with open(real_path, encoding="utf-8") as f:
    content = f.read()
with open(snap_path, encoding="utf-8") as f:
    new_snap = f.read().strip()

START = "<!-- AUTO-SNAPSHOT-START -->"
END = "<!-- AUTO-SNAPSHOT-END -->"

if START in content and END in content:
    m = re.search(re.escape(START) + r"(.*?)" + re.escape(END), content, re.S)
    inside = m.group(1).strip()
    old_snaps = [s.strip() for s in re.split(r"(?=^### スナップショット )", inside, flags=re.M) if s.strip()]
    # Keep new snapshot + up to 2 previous distinct snapshots (max 3 total)
    kept = [new_snap]
    for s in old_snaps:
        # Avoid duplicate same-minute header
        if s.splitlines()[0] != new_snap.splitlines()[0]:
            kept.append(s)
        if len(kept) >= 3:
            break
    block = START + "\n" + "\n\n".join(kept) + "\n" + END
    content = content[:m.start()] + block + content[m.end():]
else:
    # Existing HANDOFF.md without markers: append markers cleanly once at bottom
    if "## 作業ログ" not in content:
        content = content.rstrip() + "\n\n## 作業ログ（自動スナップショット・直近3件保持）\n"
    else:
        content = content.rstrip() + "\n"
    content += f"{START}\n{new_snap}\n{END}\n"

with open(real_path, "w", encoding="utf-8") as f:
    f.write(content)
PY

rm -f "$SNAP_FILE"
[[ $QUIET -eq 0 ]] && echo "$HANDOFF のスナップショットを更新しました（直近3件保持）。"
exit 0
