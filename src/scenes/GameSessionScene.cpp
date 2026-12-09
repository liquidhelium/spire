#include "scenes/GameSessionScene.hpp"
#include "scenes/MainMenuScene.hpp"

#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenu.h"
#include "2d/CCMenuItem.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCEventDispatcher.h"
#include "base/CCEventListenerCustom.h"
#include "platform/desktop/CCGLViewImpl-desktop.h"

#include <algorithm>
#include <utility>

namespace spire {
namespace {
using namespace cocos2d;
using session::CardView;
constexpr float kWidth=1152.0f,kHeight=819.0f;

Label* label(Node& parent,const std::string& text,float size,Vec2 pos,Vec2 anchor={0.5f,0.5f}){
    auto* node=Label::createWithSystemFont(text,"Microsoft YaHei",size);
    node->setAnchorPoint(anchor);node->setPosition(pos);node->setTextColor(Color4B(235,239,248,255));
    node->setHorizontalAlignment(TextHAlignment::CENTER);parent.addChild(node);return node;
}
Node* face(Size size,Color4F fill,Color4F border,const std::string& text,float fontSize){
    auto* node=DrawNode::create();node->setContentSize(size);
    node->drawSolidRect({},size,fill);node->drawRect({},size,border);
    auto* textNode=label(*node,text,fontSize,{size.width/2,size.height/2});
    textNode->setDimensions(size.width-16,size.height-10);textNode->setVerticalAlignment(TextVAlignment::CENTER);
    return node;
}
MenuItemSprite* button(Size size,const std::string& text,float fontSize,const ccMenuCallback& callback,bool enabled=true,Color4F fill={0.16f,0.25f,0.42f,1}){
    auto* item=MenuItemSprite::create(face(size,fill,{0.42f,0.65f,0.96f,1},text,fontSize),face(size,{0.23f,0.36f,0.58f,1},{0.42f,0.65f,0.96f,1},text,fontSize),nullptr,callback);
    item->setEnabled(enabled);return item;
}
std::string cardText(const CardView& card){
    return card.name+"\n"+(card.isXCost?"X":std::to_string(card.cost))+" 费\n"+card.description;
}
void fit(Sprite* sprite,Size size){
    if(!sprite)return;
    const auto original=sprite->getContentSize();
    if(original.width>0&&original.height>0)sprite->setScale(std::min(size.width/original.width,size.height/original.height));
}
Sprite* artwork(Node& parent,const std::string& path,Vec2 position,Size size){
    auto* sprite=Sprite::create(path);if(!sprite)return nullptr;
    fit(sprite,size);sprite->setPosition(position);parent.addChild(sprite);return sprite;
}
MenuItem* cardButton(const CardView& card,Size size,const ccMenuCallback& callback,bool enabled=true){
    auto* sprite=Sprite::create(card.artPath);
    if(!sprite)return button(size,cardText(card),16,callback,enabled);
    auto* item=MenuItem::create(callback);item->setContentSize(size);item->setEnabled(enabled);
    fit(sprite,size);sprite->setPosition({size.width/2,size.height/2});
    if(!enabled)sprite->setOpacity(110);
    item->addChild(sprite);return item;
}
}

GameSessionScene* GameSessionScene::create(std::shared_ptr<session::IGameSession> session, session::SessionFactory sessions){
    auto* scene=new(std::nothrow) GameSessionScene();
    if(scene)scene->sessions_=std::move(sessions);
    if(scene&&scene->sessions_&&scene->initWithSession(std::move(session))){scene->autorelease();return scene;}
    delete scene;return nullptr;
}
bool GameSessionScene::initWithSession(std::shared_ptr<session::IGameSession> session){
    if(!Scene::init()||!session)return false;session_=std::move(session);snapshot_=session_->snapshot();
    background_=LayerColor::create({14,17,26,255});root_=Node::create();content_=Node::create();
    if(!background_||!root_||!content_)return false;
    root_->addChild(content_);root_->setAnchorPoint({0.5f,0.5f});root_->setContentSize({kWidth,kHeight});
    addChild(background_);addChild(root_);
    if(!snapshot_.controlledPlayers.empty())activePlayerId_=snapshot_.controlledPlayers.front();
    _eventDispatcher->addEventListenerWithSceneGraphPriority(EventListenerCustom::create(GLViewImpl::EVENT_WINDOW_RESIZED,[this](EventCustom*){layout();}),this);
    scheduleUpdate();refresh();return true;
}
void GameSessionScene::onEnter(){Scene::onEnter();layout();}
void GameSessionScene::layout(){
    const auto frame=Director::getInstance()->getOpenGLView()->getFrameSize();
    const float scale=std::min(frame.width/kWidth,frame.height/kHeight);
    background_->setContentSize(frame);root_->setScale(scale);root_->setPosition(frame/2);
}
void GameSessionScene::update(float){
    bool changed=false;
    for(const auto& update:session_->drainUpdates()){
        snapshot_=update.snapshot;feedback_=update.accepted?"操作成功":update.message;changed=true;
    }
    if(changed)refresh();
}
void GameSessionScene::submit(session::Request request){
    const game::ActorId player=snapshot_.mode==session::GameMode::SoloAdventure?1:activePlayerId_;
    session_->submit({nextRequestId_++,nextSequence_++,snapshot_.scopeId,player},std::move(request));
    update(0);
}
void GameSessionScene::selectPlayer(game::ActorId id){activePlayerId_=id;refresh();}

void GameSessionScene::refresh(){
    snapshot_=session_->snapshot();content_->removeAllChildren();
    root_->removeChildByName("screen-art");root_->removeChildByName("screen-shade");
    std::string background="backgrounds/bg_ui_command.png";
    if(snapshot_.phase==game::RunPhase::ChoosingNode)background="backgrounds/bg_map_act1.png";
    else if(snapshot_.phase==game::RunPhase::InBattle)background="backgrounds/bg_battle_normal.png";
    if(auto* sprite=Sprite::create(background)){
        const auto size=sprite->getContentSize();sprite->setScale(std::max(kWidth/size.width,kHeight/size.height));
        sprite->setPosition({kWidth/2,kHeight/2});sprite->setName("screen-art");root_->addChild(sprite,-2);
    }
    auto* shade=LayerColor::create({5,8,16,100},kWidth,kHeight);shade->setName("screen-shade");root_->addChild(shade,-1);
    auto* menu=Menu::create();menu->setPosition(Vec2::ZERO);content_->addChild(menu);
    label(*content_,"SPIRE · "+std::to_string(snapshot_.seed),22,{576,790});
    label(*content_,feedback_,18,{576,62});
    auto* home=button({130,42},"主菜单",16,[this](Ref*){session_->disconnect();if(auto* scene=MainMenuScene::create(sessions_))Director::getInstance()->replaceScene(scene);});
    home->setPosition({1065,780});menu->addChild(home);
    switch(snapshot_.phase){
    case game::RunPhase::ChoosingNode:renderMap();break;
    case game::RunPhase::InBattle:renderBattle();break;
    case game::RunPhase::ChoosingReward:renderReward();break;
    case game::RunPhase::Victory:case game::RunPhase::Defeat:renderResult();break;
    }
}
void GameSessionScene::renderMap(){
    label(*content_,snapshot_.heroName+"  HP "+std::to_string(snapshot_.heroHp)+"/"+std::to_string(snapshot_.heroMaxHp),26,{576,730});
    for(const auto& node:snapshot_.mapNodes){
        const float x=180.0f+static_cast<float>(node.row)*390.0f;
        const float y=430.0f+(node.col==0?120.0f:-120.0f);
        auto* item=button({250,130},node.title+"\n"+node.subtitle,22,[this,id=node.id](Ref*){submit(session::EnterNode{id});},node.available);
        item->setPosition({x,y});content_->getChildren().at(0)->addChild(item);
        if(node.completed)label(*content_,"已完成",18,{x,y-88});
    }
    label(*content_,"牌组 "+std::to_string(snapshot_.players.empty()?0:snapshot_.players.front().deckIds.size())+" 张 · 已完成节点 "+std::to_string(snapshot_.completedNodes),20,{576,120});
}
void GameSessionScene::renderBattle(){
    auto* menu=static_cast<Menu*>(content_->getChildren().at(0));
    for(std::size_t i=0;i<snapshot_.battlePlayers.size();++i){
        const auto& p=snapshot_.battlePlayers[i];
        const float x=175.0f+static_cast<float>(i)*260.0f;
        const auto character=snapshot_.mode==session::GameMode::SoloAdventure&&!snapshot_.players.empty()?snapshot_.players.front().character:(i==0?game::CharacterId::BigFatFish:game::CharacterId::SmallFatFish);
        artwork(*content_,character==game::CharacterId::BigFatFish?"characters/big_fat_fish/idle.png":"characters/small_fat_fish/idle.png",{x,485},{210,240});
        const std::string text=p.name+"\nHP "+std::to_string(snapshot_.hp[i])+"/"+std::to_string(snapshot_.maxHp[i])+"\n能量 "+std::to_string(snapshot_.energy[i])+"/"+std::to_string(snapshot_.maxEnergy[i]);
        auto* item=button({230,100},text,19,[this,id=p.id](Ref*){selectPlayer(id);},true,p.id==activePlayerId_?Color4F{0.16f,0.46f,0.26f,1}:Color4F{0.16f,0.25f,0.42f,1});
        item->setPosition({x,650});menu->addChild(item);
    }
    if(snapshot_.enemies.empty())return;
    if(targetId_==game::kInvalidActorId||!session::findEnemy(snapshot_,targetId_))targetId_=snapshot_.enemies.front().id;
    for(std::size_t i=0;i<snapshot_.enemies.size();++i){
        const auto& enemy=snapshot_.enemies[i];const float x=740.0f+static_cast<float>(i)*230.0f;
        std::string enemyArt="enemies/compliance_sentinel/sprites/idle.png";
        if(enemy.name=="狂暴怪")enemyArt="enemies/ban_enforcer/sprites/idle.png";
        else if(enemy.name=="守关首领")enemyArt="enemies/boss_dario/sprites/idle.png";
        artwork(*content_,enemyArt,{x,470},{210,230});
        const std::string text=enemy.name+"\nHP "+std::to_string(enemy.hp)+"/"+std::to_string(enemy.maxHp)+"  护盾 "+std::to_string(enemy.block)+"\n"+enemy.intent.label+(enemy.intent.isAttack?" "+std::to_string(enemy.intent.damage):"");
        auto* item=button({210,130},text,18,[this,id=enemy.id](Ref*){targetId_=id;refresh();},enemy.alive(),enemy.id==targetId_?Color4F{0.55f,0.20f,0.18f,1}:Color4F{0.32f,0.18f,0.22f,1});
        item->setPosition({x,640});menu->addChild(item);
    }
    if(snapshot_.selection){
        label(*content_,"请选择一张卡牌",25,{576,510});
        std::size_t shown=0;
        for(const auto& card:snapshot_.selection->candidates){
            auto* item=cardButton(card,{180,270},[this,uid=card.uid](Ref*){submit(session::SelectCard{uid});});
            item->setPosition({120.0f+static_cast<float>(shown%5)*225.0f,360.0f-static_cast<float>(shown/5)*290.0f});menu->addChild(item);++shown;
        }
        return;
    }
    std::vector<CardView> hand;
    std::copy_if(snapshot_.hand.begin(),snapshot_.hand.end(),std::back_inserter(hand),[this](const auto& card){return card.ownerId==activePlayerId_;});
    for(std::size_t i=0;i<hand.size();++i){
        const auto& card=hand[i];
        auto* item=cardButton(card,{142,213},[this,uid=card.uid,target=card.target](Ref*){
            std::optional<game::ActorId> targetId;
            if(target==game::TargetType::SingleEnemy)targetId=targetId_;
            else if(target==game::TargetType::SingleAlly)targetId=activePlayerId_;
            submit(session::PlayCard{uid,targetId});
        },card.affordable&&snapshot_.battlePhase==game::BattlePhase::PlayerTurn);
        item->setPosition({100.0f+static_cast<float>(i%6)*180.0f,180.0f+static_cast<float>(i/6)*230.0f});menu->addChild(item);
    }
    auto* end=button({180,54},"结束回合",20,[this](Ref*){submit(session::EndTurn{});},snapshot_.battlePhase==game::BattlePhase::PlayerTurn,{0.48f,0.22f,0.16f,1});
    end->setPosition({1040,95});menu->addChild(end);
    if(snapshot_.mode==session::GameMode::SoloAdventure&&(snapshot_.battlePhase==game::BattlePhase::Victory||snapshot_.battlePhase==game::BattlePhase::Defeat)){
        auto* next=button({240,64},"继续",24,[this](Ref*){submit(session::ContinueAfterBattle{});});next->setPosition({576,480});menu->addChild(next);
    }
}
void GameSessionScene::renderReward(){
    label(*content_,"选择一张奖励卡，或跳过",28,{576,690});
    auto* menu=static_cast<Menu*>(content_->getChildren().at(0));
    for(std::size_t i=0;i<snapshot_.rewards.size();++i){
        const auto& card=snapshot_.rewards[i];auto* item=cardButton(card,{240,360},[this,i](Ref*){submit(session::SelectReward{i});});
        item->setPosition({276.0f+static_cast<float>(i)*300.0f,420});menu->addChild(item);
    }
    auto* skip=button({180,54},"跳过奖励",20,[this](Ref*){submit(session::SkipReward{});});skip->setPosition({576,170});menu->addChild(skip);
}
void GameSessionScene::renderResult(){
    const bool victory=snapshot_.phase==game::RunPhase::Victory;
    label(*content_,victory?"冒险胜利":"冒险失败",48,{576,570});
    label(*content_,"完成节点 "+std::to_string(snapshot_.completedNodes),25,{576,480});
    auto* menu=static_cast<Menu*>(content_->getChildren().at(0));
    auto* restart=button({240,64},"重新开始",24,[this](Ref*){submit(session::RestartAdventure{snapshot_.seed});});restart->setPosition({576,340});menu->addChild(restart);
}
} // namespace spire
