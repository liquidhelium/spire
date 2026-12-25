# 期末报告与答辩材料

本目录保存提交版报告、答辩演示稿及其生成代码。`_things/` 仍为本机草稿目录，不纳入 Git。

## 文件

| 文件 | 说明 |
| --- | --- |
| `Spire-程序设计范式期末项目报告.docx` | 可编辑 Word 报告 |
| `Spire-程序设计范式期末项目报告.pdf` | 报告 PDF |
| `Spire-程序设计范式期末答辩.pptx` | 可编辑 PowerPoint 答辩稿，含逐页演讲者备注；正文 10 页，另附角色、路线、跨端合作 3 页备答 |
| `Spire-程序设计范式期末答辩.pdf` | 答辩稿 PDF |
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
- 报告图 1 对应答辩稿第 3 页的四层架构；图 2 裁自 `docs/lan-evidence/04_battle_distinct_hands.png`；图 B.1 根据 `src/game/Adventure.cpp` 的地图节点生成。
- 报告与答辩稿的 PDF 导出依赖 Windows 上的 Microsoft Word / PowerPoint。若未安装或未安装 `pywin32`，脚本仍会生成 DOCX / PPTX，并跳过对应 PDF。
- `report_content.py` 保存报告定稿文本；修改正文后重新运行脚本即可更新 DOCX 与 PDF。
