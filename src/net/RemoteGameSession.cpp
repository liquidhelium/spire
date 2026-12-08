#include "spire/net/RemoteGameSession.hpp"

#include <utility>

namespace spire::net {
using namespace spire::session;

RemoteGameSession::RemoteGameSession(std::shared_ptr<net::IConnection> connection):connection_(std::move(connection)){snapshot_.connection=ConnectionState::Connected;}

GameSnapshot RemoteGameSession::snapshot()const{return snapshot_;}

void RemoteGameSession::submit(RequestContext context,Request request){
    if(!connection_||!connection_->connected()){snapshot_.connection=ConnectionState::Disconnected;pending_.push_back({context,false,SessionError::InvalidRequest,"连接已断开",snapshot_});return;}
    if(!scopeId_.empty()&&context.scopeId!=scopeId_){pending_.push_back({context,false,SessionError::InvalidRequest,"请求不属于当前游戏",snapshot_});return;}
    net::WireMessage message{.kind=net::MessageKind::Request,.requestId=context.id,.sequence=context.sequence,.context=context,.request=std::move(request)};
    const auto bytes=net::MessageCodec::encode(message);
    std::vector<std::uint8_t> frame(4);const auto n=static_cast<std::uint32_t>(bytes.size());for(unsigned i=0;i<4;++i)frame[i]=static_cast<std::uint8_t>(n>>(i*8));frame.insert(frame.end(),bytes.begin(),bytes.end());connection_->send(frame);
}

void RemoteGameSession::receive(std::span<const std::uint8_t> bytes){
    const auto message=net::MessageCodec::decode(bytes);
    if(!message||message->kind!=net::MessageKind::Update||!message->update)return;
    const auto update=*message->update;
    if(message->sequence<=lastSequence_)return;
    if(!scopeId_.empty()&&update.snapshot.scopeId!=scopeId_)return;
    lastSequence_=message->sequence;scopeId_=update.snapshot.scopeId;snapshot_=update.snapshot;pending_.push_back(update);
}
std::vector<Update> RemoteGameSession::drainUpdates(){return std::exchange(pending_,{});}
void RemoteGameSession::disconnect(){if(connection_)connection_->close();snapshot_.connection=ConnectionState::Disconnected;}

HostGameSession::HostGameSession():local_(){}
void HostGameSession::attach(ActorId playerId,std::shared_ptr<net::IConnection> connection){if(playerId)connections_[playerId]=std::move(connection);}
void HostGameSession::detach(ActorId playerId){connections_.erase(playerId);}
void HostGameSession::receive(ActorId playerId,std::span<const std::uint8_t> bytes){
    const auto message=net::MessageCodec::decode(bytes);
    if(!message||message->kind!=net::MessageKind::Request||!message->request)return;
    const auto& context=message->context;
    if(context.playerId!=playerId)return;
    const auto snapshot=local_.snapshot();
    if(!snapshot.scopeId.empty()&&context.scopeId!=snapshot.scopeId)return;
    if(auto it=responses_.find(context.id);it!=responses_.end()){publish(context,it->second);return;}
    local_.submit(context,*message->request);
    for(auto& update:local_.drainUpdates()){responses_[context.id]=update;publish(context,update);}
}
void HostGameSession::publish(RequestContext context,Update update){
    for(auto& [id,connection]:connections_){if(!connection||!connection->connected())continue;net::WireMessage message{.kind=net::MessageKind::Update,.requestId=context.id,.sequence=context.sequence,.context=context,.update=update};const auto bytes=net::MessageCodec::encode(message);std::vector<std::uint8_t> frame(4);const auto n=static_cast<std::uint32_t>(bytes.size());for(unsigned i=0;i<4;++i)frame[i]=static_cast<std::uint8_t>(n>>(i*8));frame.insert(frame.end(),bytes.begin(),bytes.end());connection->send(frame);}
}
} // namespace spire::net
