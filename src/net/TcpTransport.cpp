#include "spire/net/Transport.hpp"

#include <uv.h>

#include <cstring>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace spire::net {
namespace {

struct SharedState;

struct TcpConnection final : IConnection {
    explicit TcpConnection(std::shared_ptr<SharedState> owner):state_(std::move(owner)){}
    void send(std::span<const std::uint8_t>)override;
    void close()override;
    bool connected()const override;
    std::shared_ptr<SharedState> state_;
};

struct SharedState : std::enable_shared_from_this<SharedState> {
    uv_loop_t loop{};
    uv_tcp_t server{};
    uv_tcp_t client{};
    bool serverActive=false;
    bool clientActive=false;
    bool closing=false;
    std::shared_ptr<TcpConnection> connection;
    ITransport* transport=nullptr;
    FrameBuffer frames;
    SharedState(){uv_loop_init(&loop);server.data=this;client.data=this;}
    ~SharedState(){closeAll();uv_run(&loop,UV_RUN_DEFAULT);uv_loop_close(&loop);}
    void closeAll();
};

void allocBuffer(uv_handle_t*,std::size_t,uv_buf_t* buffer){buffer->base=new char[16384];buffer->len=16384;}
void freeBuffer(const uv_buf_t* buffer){delete[] buffer->base;}
void closeHandle(uv_handle_t* handle){if(handle&&uv_is_active(handle)&&!uv_is_closing(handle))uv_close(handle,nullptr);}

void TcpConnection::close(){if(state_)state_->closeAll();}
bool TcpConnection::connected()const{return state_&&state_->clientActive&&!uv_is_closing(reinterpret_cast<uv_handle_t*>(&state_->client));}
void afterWrite(uv_write_t* req,int){delete[] static_cast<char*>(req->data);delete req;}
void TcpConnection::send(std::span<const std::uint8_t> bytes){if(!connected())return;auto* req=new uv_write_t{};auto* data=new char[bytes.size()];std::memcpy(data,bytes.data(),bytes.size());req->data=data;uv_buf_t buf{}; buf.base = data; buf.len = static_cast<unsigned>(bytes.size());uv_write(req,reinterpret_cast<uv_stream_t*>(&state_->client),&buf,1,afterWrite);}

void onRead(uv_stream_t* stream,ssize_t nread,const uv_buf_t* buf){auto* state=static_cast<SharedState*>(stream->data);if(nread>0){state->frames.append({reinterpret_cast<const std::uint8_t*>(buf->base),static_cast<std::size_t>(nread)});while(auto bytes=state->frames.next())if(state->transport&&state->transport->onMessage)state->transport->onMessage(*bytes);}else if(nread<0&&nread!=UV_EAGAIN){state->closeAll();if(state->transport&&state->transport->onConnectionChanged)state->transport->onConnectionChanged(false);}freeBuffer(buf);}

void onConnection(uv_stream_t* server,int status){auto* state=static_cast<SharedState*>(server->data);if(status<0||state->clientActive)return;uv_tcp_init(&state->loop,&state->client);state->client.data=state;if(uv_accept(server,reinterpret_cast<uv_stream_t*>(&state->client))==0){state->clientActive=true;state->connection=std::make_shared<TcpConnection>(state->shared_from_this());if(state->transport&&state->transport->onConnectionChanged)state->transport->onConnectionChanged(true);uv_read_start(reinterpret_cast<uv_stream_t*>(&state->client),allocBuffer,onRead);}else closeHandle(reinterpret_cast<uv_handle_t*>(&state->client));}

void onConnect(uv_connect_t* req,int status){auto* state=static_cast<SharedState*>(req->data);delete req;if(status<0){state->closeAll();if(state->transport&&state->transport->onConnectionChanged)state->transport->onConnectionChanged(false);return;}state->clientActive=true;if(state->transport&&state->transport->onConnectionChanged)state->transport->onConnectionChanged(true);uv_read_start(reinterpret_cast<uv_stream_t*>(&state->client),allocBuffer,onRead);}

void SharedState::closeAll(){if(serverActive){closeHandle(reinterpret_cast<uv_handle_t*>(&server));serverActive=false;}if(clientActive){closeHandle(reinterpret_cast<uv_handle_t*>(&client));clientActive=false;}if(connection)connection->state_.reset();}

class TcpTransport final : public ITransport {
public:
    TcpTransport(){state_=std::make_shared<SharedState>();state_->transport=this;}
    ~TcpTransport()override{close();}
    void poll()override{if(state_)uv_run(&state_->loop,UV_RUN_NOWAIT);}
    void listen(std::uint16_t port)override{if(state_->serverActive)return;uv_tcp_init(&state_->loop,&state_->server);state_->server.data=state_.get();sockaddr_in addr{};if(uv_ip4_addr("0.0.0.0",port,&addr)!=0)throw std::runtime_error("Invalid listen address");if(uv_tcp_bind(&state_->server,reinterpret_cast<const sockaddr*>(&addr),0)!=0)throw std::runtime_error("Cannot bind listen port");if(uv_listen(reinterpret_cast<uv_stream_t*>(&state_->server),16,onConnection)!=0)throw std::runtime_error("Cannot listen on port");state_->serverActive=true;}
    void connect(std::string_view host,std::uint16_t port)override{if(state_->clientActive)return;uv_tcp_init(&state_->loop,&state_->client);state_->client.data=state_.get();auto* req=new uv_connect_t{};req->data=state_.get();sockaddr_in addr{};if(uv_ip4_addr(std::string(host).c_str(),port,&addr)!=0){delete req;throw std::runtime_error("Invalid host address");}uv_tcp_connect(req,&state_->client,reinterpret_cast<const sockaddr*>(&addr),onConnect);}
    void close()override{if(state_)state_->closeAll();}
    std::shared_ptr<IConnection> connection()const override{return state_?state_->connection:nullptr;}
private:
    std::shared_ptr<SharedState> state_;
};

} // namespace

std::unique_ptr<ITransport> createTcpTransport(){return std::make_unique<TcpTransport>();}
} // namespace spire::net
