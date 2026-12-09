#include "spire/net/Protocol.hpp"

#include <array>
#include <cstring>
#include <limits>
#include <type_traits>
#include <utility>

namespace spire::net {
namespace {

struct Writer {
    std::vector<std::uint8_t> data;
    void bytes(const void* p,std::size_t n){data.insert(data.end(),static_cast<const std::uint8_t*>(p),static_cast<const std::uint8_t*>(p)+n);}
    template<std::integral T>void integer(T value){using U=std::make_unsigned_t<T>;U v=static_cast<U>(value);for(unsigned i=0;i<sizeof(T)*8;i+=8)data.push_back(static_cast<std::uint8_t>(v>>i));}
    void boolean(bool v){integer<std::uint8_t>(v);}
    template<typename E>void enumeration(E v)requires std::is_enum_v<E>{integer<std::underlying_type_t<E>>(static_cast<std::underlying_type_t<E>>(v));}
    void text(std::string_view v){integer<std::uint32_t>(static_cast<std::uint32_t>(v.size()));bytes(v.data(),v.size());}
    template<typename T>void optional(const std::optional<T>& v){boolean(v.has_value());if(v)write(*v);}
    template<typename T>void list(const std::vector<T>& v){integer<std::uint32_t>(static_cast<std::uint32_t>(v.size()));for(const auto& x:v)write(x);}
    template<typename...T>void variant(const std::variant<T...>& v){integer<std::uint8_t>(static_cast<std::uint8_t>(v.index()));std::visit([this](const auto& x){write(x);},v);}
    template<typename T>void write(const T& v);
};

struct Reader {
    std::span<const std::uint8_t> data;
    std::size_t pos=0;
    bool ok=true;
    void bytes(void* p,std::size_t n){if(pos+n>data.size()){ok=false;return;}std::memcpy(p,data.data()+pos,n);pos+=n;}
    template<std::integral T>T integer(){using U=std::make_unsigned_t<T>;U v=0;for(unsigned i=0;i<sizeof(T)*8;i+=8){if(pos>=data.size()){ok=false;return 0;}v|=static_cast<U>(data[pos++])<<i;}return static_cast<T>(v);}
    bool boolean(){return integer<std::uint8_t>()!=0;}
    template<typename E>E enumeration(){return static_cast<E>(integer<std::underlying_type_t<E>>());}
    std::string text(){const auto n=integer<std::uint32_t>();if(n>data.size()-pos){ok=false;return{};}std::string v(reinterpret_cast<const char*>(data.data()+pos),n);pos+=n;return v;}
    template<typename T>std::optional<T> optional(){if(!boolean())return std::nullopt;T v=read<T>();return ok?std::optional<T>(std::move(v)):std::nullopt;}
    template<typename T>std::vector<T> list(){const auto n=integer<std::uint32_t>();if(n>data.size()){ok=false;return{};}std::vector<T> v;v.reserve(n);for(std::uint32_t i=0;i<n;++i){v.push_back(read<T>());if(!ok)break;}return v;}
    template<typename T>T read();
};

using session::ActorId;using session::CardInstanceId;using session::GameSnapshot;using session::CardView;using session::EnemyView;using session::PlayerSetupView;using session::GameMode;using session::ConnectionState;using session::Request;using session::RequestContext;using session::Update;using session::SessionError;

template<>void Writer::write(const std::string& v){text(v);}
template<>void Writer::write(const int& v){integer(v);}
template<>void Writer::write(const unsigned int& v){integer(v);}
template<>void Writer::write(const bool& v){boolean(v);}
template<>void Writer::write(const std::vector<std::string>& v){list(v);}
template<>void Writer::write(const session::EndTurn&){}
template<>void Writer::write(const session::ContinueAfterBattle&){}
template<>void Writer::write(const session::SkipReward&){}

template<>void Writer::write(const RequestContext& v){integer(v.id);integer(v.sequence);text(v.scopeId);integer(v.playerId);}
template<>void Writer::write(const PlayerSetupView& v){integer(v.id);text(v.name);enumeration(v.character);integer(v.maxHp);integer(v.maxEnergy);integer(v.drawPerTurn);list(v.deckIds);}
template<>void Writer::write(const game::StatusEntry& v){enumeration(v.type);integer(v.stacks);}
template<>void Writer::write(const game::BattleEvent& v){enumeration(v.type);integer(v.round);integer(v.sourceId);integer(v.targetId);integer(v.cardUid);text(v.cardDefId);enumeration(v.fromPile);enumeration(v.toPile);enumeration(v.status);enumeration(v.damageKind);integer(v.value);integer(v.secondaryValue);integer(v.tertiaryValue);boolean(v.flag);enumeration(v.error);text(v.detail);}
template<>void Writer::write(const CardView& v){integer(v.uid);integer(v.ownerId);text(v.definitionId);text(v.name);text(v.description);enumeration(v.type);enumeration(v.target);integer(v.cost);boolean(v.isXCost);boolean(v.affordable);enumeration(v.rarity);enumeration(v.pool);text(v.artPath);}
template<>void Writer::write(const session::EnemyIntentView& v){text(v.label);integer(v.damage);boolean(v.isAttack);integer(v.targetId);}
template<>void Writer::write(const EnemyView& v){integer(v.id);text(v.name);integer(v.hp);integer(v.maxHp);integer(v.block);list(v.statuses);write(v.intent);}
template<>void Writer::write(const session::SelectionView& v){integer(v.playerId);enumeration(v.kind);enumeration(v.sourcePile);list(v.candidates);}
template<>void Writer::write(const session::MapNodeView& v){integer(v.id);integer(v.row);integer(v.col);text(v.title);text(v.subtitle);enumeration(v.kind);list(v.nextNodes);boolean(v.available);boolean(v.completed);boolean(v.inProgress);}
template<>void Writer::write(const GameSnapshot& v){integer(v.revision);enumeration(v.mode);enumeration(v.connection);enumeration(v.phase);list(v.controlledPlayers);list(v.players);list(v.battlePlayers);list(v.enemies);list(v.hand);list(v.discard);list(v.drawCounts);list(v.exhaustCounts);list(v.hp);list(v.maxHp);list(v.playerBlocks);list(v.energy);list(v.maxEnergy);list(v.endedTurn);integer(v.round);enumeration(v.battlePhase);optional(v.selection);list(v.mapNodes);list(v.rewards);list(v.events);integer(v.heroHp);integer(v.heroMaxHp);integer(v.completedNodes);integer(v.seed);text(v.scopeId);text(v.heroName);}
template<>void Writer::write(const Update& v){write(v.context);boolean(v.accepted);enumeration(v.error);text(v.message);write(v.snapshot);}
template<>void Writer::write(const session::StartAdventure& v){enumeration(v.character);integer(v.seed);optional(v.customDeck);}
template<>void Writer::write(const session::StartBattle& v){write(v.player);integer(v.seed);}
template<>void Writer::write(const session::StartCoopBattle& v){write(v.players[0]);write(v.players[1]);integer(v.seed);}
template<>void Writer::write(const session::PlayCard& v){integer(v.cardUid);optional(v.targetId);}
template<>void Writer::write(const session::SelectCard& v){integer(v.cardUid);}
template<>void Writer::write(const session::EnterNode& v){integer(v.nodeId);}
template<>void Writer::write(const session::SelectReward& v){integer<std::uint64_t>(v.choice);}
template<>void Writer::write(const session::RestartAdventure& v){integer(v.seed);}

template<>std::string Reader::read<std::string>(){return text();}
template<>int Reader::read<int>(){return integer<int>();}
template<>unsigned int Reader::read<unsigned int>(){return integer<unsigned int>();}
template<>bool Reader::read<bool>(){return boolean();}
template<>std::vector<std::string> Reader::read<std::vector<std::string>>(){return list<std::string>();}

template<>RequestContext Reader::read<RequestContext>(){RequestContext v;v.id=integer<std::uint64_t>();v.sequence=integer<std::uint64_t>();v.scopeId=text();v.playerId=integer<ActorId>();return v;}
template<>PlayerSetupView Reader::read<PlayerSetupView>(){PlayerSetupView v;v.id=integer<ActorId>();v.name=text();v.character=enumeration<game::CharacterId>();v.maxHp=integer<int>();v.maxEnergy=integer<int>();v.drawPerTurn=integer<int>();v.deckIds=list<std::string>();return v;}
template<>game::StatusEntry Reader::read<game::StatusEntry>(){game::StatusEntry v;v.type=enumeration<game::StatusType>();v.stacks=integer<int>();return v;}
template<>game::BattleEvent Reader::read<game::BattleEvent>(){game::BattleEvent v;v.type=enumeration<game::BattleEventType>();v.round=integer<int>();v.sourceId=integer<ActorId>();v.targetId=integer<ActorId>();v.cardUid=integer<CardInstanceId>();v.cardDefId=text();v.fromPile=enumeration<game::PileType>();v.toPile=enumeration<game::PileType>();v.status=enumeration<game::StatusType>();v.damageKind=enumeration<game::DamageKind>();v.value=integer<int>();v.secondaryValue=integer<int>();v.tertiaryValue=integer<int>();v.flag=boolean();v.error=enumeration<game::CommandError>();v.detail=text();return v;}
template<>CardView Reader::read<CardView>(){CardView v;v.uid=integer<CardInstanceId>();v.ownerId=integer<ActorId>();v.definitionId=text();v.name=text();v.description=text();v.type=enumeration<game::CardType>();v.target=enumeration<game::TargetType>();v.cost=integer<int>();v.isXCost=boolean();v.affordable=boolean();v.rarity=enumeration<game::CardRarity>();v.pool=enumeration<game::CardPool>();v.artPath=text();return v;}
template<>session::EnemyIntentView Reader::read<session::EnemyIntentView>(){session::EnemyIntentView v;v.label=text();v.damage=integer<int>();v.isAttack=boolean();v.targetId=integer<ActorId>();return v;}
template<>EnemyView Reader::read<EnemyView>(){EnemyView v;v.id=integer<ActorId>();v.name=text();v.hp=integer<int>();v.maxHp=integer<int>();v.block=integer<int>();v.statuses=list<game::StatusEntry>();v.intent=read<session::EnemyIntentView>();return v;}
template<>session::SelectionView Reader::read<session::SelectionView>(){session::SelectionView v;v.playerId=integer<ActorId>();v.kind=enumeration<game::SelectionKind>();v.sourcePile=enumeration<game::PileType>();v.candidates=list<CardView>();return v;}
template<>session::MapNodeView Reader::read<session::MapNodeView>(){session::MapNodeView v;v.id=integer<int>();v.row=integer<int>();v.col=integer<int>();v.title=text();v.subtitle=text();v.kind=enumeration<game::MapNodeKind>();v.nextNodes=list<int>();v.available=boolean();v.completed=boolean();v.inProgress=boolean();return v;}
template<>GameSnapshot Reader::read<GameSnapshot>(){GameSnapshot v;v.revision=integer<std::uint64_t>();v.mode=enumeration<GameMode>();v.connection=enumeration<ConnectionState>();v.phase=enumeration<game::RunPhase>();v.controlledPlayers=list<ActorId>();v.players=list<PlayerSetupView>();v.battlePlayers=list<PlayerSetupView>();v.enemies=list<EnemyView>();v.hand=list<CardView>();v.discard=list<CardView>();v.drawCounts=list<std::size_t>();v.exhaustCounts=list<std::size_t>();v.hp=list<int>();v.maxHp=list<int>();v.playerBlocks=list<int>();v.energy=list<int>();v.maxEnergy=list<int>();v.endedTurn=list<bool>();v.round=integer<int>();v.battlePhase=enumeration<game::BattlePhase>();v.selection=optional<session::SelectionView>();v.mapNodes=list<session::MapNodeView>();v.rewards=list<CardView>();v.events=list<game::BattleEvent>();v.heroHp=integer<int>();v.heroMaxHp=integer<int>();v.completedNodes=integer<int>();v.seed=integer<std::uint64_t>();v.scopeId=text();v.heroName=text();return v;}
template<>Update Reader::read<Update>(){Update v;v.context=read<RequestContext>();v.accepted=boolean();v.error=enumeration<SessionError>();v.message=text();v.snapshot=read<GameSnapshot>();return v;}

Request readRequest(Reader& r){const auto index=r.integer<std::uint8_t>();Request result;bool matched=true;
    switch(index){case 0:{session::StartAdventure v;v.character=r.enumeration<game::CharacterId>();v.seed=r.integer<std::uint64_t>();v.customDeck=r.optional<std::vector<std::string>>();result=v;break;}
    case 1:{session::StartBattle v;v.player=r.read<PlayerSetupView>();v.seed=r.integer<std::uint64_t>();result=v;break;}
    case 2:{session::StartCoopBattle v;v.players[0]=r.read<PlayerSetupView>();v.players[1]=r.read<PlayerSetupView>();v.seed=r.integer<std::uint64_t>();result=v;break;}
    case 3:{session::PlayCard v;v.cardUid=r.integer<CardInstanceId>();v.targetId=r.optional<ActorId>();result=v;break;}
    case 4:result=session::EndTurn{};break;
    case 5:{session::SelectCard v;v.cardUid=r.integer<CardInstanceId>();result=v;break;}
    case 6:{session::EnterNode v;v.nodeId=r.integer<int>();result=v;break;}
    case 7:result=session::ContinueAfterBattle{};break;
    case 8:{session::SelectReward v;v.choice=static_cast<std::size_t>(r.integer<std::uint64_t>());result=v;break;}
    case 9:result=session::SkipReward{};break;
    case 10:{session::RestartAdventure v;v.seed=r.integer<std::uint64_t>();result=v;break;}
    default:matched=false;}
    if(!matched)r.ok=false;return result;}

} // namespace

std::vector<std::uint8_t> MessageCodec::encode(const WireMessage& message){Writer w;w.enumeration(message.kind);w.integer(message.requestId);w.integer(message.sequence);w.text(message.hello);w.write(message.context);w.boolean(message.request.has_value());if(message.request)w.variant(*message.request);w.boolean(message.update.has_value());if(message.update)w.write(*message.update);return w.data;}

std::optional<WireMessage> MessageCodec::decode(std::span<const std::uint8_t> bytes){if(bytes.empty()||bytes.size()>maxMessageBytes)return std::nullopt;Reader r{bytes};WireMessage m;m.kind=r.enumeration<MessageKind>();m.requestId=r.integer<std::uint64_t>();m.sequence=r.integer<std::uint64_t>();m.hello=r.text();m.context=r.read<RequestContext>();if(r.boolean())m.request=readRequest(r);if(r.boolean())m.update=r.read<Update>();if(!r.ok||r.pos!=r.data.size())return std::nullopt;return m;}

void FrameBuffer::append(std::span<const std::uint8_t> bytes){data_.insert(data_.end(),bytes.begin(),bytes.end());}
std::optional<std::vector<std::uint8_t>> FrameBuffer::next(){if(data_.size()<4)return std::nullopt;const std::uint32_t n=static_cast<std::uint32_t>(data_[0])|static_cast<std::uint32_t>(data_[1])<<8|static_cast<std::uint32_t>(data_[2])<<16|static_cast<std::uint32_t>(data_[3])<<24;if(n>maxMessageBytes){data_.clear();return std::nullopt;}if(data_.size()<4+n)return std::nullopt;std::vector<std::uint8_t> result(data_.begin()+4,data_.begin()+4+n);data_.erase(data_.begin(),data_.begin()+4+n);return result;}
} // namespace spire::net
