#pragma once

#include <functional>
#include <memory>

namespace spire::session {
class IGameSession;
using SessionFactory = std::function<std::shared_ptr<IGameSession>()>;
}
