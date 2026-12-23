; CSN010 Key Finder — Windows インストーラー（Inno Setup 6）
; GitHub Actions から:  iscc /DMyAppVersion=<ver> packaging\win\CSN010-KeyFinder.iss
; AppId は製品ごとに固定。更新で変えない
#define MyAppName "CSN010 Key Finder"
#define BaseName "CSN010-KeyFinder"
#define Target "CSN010KeyFinder"
#define AppGuid "{{0C8FE0AB-E104-4C5E-BEE9-3B8D0188A9E3}"
#define SupportURL "https://github.com/kazufumi01/CSN010KeyFinder/issues"
#include "common.iss"
