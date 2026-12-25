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

try:
    import win32com.client as wc
except ImportError:
    wc = None

ROOT = Path(__file__).resolve().parents[2]
OUT = Path(__file__).resolve().parent
pptfile = OUT / "Spire-程序设计范式期末答辩.pptx"
pppdf = OUT / "Spire-程序设计范式期末答辩.pdf"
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
 global pdeck,refsP
 pdeck=Presentation();pdeck.slide_width=PP(960);pdeck.slide_height=PP(540);pdeck.core_properties.title='Spire｜联机卡组构筑冒险';pdeck.core_properties.subject='同济大学 · 程序设计范式期末项目答辩';pdeck.core_properties.author='Spire 项目组';pdeck.core_properties.last_modified_by='Spire 项目组';pdeck.core_properties.comments='';pdeck.core_properties.keywords='C++20, OOP, Cocos2d-x, 跨平台, 双人合作';refsP=[]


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


def dhead(section,title,sub=None):
 s=rawslide(WHITE);i=len(pdeck.slides);s._element.cSld.set('name',title)
 if i <= len(dsequence):
  number=f'{i:02d}  /  {len(dsequence)}'
 else:
  section='备答    /    '+section
  number=f'A{i-len(dsequence)}  /  A{len(dappendix)}'
 dtx(s,40,15,748,22,section,13.5,Dblue,True);dtx(s,788,14,132,23,number,14,Dmut,False,'r',MONO)
 dtx(s,39,43,888,46,title,29.5,Dink,True)
 if sub:dtx(s,40,96,884,31,sub,18.5,Dgray,False)
 return s


def dnotes(s,secs,script):
 label=f'建议用时：{secs} 秒' if len(pdeck.slides)<=len(dsequence) else '备答材料，按提问选讲'
 s.notes_slide.notes_text_frame.text=label+'\n\n'+script.strip().replace('|','\n\n')
 refsP.append((secs,script))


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
 dtx(s,50,335,480,76,'从单人到联机，谁决定这一击的伤害？',21.5,Dink)
 dtx(s,50,463,651,33,'选题三     /     C++20     /     Cocos2d-x 4.0',16,Dgray)
 dfig(s,charP[5],550,83,287,319,'大肥鱼');dfig(s,charP[6],709,230,222,204,'小肥鱼')
 dnotes(s,18,'我们做的 Spire 是一款回合制卡牌游戏。一个人可以沿地图冒险，两个人也可以用不同设备合作打一场战斗。我想用一张最普通的攻击牌，讲清楚我们为什么这样划分对象的职责。')

def dcase():
 s=dhead('设计问题    /    一次出牌','同一张「Token 冲击」，为什么有时打 6 点，有时打 9 点？','普通版卡牌，攻击同一个没有护盾的敌人。易伤会使接下来的攻击伤害增加一半。')
 for x,card,owner in [(40,'prompt_jailbreak','甲的手牌'),(213,'token_strike','乙的手牌')]:
  dfig(s,ROOT/'assets'/'cards'/(card+'.png'),x,167,156,234,card)
  dtx(s,x,411,156,40,owner,16.5,Dgray,True,'c')
 for y,first,second,dmg,col in [(156,'乙先出冲击','目标还没有易伤','6 点',Dblue),(310,'甲先出越狱','乙攻击易伤目标','9 点',Dteal)]:
  dtx(s,410,y,506,31,first,19,col,True)
  dline(s,410,y+40,920,y+40)
  dtx(s,410,y+51,225,56,second,17.8,Dink)
  dar(s,612,y+79,665,y+79,col)
  dtx(s,677,y+52,151,55,'冲击造成',18,Dgray)
  dtx(s,800,y+42,119,73,dmg,34,col,True,'r')
 dbox(s,40,463,880,51,'单人可以自己决定先打哪张牌。换成两个玩家、两台设备，谁说了算？',col=Dink,z=18.3)
 dnotes(s,40,'左边这张牌先攻击，再施加易伤。右边的 Token 冲击只写着造成六点伤害。如果两张牌都在我手里，我会先打左边这张，再用冲击打出九点。|现在把两张牌分给两个玩家。乙松开鼠标时，可能还没看到甲刚施加的易伤。如果让每个人的画面自行扣血，两边就会算出不同的结果。我们因此先确定一条规则：玩家只提出要做什么，战斗对象根据结算那一刻的状态决定结果。')

def dmodes():
 s=dhead('变化二    /    从一场战斗到一局游戏','离开战斗之后，哪些状态还应该留下？','冒险要把这一战的结果带到下一站。合作模式则保留联机房间，下一战重新发牌。')
 for y,role,what,col,boxes,loop in [
  (165,'单人冒险','目标：击败首领',Dblue,[('选路线','查看敌人与奖励'),('一人作战','选择出牌顺序'),('战后构筑','保留生命，选牌或跳过')],'用调整后的牌组进入下一站，直至首领战'),
  (339,'双人合作','目标：共同取胜',Dteal,[('进入房间','各自选角并准备'),('两人作战','各有手牌与能量'),('共同结算','同步胜负，返回房间')],'可在原房间再战，不沿用上一场的牌组变化')]:
  dtx(s,40,y+8,157,36,role,23,col,True);dtx(s,40,y+47,155,30,what,17,Dgray)
  for (x,w),(h,t) in zip([(205,188),(445,188),(685,235)],boxes):dbox(s,x,y,w,88,h,t,col,19.5,17)
  dar(s,396,y+44,440,y+44,col);dar(s,636,y+44,680,y+44,col)
  dpath(s,[(801,y+90),(801,y+123),(299,y+123),(299,y+93)],col,1.65)
  width=388 if y<200 else 414
  rect(s,550-width/2,y+107,width,32,WHITE);dtx(s,550-width/2,y+107,width,32,loop,16.5,col,False,'c')
 dline(s,40,315,920,315)
 dnotes(s,31,'换牌和换敌人都发生在一场战斗里面。现在把范围扩大到一局游戏。单人获胜后，奖励牌要带进下一战；热补丁临时升过级的手牌却不能带过去。|双人打完后保留的是房间和席位，不需要一张冒险地图。两条路线中间都需要战斗，两边的开局和收尾不同。我们按状态需要保留多久，决定把它放在哪个对象里。')

def droles():
 s=dhead('游戏设计    /    单人冒险的角色定位','大肥鱼擅长连续攻击，小肥鱼依靠持续伤害','标准开局的十张牌中有九张相同。差异来自第十张牌、自动生效的初始遗物，以及战后能选到哪些牌。')
 for x,w,t in [(42,142,'角色'),(207,200,'初始遗物的作用'),(448,192,'起始牌的作用'),(704,216,'适合补进牌组的牌')]:
  dtx(s,x,144,w,31,t,16.5,Dmut,True,'c')
 dline(s,40,182,920,182);dline(s,40,348,920,348)
 for y,k,hero,hp,c,rt,rp,rule,rc,what,card,combo in [(190,0,'大肥鱼','80 点生命',Dblue,4,'自动备份','获胜后最多回复 4 点生命，\n减轻连续作战的消耗。','提示词越狱','使目标易伤，后续攻击\n伤害增加一半，向下取整。','MoE 稀疏激活','连续攻击两次，每次 5 点。\n目标易伤时，每次 7 点。'),(357,11,'小肥鱼','70 点生命',Dteal,5,'预加载缓存','首回合多抽两张牌，\n更容易凑齐配合。','数据投毒','叠加“幻觉”。敌人行动前\n按层数掉血，随后减一层。','开源裂变','把已有的幻觉层数翻倍，\n例如从 3 层变成 6 层。')]:
  dfig(s,charP[k],57,y,109,91,hero);dtx(s,40,y+93,144,29,hero,20,c,True,'c');dtx(s,40,y+122,144,25,hp,16.5,Dmut,False,'c')
  dfig(s,relP[rt],283,y+1,43,39,rp);dtx(s,190,y+39,230,31,rp,19,c,True,'c');dtx(s,185,y+74,240,61,rule,16.5,Dink,False,'c',ls=24.5)
  dtx(s,423,y+26,243,34,rc,20,c,True,'c');dtx(s,420,y+65,249,66,what,16.5,Dink,False,'c',ls=25)
  dar(s,659,y+77,688,y+77,c)
  dtx(s,700,y+26,220,34,card,20,c,True,'c');dtx(s,694,y+65,232,66,combo,16.5,Dink,False,'c',ls=25)
 dnotes(s,42,'这两名角色共用基础攻击和防御，区别是如何把有限的能量换成伤害。大肥鱼能让敌人进入易伤状态，适合趁这个时机连续进攻。她的生命上限更高，胜利后还有一定恢复，可以承受一些换血。|小肥鱼则要尽早积累幻觉。它是一种按层数持续扣血的状态，即使下一回合用能量防守，之前积累的层数仍然起作用。多抽两张起手牌能更早找到需要的牌。最右列展示的是后续可选的卡牌，数值按未升级且没有其他加成计算。')

def dmap():
 s=dhead('游戏设计    /    路线与成长','路线的风险会影响牌组的成长机会','第一章共 11 层。以第 6 层为例，三条路都通向补给仓，但只有精英战的选牌奖励可能出现稀有牌。')
 dcap(s,40,145,413,'第 5 至 7 层的实际连接关系',Dink)
 dbox(s,142,191,225,47,'热补丁廊道',col=Dink,z=18)
 for x,c,t,t2 in [(40,Dgold,'算力中心','精英战'),(189,Dblue,'巡检通道','普通战'),(338,Dgold,'风控终端','精英战')]:
  dbox(s,x,280,131,72,t,t2,c,17.5,16)
  xc=x+65.5
  if x!=189:
   dpath(s,[(254.5,239),(254.5,257),(xc,257),(xc,275)],Darr,1.8);dpath(s,[(xc,353),(xc,377),(254.5,377)],Darr,1.8,False)
 dar(s,254.5,239,254.5,275,Darr,1.8);dar(s,254.5,353,254.5,395,Darr,1.8)
 dbox(s,142,399,225,47,'遗物补给仓',col=Dink,z=18)
 dcap(s,506,145,415,'角色限定卡池，战斗类型决定稀有度分布',Dblue,17.5)
 dsource(s,506,186,414,117,'''rewardChoices_ = drawRewards(
    config_.character, registry_,
    rng_, tier);''',17.8,25)
 dtx(s,506,310,413,57,'例如，小肥鱼想获得稀有牌“开源裂变”，\n就有理由选择两侧的精英战。',17.5,Dgray,False,ls=25.8)
 dcap(s,506,382,410,'从三张候选牌中选一张，写入本次冒险的牌组',Dteal,17)
 dsource(s,506,418,414,78,'''masterDeck_.push_back(
    rewardChoices_[choiceIndex]);''',17.8,24,Dteal)
 dnotes(s,38,'角色的构筑方向也会影响路线选择。例如，小肥鱼希望用开源裂变放大幻觉。它属于小肥鱼能获得的稀有牌。中间走普通战，稀有牌的抽取权重是零；挑战两侧任一精英，才有机会把它加入牌组。|右边的第一段代码生成奖励。角色决定从哪些牌里抽，战斗类型决定各档的权重。第二段只保存玩家最终选中的牌。这样，地图负责安排挑战，角色和奖励规则共同决定能获得什么。')

def darch():
 s=dhead('总体架构    /    一次出牌经过的对象','场景提交牌和目标，只有战斗引擎结算伤害','场景不提交伤害值。无论谁出牌，引擎都在处理这次请求时检查目标身上的易伤。')
 for x,who,work,sub,idn,c in [(40,'游戏场景','玩家选了什么','把拖动转换成出牌请求，\n按最新战况更新画面。','GameSessionScene',Dink),(371,'游戏会话','操作交给谁','交给本机或房主，\n取回结算后的战况。','IGameSession',Dblue),(702,'战斗引擎','这次攻击算多少','检查目标与状态，\n结算伤害和剩余生命。','BattleEngine',Dteal)]:
  n=len(s.shapes);rect(s,x,168,218,201,Dpen[c]);dtx(s,x+4,181,210,38,who,23,c,True,'c');dtx(s,x+4,220,210,28,idn,16.5,Dgray,False,'c',MONO if c==Dblue else FONT);dline(s,x+19,258,x+199,258,'B9CCDA');dtx(s,x+4,268,210,30,work,17.5,c,True,'c');dtx(s,x+5,300,208,54,sub,16.5,Dink,False,'c',ls=25);dgroup(s,n,who)
 for x,top,back in [(258,'提交请求','返回快照'),(589,'调用规则','结算结果')]:
  dtx(s,x+2,182,109,34,top,16,Dblue,True,'c');dar(s,x+5,223,x+107,223,Dblue,2.25);dar(s,x+108,308,x+6,308,Dteal,2.25);dtx(s,x+2,312,109,34,back,16,Dteal,True,'c')
 dcap(s,40,384,360,'请求：牌的实例编号和可选目标',Dblue,16.5)
 dsource(s,40,418,348,100,'''struct PlayCard {
    CardInstanceId cardUid = 0;
    std::optional<ActorId> targetId;
};''',15.6,20)
 dcap(s,410,384,512,'引擎：计算攻击伤害时检查易伤（节选）',Dteal,16.5)
 dsource(s,410,418,510,100,'''if (target && target->statusStacks(
        StatusType::Vulnerable) > 0) {
    effective64 = effective64 + effective64 / 2;
}''',16,20,Dteal)
 dnotes(s,40,'蓝色箭头传操作，绿色箭头传回结果。左下角是场景真正提交的出牌参数。它只告诉会话是哪张牌、指向哪个目标，没有六点还是九点这个字段。右下角是引擎计算攻击伤害的代码。中间的会话负责把请求送到拥有战斗对象的地方，再给场景一份可用于绘制的状态副本，也就是快照。|下面用三个变化检验这张图：换一张牌或一个敌人，换一场战斗的组织方式，最后把操作换到另一台设备上。每次看哪些代码需要动，哪些可以保持不变。')

def dlife():
 s=dhead('变化二    /    所有权与生命周期','一局会话只能处于一种模式','冒险中的战斗随节点创建和释放；独立战斗不需要地图。两种模式都把出牌交给 BattleEngine。')
 for y,role,mode,detail,col in [(149,'单人冒险','AdventureRun','保留生命、牌组和遗物',Dblue),(246,'双人合作','StandaloneBattle','保留本场的开局配置',Dteal)]:
  dtx(s,40,y,104,72,role,18.5,col,True)
  dbox(s,145,y,202,72,'LocalGameSession',col=col,z=17.5)
  dar(s,350,y+36,397,y+36,col)
  dbox(s,402,y,245,72,mode,detail,col,17.8,16)
  dar(s,650,y+36,697,y+36,col)
  dbox(s,702,y,218,72,'BattleEngine','本场手牌和能量',col,18,16)
 dcap(s,40,345,447,'会话：空闲、冒险、独立战斗三选一',Dblue,17.5)
 dsource(s,40,382,414,127,'''using Mode = std::variant<
    std::monostate,
    game::AdventureRun,
    StandaloneBattle>;''',17.5,24)
 dcap(s,482,345,438,'冒险：只在战斗节点持有战斗对象',Dteal,17.5)
 dsource(s,482,382,438,68,'''std::unique_ptr<BattleEngine>
    activeBattle_;''',17.8,23,Dteal)
 dtx(s,482,455,441,60,'战后收回剩余生命，释放战斗对象。\n下一场重新发牌，临时升级随上一场结束。',16.8,Dgray,ls=25)
 dnotes(s,44,'这两条线表示二选一，不是同时创建两套战斗。原来这里有两根独立的指针，切换时必须记住清掉另一根。现在左下角用 variant 表达三种状态：没开局、一局冒险，或者一场独立战斗。切换模式就会销毁旧对象。|右下角解决的是另一件事。冒险在看地图时仍然存在，但暂时没有战斗，所以它用 unique_ptr 独占当前战斗。出牌时会话只借用当前引擎。这样，模式之间的互斥和一场战斗的寿命分别由类型表达。')

def dturn():
 s=dhead('变化二    /    从一名玩家到两名玩家','人数变了，推进回合的条件不变','每名玩家各有手牌、能量和结束标记。两人可以交错出牌，但整场战斗只有一个当前阶段。')
 dcap(s,40,143,455,'战斗对象用两个容器分别保存玩家和敌人',Dblue)
 dsource(s,40,181,467,74,'''std::vector<PlayerState> players_;
std::vector<EnemyState> enemies_;''',17.8,24.7)
 dcap(s,40,274,467,'检查所有存活玩家是否都已结束个人回合',Dblue)
 dsource(s,40,309,467,193,'''bool
BattleEngine::allLivingPlayersEndedTurn() const {
  for (const auto& player : players_) {
    if (player.isAlive() && !player.endedTurn) {
      return false;
    }
  }
  return true;
}''',15.7,19.6)
 dbox(s,559,151,339,53,'一名玩家结束个人回合',col=Dink,z=18.5)
 dar(s,728.5,206,728.5,231)
 dbox(s,559,235,339,71,'所有存活玩家都结束了吗？','逐个检查玩家的结束标记',Dblue,18.5,16.5)
 for side,word,col,x,title,desc in [(0,'否',Dteal,532,'仍是玩家阶段','其他人继续行动'),(1,'是',Dblue,737,'进入敌方阶段','敌人依次行动')]:
  mid=x+90;dpath(s,[(728.5,307),(728.5,337),(mid,337),(mid,384)],col,2);dtx(s,mid+12,343,59,29,word,17,col,True)
  dbox(s,x,388,180,83,title,desc,col,18,16)
 dtx(s,532,477,385,31,'单人战斗同样适用：只需检查一名玩家。',15.5,Dmut,False,'c')
 dnotes(s,38,'一场战斗里，玩家甲结束了个人回合，乙还能够出牌。这个时候，战斗仍处在玩家阶段。左边的两个 vector 分别保存参战的玩家和敌人，是否结束行动则记录在每个玩家身上。|看左下角的判断，只要找到一个还活着而且没有结束的玩家，就先不让敌人行动。单人时一次结束就能推进，双人时两人可以交错出牌。这里不需要根据单机、联机分别写回合循环。')

def deffects():
 s=dhead('变化一    /    卡牌的组合与多态','换一张牌，先看已有的效果能否组合','「提示词越狱」先攻击，再施加易伤。换掉第二个效果，就能让攻击附带其他能力。')
 for j,(col,name,dmg,kind) in enumerate([(Dblue,'提示词越狱','攻击 8 点','施加 2 层易伤'),(Dteal,'数据投毒','攻击 5 点','施加 3 层幻觉'),(Dpurple,'注意力检索','攻击 7 点','抽 1 张牌')]):
  top=147+j*53;dtx(s,40,top,153,43,name,18.5,col,True)
  dbox(s,189,top,302,43,dmg,col=col,z=18);dar(s,496,top+21.5,569,top+21.5,col);dbox(s,574,top,346,43,kind,col=col,z=18)
 dcap(s,40,317,385,'卡牌定义：按顺序保存效果对象',Dblue)
 dsource(s,40,354,390,85,'''std::vector<
    std::shared_ptr<const IEffect>
> effects;''',17.6,22.5)
 dtx(s,40,445,399,69,'每个效果都实现 IEffect 接口。\n组合已有的效果，就能定义一张新牌。',17,Dink,False,ls=25)
 dcap(s,452,317,468,'战斗引擎：按顺序调用各个效果的虚函数',Dteal)
 dsource(s,452,354,468,118,'''for (const auto& effect : played.def->effects) {
    if (effect) {
        effect->enqueue(ctx);
    }
}''',16.25,21.1,Dteal)
 dtx(s,452,478,472,34,'每个效果把本次要执行的动作放进队列。',17,Dink)
 dnotes(s,44,'卡牌定义保存一组效果，战斗中的每张牌引用相应的定义。看上面三张普通版卡牌，第一步的伤害可以用同一类效果表示，只是数值不同。要把第二步从施加状态改成抽牌，就换成抽牌效果。|左边用 vector 保留先后顺序，用指向常量的智能指针保存不同种类的效果。右边的循环不判断卡名，而是调用各个效果的虚函数。它们根据这次出牌的角色和目标，把具体动作放进队列，伤害计算仍由战斗引擎统一完成。')

def dpause():
 s=dhead('变化一    /    动作队列与玩家选择','遇到需要选牌的效果，战斗如何暂停和继续？','普通版“热补丁”先提供 4 点护盾，再让玩家选一张手牌升级。选哪张牌，要等下一次输入才能知道。')
 for j,(x,w,c,t,sub) in enumerate([(40,175,Dink,'打出热补丁','消耗 1 点能量'),(256,170,Dblue,'获得护盾','立即加 4 点'),(466,237,Dgold,'等待玩家选牌','记住谁能选、能选哪些牌'),(743,177,Dteal,'完成升级','仅本场战斗有效')]):
  dbox(s,x,164,w,83,t,sub,c,18.5,16)
  if j:dar(s,x-36,205.5,x-5,205.5,c,2.1)
 dline(s,52,268,426,268,Dblue,1.8);dtx(s,40,272,395,31,'第一次输入：打出热补丁，先结算护盾',16.5,Dblue,True,'c')
 dline(s,467,268,920,268,Dteal,1.8);dtx(s,463,272,458,31,'第二次输入：选定要升级的手牌，继续结算',16.5,Dteal,True,'c')
 dcap(s,40,323,407,'引擎保存未完成的动作和待选信息',Dblue,17.3)
 dsource(s,40,360,416,112,'''std::list<std::unique_ptr<IAction>>
    actionQueue_;
std::optional<PendingCardSelection>
    pendingSelection_;''',17.2,22.5)
 dtx(s,40,475,420,39,'待选信息存在时，引擎暂停执行队列。',16.6,Dgray)
 dcap(s,483,323,438,'玩家选定并完成升级后，继续处理队列',Dteal,17.3)
 dsource(s,483,360,437,112,'''pendingSelection_.reset();
drainActionQueue();
if (!pendingSelection_)
    finishPlayedCard();''',17.5,22.5,Dteal)
 dtx(s,483,475,443,39,'之前获得的护盾保留，不重复扣费或加盾。',16.6,Dgray)
 dnotes(s,41,'为什么不直接在一次函数调用中把所有效果做完？普通版热补丁就需要两次输入。打出它时，战斗已经扣过能量、加了护盾，接下来要玩家指定一张可以升级的手牌。此时引擎把候选牌和选择者保存在左边的 optional 里，暂停执行队列，把选择交还给界面。|玩家选好后，战斗对象升级那张手牌，清除这次待选信息，继续处理队列。不再有待选项时，才把热补丁放进弃牌堆。整个过程不需要重放第一次操作。')

def denemies():
 s=dhead('变化一    /    敌人的继承与动态多态','战斗引擎决定何时行动，敌人策略决定用哪一招','敌人必须提前公布下一招。哨兵按固定顺序攻击，首领还会根据当前生命改变已经公布的招式。')
 dcap(s,40,144,465,'策略接口：根据战况和自身状态选招（节选）',Dblue,17.3)
 dsource(s,40,180,457,149,'''class IEnemyAI {
public:
    virtual ~IEnemyAI() = default;
    virtual EnemyIntent decideIntent(
        const BattleEngine& engine,
        const EnemyState& self) = 0;
};''',16.6,19.5)
 dcap(s,40,345,461,'首领策略：继承接口并实现选招规则（节选）',Dteal,17.3)
 dsource(s,40,380,457,141,'''class BossDarioAI final : public IEnemyAI {
public:
    EnemyIntent decideIntent(
        const BattleEngine& engine,
        const EnemyState& self) override;
};''',16.8,20.9,Dteal)
 dcap(s,522,144,403,'引擎通过策略指针调用同一个函数',Dblue,17.3)
 dsource(s,522,180,398,78,'''enemy.intent =
    enemy.ai->decideIntent(*this, enemy);''',15.75,22.5)
 for mid,pic,lab,what,clr in [(617,2,'首战哨兵','依次攻击 10、9、12 点\n之后循环',Dblue),(825,1,'首领达里奥','被玩家打到半血时\n改用“终极封号令”',Dteal)]:
  dpath(s,[(721,260),(721,277),(mid,277),(mid,294)],Darr,1.8);dfig(s,enP[pic],mid-46,300,92,78,lab);dtx(s,mid-95,378,190,29,lab,18,clr,True,'c');dtx(s,mid-100,406,200,51,what,15.9,Dink,False,'c',ls=22.5)
  dpath(s,[(mid,459),(mid,473),(721,473)],Darr,1.7,False)
 dar(s,721,472,721,486,Darr,1.8);dbox(s,524,489,396,36,'统一得到行动预告，交给界面显示',col=Dink,z=16.5)
 dnotes(s,47,'有的差异可以用参数表示，有的差异在于决策过程本身。第一关的哨兵只需记住下一次攻击排第几。首领达里奥还要记录阶段。如果玩家把他的生命从一半以上打到一半或以下，首领策略就会重新选招，界面也随之更新。|左边摘出基类和首领对应的同一个虚函数。输入是战斗状态和敌人自身，输出是行动预告。每个敌人持有一个指向策略基类的指针，右边这句会调用实际策略的实现。增加另一种选招方式时，在新策略里表达规则，创建敌人时配给它，不必修改回合循环。')

def dcontract():
 s=dhead('变化三    /    从一台设备到两台设备','本机可以马上结算，访客要等房主回复','双人规则解决谁还能出牌。两台设备带来另一个问题：提交操作时，结果可能还没有到达。')
 dcap(s,40,144,456,'场景可调用的抽象接口（节选）',Dblue)
 dsource(s,40,181,460,290,'''class IGameSession {
public:
    virtual ~IGameSession() = default;
    virtual GameSnapshot snapshot() const = 0;

    virtual void submit(
        RequestContext, Request) = 0;

    virtual std::vector<Update>
        drainUpdates() = 0;
};''',16.5,23.2)
 dtx(s,40,476,462,41,'本地会话和远端会话都实现这组操作。',17,Dgray)
 dbox(s,529,151,119,44,'场景',col=Dink,z=17.5);dbox(s,801,151,119,44,'会话',col=Dblue,z=17.5)
 dline(s,588.5,195,588.5,506,'A8BED3',1.5);dline(s,860.5,195,860.5,506,'A8BED3',1.5)
 for y,t,back in [(234,'snapshot()',False),(278,'当前战况快照',True),(342,'submit(上下文, EndTurn{})',False),(451,'drainUpdates()',False),(501,'更新：甲已结束，乙仍可行动',True)]:
  clr=Dteal if back else Dblue
  dtx(s,591,y-34,267,31,t,16.1 if back else 17.1,clr,not back,'c',FONT if back else MONO)
  dar(s,858 if back else 591,y,591 if back else 858,y,clr,2.05)
 dtx(s,591,344,267,32,'甲请求结束个人回合',16.3,Dgray,False,'c')
 dline(s,575,394,874,394,Dline,1.25);rect(s,633,380,181,29,WHITE);dtx(s,633,380,181,29,'随后刷新画面时',15.5,Dmut,False,'c')
 dnotes(s,48,'回到架构图中间。IGameSession 是场景访问一局游戏的抽象接口。右图蓝色箭头是场景发起的调用，绿色是取得的数据。场景打开时先读取快照。甲想结束个人回合，场景提交两部分信息：请求上下文说明谁在操作哪一场战斗，请求本身说明要做什么。|左边 submit 的返回类型是 void，它不直接返回结算结果。场景刷新时再调用 drainUpdates，取走积累的更新。里面有操作是否被接受和新的状态快照。无论是本机的结果、房主稍后发来的回复，还是队友引起的变化，场景都从这个入口读取。')

def dcreate():
 s=dhead('变化三    /    会话的创建与替换','同一个战斗场景，可以接入三条操作路径','场景接收 IGameSession。单人开局创建新会话；房主和访客沿用房间中已经分配好席位的会话。')
 for y,role,impl,way,col in [(152,'单人','LocalGameSession','交给本机的战斗对象',Dblue),(218,'房主','HostLocalSession','经房主席位提交给本机',Dteal),(284,'访客','RemoteGameSession','经 TCP 提交给房主',Dteal)]:
  dtx(s,40,y,75,50,role,18.5,col,True)
  dbox(s,120,y,262,50,impl,col=col,z=17.8)
  dar(s,387,y+25,443,y+25,col)
  dbox(s,448,y,275,50,way,col=col,z=17.5)
  dar(s,727,y+25,773,y+25,col)
 dbox(s,778,152,142,50,'本机结算',col=Dblue,z=18)
 dbox(s,778,218,142,116,'房主结算','同一场战斗',Dteal,18,16)
 dcap(s,40,350,348,'选角后调用传入的工厂函数',Dblue,16.8)
 dsource(s,40,386,345,126,'''using SessionFactory = std::function<
    std::shared_ptr<IGameSession>()
>;
auto session = sessions();''',15.3,22)
 dcap(s,411,350,510,'房间按身份选择实现，与操作系统无关（节选）',Dteal,16.8)
 dsource(s,411,386,509,126,'''std::shared_ptr<session::IGameSession>
LanRoomController::activeSession() const {
    if (role_ == LanRole::Host) return localHostAdapter_;
    if (role_ == LanRole::Guest) return remoteSession_;
    return {};
}''',15.1,18.8,Dteal)
 dnotes(s,39,'如果战斗场景自己创建本地会话，访客进入战斗时就会另开一局。这里我们把选择权放在创建场景之前。单人选角完成后，调用应用传入的工厂函数。联机时，房间根据本机占用的席位，交出已经接好的会话。|房主虽然不用经过 TCP，但同样要按席位提交操作，不能绕过房主端的检查直接扣血。两条合作路径最终指向同一场战斗。决定走哪条路径的是房间身份，和这台设备是手机还是电脑无关。')

def dwire():
 s=dhead('变化三    /    网络消息的类型与校验','访客发出请求，房主返回更新','一条消息只表达一件事。收到的字节先在房间入口解码，再把相应的对象交给会话。')
 dcap(s,40,150,434,'发送时：消息类型决定携带什么',Dblue)
 dsource(s,40,187,430,151,'''using WireMessage = std::variant<
    Hello, RequestMessage, UpdateMessage,
    LanRoomCommand, LanRoomState,
    LanRoomError, Ping, Pong>;''',16.5,25)
 dtx(s,40,351,431,76,'请求带玩家身份和具体操作。\n更新带发送序号和结算结果。',17.7,Dink,ls=28)
 dcap(s,502,150,416,'接收时：类型正确，还要检查业务条件',Dteal,17.5)
 for y,title,detail in [(187,'解码器检查消息格式','请求和更新同时出现，拒绝解析。'),(282,'房主核对席位与战斗编号','上一场迟到的请求不能影响新一场。'),(377,'战斗引擎重新检查目标','队友已经击败目标时，拒绝出牌。')]:
  dbox(s,502,y,418,73,title,detail,Dteal,17.7,16.3)
  if y<377:dar(s,711,y+74,711,y+92,Dteal,1.7)
 dline(s,40,469,920,469)
 dtx(s,40,477,880,40,'程序内部不能把请求和更新拼在一起；网络传来的字节仍须逐项检查。',18.5,Dink,True)
 dnotes(s,39,'我们曾用一个标签和多个可选字段表示网络消息。这样即使标签写着请求，更新字段也可能被填进去。现在一条消息只能是左边的一种，发送时由实际类型决定协议标签。编号在编解码器里明确指定，不依赖类型的排列顺序。|但类型约束只管程序内部。收到的字节不可信；即使格式正确，也可能来自上一场，或者目标刚刚被队友击败了。所以格式、席位与战斗规则分别由三个位置负责。')

def dnetwork():
 s=dhead('变化三    /    结算顺序与信息范围','两个人共享战局，但不能看到对方的手牌','回到开场的两张牌：房主先处理哪条请求，就先结算哪张牌。双方收到相同的敌人生命值。')
 for yy,who,way,back,detail,clr in [(152,'房主的操作','本机提交','房主画面','公共战况和自己的手牌',Dblue),(256,'访客的操作','通过 TCP 发送','访客画面','公共战况和自己的手牌',Dteal)]:
  dbox(s,40,yy,180,79,who,way,clr,18.5,16.5);dbox(s,677,yy,243,79,back,detail,clr,18.5,16.5)
  dar(s,223,yy+39,288,yy+39,clr);dar(s,603,yy+39,673,yy+39,clr)
 n0=len(s.shapes);rect(s,292,152,309,183,Dsoft);dtx(s,298,164,297,34,'房主设备',20,Dink,True,'c');dtx(s,299,201,294,31,'按收到的顺序处理双方请求',17,Dink,False,'c');dline(s,313,244,580,244);dtx(s,300,252,289,30,'一份战斗状态',19,Dblue,True,'c');dtx(s,300,289,289,29,'按接收人分别生成快照',17,Dink,False,'c');dgroup(s,n0,'房主统一结算并按席位生成快照')
 dcap(s,40,356,584,'发送前，在快照副本中移除对方的手牌',Dteal,17.5)
 dsource(s,40,394,530,113,'''const auto other = [recipient](const CardView& card) {
    return card.ownerId != recipient;
};
std::erase_if(snapshot.hand, other);''',16.3,22.1,Dteal)
 dtx(s,602,377,321,35,'公开敌人状态，保留手牌隐私',19,Dink,True)
 dtx(s,602,418,322,83,'两人看见相同的敌人生命值。\n筛选只修改各自的快照副本，\n不改变战斗中的真实手牌。',16.8,Dgray,False,ls=24.7)
 dnotes(s,46,'假设没有其他修正。大肥鱼先用提示词越狱，队友再对同一敌人打出普通版 Token 冲击，这次攻击会从六点提高到九点。如果先打 Token 冲击，就只有六点。项目里只有房主维护一份有效的战斗状态，双方的请求都交给房主的本地会话处理。|统一计算不意味着把所有信息发给每个人。下面的代码按接收者筛选快照中的手牌。删除只发生在发给这一名玩家的副本里，不影响房主保存的真实牌堆，双方看到的敌人状态仍然相同。')

def dplatform():
 s=dhead('多端支持    /    视口和输入','电脑和手机共用场景，布局和输入适配设备','窗口比例、屏幕缺口和输入方式不同。渲染与命中检测必须落在同一套坐标上，才能共用交互逻辑。')
 dcap(s,40,145,385,'同一逻辑画布，按可用空间等比缩放',Dblue,17.5)
 def screen(x,y,w,h,sz,phone=False):
  first=len(s.shapes);r=rect(s,x,y,w,h,'E4EAF1',Dmut,SH.ROUNDED_RECTANGLE,1.5);r.adjustments[0]=.115 if phone else .035
  margin=8
  if phone:
   rect(s,x+9,y+8,16,h-16,'B2C2D2');rect(s,x+w-15,y+8,6,h-16,'B2C2D2');rect(s,x+13,y+h/2-15,6,30,Dmut)
  else:
   rect(s,x+w*.45,y+h,w*.1,10,Dmut);rect(s,x+w*.29,y+h+10,w*.42,4,Dmut)
  tw=(h-2*margin)*1152/819;tx=x+(w-tw)/2+(4 if phone else 0);ty=y+margin
  rect(s,tx,ty,tw,h-2*margin,WHITE,Dblue,SH.RECTANGLE,1.2)
  for k,item in enumerate([charP[4],enP[2]]):dfig(s,item,tx+tw*(.12+.48*k),ty+sz*.22,sz*.38,sz*.45,'场景内角色' if k==0 else '场景内敌人')
  for n in range(4):rect(s,tx+tw*.29+tw*.11*n,ty+sz*.73,tw*.087,sz*.17,Dblue if n==1 else 'AAC4F6')
  dgroup(s,first,'手机布局示意' if phone else '电脑布局示意')
 screen(44,199,155,114,98);screen(227,211,190,91,75,True)
 dtx(s,40,333,165,31,'Windows',18,Dink,True,'c');dtx(s,221,333,202,31,'Android',18,Dink,True,'c');dtx(s,35,364,175,31,'鼠标按下、拖动',16.5,Dgray,False,'c');dtx(s,218,364,208,31,'手指按住、拖动',16.5,Dgray,False,'c')
 for mid in (122,321):dpath(s,[(mid,397),(mid,418),(222,418)],Darr,1.9,False)
 dar(s,222,417,222,445,Darr,1.9);dbox(s,41,448,386,56,'场景识别手势，确定选中的牌和目标',col=Dblue,z=17.5)
 dcap(s,465,145,455,'布局：用扣除系统边距后的宽高计算比例',Dblue,17.5)
 dsource(s,465,181,455,124,'''const float scale = std::min(
    width / size.width, height / size.height);
background.setContentSize(frame);
root.setScale(scale);''',16.2,23.6)
 dcap(s,465,326,455,'出牌：会话收到的是编号，不是屏幕坐标',Dteal,17.5)
 dsource(s,465,364,455,111,'''struct PlayCard {
    CardInstanceId cardUid = 0;
    std::optional<ActorId> targetId;
};''',17.2,22.5,Dteal)
 dtx(s,465,476,458,42,'对自己使用的牌不需要传入目标编号。',16.5,Dgray)
 dnotes(s,38,'左图是布局示意，蓝框代表真正放置交互内容的区域。桌面可以改变窗口大小，手机要先避开系统手势区和屏幕缺口。右上角取横纵两个缩放比中较小的一个，让完整画布落在可用区域内，命中检测再把输入位置换回节点坐标。|不论是鼠标还是手指，出了场景这一层，提交的都是牌的编号和可选的目标编号。房主不需要知道队友的屏幕有多宽，也不需要知道对方用哪一种设备。')

def dproof():
 s=dhead('验证    /    把开场问题写成回归测试','交换出牌顺序，再把其中一张牌交给访客','测试固定两张普通牌和无护盾的目标，分别比较「Token 冲击」结算前后的敌人生命值。')
 dcap(s,40,150,491,'同一组输入，分别走单人和房主会话',Dblue,17.4)
 for x,w,title in [(40,187,'先结算的牌'),(227,132,'单人冒险'),(359,132,'双人合作')]:
  dtx(s,x,194,w,32,title,16.5,Dgray,True,'c')
 dline(s,40,230,491,230)
 for y,card,dmg,col in [(239,'Token 冲击','6 点',Dblue),(306,'提示词越狱','9 点',Dteal)]:
  dtx(s,40,y,187,54,card,18,col,True,'c')
  for x in (227,359):dtx(s,x,y,132,54,dmg,21,col,True,'c')
  dline(s,40,y+59,491,y+59)
 dtx(s,40,376,455,58,'双人用例还检查：访客收到的敌人生命值，\n必须与房主结算后的数值一致。',16.7,Dgray,ls=25)
 dcap(s,522,150,400,'联机实测画面：各自的手牌',Dteal,17.4)
 with Image.open(ROOT/'docs/lan-evidence/04_battle_distinct_hands.png') as screen:
  for y,label,left in [(193,'房主',11),(316,'访客',994)]:
   dtx(s,516,y,59,107,label,17,Dteal,True,'c')
   dfig(s,screen.crop((left+100,455,left+810,690)),579,y,341,111,label+'手牌实测截图')
 dline(s,40,451,920,451)
 dtx(s,40,463,882,44,'测试入口：tests/SessionTests.cpp  ·  attackOrderAcrossSessionModes',16.4,Dink,True)
 dnotes(s,40,'回到开场的问题。左边是自动测试，单人用同一个角色打出两张牌，合作则让房主使用提示词越狱，访客使用 Token 冲击。两种顺序各走一遍，实际比较的是敌人掉了多少血，而不是读取卡面描述。访客请求和回包都经过真实编解码，连接由测试程序代收，不依赖手机。|右边是仓库保存的双窗口实测截图，说明两边手牌不同，并非左边这组伤害测试的截屏。另一次跨端实测是在平衡调整前，Windows 电脑与魅族 22 手机通过 Tailscale 互换房主，两次都完成了战斗。')

def dclose():
 s=dhead('设计取舍    /    变化的影响范围','再加一个玩法，需要改到哪里？','判断这些边界是否合理，可以看一次具体的修改会牵动哪些对象。')
 for x,w,title in [(40,230,'需求举例'),(281,324,'需要改动'),(618,303,'可以沿用')]:
  dtx(s,x,147,w,33,title,17,Dgray,True)
 dline(s,40,186,920,186)
 for y,task,change,keep,col in [
  (192,'新增一张攻击后抽牌的牌','在卡牌定义中组合攻击和抽牌，\n配置数值、卡池与图像。','已有的效果对象、出牌请求\n和伤害计算。',Dblue),
  (274,'新增一种敌人选招方式','实现 IEnemyAI 的选招逻辑，\n创建敌人时配上新策略。','已有的回合循环\n和意图显示。',Dteal),
  (356,'新增双方可见的连击数','定义计数和清零规则，\n同步修改快照、协议与显示。','已有的请求入口、\n房主席位检查与消息传输。',Dgold)]:
  dtx(s,40,y,239,75,task,16.9,col,True)
  dtx(s,281,y,328,75,change,16.6,Dink,ls=24.8)
  dtx(s,618,y,302,75,keep,16.6,Dink,ls=24.8)
  dline(s,40,y+76,920,y+76)
 dbox(s,40,452,880,60,'从单人到联机，出牌的路径变了，决定这一击伤害的仍是同一个战斗引擎。',col=Dblue,z=18.5)
 dnotes(s,38,'最后看三种假设。组合已有能力，可以改卡牌定义；新的决策过程适合用策略接口扩展。但如果新增一个双方都要看到的连击数，规则、快照、协议和界面就有理由一起改。|为什么敌人用虚函数，消息却用 variant？因为我们希望能随时增加一种敌人策略，但协议里的消息种类必须双方都认识，不能各自增加。回到开头，这一击是六点还是九点，取决于结算时目标身上有没有易伤，不取决于谁的屏幕先播完动画。')

dsequence = [
    dtitle, dcase, darch, deffects, dpause, denemies, dmodes, dlife, dturn,
    dcontract, dcreate, dwire, dnetwork, dproof, dclose,
]
dappendix = [droles, dmap, dplatform]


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
