# 期末报告与答辩材料

本目录保存提交版报告、答辩演示稿及其生成代码。`_things/` 仍为本机草稿目录，不纳入 Git。

## 文件

| 文件 | 说明 |
| --- | --- |
| `Spire-程序设计范式期末项目报告.docx` | 可编辑 Word 报告 |
| `Spire-程序设计范式期末项目报告.pdf` | 报告 PDF |
| `Spire-程序设计范式期末答辩.pptx` | 可编辑 PowerPoint 答辩稿，含逐页演讲者备注；正文 11 页，另附路线、跨端合作 2 页备答 |
| `Spire-程序设计范式期末答辩.pdf` | 答辩稿 PDF |
| `文字稿.txt` | 答辩正文讲稿，按幻灯片顺序每页一段，段间空一行；生成 PPTX 时写入演讲者备注 |
| `report_content.py` | 报告正文、章节标题与摘要数据 |
| `generate_report.py` | 生成报告 DOCX；Windows 下通过 Word 更新域并导出 PDF |
| `generate_slides.py` | 生成答辩 PPTX；Windows 下通过 PowerPoint 导出 PDF |

## 重新生成

在仓库根目录执行：

```powershell
python -m pip install python-docx pillow lxml python-pptx pygments pywin32
python docs/report/generate_report.py
python docs/report/generate_slides.py
```

- 报告以对象建模、战斗结算、状态生命周期和联机同步为主线，单列测试方法、结果与扩展范围。操作、路线、伤害计算和双机记录见附录 A—D。
- 答辩正文限时 4–5 分钟，11 页建议用时合计 4 分 30 秒。备注中的备答说明和最后两页按提问选讲，不计入正文。
- 报告图 1 对应答辩稿第 4 页的四层架构；图 2 和答辩稿第 10 页裁自早期桌面联调截图 `docs/lan-evidence/04_battle_distinct_hands.png`。附录 D 的 Windows 与 Android 双机记录对应 `23f1bdd`，不代表当前协议的双机验证。图 B.1 表示楼层安排，不代表某一局的具体路线。
- 附录 G.1 按 Git 提交记录列出成员分工。G.2 按模块归纳全组使用 AI 的情况，索引指向课程附件 `06-Spire-AI辅助开发对话记录.zip` 中的 omp 章节、Antigravity 和 Codex 文件。对话附件不随公开仓库分发。
- 报告与答辩稿的 PDF 导出依赖 Windows 上的 Microsoft Word / PowerPoint。若未安装或未安装 `pywin32`，脚本仍会生成 DOCX / PPTX，并跳过对应 PDF。
- 公开版只列 GitHub 账号。生成课程版时，在 PowerShell 中先执行 `$env:SPIRE_ROSTER = '_things/课程版/成员.json'`，再运行上述两条生成命令。该 UTF-8 JSON 文件以 GitHub 账号为键、以“姓名 学号”为值。报告和答辩稿均输出到名单所在目录。执行 `Remove-Item Env:SPIRE_ROSTER` 后恢复公开版。请勿提交实名文件。
