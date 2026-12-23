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
Dtotal = 15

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
 dtx(s,40,15,748,22,section,13.5,Dblue,True);dtx(s,788,14,132,23,f'{i:02d}  /  {Dtotal}',14,Dmut,False,'r',MONO)
 dtx(s,39,43,888,46,title,29.5,Dink,True)
 if sub:dtx(s,40,96,884,31,sub,18.5,Dgray,False)
 return s


def dnotes(s,secs,script):
 s.notes_slide.notes_text_frame.text=f'建议用时：{secs} 秒\n\n'+script.strip().replace('|','\n\n')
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
 dtx(s,50,335,480,76,'单人冒险与双人合作如何共用战斗规则',21.5,Dink)
 dtx(s,50,463,651,33,'选题三     /     C++20     /     Cocos2d-x 4.0',16,Dgray)
 dfig(s,charP[5],550,83,287,319,'大肥鱼');dfig(s,charP[6],709,230,222,204,'小肥鱼')
 dnotes(s,17,'我们做的是 Spire，一款以网络机房为背景的回合制卡牌游戏。项目有两种玩法：一个人沿地图完成冒险，或两个人在不同设备上合作作战。这两种玩法的组织方式不同，战斗由同一套 C++ 对象完成。')

def dmodes():
 s=dhead('游戏设计    /    两种模式','单人冒险串联多场战斗，双人合作以一场战斗为单位','两种模式都要根据敌人的行动预告，用每回合有限的能量打出手牌，安排进攻和防守。')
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
 dnotes(s,35,'单人冒险把多场战斗连在一起。上一战剩多少生命，哪些牌加入牌组，会改变下一战的选择。构筑指的就是随着冒险推进，逐步调整能抽到的牌。|双人联机以一场战斗为单位。两名玩家不能互相支配手牌，但可以配合攻击同一个敌人。两条流程的中间都有回合、伤害和胜负；外侧才分别是地图进度和联机房间。')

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
 s=dhead('总体架构    /    对象之间交换什么','场景收集操作，会话传递请求，规则对象改变战局','单人战斗在本机结算，加入房间后则由房主结算。怎样让同一个战斗界面适用于两种情况？')
 for x,who,work,sub,idn,c in [(40,'游戏场景','玩家如何操作','把拖动转换成出牌请求，\n按最新战况更新画面。','Cocos2d-x',Dink),(371,'游戏会话','操作交给谁','把操作交给本机或房主，\n收集处理结果。','IGameSession',Dblue),(702,'游戏规则','战局如何变化','管理冒险进度，\n处理回合、伤害与胜负。','C++ 规则对象',Dteal)]:
  n=len(s.shapes);rect(s,x,168,218,201,Dpen[c]);dtx(s,x+4,181,210,38,who,23,c,True,'c');dtx(s,x+4,220,210,28,idn,16.5,Dgray,False,'c',MONO if c==Dblue else FONT);dline(s,x+19,258,x+199,258,'B9CCDA');dtx(s,x+4,268,210,30,work,17.5,c,True,'c');dtx(s,x+5,300,208,54,sub,16.5,Dink,False,'c',ls=25);dgroup(s,n,who)
 for x,top,back in [(258,'提交请求','返回快照'),(589,'调用规则','结算结果')]:
  dtx(s,x+2,182,109,34,top,16,Dblue,True,'c');dar(s,x+5,223,x+107,223,Dblue,2.25);dar(s,x+108,308,x+6,308,Dteal,2.25);dtx(s,x+2,312,109,34,back,16,Dteal,True,'c')
 dtx(s,42,402,879,40,'场景只通过会话访问这一局游戏。',21.5,Dblue,True)
 dtx(s,42,448,877,46,'会话返回一份用于显示的状态副本，称为快照。场景能从中读出生命值，但不能直接给敌人扣血。',18.5,Dink)
 dnotes(s,40,'从左到右看，场景处理输入和绘制。它知道玩家指向哪个敌人，却不应该根据动画自己扣血。伤害要按照敌人的护盾、状态和回合顺序来计算，这些数据由右侧的规则对象管理。|中间的会话解决的是另一个问题：界面不一定和真实战局在同一台机器上。场景只需通过会话接口提交请求、取回状态。单人和联机可以走不同的路径，但画面都能根据同一种快照绘制。下面先看右侧的规则对象。')

def dlife():
 s=dhead('规则设计    /    对象的归属与生命周期','单人冒险要保留进度，双人合作只需管理当前战斗','两种模式都用 BattleEngine 表示一场战斗。区别在于由谁持有它，以及战后还要保存哪些状态。')
 for y,mode,owner,c in [(152,'单人','本地会话',Dblue),(241,'合作','房主的本地会话',Dteal)]:
  dtx(s,40,y,63,68,mode,19,c,True,'l');dbox(s,108,y,176,68,owner,col=c,z=18)
  dbox(s,640,y,280,68,'战斗对象  BattleEngine','管理手牌、能量和敌人',c,18,16.5)
 dar(s,288,186,332,186,Dblue);dbox(s,337,152,249,68,'冒险对象  AdventureRun','保留牌组、生命和遗物',Dblue,17.4,16.3);dar(s,590,186,635,186,Dblue)
 dar(s,288,275,635,275,Dteal);dtx(s,289,240,345,30,'不经过地图，直接持有这场战斗',16.5,Dteal,False,'c')
 dcap(s,40,329,431,'单人：冒险对象独占当前战斗（成员节选）',Dblue,17.3)
 dsource(s,40,367,421,77,'''std::unique_ptr<BattleEngine>
    activeBattle_;''',18,24.5)
 dtx(s,40,449,428,68,'战后取回剩余生命，释放战斗对象。\n下一场按新牌组发牌，不继承上一场手牌。',16.9,Dgray,ls=25.5)
 dcap(s,488,329,433,'会话：两种模式共用结束回合的处理逻辑（节选）',Dteal,16.9)
 dsource(s,488,367,432,141,'''auto* battle = adventure_
    ? adventure_->activeBattle()
    : battle_.get();
auto r = battle->submitEndTurn(
    {c.playerId});''',17.3,23,Dteal)
 dnotes(s,50,'现在看谁拥有一场战斗。单人冒险需要把牌组、生命和遗物带过多个关卡，所以本地会话先创建冒险对象。冒险用 unique_ptr 独占当前战斗。离开战斗时，它先取回生命值，再释放战斗对象。哪怕上一场把手牌临时升级了，下一场仍然用冒险保存的牌组重新发牌。|合作战斗不需要保存地图进度。房主的本地会话直接持有战斗。右边是处理结束回合的关键语句，省略了失败分支。两条路径拿到的都是战斗对象的指针，借用它执行同一个操作，不转移所有权。')

def dturn():
 s=dhead('规则设计    /    单人和双人共用的回合模型','所有存活玩家都结束行动后，才轮到敌人','每名玩家各有手牌、能量和结束标记。两人可以交错出牌，但整场战斗只有一个当前阶段。')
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
 s=dhead('规则设计    /    组合与多态','把卡牌写成有顺序的效果组合','三张牌的第一步都是攻击。第二步可以施加易伤、叠加幻觉，或让出牌者再抽一张牌。')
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
 s=dhead('规则设计    /    动作队列与玩家选择','出牌结算如何在两次输入之间保留进度','普通版“热补丁”先提供 4 点护盾，再让玩家选一张手牌升级。选哪张牌，要等下一次输入才能知道。')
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
 s=dhead('规则设计    /    继承与动态多态','战斗引擎决定何时行动，敌人策略决定用哪一招','敌人必须提前公布下一招。哨兵按固定顺序攻击，首领还会根据当前生命改变已经公布的招式。')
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
 s=dhead('界面与规则    /    会话接口','场景提交操作，再从会话读取结果','本地会话可以立即结算，访客却需要等待房主回复。提交请求的函数返回时，结果不一定已经到达。')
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
 s=dhead('界面与规则    /    会话的创建与使用','单人开局需要新会话，联机要沿用房间里的会话','如果战斗场景总是自己创建本地会话，访客进入战斗时就会另开一局，接不到队友的操作。')
 dcap(s,40,144,425,'单人：把创建会话的函数传给选角界面',Dblue,17.8)
 dsource(s,40,182,432,106,'''using SessionFactory = std::function<
    std::shared_ptr<IGameSession>()
>;''',17.45,23)
 dtx(s,40,294,440,70,'应用传入的 sessions 是这种无参函数。\n确认选角时调用它，才会创建本地会话。',16.6,Dink,False,ls=25.7)
 dsource(s,40,375,432,48,'''auto session = sessions();''',17.6,23.5)
 dcap(s,503,144,419,'联机：房间已经给双方分配好席位',Dteal,17.8)
 dbox(s,503,182,191,106,'房主席位','把操作交给\n本机的战斗',Dteal,18.5,16.5)
 dbox(s,728,182,192,106,'访客席位','通过已有连接\n把操作交给房主',Dteal,18.5,16.5)
 dtx(s,503,294,420,70,'房间负责维护连接和席位。\n进入战斗时，场景从房间取出已有的会话。',16.6,Dink,False,ls=25.7)
 dsource(s,503,375,417,48,'''auto session = lan->activeSession();''',17.5,23.5,Dteal)
 for x,c in [(256,Dblue),(712,Dteal)]:dar(s,x,425,x,453,c,1.95)
 dbox(s,110,457,740,55,'同一个战斗场景通过 IGameSession 提交操作、读取战况',col=Dink,z=18.5)
 dnotes(s,40,'单人模式要等玩家确认角色后才开局。左上角的 SessionFactory 就是创建会话的函数类型。启动程序时，应用把一个创建本地会话的函数传给菜单，再由菜单传给选角界面。左下角的 sessions 是这个函数，调用它才得到新会话。这样选角界面只负责选角，不指定创建哪个具体类。|右边是联机。双方已经在同一房间选好了角色，连接和席位都要保留。场景向房间取出当前会话。两个入口最终交给战斗场景的类型完全相同。')

def dnetwork():
 s=dhead('双人合作    /    操作顺序与信息范围','房主按收到的顺序结算，再给双方各发一份战况','如果一人施加易伤、另一人攻击，先后顺序就会影响伤害。两台设备不能各自先算自己的牌。')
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

def dclose():
 s=dhead('设计总结    /    跨端合作','电脑和手机都能当房主，战斗规则保持不变','设备决定如何接收输入，房间身份决定请求交给谁。两件事可以独立变化。')
 for x,who,detail,c in [(40,'Windows 建房','Android 加入',Dblue),(504,'Android 建房','Windows 加入',Dteal)]:
  dtx(s,x,150,416,39,who,21.5,c,True,'c');dtx(s,x,188,416,32,detail,18,Dink,False,'c');mid=x+208;dpath(s,[(mid,229),(mid,251),(480,251)],c,2,False)
 dar(s,480,250,480,274,Darr,2)
 dsource(s,40,278,609,168,'''std::shared_ptr<session::IGameSession>
LanRoomController::activeSession() const {
    if (role_ == LanRole::Host) return localHostAdapter_;
    if (role_ == LanRole::Guest) return remoteSession_;
    return {};
}''',17.7,23.2)
 dtx(s,675,282,247,34,'房主',19,Dblue,True);dtx(s,675,314,247,41,'操作直接交给本机结算。',17,Dink)
 dtx(s,675,365,247,34,'访客',19,Dteal,True);dtx(s,675,397,247,41,'操作通过网络交给房主。',17,Dink)
 dline(s,40,464,920,464)
 dtx(s,40,471,881,51,'Windows 电脑与魅族 22 手机通过 Tailscale 联机，互换房主后均完成了合作战斗。',18.5,Dink,True)
 dnotes(s,38,'这里按房主或访客的身份选择会话，没有判断操作系统。在本次平衡调整前，我们用 Windows 电脑和安卓手机通过 Tailscale 联机。先由电脑建房，再交换身份，两次都完成了合作战斗。|回到项目本身，角色的差异来自卡牌和行为组合，单人冒险与双人合作围绕战斗组织各自的流程，设备只影响玩家如何接入。这就是同一套战斗规则能在两种模式、两台设备上复用的原因。')

dsequence = [
    dtitle, dmodes, droles, dmap, darch, dlife, dturn, deffects, dpause,
    denemies, dcontract, dcreate, dnetwork, dplatform, dclose,
]


def dmakefinal() -> None:
    pstart()
    pdeck.core_properties.subject = "程序设计范式课程项目答辩 · 单人冒险与双人合作的共享战斗模型"
    pdeck.core_properties.title = "Spire · 联机卡组构筑冒险"
    for build in dsequence:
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
