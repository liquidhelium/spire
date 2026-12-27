"""Build the Spire final defense slides (PPTX and PDF).

Run from the repository root:
    python docs/report/generate_slides.py

Requirements: Python 3.11+, python-pptx, Pillow, pygments, lxml. On Windows,
PowerPoint and pywin32 are needed for the optional PDF export. The PPTX is
still produced if PowerPoint is unavailable. All slide shapes and source-code
excerpts are editable in PowerPoint.
"""
from __future__ import annotations

import io
import sys
import textwrap as dtw
from pathlib import Path

from PIL import Image
from pptx import Presentation
from pptx.dml.color import RGBColor as PC
from pptx.enum.shapes import MSO_CONNECTOR as CON
from pptx.enum.shapes import MSO_SHAPE as SH
from pptx.enum.text import MSO_ANCHOR as AN
from pptx.enum.text import MSO_AUTO_SIZE as ASN
from pptx.enum.text import PP_ALIGN as PA
from pptx.oxml.xmlchemy import OxmlElement as PX
from pptx.util import Pt as PP
from pygments import lex as dlex
from pygments.lexers import CppLexer
from pygments.token import Comment as dCo
from pygments.token import Keyword as dKw
from pygments.token import Name as dNm
from pygments.token import Number as dNu
from pygments.token import Operator as dOp
from pygments.token import String as dSt

from report_content import CONTRIBUTIONS, COVER_MEMBERS, OUTPUT_DIR, SCORE_SHARE

try:
    import win32com.client as wc
except ImportError:
    wc = None

ROOT = Path(__file__).resolve().parents[2]
pptfile = OUTPUT_DIR / "Spire-程序设计范式期末答辩.pptx"
pppdf = OUTPUT_DIR / "Spire-程序设计范式期末答辩.pdf"
dcpp = CppLexer()

PN = "0A1832"
INK = "122541"
SUB = "465C74"
MUTE = "61748D"
BLUE = "204DD0"
TEAL = "007264"
GREEN = "C8F636"
WHITE = "FFFFFF"
PAPER = "F8FAFC"
HAIR = "CED7E4"
WASH = "E8EEFF"
PALE = "D8E4FE"
DHAIR = "314565"
AQUA = "66EBDE"
CORAL = "A03F27"
FONT = "Microsoft YaHei"
EN = "Calibri"
MONO = "Consolas"

Dink = "162D44"
Dgray = "435A6F"
Dmut = "52697D"
Dline = "CBD7E2"
Dsoft = "F2F5F9"
Dblue = "1B53AF"
Dteal = "006A61"
Dgold = "844C12"
Dpurple = "614099"
Dbg = "EAF1FD"
Dtg = "E4F5F1"
Dgg = "FFF3E4"
Darr = "56748E"
Dpen = {
    "1B53AF": "EAF1FD",
    "006A61": "E4F5F1",
    "844C12": "FFF3E4",
    "162D44": "F2F5F9",
    "435A6F": "F2F5F9",
    "614099": "F2EEFB",
}

charP = [
    ROOT / "assets/characters/big_fat_fish/attack.png",
    ROOT / "assets/characters/big_fat_fish/defeat.png",
    ROOT / "assets/characters/big_fat_fish/guard.png",
    ROOT / "assets/characters/big_fat_fish/hurt.png",
    ROOT / "assets/characters/big_fat_fish/idle.png",
    ROOT / "assets/characters/big_fat_fish/skill.png",
    ROOT / "assets/characters/small_fat_fish/attack.png",
    ROOT / "assets/characters/small_fat_fish/defeat.png",
    ROOT / "assets/characters/small_fat_fish/guard.png",
    ROOT / "assets/characters/small_fat_fish/hurt.png",
    ROOT / "assets/characters/small_fat_fish/idle.png",
    ROOT / "assets/characters/small_fat_fish/skill.png",
]
relP = [
    ROOT / "assets/relics/UPS备用电源.png",
    ROOT / "assets/relics/前置堡垒机.png",
    ROOT / "assets/relics/恶意载荷芯片.png",
    ROOT / "assets/relics/涡轮散热扇.png",
    ROOT / "assets/relics/自动备份.png",
    ROOT / "assets/relics/预加载缓存.png",
]
enP = [
    ROOT / "assets/enemies/ban_enforcer.png",
    ROOT / "assets/enemies/boss_dario.png",
    ROOT / "assets/enemies/compliance_sentinel.png",
]

def pstart():
 global pdeck, speech
 speech = Path(__file__).with_name('文字稿.txt').read_text(encoding='utf-8-sig').strip().split('\n\n')
 if len(speech) != len(dsequence):
  raise ValueError(f'文字稿应按正文顺序分为 {len(dsequence)} 段，段间空一行。')
 pdeck=Presentation();pdeck.slide_width=PP(960);pdeck.slide_height=PP(540);pdeck.core_properties.title='Spire｜联机卡组构筑冒险';pdeck.core_properties.subject='同济大学 · 程序设计范式期末项目答辩';pdeck.core_properties.author='Spire 项目组';pdeck.core_properties.last_modified_by='Spire 项目组';pdeck.core_properties.comments='';pdeck.core_properties.keywords='C++20, OOP, Cocos2d-x, 跨平台, 双人合作'


def paint(s,color):
 s.fill.solid();s.fill.fore_color.rgb=PC.from_string(color)


def rect(s,x,y,w,h,fill,stroke=None,typ=SH.RECTANGLE,linew=1,rot=0):
 a=s.shapes.add_shape(typ,*map(PP,(x,y,w,h)));paint(a,fill);a.rotation=rot;a.shadow.inherit=False
 if stroke:a.line.color.rgb=PC.from_string(stroke);a.line.width=PP(linew)
 else:a.line.fill.background()
 return a


def lin(s,x,y,x2,y2,c=HAIR,width=1,arr=False):
 a=s.shapes.add_connector(CON.STRAIGHT,*map(PP,(x,y,x2,y2)));a.line.width=PP(width);a.line.color.rgb=PC.from_string(c);a.shadow.inherit=False
 if arr:
  q=PX('a:tailEnd');q.set('type','triangle');q.set('w','sm');q.set('len','sm');a._element.spPr.get_or_add_ln().append(q)
 return a


def txt(s,x,y,w,h,t,z=18,c=INK,b=False,font=FONT,al='l',ls=None,rotation=0,name=None):
 box=s.shapes.add_textbox(*map(PP,(x,y,w,h)));box.rotation=rotation;box.name=name or t[:42];tf=box.text_frame;tf.clear();tf.auto_size=ASN.NONE;tf.word_wrap=False;tf.margin_left=tf.margin_top=tf.margin_bottom=tf.margin_right=0;tf.vertical_anchor=AN.MIDDLE
 for j,li in enumerate(t.split('\n')):
  p=tf.add_paragraph() if j else tf.paragraphs[0];p.alignment={'l':PA.LEFT,'c':PA.CENTER,'r':PA.RIGHT}[al];p.space_before=p.space_after=PP(0);p.line_spacing=PP(ls or z*1.36)
  r=p.add_run();r.text=li;r.font.name=font;r.font.size=PP(z);r.font.bold=b;r.font.color.rgb=PC.from_string(c);rp=r._r.get_or_add_rPr();rp.set('lang','zh-CN');ea=PX('a:ea');ea.set('typeface',FONT);rp.append(ea)
 return box


def imagep(s,source,x,y,w,h,rotate=0,full=False,maxpx=1000,desc=None):
 img=source.copy() if isinstance(source,Image.Image) else Image.open(source).convert('RGBA');img=img.crop(img.getbbox()) if not full else img
 ar=min(w/img.width,h/img.height);ww=img.width*ar;hh=img.height*ar;img.thumbnail((maxpx,maxpx),Image.Resampling.LANCZOS);bf=io.BytesIO();img.save(bf,format='PNG');bf.seek(0);a=s.shapes.add_picture(bf,*map(PP,(x+(w-ww)*.5,y+(h-hh)*.5,ww,hh)));a.rotation=rotate;a.name=desc or (source.stem if isinstance(source,Path) else '实测画面');return a


def rawslide(color=PAPER):
 s=pdeck.slides.add_slide(pdeck.slide_layouts[6]);paint(s.background,color);return s


def dgroup(s,at,tag):
 elems=list(s.shapes)[at:]
 if len(elems)<2:return elems[0]
 g=s.shapes.add_group_shape(elems);g.name=tag;return g


def dline(s,x,y,X,Y,c=Dline,z=1.1):
 a=lin(s,x,y,X,Y,c,z);a.name='分隔线';return a


def dpath(s,pts,c=Darr,z=2.1,arr=True):
 start=len(s.shapes)
 for i,((x,y),(X,Y)) in enumerate(zip(pts,pts[1:])):
  last=i==len(pts)-2 and arr
  a=lin(s,x,y,X,Y,c,z,last);a.name='流程箭头' if last else '连接线'
  if last:
   end=a._element.spPr.get_or_add_ln().find('{http://schemas.openxmlformats.org/drawingml/2006/main}tailEnd');end.set('w','med');end.set('len','med')
 return a


def dar(s,x,y,X,Y,c=Darr,z=2.15):return dpath(s,[(x,y),(X,Y)],c,z)


def dhead(section,title):
 s=rawslide(WHITE);i=len(pdeck.slides);s._element.cSld.set('name',title)
 if i <= len(dsequence):
  number=f'{i:02d}  /  {len(dsequence)}'
 else:
  section='备答    /    '+section
  number=f'A{i-len(dsequence)}  /  A{len(dappendix)}'
 dtx(s,40,15,748,22,section,13.5,Dblue,True);dtx(s,788,14,132,23,number,14,Dmut,False,'r',MONO)
 dtx(s,39,43,888,46,title,29.5,Dink,True)
 return s


def dnotes(s, secs, extra=''):
 index = len(pdeck.slides) - 1
 if index < len(speech):
  text = f'建议用时：{secs} 秒\n\n{speech[index]}'
  if extra:
   text += '\n\n备答（不计入正文）：\n' + extra
 else:
  text = '备答材料，按提问选讲\n\n' + extra
 s.notes_slide.notes_text_frame.text = text.replace('|', '\n\n')


def dbox(s,x,y,w,h,ttl,sub=None,col=Dblue,z=19,sz=16.5,fill=None,edge=None,al='c',pad=11):
 a=len(s.shapes);rect(s,x,y,w,h,fill or Dpen[col],edge)
 if sub:
  th=1.41*z;bh=(sub.count('\n')+1)*sz*1.34;sy=y+(h-th-bh-5)/2
  dtx(s,x+pad,sy,w-2*pad,th,ttl,z,col,True,al);dtx(s,x+pad,sy+th+5,w-2*pad,bh,sub,sz,Dink,False,al,ls=sz*1.34)
 else:dtx(s,x+pad,y,w-2*pad,h,ttl,z,col,True,al)
 return dgroup(s,a,ttl)


def dcap(s,x,y,w,t,c=Dblue,z=17.5):return dtx(s,x,y,w,28,t,z,c,True)


def dsource(s,x,y,w,h,src,z=17.5,lh=None,accent=Dblue,fill=Dsoft,pad=15):
 src=dtw.dedent(src).strip('\n');aa=len(s.shapes);r=rect(s,x,y,w,h,fill);r.name='代码背景';rect(s,x,y,3.0,h,accent)
 box=s.shapes.add_textbox(*map(PP,(x+pad+2,y+2,w-pad*2-2,h-4)));box.name='C++ 选段 · '+src.strip().split('\n')[0][:39];tf=box.text_frame;tf.clear();tf.auto_size=ASN.NONE;tf.word_wrap=False;tf.margin_left=tf.margin_right=tf.margin_top=tf.margin_bottom=0;tf.vertical_anchor=AN.MIDDLE
 for ix,line in enumerate(src.split('\n')):
  para=tf.add_paragraph() if ix else tf.paragraphs[0];para.alignment=PA.LEFT;para.space_after=para.space_before=PP(0);para.line_spacing=PP(lh or z*1.32)
  buf=[]
  for typ,st in dlex(line,dcpp):
   st=st.replace('\n','')
   if not st:continue
   c,heavy=(Dpurple,True) if typ in dKw else (Dgold,False) if typ in dSt or typ in dNu else (Dmut,False) if typ in dCo else (Dblue,True) if st[0].isupper() or st in {'vector','unique_ptr','shared_ptr','function','optional','variant','make_shared','make_unique'} else (Dteal,True) if typ in dNm and '(' in line and st+'(' in line else (Dink,False)
   if buf and (c,heavy)==buf[-1][:2]:buf[-1]=(c,heavy,buf[-1][2]+st)
   else:buf.append((c,heavy,st))
  for c,heavy,st in buf:
   rn=para.add_run();rn.text=st;rn.font.name=MONO;rn.font.bold=heavy;rn.font.size=PP(z);rn.font.color.rgb=PC.from_string(c);pr=rn._r.get_or_add_rPr();pr.set('lang','en-US');ea=PX('a:ea');ea.set('typeface',FONT);pr.append(ea)
 return dgroup(s,aa,box.name)


def dfig(s,path,x,y,w,h,name):return imagep(s,path,x,y,w,h,maxpx=930,desc=name)


def dtx(s,x,y,w,h,t,z=18,c=Dink,b=False,a='l',f=FONT,ls=None):
 return txt(s,x,y,w,h,t,z,c,b,f,a,ls or 1.37*z)


def dtitle():
 s=rawslide(WHITE);s._element.cSld.set('name','Spire · 联机卡组构筑冒险')
 dtx(s,49,40,680,28,'同济大学     程序设计范式期末项目答辩',16.5,Dgray,True)
 dtx(s,44,112,440,128,'Spire',87,Dblue,True,'l',EN)
 dtx(s,48,238,504,63,'联机卡组构筑冒险',41,Dink,True)
 dline(s,50,323,487,323,Dline,1.5)
 dtx(s,50,335,480,76,'单人冒险与双人合作，共用一套战斗规则',21.5,Dink)
 dtx(s,50,412,490,30,'   /   '.join(COVER_MEMBERS),17,Dgray)
 dtx(s,50,463,651,33,'选题三     /     C++20     /     Cocos2d-x 4.0',16,Dgray)
 dfig(s,charP[5],550,83,287,319,'大肥鱼');dfig(s,charP[6],709,230,222,204,'小肥鱼')
 dnotes(s, 15)


def dteam():
    s = dhead('项目概况    /    团队协作', '成员分工与分数分配')
    highlights = {
        'liquidhelium': ('工程架构与交互', '会话与界面分离、手牌动画、随机地图、Android 适配与跨端联机'),
        'box-66': ('战斗引擎与冒险规则', '卡牌与遗物效果、关卡难度、角色卡池、规则测试与联机同步'),
        'bobzrzr-gif': ('美术制作与联机玩法', '角色与敌人动作、特效与音效、场景整合、联机大厅与 iOS 移植'),
    }
    dcap(s, 58, 112, 170, '成员')
    dcap(s, 260, 112, 488, '主要贡献')
    dtx(s, 803, 112, 110, 28, '分数占比', 17.5, Dblue, True, 'c')
    dline(s, 40, 151, 920, 151)
    for i, (label, (account, _, _)) in enumerate(zip(COVER_MEMBERS, CONTRIBUTIONS)):
        y = 152 + 112 * i
        title, detail = highlights[account]
        dtx(s, 58, y, 192, 110, label, 20, Dink, True)
        dtx(s, 260, y + 16, 524, 36, title, 21, Dink, True)
        dtx(s, 260, y + 55, 535, 34, detail, 16.5, Dgray)
        dbox(s, 803, y + 23, 110, 64, SCORE_SHARE, z=29)
        dline(s, 40, y + 111, 920, y + 111)
    dnotes(s, 15)


def droles():
    s = dhead('选题三    /    角色定位与数值设计', '同样的 3 点能量，两名角色怎么用？')
    dtx(s, 41, 91, 875, 33, '大肥鱼看自己有多少护盾，小肥鱼看敌人身上有没有幻觉。两套打法开局就能用。', 18, Dgray)
    for x, image, relic, color, title, combo, result, item, trigger in [
        (40, 0, 4, Dblue, '大肥鱼    80 生命 · 叠盾反击',
         '两张防火墙 → 算力反冲', '按盾值打出 10 点伤害，保留 10 点盾',
         '自动备份', '胜利后回复 4 点生命'),
        (492, 11, 5, Dteal, '小肥鱼    70 生命 · 幻觉追击',
         '数据投毒 → 闭源崩塌 → 防火墙', '17 点直接伤害，3 层幻觉，5 点盾',
         '预加载缓存', '首回合多抽 2 张牌'),
    ]:
        start = len(s.shapes)
        rect(s, x, 140, 428, 172, Dpen[color])
        dfig(s, charP[image], x + 9, 155, 103, 142, title[:3])
        dtx(s, x + 121, 151, 300, 34, title, 19.5, color, True)
        dtx(s, x + 121, 193, 300, 29, combo, 16.5, Dink)
        dtx(s, x + 121, 223, 300, 29, result, 16, Dink)
        dfig(s, relP[relic], x + 120, 266, 29, 29, item)
        dtx(s, x + 155, 264, 268, 33, item + '：' + trigger, 16, color, True)
        dgroup(s, start, title)

    dcap(s, 40, 331, 238, '七项基础功能均已完成', Dblue, 18.5)
    dline(s, 248, 346, 920, 346)
    for x, rows in [
        (40, [('回合与出牌', '28 种基础牌，各有对应的升级版'),
              ('效果结算', '直接伤害、护盾、幻觉（中毒）'),
              ('遗物', '6 种，覆盖开战、出牌、回合结束')]),
        (492, [('敌人意图', '7 种普通敌人、3 组精英、1 名两阶段首领'),
               ('单机冒险', '1 章 16 层，随机地图、战后选牌'),
               ('双人联机', '局域网建房、准备、合作战斗')]),
    ]:
        for i, (label, detail) in enumerate(rows):
            y = 370 + 47 * i
            dtx(s, x, y, 97, 40, label, 17, Dink, True)
            dtx(s, x + 104, y, 324, 40, detail, 16.5, Dgray)
    dnotes(s, 41, '从 START 进入单人冒险或局域网合作。单人使用角色标准牌组；同机双人和自由组牌从模式页的“调试模式”进入。主菜单的 SETTINGS 调音量，ABOUT 查看来源。'
           '|演示选角与出牌：两人的标准开局各 10 张，基础每回合抽 5 张，小肥鱼首回合抽 7 张。按实际手牌选例，双方起初无盾、无状态。两组牌每张均为 1 费。数据投毒打 5 点，闭源崩塌打两次 6 点，合计 17 点。若不再叠加，3 层幻觉在敌人行动前依次扣 3、2、1 点生命，另计。'
           '|战后选牌与双人试玩共用一套筛选规则：按角色从注册表取专属牌和共用牌，排除初始稀有度和升级版。商店随机卡位只卖角色专属牌。'
           '|演示构筑与遗物：战后从三张牌中选一张，下一战查看牌组。28 种基础牌另有 28 种升级版。若获得涡轮散热扇，同回合打出第三张攻击牌可获得 4 点盾；若装备 UPS 备用电源，结束回合时没有盾则获得 3 点盾。连同开战触发的预加载缓存，可以展示多个时机。'
           '|演示敌人与流程：第一章有 7 种普通敌人，3 组精英中有一组是双子，共 4 种精英角色。首领达里奥半血转阶段。单人沿分支推进至胜负结算；双人由两台设备建房、加入、选角并准备，房主开战后各自出牌，合作打完一场。')


def dneeds():
    s = dhead('整体设计', '我们想做什么样的游戏？')
    dcap(s, 40, 124, 405, '游戏需求', Dgray, 19)
    dcap(s, 529, 124, 391, '设计上的分工', Dblue, 19)
    rows = [
        ('单人沿地图闯关，双人合作打怪', '两种玩法共用一套战斗规则'),
        ('可以不断加入新卡牌、新敌人', '卡牌能组合效果，敌人各自选招'),
        ('电脑和手机能一起玩，都能建房', '把画面、联网和战斗规则分开'),
    ]
    for i, (need, choice) in enumerate(rows):
        y = 171 + i * 109
        dline(s, 40, y, 920, y)
        dtx(s, 40, y, 399, 108, need, 21.5, Dink)
        dar(s, 435, y + 54, 486, y + 54, Darr)
        dtx(s, 529, y, 391, 108, choice, 21.5, Dblue, True)
    dnotes(s, 27)


def darch():
    s = dhead('整体设计', '两种玩法，共用一个战斗内核')
    # Native PowerPoint nodes and connectors keep the diagram editable.
    for y, h, label, color in [
        (99, 68, '表现与交互', Dink),
        (191, 68, '游戏会话', Dblue),
        (283, 68, '玩法组织', Dpurple),
        (375, 141, '战斗内核', Dteal),
    ]:
        start = len(s.shapes)
        rect(s, 40, y, 880, h, Dpen[color])
        rect(s, 40, y, 4, h, color)
        dtx(s, 54, y, 120, h, label, 18.5, color, True, 'c')
        dgroup(s, start, label)

    left, mid, right = 289, 544, 799

    def node(x, y, label, color, width=180):
        dbox(s, x - width / 2, y - 22, width, 44, label, col=color, z=18,
             fill=WHITE, edge=color)

    node(mid, 133, '游戏场景', Dink)
    node(right, 133, '跨平台适配', Dink)
    dar(s, mid + 92, 133, right - 94, 133)

    for x, label in [(left, '本地会话'), (mid, '房主会话'), (right, '远端会话')]:
        node(x, 225, label, Dblue)
    dline(s, left, 179, right, 179, Darr, 1.8)
    dar(s, mid, 156, mid, 200, Darr, 1.8)
    for x in (left, right):
        dar(s, x, 179, x, 200, Darr, 1.8)
    dar(s, right - 92, 225, mid + 94, 225, Dblue)
    dtx(s, mid + 90, 198, 75, 24, 'TCP', 15, Dblue, True, 'c', MONO)
    dar(s, mid - 92, 225, left + 94, 225, Dblue)

    node(left, 317, '单人冒险', Dpurple)
    node(right, 317, '独立合作战斗', Dpurple)
    dar(s, left, 248, left, 292, Darr, 1.8)
    dpath(s, [(left, 271), (right, 271), (right, 292)], Darr, 1.8)

    node(mid, 409, '战斗引擎   BattleEngine', Dteal, 274)
    dpath(s, [(left, 340), (left, 363), (right, 363), (right, 340)], Darr, 1.8, False)
    dar(s, mid, 363, mid, 384, Darr, 1.8)
    dline(s, left, 446, right, 446, Dteal, 1.8)
    for x, label in [(left, '卡牌与效果'), (mid, '敌人策略'), (right, '遗物与触发器')]:
        node(x, 482, label, Dteal)
        dar(s, x, 432 if x == mid else 446, x, 457, Dteal, 1.8)

    dnotes(s, 22)


def deffects():
    s = dhead('战斗内核    /    卡牌', '一张卡牌，就是一组按顺序执行的效果')
    rows = [
        (134, '提示词越狱', '攻击 8 点', '施加 2 层易伤', Dblue),
        (218, '数据投毒', '攻击 5 点', '施加 3 层幻觉', Dteal),
        (302, '注意力检索', '攻击 7 点', '抽 1 张牌', Dpurple),
    ]
    for y, name, first, second, color in rows:
        dtx(s, 44, y, 185, 64, name, 21, color, True)
        dbox(s, 240, y, 266, 64, first, col=color, z=20)
        dar(s, 519, y + 32, 598, y + 32, color)
        dbox(s, 611, y, 305, 64, second, col=color, z=20)
    dsource(s, 42, 404, 467, 91, '''std::vector<std::shared_ptr<const IEffect>>
    effects;''', 17.4, 24)
    dtx(s, 548, 402, 377, 94, '组合已有的效果就能做新牌，\n引擎不用逐个判断卡名。', 19, Dink, ls=30)
    dnotes(s, 27, '引擎把本次出牌者、目标和消耗的能量交给各个效果的 enqueue，再执行队列中的动作。遇到需要选牌的动作，队列会暂停，等玩家选好再继续。')


def denemies():
    s = dhead('战斗内核    /    敌人', '引擎安排何时行动，敌人自己决定用哪一招')
    for x, pic, name, rule, color in [
        (45, 2, '合规审查哨兵', '按固定顺序循环攻击', Dblue),
        (490, 1, '首领达里奥', '被玩家打到半血时改变招式', Dteal),
    ]:
        dfig(s, enP[pic], x + 117, 113, 190, 142, name)
        dtx(s, x, 264, 424, 38, name, 21, color, True, 'c')
        dtx(s, x, 306, 424, 36, rule, 19, Dink, False, 'c')
    dline(s, 479, 135, 479, 335)
    for y, label, code, color in [
        (359, '选招 · IEnemyAI', 'enemy.intent = enemy.ai->decideIntent(*this, enemy);', Dblue),
        (424, '执行 · 按类型分派', 'std::visit(IntentExecutor{engine, self}, intent.payload);', Dteal),
    ]:
        dtx(s, 45, y, 180, 54, label, 18, color, True)
        dsource(s, 230, y, 685, 54, code, 18, 24, color)
    dtx(s, 45, 486, 870, 37, 'EnemyIntent 用 std::variant 保存一种行动，攻击和给队友加盾各有自己的参数。', 16.5, Dgray)
    dnotes(s, 30, '玩家把达里奥打到半血或以下，他还活着时，refreshIntentOnStateChange 会把预告改成终极封号令。若在敌方回合因幻觉或反伤跨线，则保留已预告的招式，下一轮才转阶段。'
           '|下面两行分别取自选招和执行环节。EnemyIntent 的 payload 用 std::variant 表示五种行动之一。攻击有目标、伤害和次数，给队友加盾只需目标和盾值。实际行动时，std::visit 按类型调用对应的处理逻辑。增加使用已有招式的新策略，不用改回合循环。')


def dlife():
    s = dhead('玩法复用    /    一场战斗和一局游戏', '单人把多场战斗串起来，双人一起打一场')
    for y, title, owner, contents, color in [
        (131, '单人冒险', 'AdventureRun', '跨关保留生命、牌组和遗物', Dblue),
        (258, '双人合作', 'StandaloneBattle', '双方选好角色，开始独立战斗', Dteal),
    ]:
        dtx(s, 42, y, 117, 95, title, 20, color, True)
        dbox(s, 171, y, 355, 95, owner, contents, color, 20, 17.5)
        dar(s, 536, y + 47.5, 609, y + 47.5, color)
    dbox(s, 620, 131, 298, 222, 'BattleEngine', '只管当前这一场的\n手牌、能量与敌人', Dink, 23, 19)
    dsource(s, 42, 391, 471, 114, '''using Mode = std::variant<
    std::monostate, game::AdventureRun,
    StandaloneBattle>;''', 17.4, 24)
    dtx(s, 551, 394, 375, 108, '本地会话只有三种状态：\n空闲、冒险或独立战斗。', 19, Dink, ls=30)
    dnotes(s, 22, 'AdventureRun 用 unique_ptr 独占当前战斗。图中两条线表示两种持有方式，并不同时存在。这一点写在左下角的 variant 里，切换模式时旧对象随之销毁。')


def dturn():
    s = dhead('玩法复用    /    玩家与回合', '所有存活玩家都结束行动后，才轮到敌人')
    for y, name, players, result, color in [
        (134, '单人', '甲已结束', '敌人行动', Dblue),
        (222, '双人', '甲已结束，乙还在行动', '乙可以继续出牌', Dteal),
        (310, '双人', '甲、乙都已结束', '敌人行动', Dblue),
    ]:
        dtx(s, 43, y, 92, 64, name, 20, Dgray, True)
        dbox(s, 150, y, 389, 64, players, col=Dink, z=19)
        dar(s, 555, y + 32, 621, y + 32, color)
        dbox(s, 637, y, 280, 64, result, col=color, z=19)
    dline(s, 42, 412, 918, 412)
    dtx(s, 42, 433, 876, 56, '每名玩家分别记录是否结束行动，单人和双人就能用同一条回合规则。', 19.5, Dink)
    dnotes(s, 16)


def dsessions():
    s = dhead('接入方式    /    会话接口', '同一个战斗画面，接入三种会话')
    dbox(s, 42, 167, 226, 226, '游戏画面', '提交操作\n读取战况', Dink, 23, 19)
    dtx(s, 42, 396, 226, 44, 'IGameSession', 19, Dblue, True, 'c', MONO)
    dline(s, 269, 280, 310, 280, Darr, 1.8)
    dline(s, 310, 165, 310, 393, Darr, 1.8)
    for y, role, kind, route, color in [
        (121, '单人', 'LocalGameSession', '本机直接结算', Dblue),
        (235, '房主', 'HostLocalSession', '在本机提交自己的操作', Dteal),
        (349, '访客', 'RemoteGameSession', '通过网络提交给房主', Dteal),
    ]:
        dar(s, 310, y + 44, 355, y + 44, Darr, 1.8)
        dbox(s, 360, y, 275, 88, role, kind, color, 19, 17)
        dtx(s, 672, y, 252, 88, route, 18.2, Dink)
    dtx(s, 42, 461, 878, 50, '进入战斗时选好会话，出牌时就不需要区分本机还是网络。', 20, Dblue, True)
    dnotes(s, 20, '单人开局时，选角界面调用传入的工厂函数创建本地会话。联机时，房主画面通过 HostLocalSession 提交，访客通过 RemoteGameSession 发送请求。两边的请求都交给房主的 HostGameSession，由它校验席位，再交给 LocalGameSession 结算。')


def dnetwork():
    s = dhead('接入方式    /    双人联机', '房主统一结算，双方只看到自己的手牌')
    with Image.open(ROOT / 'docs/lan-evidence/04_battle_distinct_hands.png') as screen:
        for x, left, label, color in [(42, 11, '房主画面', Dblue), (497, 994, '访客画面', Dteal)]:
            dtx(s, x, 105, 421, 39, label, 19.5, color, True, 'c')
            dfig(s, screen.crop((left, 39, left + 915, 689)), x, 154, 421, 299, label + '实测截图')
    dtx(s, 40, 464, 880, 54, '早期版本双窗口实测：敌人生命值相同，底部手牌不同。', 19, Dink, False, 'c')
    dnotes(s, 27, '截图只用于比较两端视角。当前版本已为联机角色装配初始遗物，小肥鱼标准开局首回合抽 7 张。房主按接收者移除队友的手牌、抽牌堆和弃牌堆明细，再分发战况。|Windows 和 Android 交换房主的双机实测对应 23f1bdd，见备答页 A2，不是第 6 版协议的双机实测。')


def dclose():
    s = dhead('扩展设想', '如果下一版让两个人一起闯完整张地图呢？')
    for x, label, rows, color in [
        (43, '可以沿用', ['卡牌效果和敌人招式', '双人出牌和回合规则', '已有的房间和连接'], Dteal),
        (501, '需要设计', ['两个人怎样选下一站？', '战后奖励怎么分？', '怎样同步两个人的冒险进度？'], Dblue),
    ]:
        rect(s, x, 139, 416, 253, Dpen[color])
        dtx(s, x + 26, 155, 360, 42, label, 22, color, True)
        for i, text in enumerate(rows):
            dtx(s, x + 26, 211 + 53 * i, 370, 44, text, 19, Dink)
    dline(s, 43, 433, 917, 433)
    dtx(s, 43, 449, 874, 55, '要重新设计的是两个人如何一起闯关，不必重写每一场战斗。', 21, Dink, True, 'c')
    dnotes(s, 23)


def dmap():
    s = dhead('路线与成长', '路线随机生成，什么时候值得挑战精英？')
    dtx(s, 41, 101, 878, 38, '首层任选起点，分岔处可避开精英。进入问号节点，才知道是普通战还是带商店的营火。', 18.5, Dgray)
    stages = [
        ('第 1–5 层', '单敌战起步\n第 4 层起加强', Dblue),
        ('第 6–8 层', '可到营火\n可挑战精英', Dgold),
        ('第 9 层', '遗物补给仓\n领补给再交易', Dteal),
        ('第 10–14 层', '双敌战为主\n末两层无营火', Dgold),
        ('第 15–16 层', '先到营火\n再战达里奥', Dblue),
    ]
    for i, (layer, rule, color) in enumerate(stages):
        x = 40 + i * 181
        dbox(s, x, 164, 156, 111, layer, rule, color, 18.5, 16.5)
        if i:
            dar(s, x - 23, 219, x - 3, 219, Darr, 1.7)
    dline(s, 40, 312, 920, 312)
    for x, title, first, second, color in [
        (41, '牌组已成形，挑战精英', '胜利得 35 金，普通战只有 20 金。', '还可获得遗物，并有机会选到稀有牌。', Dgold),
        (496, '生命紧张，优先找营火', '休整可回复生命上限的 30%。', '也可放弃休整，免费升级一张牌。', Dteal),
    ]:
        dtx(s, x, 338, 420, 45, title, 21, color, True)
        dtx(s, x, 395, 423, 85, first + '\n' + second, 18.5, Dink, ls=35)
    dline(s, 479, 345, 479, 473)
    dnotes(s, 30, '这是楼层节奏示意，不是某个种子的实测路线。前 3 层每场只遇一名敌人，从哨兵、寄居蟹和水母中选。第 4、5 层有更复杂的单敌战和双哨兵。第 6 至 8 层已有营火，精英只出现在第 7 或第 8 层中的一层。第 9 层补给后，第 10 至 14 层以双敌战为主，也可挑战精英。第 13、14 层没有营火，第 15 层必有营火，之后才是首领。'
           '|第 6 至 8 层和第 10 至 12 层有问号，进入才揭开普通战或营火。沿途不会连续遇到两场精英，也不会连续经过两个营火。'
           '|精英战三选一的每个候选位都有 10% 的稀有牌权重，普通战没有。精英还奖励一件遗物；本章最多新增三件，无法发放时补偿 40 金。第 9 层补给仓提供免费遗物选择，无法领取时同样补偿。'
           '|营火的休整和免费升级二选一，大肥鱼最多回 24 点，小肥鱼最多回 21 点，随机商人的交易另算。演示时可先看通往首领的分支，再换种子比较连线，最后用原种子重开。地图生成与战斗、奖励使用独立的随机流。')


def dplatform():
    s = dhead('跨端合作', '电脑和手机都能当房主')
    for y, src, dst, color in [
        (140, 'Windows 电脑建房', 'Android 手机加入', Dblue),
        (262, 'Android 手机建房', 'Windows 电脑加入', Dteal),
    ]:
        dbox(s, 55, y, 335, 84, src, col=color, z=21)
        dar(s, 407, y + 42, 550, y + 42, color)
        dbox(s, 568, y, 335, 84, dst, col=color, z=21)
    dline(s, 55, 398, 903, 398)
    dtx(s, 55, 412, 848, 80, '早期版本实测：Windows 电脑和魅族 22 手机通过 Tailscale 联机，\n交换房主后均完成了合作战斗。', 19, Dink, False, 'c', ls=29)
    dnotes(s, 25, '这两次跨端验证是在平衡调整前完成的，不代表新版协议已做同样的设备实测。鼠标和触摸的区别由界面处理。选择本地还是远端会话取决于房间身份，不取决于手机或电脑。|现场演示使用相同版本的两端，接入互通的局域网或 Tailscale 网络。房主创建房间，访客填房主的可达 IPv4 地址和同一端口。双方选角、准备后由房主开始战斗。')


dsequence = [dtitle, dteam, droles, dneeds, darch, deffects, denemies, dlife, dturn, dsessions, dnetwork, dclose]
dappendix = [dmap, dplatform]


def dmakefinal() -> None:
    pstart()
    pdeck.core_properties.subject = "程序设计范式课程项目答辩 · 单人冒险与双人合作的共享战斗模型"
    pdeck.core_properties.title = "Spire · 联机卡组构筑冒险"
    for build in (*dsequence, *dappendix):
        build()
    pdeck.save(pptfile)


def export_pdf() -> bool:
    if wc is None:
        print("PowerPoint COM unavailable; PDF not exported", file=sys.stderr)
        return False
    app = wc.DispatchEx("PowerPoint.Application")
    pres = None
    try:
        pres = app.Presentations.Open(str(pptfile), -1, 0, 0)
        pres.SaveAs(str(pppdf), 32)
        return True
    finally:
        if pres is not None:
            pres.Close()
        if app.Presentations.Count == 0:
            app.Quit()


def main() -> int:
    dmakefinal()
    print(f"wrote {pptfile}")
    try:
        if export_pdf():
            print(f"wrote {pppdf}")
    except Exception as exc:
        print(f"PDF export unavailable ({exc})", file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
