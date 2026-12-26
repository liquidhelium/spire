"""Build the Spire final course report (DOCX and PDF).

Run from the repository root:
    python docs/report/generate_report.py

Requirements: Python 3.11+, python-docx, Pillow, lxml. On Windows, Microsoft
Word and pywin32 are needed to update fields and export the PDF. The DOCX is
still produced if Word is unavailable. The architecture and floor rules are
drawn here; the co-op image uses docs/lan-evidence/04_battle_distinct_hands.png.
"""
from __future__ import annotations

import io
import math
import shutil
import sys
import tempfile
import zipfile
from copy import deepcopy
from functools import lru_cache
from pathlib import Path

from lxml import etree as et
from PIL import Image, ImageDraw, ImageFont
from docx import Document
from docx.enum.section import WD_SECTION
from docx.enum.style import WD_STYLE_TYPE
from docx.enum.table import (
    WD_CELL_VERTICAL_ALIGNMENT,
    WD_ROW_HEIGHT_RULE,
    WD_TABLE_ALIGNMENT,
)
from docx.enum.text import (
    WD_ALIGN_PARAGRAPH as Align,
    WD_TAB_ALIGNMENT,
    WD_TAB_LEADER,
    WD_UNDERLINE,
)
from docx.oxml import OxmlElement as OX
from docx.oxml.ns import qn
from docx.shared import Mm, Pt, RGBColor
from docx.text.paragraph import Paragraph
from docx.text.run import Run

try:
    import win32com.client as wc
except ImportError:
    wc = None

from report_content import ABSTRACT as abstract
from report_content import CHAPTERS as chapters
from report_content import REPORT as report

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent
wdpath = OUT / "Spire-程序设计范式期末项目报告.docx"
pdfpath = OUT / "Spire-程序设计范式期末项目报告.pdf"

ink = "161616"
gray = "494949"
CN = "宋体"
HEI = "黑体"
LAT = "Times New Roman"
bodyW = 158
figs = {}
coop_shot = ROOT / "docs" / "lan-evidence" / "04_battle_distinct_hands.png"

def _orig_newdoc():
 d=Document();s=d.sections[0];s.page_width=Mm(210);s.page_height=Mm(297);s.top_margin=Mm(24);s.bottom_margin=Mm(23);s.left_margin=Mm(27);s.right_margin=Mm(25);s.header_distance=Mm(12);s.footer_distance=Mm(12);s.different_first_page_header_footer=True
 for e in list(s._sectPr):
  if e.tag==qn('w:docGrid'):s._sectPr.remove(e)
 cp=d.core_properties;cp.title='Spire：联机卡组构筑冒险';cp.subject='同济大学《程序设计范式》期末项目报告';cp.author='Spire 项目组';cp.keywords='C++20；面向对象设计；卡组构筑；双人合作';cp.comments='';cp.last_modified_by='Spire 项目组'
 for sty,size in [('Normal',12),('Heading 1',18),('Heading 2',14)]:
  st=d.styles[sty];font(st,size,CN if sty=='Normal' else HEI,LAT,sty!='Normal');st.paragraph_format.space_after=Pt(0)
 hp=pf(s.header.paragraphs[0],16,align=Align.LEFT);hp.paragraph_format.tab_stops.add_tab_stop(Mm(bodyW),WD_TAB_ALIGNMENT.RIGHT);addtxt(hp,'同济大学　程序设计范式期末项目报告\tSpire　联机卡组构筑冒险',9,CN,LAT,False,gray)
 hpb=el('pBdr');hpb.append(el('bottom',val='single',sz=5,space=3,color='868686'));hp._p.get_or_add_pPr().append(hpb)
 fp=pf(s.footer.paragraphs[0],16,align=Align.CENTER);field(fp,'PAGE',10.5)
 return d


def newdoc():
 d=_orig_newdoc();hp=d.sections[0].header.paragraphs[0];hp.style='Normal';hp.paragraph_format.tab_stops.clear_all();hp.paragraph_format.tab_stops.add_tab_stop(Mm(bodyW-.6),WD_TAB_ALIGNMENT.RIGHT);return d


def _orig_cover(d):
 titleline(d,'同　济　大　学',22,0,3,CN,True);titleline(d,'TONGJI  UNIVERSITY',12,0,98,CN)
 titleline(d,'程序设计范式期末项目报告',21,0,19,HEI,True)
 titleline(d,'Spire：联机卡组构筑冒险',24,0,12,HEI,True)
 titleline(d,'选题三',14,0,99,CN)
 for i,t in enumerate(['姓　　名','学　　号','学院专业']):
  p=pf(d.add_paragraph(),32,align=Align.LEFT);p.paragraph_format.left_indent=Mm(30);addtxt(p,t+'　',14);r=addtxt(p,'　　　　　　　　　',14);r.underline=True
 titleline(d,'二〇二六年十二月',14,88,0,CN)


def cover(d):
 _orig_cover(d)
 for p in d.paragraphs[-4:-1]:
  p.paragraph_format.left_indent=Mm(23);p.paragraph_format.tab_stops.add_tab_stop(Mm(135),WD_TAB_ALIGNMENT.RIGHT);p.runs[-1].text='\t';p.runs[-1].underline=WD_UNDERLINE.SINGLE


def tocpage(d):
 pp=titleline(d,'摘　要',17,0,10,HEI,True);pp.paragraph_format.page_break_before=True
 basepara(d,abstract);p=pf(d.add_paragraph(),21,1,13,0,Align.LEFT);addtxt(p,'关键词：',12,HEI);addtxt(p,'卡组构筑；面向对象设计；回合制战斗；双人合作',11.5)
 titleline(d,'目　录',17,10,7,HEI,True)
 for i,h in enumerate(chapters,1):
  p=pf(d.add_paragraph(),28,pre=12 if h.startswith('附录 A') else 0,align=Align.LEFT);p.paragraph_format.tab_stops.add_tab_stop(Mm(bodyW-2),WD_TAB_ALIGNMENT.RIGHT,WD_TAB_LEADER.DOTS)
  link=el('hyperlink',anchor=f'SpireCh{i}');r=addtxt(p,h,12);link.append(r._r);p._p.append(link);addtxt(p,'\t',12);field(p,f'PAGEREF SpireCh{i} \\h',12)


def titleline(d,t,size,pre=0,post=0,cn=HEI,bold=False,ln=None):
 p=pf(d.add_paragraph(),ln or size*1.55,pre,post,0,Align.CENTER);addtxt(p,t,size,cn,LAT,bold);return p


def basepara(d,text,sz=12,ht=21.5):
 p=pf(d.add_paragraph(),ht,0,5,sz*2);addtxt(p,text,sz);return p


def headpara(d,t,major=False,page=False,idx=0):
 p=pf(d.add_paragraph(style='Heading 1' if major else 'Heading 2'),31 if major else 24,0 if page else 6,9 if major else 5,0,Align.LEFT);p.paragraph_format.page_break_before=page;p.paragraph_format.keep_with_next=True
 if major:p._p.append(el('bookmarkStart',id=idx,name=f'SpireCh{idx}'))
 addtxt(p,t,18 if major else 14,HEI,LAT,True)
 if major:p._p.append(el('bookmarkEnd',id=idx))
 return p


def tblock(d,cap,widths,rows):
 assert sum(widths)==100 and all(len(r)==len(widths) for r in rows)
 p=titleline(d,cap,10.5,4,4,CN,False,17);p.paragraph_format.keep_with_next=True
 tab=d.add_table(rows=len(rows),cols=len(widths));tab.autofit=False;tab.alignment=WD_TABLE_ALIGNMENT.CENTER
 pr=tab._tbl.tblPr;tb=el('tblBorders');
 for t,g,k in [('top','333333',8),('bottom','333333',8),('insideH','BDBDBD',4),('insideV','FFFFFF',0),('left','FFFFFF',0),('right','FFFFFF',0)]:tb.append(el(t,val='single' if k else 'nil',sz=k,color=g))
 pr.append(tb);mar=el('tblCellMar');
 for key,sz in [('top',59),('bottom',59),('left',98),('right',98)]:mar.append(el(key,w=sz,type='dxa'))
 pr.append(mar)
 for i,f in enumerate(widths): tab.columns[i].width=Mm(bodyW*f/100)
 for n,(rr,values) in enumerate(zip(tab.rows,rows)):
  trp=rr._tr.get_or_add_trPr();trp.append(el('cantSplit'))
  if n==0:trp.append(el('tblHeader'))
  if cap.startswith('表 G.1') and n:rr.height=Mm(10)
  for j,(c,v) in enumerate(zip(rr.cells,values)):
   c.width=tab.columns[j].width;c.vertical_alignment=WD_CELL_VERTICAL_ALIGNMENT.CENTER
   p=pf(c.paragraphs[0],16,0,0,0,Align.LEFT);p.paragraph_format.widow_control=False
   if not n:c._tc.get_or_add_tcPr().append(el('shd',fill='F0F0F0'))
   addtxt(p,v,10.5,HEI if not n else CN,LAT,not n)


def insertfig(d,name,cap):
 buf=io.BytesIO();figs[name].save(buf,format='PNG');buf.seek(0);p=d.add_paragraph();p.alignment=Align.CENTER;f=p.paragraph_format;f.line_spacing=1.0;f.space_before=Pt(4);f.space_after=Pt(0);f.keep_with_next=True
 p.add_run().add_picture(buf,width=Mm({'route':147,'architecture':158,'coop':158}[name]));titleline(d,cap,10,3,7,CN,False,16)


def _original_create():
 d=newdoc();cover(d);tocpage(d)
 for k,*items in report:
  is_ch=isinstance(k,int);headpara(d,chapters[k-1] if is_ch else k,is_ch,True,k if is_ch else 0)
  for j,item in enumerate(items):
   if isinstance(item,str):
    if item.startswith('##'):headpara(d,item[2:])
    else:
     p=basepara(d,item)
     if j and isinstance(items[j-1],tuple) and items[j-1][0]=='t':p.paragraph_format.space_before=Pt(7)
   elif item[0]=='t':tblock(d,*item[1:])
   elif item[0]=='pic':insertfig(d,*item[1:])
   elif item[0]=='ref':
    p=pf(d.add_paragraph(),16.5,7,0,0,Align.LEFT);addtxt(p,item[1],10,CN,LAT,False,gray)
   else:
    p=pf(d.add_paragraph(),15,2,8,0,Align.LEFT);p.paragraph_format.left_indent=Mm(8);addtxt(p,item[1],10.5,CN,'Consolas')
 return d


def create_report():
 d=_original_create()
 for h in d._element.iter(qn('w:hyperlink')):
  h.set(qn('w:history'),'1')
 return d


def exportdoc():
 import shutil
 with tempfile.TemporaryDirectory(prefix='spire-final-') as td:
  docp=Path(td)/wdpath.name;pdfp=Path(td)/pdfpath.name
  d=create_report();d.save(docp);word=wordapp()
  try:
   wd=word.Documents.Open(str(docp),ReadOnly=False,AddToRecentFiles=False,ConfirmConversions=False,Visible=False);wd.Repaginate();wd.Fields.Update();wd.Repaginate();wd.Fields.Update();wd.Save();wd.ExportAsFixedFormat(str(pdfp),17,CreateBookmarks=1,DocStructureTags=True)
  finally:
   word.Quit(0)
  cleanmeta(docp)
  for src,dst in [(docp,wdpath),(pdfp,pdfpath)]:shutil.copyfile(src,dst)


def cleanmeta(path):
 with zipfile.ZipFile(path) as z:
  content=[(inf,z.read(inf)) for inf in z.infolist()]
 with zipfile.ZipFile(path,'w') as z:
  for inf,data in content:
   if inf.filename=='docProps/core.xml':
    root=et.fromstring(data);root.find('{http://schemas.openxmlformats.org/package/2006/metadata/core-properties}lastModifiedBy').text='Spire 项目组';data=et.tostring(root,encoding='UTF-8',xml_declaration=True,standalone=True)
   z.writestr(inf,data)


def wordapp():
 w=wc.DispatchEx('Word.Application');w.Visible=False;w.DisplayAlerts=0;w.AutomationSecurity=3;return w


def el(n,**a):
 e=OX('w:'+n)
 for k,v in a.items(): e.set(qn('w:'+k),str(v))
 return e


def font(o,pt=12,cjk=CN,latin=LAT,b=False,c=ink):
 o.font.name=latin;o.font.size=Pt(pt);o.font.bold=b;o.font.color.rgb=RGBColor.from_string(c)
 f=o._element.get_or_add_rPr().rFonts
 for a in ('asciiTheme','hAnsiTheme','eastAsiaTheme','cstheme'):
  f.attrib.pop(qn('w:'+a),None)
 f.set(qn('w:eastAsia'),cjk);f.set(qn('w:hint'),'eastAsia')
 return o


def pf(p,height=21,pre=0,post=0,indent=0,align=Align.JUSTIFY):
 f=p.paragraph_format;f.line_spacing=Pt(height);f.space_before=Pt(pre);f.space_after=Pt(post);f.first_line_indent=Pt(indent);f.alignment=align;f.widow_control=True
 pr=p._element.get_or_add_pPr()
 for k in ('snapToGrid','autoSpaceDE','autoSpaceDN'):
  pr.append(el(k,val=0))
 return p


def addtxt(p,txt,sz=12,cn=CN,en=LAT,b=False,col=ink):
 return font(p.add_run(txt),sz,cn,en,b,col)


def field(p,string,size=11):
 r=addtxt(p,'',size);r._r.append(el('fldChar',fldCharType='begin'));i=el('instrText');i.set(qn('xml:space'),'preserve');i.text=' '+string+' ';r._r.append(i);r._r.append(el('fldChar',fldCharType='separate'));addtxt(p,'1',size);p.add_run()._r.append(el('fldChar',fldCharType='end'))


def fig_canvas(W,H):
 a=Image.new('RGB',(W,H),'white');d=ImageDraw.Draw(a);ink='#131313'
 def label(x,y,s,sz=40,face='simsun.ttc',color=ink):
  ff=_face(sz,face); l,t,r,b=d.textbbox((0,0),s,font=ff);d.text((x-(l+r)/2,y-(b+t)/2),s,font=ff,fill=color)
 def line(x,y,X,Y,arrow=True):
  d.line((x,y,X,Y),fill='#383838',width=4)
  if arrow:
   t=math.atan2(Y-y,X-x);d.polygon([(X,Y)]+[(X-19*math.cos(t+a),Y-19*math.sin(t+a)) for a in (.41,-.41)],fill=ink)
 return a,label,line


@lru_cache(None)
def _face(sz,face='simsun.ttc'): return ImageFont.truetype('C:/Windows/Fonts/'+face,sz)


def architecture():
    """Match the four bands of the defense slide at print resolution."""
    image, text, line = fig_canvas(1950, 948)
    draw = ImageDraw.Draw(image)
    ink, blue, purple, teal = '#19314a', '#1a50ac', '#634397', '#04675c'
    for y, height, label, color, fill in [
        (0, 154, '表现与交互', ink, '#eff3f7'),
        (210, 154, '游戏会话', blue, '#ebf2ff'),
        (420, 154, '玩法组织', purple, '#f2eef9'),
        (630, 318, '战斗内核', teal, '#e4f4ef'),
    ]:
        draw.rectangle((0, y, 1949, y + height - 1), fill)
        draw.rectangle((0, y, 9, y + height - 1), color)
        text(172, y + height / 2, label, 43, 'msyhbd.ttc', color)

    left, mid, right = 545, 1110, 1675

    def node(x, y, label, color, half_width=218):
        draw.rectangle((x - half_width, y - 51, x + half_width, y + 51),
                       fill='white', outline=color, width=3)
        text(x, y, label, 42, 'msyhbd.ttc', color)

    node(mid, 77, '游戏场景', ink)
    node(right, 77, '跨平台适配', ink)
    line(mid + 220, 77, right - 222, 77)
    line(left, 182, right, 182, False)
    for x, label in [(left, '本地会话'), (mid, '房主会话'), (right, '远端会话')]:
        line(x, 129 if x == mid else 182, x, 232)
        node(x, 287, label, blue)
    line(right - 220, 287, mid + 222, 287)
    text((mid + right) / 2, 254, 'TCP', 36, 'consola.ttf', blue)
    line(mid - 220, 287, left + 222, 287)

    line(left, 392, right, 392, False)
    for x, label in [(left, '单人冒险'), (right, '独立合作战斗')]:
        line(x, 339 if x == left else 392, x, 442)
        node(x, 497, label, purple)
        line(x, 548, x, 602, False)
    line(left, 602, right, 602, False)
    line(mid, 602, mid, 652)
    node(mid, 707, '战斗引擎  BattleEngine', teal, 310)
    line(left, 790, right, 790, False)
    for x, label in [(left, '卡牌与效果'), (mid, '敌人策略'), (right, '遗物与触发器')]:
        line(x, 759 if x == mid else 790, x, 814)
        node(x, 869, label, teal)
    return image


def coopfigure():
    image = Image.new('RGB', (1860, 650), 'white')
    with Image.open(coop_shot) as src:
        image.paste(src.crop((11, 39, 926, 689)), (0, 0))
        image.paste(src.crop((994, 39, 1909, 689)), (945, 0))
    return image


def act1_floor_rules():
    """Show the progression by floor band, not a particular seed or path."""
    combat = '#1a50ac', '#ebf2ff'
    branch = '#634397', '#f2eef9'
    supply = '#04675c', '#e4f4ef'
    stages = [
        ('第 1—3 层', '单体普通战', '每层都出现哨兵、寄居蟹和水母。', combat),
        ('第 4—5 层', '加强普通战', '引入行动更复杂的单个敌人和双哨兵组合。', combat),
        ('第 6—8 层', '营火与精英', '开始出现营火，本段精英集中在第 7 或第 8 层。', branch),
        ('第 9 层', '遗物补给仓', '每条路线都经过一处补给仓。', supply),
        ('第 10—14 层', '双敌为主', '本段有精英和营火，第 13、14 层不设营火。', branch),
        ('第 15 层', '营火', '所有路线均可在首领战前休整或精炼。', supply),
        ('第 16 层', '首领战', '各条路线汇合，挑战两阶段首领达里奥。', combat),
    ]
    step = 108
    image, text, line = fig_canvas(1950, step * len(stages))
    draw = ImageDraw.Draw(image)
    line(336, step // 2, 336, image.height - step // 2, False)
    for i, (floors, title, rule, (color, fill)) in enumerate(stages):
        y = i * step + step // 2
        draw.ellipse((320, y - 16, 352, y + 16), fill=color)
        draw.rectangle((384, y - 48, image.width - 1, y + 48), fill=fill)
        text(148, y, floors, 44, 'msyhbd.ttc', color)
        text(578, y, title, 44, 'msyhbd.ttc', color)
        draw.text((780, y), rule, font=_face(44), fill='#19314a', anchor='lm')
    return image


def main() -> int:
    figs["route"] = act1_floor_rules()
    figs["architecture"] = architecture()
    figs["coop"] = coopfigure()
    try:
        exportdoc()
        print(f"wrote {wdpath}")
        print(f"wrote {pdfpath}")
    except Exception as exc:
        print(f"Word/PDF export unavailable ({exc}); writing DOCX only", file=sys.stderr)
        d = create_report()
        d.save(wdpath)
        cleanmeta(wdpath)
        print(f"wrote {wdpath}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
